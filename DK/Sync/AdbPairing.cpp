#include "AdbPairing.h"
#include <algorithm>
#include <chrono>

namespace dk::sync::adb {
using namespace apple::crypto;

namespace {
using View = std::span<const std::uint8_t>;
constexpr std::uint8_t kVersion = 1, kSpake2Message = 0, kPeerInfo = 1;
constexpr std::uint8_t kRsaPublicKey = 0, kDeviceId = 1;
constexpr std::size_t kPeerInfoSize = 8192, kMaxPayload = 2 * kPeerInfoSize;

// These names and labels include their terminating NUL in Android's code.
constexpr std::string_view kClientName{"adb pair client\0", 16}, kServerName{"adb pair server\0", 16};
constexpr std::string_view kExportLabel{"adb-label\0", 10};
constexpr std::string_view kKeyInfo{"adb pairing_auth aes-128-gcm key"};

View bytes(std::string_view text) { return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()}; }

class Packets {
public:
    Packets(AdbTls& tls, int timeoutMs)
        : tls_(tls), end_(std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs)) {}
    bool send(std::uint8_t type, View payload) {
        const auto size = static_cast<std::uint32_t>(payload.size());
        Bytes out{kVersion, type, static_cast<std::uint8_t>(size >> 24), static_cast<std::uint8_t>(size >> 16),
                  static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>(size)};
        out.insert(out.end(), payload.begin(), payload.end());
        return tls_.writeAll(out, left());
    }
    // An empty optional is a lost connection; an empty packet is a malformed one.
    std::optional<Bytes> receive(std::uint8_t type) {
        std::array<std::uint8_t, 6> head{};
        if (!tls_.readExact(head, left())) return {};
        const std::size_t size = std::size_t{head[2]} << 24 | std::size_t{head[3]} << 16 | std::size_t{head[4]} << 8 | head[5];
        if (head[0] != kVersion || head[1] != type || !size || size > kMaxPayload) return Bytes{};
        Bytes out(size);
        if (!tls_.readExact(out, left())) return {};
        return out;
    }

private:
    int left() const {
        return static_cast<int>(std::max<long long>(1, std::chrono::duration_cast<std::chrono::milliseconds>(
            end_ - std::chrono::steady_clock::now()).count()));
    }
    AdbTls& tls_;
    std::chrono::steady_clock::time_point end_;
};
} // namespace

PairingOutcome pairWithPhone(std::unique_ptr<apple::IByteStream> transport, const AdbKey& key,
                             std::string_view password, std::string_view label, int timeoutMs) {
    const auto ended = [](PairingResult result) { return PairingOutcome{result, {}}; };
    const auto tls = AdbTls::connect(std::move(transport), key, timeoutMs);
    if (!tls) return ended(PairingResult::connectionLost);
    // The password is tied to this very TLS connection, so nobody can sit in between.
    auto exported = tls->exportKey(kExportLabel, 64);
    if (!exported) return ended(PairingResult::protocolError);
    Bytes secret(password.begin(), password.end());
    secret.insert(secret.end(), exported->begin(), exported->end());
    secureZero(*exported);
    Spake2Ed25519 spake;
    const bool ready = spake.init(Spake2Ed25519::Role::alice, bytes(kClientName), bytes(kServerName), secret);
    secureZero(secret);
    if (!ready) return ended(PairingResult::protocolError);

    Packets packets(*tls, timeoutMs);
    if (!packets.send(kSpake2Message, spake.message())) return ended(PairingResult::connectionLost);
    const auto reply = packets.receive(kSpake2Message);
    if (!reply) return ended(PairingResult::connectionLost);
    auto shared = spake.process(*reply);
    if (!shared) return ended(PairingResult::protocolError);
    auto prk = hmacSha256(std::array<std::uint8_t, 32>{}, *shared);
    secureZero(*shared);
    auto derived = prk ? hkdfExpandSha256(*prk, bytes(kKeyInfo), 16) : std::nullopt;
    if (!derived) return ended(PairingResult::protocolError);
    secureZero(*prk);
    const std::span<const std::uint8_t, 16> aes(derived->data(), 16);
    // Each side counts its own messages from zero, and sends only one.
    static constexpr std::array<std::uint8_t, 12> nonce{};

    Bytes info(kPeerInfoSize);
    const auto line = key.androidPublicKey(label);
    if (line.size() + 2 > info.size()) return ended(PairingResult::protocolError);
    info[0] = kRsaPublicKey;
    std::copy(line.begin(), line.end(), info.begin() + 1);
    const auto sealed = aes128GcmEncrypt(aes, nonce, {}, info);
    if (!sealed || !packets.send(kPeerInfo, *sealed)) return ended(PairingResult::connectionLost);
    const auto theirs = packets.receive(kPeerInfo);
    // The phone answers only when it could open our message; with a wrong
    // password it hangs up.
    if (!theirs) return ended(PairingResult::wrongPassword);
    const auto opened = aes128GcmDecrypt(aes, nonce, {}, *theirs);
    secureZero(*derived);
    if (!opened) return ended(PairingResult::wrongPassword);
    if (opened->size() != kPeerInfoSize || (*opened)[0] != kDeviceId) return ended(PairingResult::protocolError);
    const auto end = std::find(opened->begin() + 1, opened->end(), 0);
    return {PairingResult::paired, std::string(opened->begin() + 1, end)};
}
} // namespace dk::sync::adb
