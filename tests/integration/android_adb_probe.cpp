// Runs Daste's own wireless-debugging code against a real Android system
// (.github/workflows/android-clipboard-emulator.yml, on Linux) and against
// AndroidLinkTest.py (on Windows with the Windows sockets and cryptography).
//   probe new STATE                              a key and identity without a phone
//   probe pair HOST PORT PASSWORD STATE
//   probe sync HOST PORT STATE HELPER.jar        texts as hex lines on stdin/stdout
//   probe forget HOST PORT STATE
// STATE holds the throwaway key in the clear; the product protects it with DPAPI.
#include "AdbPairing.h"
#include "AndroidClipSession.h"
#ifdef _WIN32
#include "../../DK/Services/WindowsIPhoneProbe.h"
#else
#include <netdb.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include <fstream>
#include <iostream>
#include <iterator>

using namespace dk::sync;
using namespace dk::sync::adb;

namespace {
#ifdef _WIN32
std::unique_ptr<apple::IByteStream> dial(const char* host, const char* port) {
    const auto endpoint = dk::win32::parseIPhoneEndpoint(std::string(host) + ":" + port, 0);
    return endpoint ? dk::win32::connectWinsockStream(*endpoint, 4000) : nullptr;
}
#else
class Socket final : public apple::IByteStream {
public:
    explicit Socket(int fd) : fd_(fd) {}
    ~Socket() override { close(); ::close(fd_); }
    bool writeAll(std::span<const std::uint8_t> data, int) override {
        while (!data.empty()) {
            const auto n = ::send(fd_, data.data(), data.size(), MSG_NOSIGNAL);
            if (n <= 0) return false;
            data = data.subspan(static_cast<std::size_t>(n));
        }
        return true;
    }
    std::optional<std::size_t> readSome(std::span<std::uint8_t> out, int ms) override {
        pollfd p{fd_, POLLIN, 0};
        if (::poll(&p, 1, ms) <= 0) return {};
        const auto n = ::recv(fd_, out.data(), out.size(), 0);
        if (n < 0) return {};
        return static_cast<std::size_t>(n);
    }
    void close() noexcept override { ::shutdown(fd_, SHUT_RDWR); }
private:
    int fd_;
};

std::unique_ptr<apple::IByteStream> dial(const char* host, const char* port) {
    addrinfo hints{}, *found = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &found) != 0) return {};
    const int fd = ::socket(found->ai_family, found->ai_socktype, 0);
    const bool ok = ::connect(fd, found->ai_addr, found->ai_addrlen) == 0;
    freeaddrinfo(found);
    if (!ok) return {};
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    return std::make_unique<Socket>(fd);
}
#endif

Bytes load(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
std::string hex(std::string_view text) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    for (const unsigned char c : text) { out += digits[c >> 4]; out += digits[c & 15]; }
    return out;
}
std::string unhex(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i + 1 < text.size(); i += 2) out += static_cast<char>(std::stoi(text.substr(i, 2), nullptr, 16));
    return out;
}
bool save(const char* path, const PhoneIdentity& identity, const AdbKey& key) {
    const auto blob = key.exportPrivate();
    std::ofstream out(path, std::ios::binary);
    if (blob) out << identity.folder << std::string(identity.secret.begin(), identity.secret.end()) << std::string(blob->begin(), blob->end());
    return blob && out.good();
}
int fail(const std::string& why) {
    std::cout << "failed " << why << std::endl;
    return 1;
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "new") {
        const auto key = AdbKey::generate();
        const auto identity = PhoneIdentity::create();
        if (!key || !identity || !save(argv[2], *identity, *key)) return fail("state");
        std::cout << hex({reinterpret_cast<const char*>(key->certificate().data()), key->certificate().size()}) << " "
                  << hex({reinterpret_cast<const char*>(identity->secret.data()), identity->secret.size()}) << std::endl;
        return 0;
    }
    if (argc < 5) return 2;
    const std::string mode = argv[1];
    auto link = dial(argv[2], argv[3]);
    if (!link) return fail("dial");
    if (mode == "pair") {
        const auto key = AdbKey::generate();
        const auto identity = PhoneIdentity::create();
        const auto result = pairWithPhone(std::move(link), *key, argv[4], "Daste@test");
        if (result.result != PairingResult::paired) return fail("pairing " + std::to_string(static_cast<int>(result.result)));
        if (!save(argv[5], *identity, *key)) return fail("state");
        std::cout << "paired " << result.deviceId << std::endl;
        return 0;
    }
    const auto state = load(argv[4]);
    if (state.size() < 41) return 2;
    PhoneIdentity identity{std::string(state.begin(), state.begin() + 8), {}};
    std::copy_n(state.begin() + 8, 32, identity.secret.begin());
    const auto key = AdbKey::import(std::span(state).subspan(40));
    AdbFailure failure;
    const auto adb = AdbConnection::connect(std::move(link), *key, 10000, &failure);
    if (!adb) return fail("connect " + std::to_string(static_cast<int>(failure)));
    std::cout << "connected " << adb->model() << std::endl;
    if (mode == "enroll") return AndroidClipSession::enroll(*adb, identity) ? 0 : fail("enroll");
    if (mode == "forget") return AndroidClipSession::remove(*adb, identity) ? 0 : fail("forget");
    if (mode == "wrong") identity.secret[0] ^= 1;
    if (argc < 6) return 2;
    SessionFailure why;
    std::vector<std::string> details;
    const auto session = AndroidClipSession::open(*adb, identity, load(argv[5]), &why, &details);
    for (const auto& line : details) std::cout << "detail " << line << std::endl;
    if (!session) return fail("session " + std::to_string(static_cast<int>(why)) + " " + adb->endedBy());
    for (const auto& [name, value] : session->info()) std::cout << "info " << name << " " << value << std::endl;
    std::thread reader([&] {
        while (const auto event = session->next(60000)) {
            if (event->kind == ClipEvent::Kind::text) std::cout << "clip " << event->catchUp << " " << hex(event->text) << std::endl;
            if (event->kind == ClipEvent::Kind::stored) std::cout << "stored " << event->sequence << " " << int(event->result) << std::endl;
            if (event->kind == ClipEvent::Kind::note) std::cout << "note " << event->text << std::endl;
        }
        std::cout << "ended" << std::endl;
        std::_Exit(0);
    });
    std::uint32_t sequence = 0;
    for (std::string line; std::getline(std::cin, line);) {
        if (line == "ping" ? !session->ping() : !session->sendText(++sequence, unhex(line), false)) break;
    }
    session->close();
    reader.join();
}
