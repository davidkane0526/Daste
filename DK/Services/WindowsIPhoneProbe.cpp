#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shlobj.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <tcpmib.h>
#include <windns.h>
#include <wincrypt.h>
#include "WindowsIPhoneProbe.h"
#include "ApplePairingDiscoveryTag.h"
#include "../Sync/AppleCrypto.h"
#include "../Sync/AppleRemotePairing.h"
#include "../Sync/AppleRemoteXpc.h"
#include "../Sync/AppleTlsPskTunnel.h"
#include "../Sync/AppleUserspaceTcp.h"
#include "../Sync/AppleUsbCoreDevice.h"
#include "../Sync/WindowsIdentity.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>
#include <thread>
#include <unordered_map>

// All iPhone USB (usbmuxd, lockdownd TLS, CoreDeviceProxy CDTunnel) and WLAN paths
// run purely in C++20 using Windows Winsock2/Schannel/CNG without idevice_ffi.dll.

namespace dk::win32 {
namespace {

bool ensureWinsock() noexcept {
    static const bool ok = [] {
        WSADATA data{};
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return ok;
}

class WinsockByteStream final : public sync::apple::IByteStream {
public:
    explicit WinsockByteStream(SOCKET s, const std::atomic_bool* cancel = nullptr) noexcept
        : s_(s), cancel_(cancel) {}
    ~WinsockByteStream() override { close(); }

    bool writeAll(std::span<const std::uint8_t> data, int timeoutMs) override {
        if (s_ == INVALID_SOCKET) return false;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (!data.empty()) {
            if (!wait(true, deadline)) { close(); return false; }
            const int n = ::send(s_, reinterpret_cast<const char*>(data.data()),
                                 static_cast<int>(data.size()), 0);
            if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) continue;
            if (n <= 0) { close(); return false; }
            data = data.subspan(static_cast<std::size_t>(n));
        }
        return true;
    }

    std::optional<std::size_t> readSome(std::span<std::uint8_t> out, int timeoutMs) override {
        if (s_ == INVALID_SOCKET || out.empty()) return std::nullopt;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (wait(false, deadline)) {
            const int n = ::recv(s_, reinterpret_cast<char*>(out.data()),
                                 static_cast<int>(out.size()), 0);
            if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) continue;
            if (n == SOCKET_ERROR) { close(); return std::nullopt; }
            if (n == 0) { close(); return 0; }
            return static_cast<std::size_t>(n);
        }
        return std::nullopt;
    }

    void close() noexcept override {
        const SOCKET s = s_.exchange(INVALID_SOCKET);
        if (s != INVALID_SOCKET) {
            ::shutdown(s, SD_BOTH);
            ::closesocket(s);
        }
    }

private:
    bool cancelled() const noexcept { return cancel_ && cancel_->load(); }

    bool wait(bool writing, std::chrono::steady_clock::time_point deadline) const noexcept {
        for (;;) {
            const SOCKET s = s_.load();
            if (s == INVALID_SOCKET || cancelled()) return false;
            auto leftUs = std::chrono::duration_cast<std::chrono::microseconds>(
                deadline - std::chrono::steady_clock::now()).count();
            if (leftUs <= 0) return false;
            leftUs = std::min<decltype(leftUs)>(leftUs, 100000);
            timeval tv{static_cast<long>(leftUs / 1000000), static_cast<long>(leftUs % 1000000)};
            fd_set ready, errors;
            FD_ZERO(&ready);
            FD_ZERO(&errors);
            FD_SET(s, &ready);
            FD_SET(s, &errors);
            const int n = ::select(0, writing ? nullptr : &ready,
                                   writing ? &ready : nullptr, &errors, &tv);
            if (cancelled() || s_.load() == INVALID_SOCKET) return false;
            if (n == SOCKET_ERROR || FD_ISSET(s, &errors)) return false;
            if (n > 0 && FD_ISSET(s, &ready)) return true;
        }
    }

    std::atomic<SOCKET> s_{INVALID_SOCKET};
    const std::atomic_bool* cancel_ = nullptr;
};

class TlsCarrier final : public sync::apple::IIpv6PacketCarrier {
public:
    explicit TlsCarrier(sync::apple::AppleTlsPskTunnel& tunnel) noexcept : tunnel_(tunnel) {}

    bool sendPacket(std::span<const std::uint8_t> packet, int timeoutMs) override {
        return tunnel_.sendIpv6Packet(packet, timeoutMs);
    }

    bool recvPacket(sync::apple::Bytes& outPacket, int timeoutMs, bool& timedOut) override {
        return tunnel_.recvIpv6Packet(outPacket, timeoutMs, timedOut);
    }

    void closeCarrier() noexcept override {
        tunnel_.close();
    }

private:
    sync::apple::AppleTlsPskTunnel& tunnel_;
};

class PairingLock {
    HANDLE file_ = INVALID_HANDLE_VALUE;
public:
    explicit PairingLock(const std::filesystem::path& directory) {
        const auto path = directory / L"iPhonePairing.lock";
        file_ = CreateFileW(path.c_str(), GENERIC_READ | DELETE, 0, nullptr,
                            OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    }
    ~PairingLock() { if (file_ != INVALID_HANDLE_VALUE) CloseHandle(file_); }
    explicit operator bool() const noexcept { return file_ != INVALID_HANDLE_VALUE; }
    PairingLock(const PairingLock&) = delete;
    PairingLock& operator=(const PairingLock&) = delete;
};

IPhoneProbeResult mapUsbOpenStatus(sync::apple::UsbCoreDeviceStatus st) noexcept {
    using S = sync::apple::UsbCoreDeviceStatus;
    using R = IPhoneProbeResult;
    switch (st) {
    case S::serviceUnavailable: return R::appleServiceUnavailable;
    case S::noUsbDevice: return R::noUsbDevice;
    case S::multipleUsbDevices: return R::multipleUsbDevices;
    case S::missingTrust: return R::missingTrust;
    default: return R::usbTunnelUnavailable;
    }
}

IPhoneProbeResult enrollOverUsb(
    sync::apple::UsbCoreDeviceProxy& proxy,
    std::string_view udid,
    const std::filesystem::path& path) {
    using Result = IPhoneProbeResult;
    const PairingLock lock(path.parent_path());
    if (!lock) return Result::remotePairingSaveFailed;
    if (std::filesystem::exists(path)) return Result::remotePairingAlreadySaved;

    const auto id = sync::win::randomId();
    if (!id) return Result::remotePairingFailed;
    const auto hostName = "Daste Clipboard " + id->substr(0, 12);

    const auto& info = proxy.info();
    sync::apple::UserspaceTcpStack stack(
        proxy, info.clientAddress, info.serverAddress, info.mtu, false);
    if (!stack.valid()) return Result::remotePairingFailed;

    auto rsdStream = stack.connect(info.serverRsdPort, 8000);
    if (!rsdStream) return Result::remotePairingFailed;
    const auto rsd = sync::apple::performRsdHandshake(
        *rsdStream, sync::apple::defaultRsdHostUuid(), 8000);
    rsdStream->close();
    if (!rsd) return Result::remotePairingFailed;

    const auto tsIt = rsd->services.find("com.apple.internal.dt.coredevice.untrusted.tunnelservice");
    if (tsIt == rsd->services.end()) return Result::remotePairingFailed;

    auto tsStream = stack.connect(tsIt->second.port, 8000);
    if (!tsStream) return Result::remotePairingFailed;
    sync::apple::RemoteXpcSession xpc(*tsStream);
    if (!xpc.init(8000)) return Result::remotePairingFailed;
    // Consume the initial tunnelservice greeting event before starting RPPairing.
    if (!xpc.recvRoot(8000)) return Result::remotePairingFailed;

    sync::apple::XpcRpPairingTransport rpTx(xpc);
    sync::apple::AppleRemotePairingClient rpClient;
    sync::apple::IPhonePairingRecord newRecord;
    const auto status = rpClient.pairSetup(rpTx, hostName, newRecord, 60000);
    tsStream->close();
    if (status != sync::apple::PairSetupStatus::ok) {
        return Result::remotePairingFailed;
    }
    if (newRecord.deviceUdid.empty() && !udid.empty()) {
        newRecord.deviceUdid = std::string(udid);
    }
    if (!sync::apple::savePairingRecord(path, newRecord)) {
        return Result::remotePairingSaveFailed;
    }
    return Result::remotePairingSaved;
}

IPhoneProbeResult inspectCoreDeviceRsdServices(const sync::apple::RsdHandshakeResult& rsd) noexcept {
    if (rsd.services.find("com.apple.coredevice.pasteboardservice") != rsd.services.end()) {
        return IPhoneProbeResult::pasteboardAvailable;
    }
    for (const char* probeSvc : {
             "com.apple.coredevice.deviceinfo",
             "com.apple.coredevice.appservice",
             "com.apple.coredevice.diagnosticsservice"}) {
        if (rsd.services.find(probeSvc) != rsd.services.end()) {
            return IPhoneProbeResult::pasteboardUnavailable;
        }
    }
    return IPhoneProbeResult::ddiRequired;
}

IPhoneProbeResult runUsb(bool pair) noexcept {
    using Result = IPhoneProbeResult;
    try {
        std::filesystem::path path;
        if (pair) {
            path = sync::apple::defaultPairingRecordPath();
            if (path.empty()) return Result::remotePairingSaveFailed;
            if (std::filesystem::exists(path)) return Result::remotePairingAlreadySaved;
        }

        sync::apple::UsbOpenOptions opts;
        opts.enableWifiConnections = pair;
        opts.timeoutMs = pair ? 12000 : 8000;
        auto opened = sync::apple::openUsbCoreDeviceProxy(opts);
        if (opened.status != sync::apple::UsbCoreDeviceStatus::ok || !opened.proxy) {
            return mapUsbOpenStatus(opened.status);
        }

        if (pair) {
            return enrollOverUsb(*opened.proxy, opened.udid, path);
        }

        const auto& info = opened.proxy->info();
        sync::apple::UserspaceTcpStack outerStack(
            *opened.proxy, info.clientAddress, info.serverAddress, info.mtu, true);
        if (!outerStack.valid()) return Result::usbTunnelUnavailable;

        auto outerRsdStream = outerStack.connect(info.serverRsdPort, 8000);
        if (!outerRsdStream) {
            outerStack.stop();
            return Result::usbTunnelUnavailable;
        }
        const auto outerRsd = sync::apple::performRsdHandshake(
            *outerRsdStream, sync::apple::defaultRsdHostUuid(), 8000);
        outerRsdStream->close();
        if (!outerRsd) {
            outerStack.stop();
            return Result::usbTunnelUnavailable;
        }

        if (outerRsd->services.find("com.apple.coredevice.pasteboardservice") != outerRsd->services.end()) {
            outerStack.stop();
            return Result::pasteboardAvailable;
        }

        sync::apple::IPhonePairingRecord rec;
        const auto recStatus = sync::apple::loadPairingRecord(sync::apple::defaultPairingRecordPath(), rec);
        const auto tsIt = outerRsd->services.find("com.apple.internal.dt.coredevice.untrusted.tunnelservice");
        if (recStatus != sync::apple::PairingLoadStatus::ok || tsIt == outerRsd->services.end()) {
            outerStack.stop();
            return inspectCoreDeviceRsdServices(*outerRsd);
        }

        auto tsStream = outerStack.connect(tsIt->second.port, 8000);
        if (!tsStream) {
            outerStack.stop();
            return Result::usbTunnelUnavailable;
        }
        sync::apple::RemoteXpcSession tsXpc(*tsStream);
        if (!tsXpc.init(8000) || !tsXpc.recvRoot(8000)) {
            tsStream->close();
            outerStack.stop();
            return Result::usbTunnelUnavailable;
        }

        sync::apple::XpcRpPairingTransport rpTx(tsXpc);
        sync::apple::AppleRemotePairingClient rpClient;
        if (rpClient.pairVerify(rpTx, rec, 6000) != sync::apple::PairVerifyStatus::ok) {
            tsStream->close();
            outerStack.stop();
            return Result::usbTunnelUnavailable;
        }
        const auto tunnelPort = rpClient.createTcpListener(rpTx, GetCurrentProcessId(), 5000);
        if (!tunnelPort) {
            tsStream->close();
            outerStack.stop();
            return Result::usbTunnelUnavailable;
        }

        auto dataStream = outerStack.connect(*tunnelPort, 6000);
        if (!dataStream) {
            tsStream->close();
            outerStack.stop();
            return Result::usbTunnelUnavailable;
        }

        sync::apple::AppleTlsPskTunnel tlsTunnel(*dataStream);
        if (!tlsTunnel.connect(rpClient.encryptionKey(), 8000)) {
            tlsTunnel.close();
            tsStream->close();
            outerStack.stop();
            return Result::usbTunnelUnavailable;
        }

        TlsCarrier tlsCarrier(tlsTunnel);
        sync::apple::UserspaceTcpStack innerStack(
            tlsCarrier, tlsTunnel.info().clientAddress, tlsTunnel.info().serverAddress,
            tlsTunnel.info().mtu, true);
        if (!innerStack.valid()) {
            tlsTunnel.close();
            tsStream->close();
            outerStack.stop();
            return Result::usbTunnelUnavailable;
        }

        auto authRsdStream = innerStack.connect(tlsTunnel.info().serverRsdPort, 6000);
        std::optional<sync::apple::RsdHandshakeResult> authRsd;
        if (authRsdStream) {
            authRsd = sync::apple::performRsdHandshake(
                *authRsdStream, sync::apple::defaultRsdHostUuid(), 6000);
            authRsdStream->close();
        }
        innerStack.stop();
        tlsTunnel.close();
        tsStream->close();
        outerStack.stop();

        if (!authRsd) return Result::usbTunnelUnavailable;
        return inspectCoreDeviceRsdServices(*authRsd);
    } catch (...) {
        return Result::usbTunnelUnavailable;
    }
}

// ---------------- LAN mDNS discovery ----------------

struct LanInterface {
    ULONG ipv4Index = 0;
    ULONG ipv6Index = 0;
    std::vector<in_addr> ipv4Addrs;
    std::vector<in6_addr> ipv6LinkLocals;
};

bool matchesBase64DiscoveryTag(
    const sync::apple::DiscoveryKey& key,
    std::string_view identifier,
    std::string_view tokenB64) noexcept {
    sync::apple::DiscoveryTag tag{};
    DWORD length = static_cast<DWORD>(tag.size());
    if (tokenB64.size() != 8 ||
        !CryptStringToBinaryA(tokenB64.data(), 8, CRYPT_STRING_BASE64 | CRYPT_STRING_STRICT,
                              tag.data(), &length, nullptr, nullptr) ||
        length != tag.size()) {
        return false;
    }
    return sync::apple::matchesDiscoveryTag(key, identifier, tag);
}

void appendValidIpv4Endpoint(
    in_addr v4, std::uint16_t port, std::vector<IPhoneEndpoint>& out) {
    const std::uint32_t hostOrder = ntohl(v4.s_addr);
    const std::uint8_t top = static_cast<std::uint8_t>(hostOrder >> 24);
    const bool isLinkLocal = ((hostOrder >> 16) == 0xa9feu);
    if (top == 0 || top == 127 || top >= 224 || isLinkLocal) return;
    IPhoneEndpoint ep;
    auto* sin = reinterpret_cast<sockaddr_in*>(&ep.addr);
    sin->sin_family = AF_INET;
    sin->sin_addr = v4;
    sin->sin_port = htons(port);
    ep.addrLen = sizeof(sockaddr_in);
    ep.port = port;
    ep.isIpv4 = true;
    char ipBuf[INET_ADDRSTRLEN]{};
    if (InetNtopA(AF_INET, &v4, ipBuf, sizeof(ipBuf))) {
        ep.display = std::string(ipBuf) + ":" + std::to_string(port);
        out.push_back(std::move(ep));
    }
}

void appendValidIpv6Endpoint(
    const in6_addr& v6, std::uint16_t port, ULONG ipv6Index, std::vector<IPhoneEndpoint>& out) {
    const bool isUnspecified = IN6_IS_ADDR_UNSPECIFIED(&v6);
    const bool isLoopback = IN6_IS_ADDR_LOOPBACK(&v6);
    const bool isMulticast = IN6_IS_ADDR_MULTICAST(&v6);
    const bool isV4Mapped = IN6_IS_ADDR_V4MAPPED(&v6);
    const bool isLinkLocal = IN6_IS_ADDR_LINKLOCAL(&v6);
    if (isUnspecified || isLoopback || isMulticast || isV4Mapped || (isLinkLocal && ipv6Index == 0)) {
        return;
    }
    IPhoneEndpoint ep;
    auto* sin6 = reinterpret_cast<sockaddr_in6*>(&ep.addr);
    sin6->sin6_family = AF_INET6;
    sin6->sin6_addr = v6;
    sin6->sin6_port = htons(port);
    sin6->sin6_scope_id = isLinkLocal ? ipv6Index : 0;
    ep.addrLen = sizeof(sockaddr_in6);
    ep.port = port;
    ep.isIpv4 = false;
    char ipBuf[INET6_ADDRSTRLEN]{};
    if (InetNtopA(AF_INET6, &v6, ipBuf, sizeof(ipBuf))) {
        ep.display = "[" + std::string(ipBuf) + "]:" + std::to_string(port);
        out.push_back(std::move(ep));
    }
}

std::string asciiLowerTrimDot(std::string_view s) {
    while (!s.empty() && s.back() == '.') s.remove_suffix(1);
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z') out.push_back(static_cast<char>(c - 'A' + 'a'));
        else out.push_back(static_cast<char>(c));
    }
    return out;
}

bool parseDnsName(std::span<const std::uint8_t> pkt, std::size_t& ioOff, std::string& outName) {
    outName.clear();
    std::size_t cur = ioOff;
    bool jumped = false;
    std::size_t nextOff = 0;
    int jumps = 0;
    while (cur < pkt.size()) {
        const std::uint8_t len = pkt[cur];
        if (len == 0) {
            if (!jumped) nextOff = cur + 1;
            ioOff = nextOff;
            return true;
        }
        if ((len & 0xC0u) == 0xC0u) {
            if (cur + 1 >= pkt.size() || ++jumps > 16) return false;
            const std::size_t ptr = (static_cast<std::size_t>(len & 0x3Fu) << 8) | pkt[cur + 1];
            if (ptr >= pkt.size()) return false;
            if (!jumped) nextOff = cur + 2;
            cur = ptr;
            jumped = true;
            continue;
        }
        if ((len & 0xC0u) != 0) return false;
        ++cur;
        if (cur + len > pkt.size()) return false;
        if (!outName.empty()) {
            if (outName.size() >= 255) return false;
            outName.push_back('.');
        }
        if (outName.size() + len > 255) return false;
        for (std::uint8_t i = 0; i < len; ++i) {
            outName.push_back(static_cast<char>(pkt[cur + i]));
        }
        cur += len;
    }
    return false;
}

sync::apple::Bytes buildMdnsDnsQuery(
    std::string_view qname, std::uint16_t qtype, bool unicastResponse) {
    while (!qname.empty() && qname.front() == '.') qname.remove_prefix(1);
    while (!qname.empty() && qname.back() == '.') qname.remove_suffix(1);
    if (qname.empty() || qname.size() > 253) return {};

    sync::apple::Bytes pkt(12, 0);
    pkt[4] = 0;
    pkt[5] = 1; // QDCOUNT = 1

    std::size_t pos = 0;
    while (pos < qname.size()) {
        const std::size_t dot = qname.find('.', pos);
        const std::size_t end = (dot == std::string_view::npos) ? qname.size() : dot;
        const std::size_t labelLen = end - pos;
        if (labelLen == 0 || labelLen > 63) return {};
        pkt.push_back(static_cast<std::uint8_t>(labelLen));
        for (std::size_t i = pos; i < end; ++i) {
            pkt.push_back(static_cast<std::uint8_t>(qname[i]));
        }
        pos = (dot == std::string_view::npos) ? qname.size() : (dot + 1);
    }
    pkt.push_back(0);

    const std::uint16_t qclass = unicastResponse ? 0x8001u : 0x0001u;
    pkt.push_back(static_cast<std::uint8_t>((qtype >> 8) & 0xFFu));
    pkt.push_back(static_cast<std::uint8_t>(qtype & 0xFFu));
    pkt.push_back(static_cast<std::uint8_t>((qclass >> 8) & 0xFFu));
    pkt.push_back(static_cast<std::uint8_t>(qclass & 0xFFu));
    return pkt;
}

struct RawMdnsSocket {
    SOCKET sock = INVALID_SOCKET;
    LanInterface iface;
    bool isIpv6 = false;
    bool isPort5353 = false;
    std::set<std::string> probedInstances;

    RawMdnsSocket() = default;
    RawMdnsSocket(const RawMdnsSocket&) = delete;
    RawMdnsSocket& operator=(const RawMdnsSocket&) = delete;
    RawMdnsSocket(RawMdnsSocket&& other) noexcept
        : sock(other.sock), iface(std::move(other.iface)),
          isIpv6(other.isIpv6), isPort5353(other.isPort5353),
          probedInstances(std::move(other.probedInstances)) {
        other.sock = INVALID_SOCKET;
    }
    ~RawMdnsSocket() {
        if (sock != INVALID_SOCKET) ::closesocket(sock);
    }

    bool sendMdnsQuery(std::span<const std::uint8_t> pkt) const noexcept {
        if (sock == INVALID_SOCKET || pkt.empty()) return false;
        if (!isIpv6) {
            sockaddr_in dst{};
            dst.sin_family = AF_INET;
            dst.sin_port = htons(5353);
            dst.sin_addr.s_addr = htonl(0xE00000FBu); // 224.0.0.251
            return ::sendto(sock, reinterpret_cast<const char*>(pkt.data()),
                            static_cast<int>(pkt.size()), 0,
                            reinterpret_cast<const sockaddr*>(&dst), sizeof(dst)) != SOCKET_ERROR;
        }
        sockaddr_in6 dst6{};
        dst6.sin6_family = AF_INET6;
        dst6.sin6_port = htons(5353);
        dst6.sin6_addr.u.Byte[0] = 0xFF;
        dst6.sin6_addr.u.Byte[1] = 0x02;
        dst6.sin6_addr.u.Byte[15] = 0xFB; // ff02::fb
        dst6.sin6_scope_id = iface.ipv6Index;
        return ::sendto(sock, reinterpret_cast<const char*>(pkt.data()),
                        static_cast<int>(pkt.size()), 0,
                        reinterpret_cast<const sockaddr*>(&dst6), sizeof(dst6)) != SOCKET_ERROR;
    }
};

std::uint64_t sumActiveLanMulticastPkts(const std::vector<LanInterface>& ifaces) noexcept {
    PMIB_IF_TABLE2 table = nullptr;
    if (GetIfTable2(&table) != NO_ERROR || !table) return 0;
    std::uint64_t total = 0;
    for (ULONG i = 0; i < table->NumEntries; ++i) {
        const auto& row = table->Table[i];
        const bool match = std::any_of(ifaces.begin(), ifaces.end(), [&](const LanInterface& lan) {
            return row.InterfaceIndex == lan.ipv4Index ||
                   (lan.ipv6Index != 0 && row.InterfaceIndex == lan.ipv6Index);
        });
        if (match) {
            total += row.InMulticastOctets;
        }
    }
    FreeMibTable(table);
    return total;
}

struct DnsRequest;
struct PairingDiscovery {
    sync::apple::DiscoveryKey key{};
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<IPhoneEndpoint> matches;
    std::vector<MdnsParsedService> observedServices;
    std::set<std::string> seenEndpoints;
    std::set<std::string> startedResolves;
    std::set<std::string> seenInstances;
    std::set<std::string> mismatchedInstances;
    bool matchedViaRaw = false;
    std::vector<std::unique_ptr<DnsRequest>> resolvers;
    ~PairingDiscovery() { SecureZeroMemory(key.data(), key.size()); }
};

struct DiscoveryCallbacks {
    std::mutex mutex;
    std::uintptr_t serial = 0;
    std::unordered_map<std::uintptr_t, std::pair<std::shared_ptr<PairingDiscovery>, LanInterface>> active;
};

DiscoveryCallbacks& discoveryCallbacks() {
    static auto* const callbacks = new DiscoveryCallbacks;
    return *callbacks;
}

struct DnsRequest {
    std::wstring name;
    DNS_SERVICE_CANCEL cancellation{};
    std::uintptr_t context = 0;
    bool browse = false;
    bool pending = false;

    DnsRequest(std::wstring n, LanInterface iface,
               const std::shared_ptr<PairingDiscovery>& state, bool isBrowse)
        : name(std::move(n)), browse(isBrowse) {
        auto& callbacks = discoveryCallbacks();
        std::lock_guard lock(callbacks.mutex);
        context = ++callbacks.serial;
        callbacks.active.emplace(context, std::pair(state, iface));
    }

    ~DnsRequest() {
        {
            auto& callbacks = discoveryCallbacks();
            std::lock_guard lock(callbacks.mutex);
            callbacks.active.erase(context);
        }
        if (pending) {
            if (browse) DnsServiceBrowseCancel(&cancellation);
            else DnsServiceResolveCancel(&cancellation);
        }
    }
};

std::pair<std::shared_ptr<PairingDiscovery>, LanInterface> discoveryState(void* context) {
    auto& callbacks = discoveryCallbacks();
    std::lock_guard lock(callbacks.mutex);
    const auto found = callbacks.active.find(reinterpret_cast<std::uintptr_t>(context));
    if (found == callbacks.active.end()) return {};
    return found->second;
}

void recordObservedServiceLocked(PairingDiscovery& state, MdnsParsedService svc) {
    if (state.observedServices.size() >= 32) return;
    const std::string key = asciiLowerTrimDot(svc.instanceName);
    for (auto& existing : state.observedServices) {
        if (!key.empty() && asciiLowerTrimDot(existing.instanceName) == key) {
            if (!svc.targetHost.empty()) existing.targetHost = svc.targetHost;
            if (svc.port != 0) existing.port = svc.port;
            if (!svc.identifier.empty()) existing.identifier = svc.identifier;
            if (!svc.authTagB64.empty()) existing.authTagB64 = svc.authTagB64;
            if (svc.authTagMatched) existing.authTagMatched = true;
            for (const auto& v4 : svc.ipv4s) {
                if (std::none_of(existing.ipv4s.begin(), existing.ipv4s.end(),
                                 [&](const in_addr& a) { return a.s_addr == v4.s_addr; })) {
                    existing.ipv4s.push_back(v4);
                }
            }
            for (const auto& v6 : svc.ipv6s) {
                if (std::none_of(existing.ipv6s.begin(), existing.ipv6s.end(),
                                 [&](const in6_addr& a) { return std::memcmp(&a, &v6, sizeof(in6_addr)) == 0; })) {
                    existing.ipv6s.push_back(v6);
                }
            }
            return;
        }
    }
    state.observedServices.push_back(std::move(svc));
}

void WINAPI resolveCompleted(DWORD status, void* context, PDNS_SERVICE_INSTANCE instance) noexcept {
    try {
        auto [state, iface] = discoveryState(context);
        if (state && status == ERROR_SUCCESS && instance && instance->wPort &&
            (instance->ip4Address || instance->ip6Address) &&
            instance->keys && instance->values && instance->dwPropertyCount <= 64) {
            std::string identifier, token;
            bool valid = true;
            for (DWORD item = 0; item < instance->dwPropertyCount; ++item) {
                const auto* name = instance->keys[item];
                if (!name) continue;
                std::string* target = nullptr;
                if (_wcsicmp(name, L"identifier") == 0) target = &identifier;
                else if (_wcsicmp(name, L"authTag") == 0) target = &token;
                if (!target) continue;
                const auto* value = instance->values[item];
                const auto length = value ? wcsnlen_s(value, 256) : 0;
                if (!target->empty() || !length || length == 256) { valid = false; break; }
                for (std::size_t pos = 0; pos < length; ++pos) {
                    if (value[pos] < 33 || value[pos] > 126) { valid = false; break; }
                    target->push_back(static_cast<char>(value[pos]));
                }
                if (!valid) break;
            }
            if (valid && !identifier.empty() && token.size() == 8) {
                const bool matched = matchesBase64DiscoveryTag(state->key, identifier, token);
                MdnsParsedService obs;
                if (instance->pszInstanceName) {
                    for (const wchar_t* p = instance->pszInstanceName; *p && obs.instanceName.size() < 255; ++p) {
                        if (*p >= 32 && *p < 127) obs.instanceName.push_back(static_cast<char>(*p));
                    }
                }
                if (instance->pszHostName) {
                    for (const wchar_t* p = instance->pszHostName; *p && obs.targetHost.size() < 255; ++p) {
                        if (*p >= 32 && *p < 127) obs.targetHost.push_back(static_cast<char>(*p));
                    }
                }
                obs.port = instance->wPort;
                obs.identifier = identifier;
                obs.authTagB64 = token;
                obs.authTagMatched = matched;
                if (instance->ip4Address) {
                    in_addr v4{};
                    std::memcpy(&v4.s_addr, instance->ip4Address, 4);
                    obs.ipv4s.push_back(v4);
                }
                if (instance->ip6Address) {
                    in6_addr v6{};
                    std::memcpy(&v6.u.Byte, instance->ip6Address, 16);
                    obs.ipv6s.push_back(v6);
                }
                {
                    std::lock_guard lock(state->mutex);
                    recordObservedServiceLocked(*state, obs);
                }
                if (matched) {
                    const std::uint16_t port = instance->wPort;
                    std::vector<IPhoneEndpoint> found;

                    if (instance->ip4Address) {
                        in_addr v4{};
                        std::memcpy(&v4.s_addr, instance->ip4Address, 4);
                        appendValidIpv4Endpoint(v4, port, found);
                    }
                    if (instance->ip6Address) {
                        in6_addr v6{};
                        std::memcpy(&v6.u.Byte, instance->ip6Address, 16);
                        appendValidIpv6Endpoint(v6, port, iface.ipv6Index, found);
                    }

                    if (!found.empty()) {
                        std::lock_guard lock(state->mutex);
                        for (auto& ep : found) {
                            if (state->seenEndpoints.insert(ep.display).second) {
                                state->matches.push_back(std::move(ep));
                            }
                        }
                        state->changed.notify_all();
                    }
                } else {
                    std::lock_guard lock(state->mutex);
                    state->mismatchedInstances.insert(std::to_string(iface.ipv4Index) + "|" + identifier);
                }
            }
        }
    } catch (...) {}
    if (instance) DnsServiceFreeInstance(instance);
}

void WINAPI browseCompleted(DWORD status, void* context, PDNS_RECORD records) noexcept {
    try {
        auto [state, iface] = discoveryState(context);
        if (state && status == ERROR_SUCCESS) {
            std::lock_guard lock(state->mutex);
            for (auto* record = records; record && state->resolvers.size() < 48; record = record->pNext) {
                if (record->wType != DNS_TYPE_PTR || !record->dwTtl || !record->Data.PTR.pNameHost) continue;
                const auto* wname = record->Data.PTR.pNameHost;
                const auto wlen = wcsnlen_s(wname, 256);
                if (!wlen || wlen == 256) continue;
                std::string instLower;
                instLower.reserve(wlen);
                for (std::size_t i = 0; i < wlen; ++i) {
                    instLower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(wname[i]))));
                }
                state->seenInstances.insert(asciiLowerTrimDot(instLower));
                std::string key = std::to_string(iface.ipv4Index) + "|" + instLower;
                if (!state->startedResolves.insert(key).second) continue;

                auto req = std::make_unique<DnsRequest>(std::wstring(wname, wlen), iface, state, false);
                DNS_SERVICE_RESOLVE_REQUEST resolve{};
                resolve.Version = DNS_QUERY_REQUEST_VERSION1;
                resolve.InterfaceIndex = iface.ipv4Index;
                resolve.QueryName = req->name.data();
                resolve.pResolveCompletionCallback = resolveCompleted;
                resolve.pQueryContext = reinterpret_cast<void*>(req->context);
                req->pending = DnsServiceResolve(&resolve, &req->cancellation) == DNS_REQUEST_PENDING;
                if (req->pending) state->resolvers.push_back(std::move(req));
            }
        }
    } catch (...) {}
    if (records) DnsFree(records, DnsFreeRecordList);
}

std::vector<LanInterface> activeLanInterfaces() {
    std::vector<std::byte> bytes(15 * 1024);
    ULONG size = static_cast<ULONG>(bytes.size());
    constexpr ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    auto query = [&] {
        return GetAdaptersAddresses(AF_UNSPEC, flags, nullptr,
                                    reinterpret_cast<IP_ADAPTER_ADDRESSES*>(bytes.data()), &size);
    };
    auto status = query();
    if (status == ERROR_BUFFER_OVERFLOW && size <= 256 * 1024) {
        bytes.resize(size);
        status = query();
    }
    std::vector<LanInterface> result;
    if (status != NO_ERROR) return result;
    for (auto* adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(bytes.data());
         adapter; adapter = adapter->Next) {
        if (adapter->OperStatus != IfOperStatusUp ||
            adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK) {
            continue;
        }
        const ULONG idx = adapter->IfIndex != 0 ? adapter->IfIndex : adapter->Ipv6IfIndex;
        if (idx == 0) continue;
        LanInterface lan;
        lan.ipv4Index = idx;
        lan.ipv6Index = adapter->Ipv6IfIndex;
        for (auto* ua = adapter->FirstUnicastAddress; ua; ua = ua->Next) {
            if (!ua->Address.lpSockaddr) continue;
            if (ua->Address.lpSockaddr->sa_family == AF_INET) {
                const in_addr v4 = reinterpret_cast<const sockaddr_in*>(ua->Address.lpSockaddr)->sin_addr;
                const std::uint32_t hostOrder = ntohl(v4.s_addr);
                const std::uint8_t top = static_cast<std::uint8_t>(hostOrder >> 24);
                const bool isLinkLocal = ((hostOrder >> 16) == 0xa9feu);
                if (top == 0 || top == 127 || top >= 224 || isLinkLocal) continue;
                const bool dup = std::any_of(lan.ipv4Addrs.begin(), lan.ipv4Addrs.end(),
                                             [&](const in_addr& a) { return a.s_addr == v4.s_addr; });
                if (!dup) lan.ipv4Addrs.push_back(v4);
            } else if (ua->Address.lpSockaddr->sa_family == AF_INET6 && lan.ipv6Index != 0) {
                const in6_addr& v6 = reinterpret_cast<const sockaddr_in6*>(ua->Address.lpSockaddr)->sin6_addr;
                if (!IN6_IS_ADDR_LINKLOCAL(&v6)) continue;
                const bool dup = std::any_of(lan.ipv6LinkLocals.begin(), lan.ipv6LinkLocals.end(),
                                             [&](const in6_addr& a) {
                                                 return std::memcmp(&a, &v6, sizeof(in6_addr)) == 0;
                                             });
                if (!dup) lan.ipv6LinkLocals.push_back(v6);
            }
        }
        result.push_back(std::move(lan));
    }
    return result;
}

bool loadAnyDiscoveryKey(sync::apple::DiscoveryKey& outKey) noexcept {
    const auto path = sync::apple::defaultPairingRecordPath();
    sync::apple::IPhonePairingRecord rec;
    const auto st = sync::apple::loadPairingRecord(path, rec);
    if (st == sync::apple::PairingLoadStatus::ok) {
        outKey = rec.altIrk;
        return true;
    }
    if (st == sync::apple::PairingLoadStatus::legacyMissingDeviceKey) {
        return sync::apple::loadLegacyDiscoveryKeyFromPlist(path, outKey);
    }
    return false;
}

} // namespace

IPhoneProbeResult probeIPhoneOverUsb() noexcept { return runUsb(false); }
IPhoneProbeResult pairIPhoneOverUsb() noexcept { return runUsb(true); }

bool forgetIPhonePairing() noexcept {
    try {
        const auto path = sync::apple::defaultPairingRecordPath();
        if (path.empty()) return false;
        if (!std::filesystem::exists(path.parent_path())) return true;
        const PairingLock lock(path.parent_path());
        if (!lock) return false;
        return DeleteFileW(path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
    } catch (...) {
        return false;
    }
}

std::optional<IPhoneEndpoint> parseIPhoneEndpoint(
    std::string_view text, std::uint16_t defaultPort) noexcept {
    try {
        if (!ensureWinsock() || text.empty()) return std::nullopt;
        std::string host;
        std::uint16_t port = defaultPort;

        if (text.front() == '[') {
            const auto close = text.find(']');
            if (close == text.npos || close == 1) return std::nullopt;
            host = std::string(text.substr(1, close - 1));
            if (close + 1 < text.size()) {
                if (text[close + 1] != ':') return std::nullopt;
                const auto pStr = text.substr(close + 2);
                unsigned p = 0;
                const auto [ptr, ec] = std::from_chars(pStr.data(), pStr.data() + pStr.size(), p);
                if (ec != std::errc{} || ptr != pStr.data() + pStr.size() || p == 0 || p > 65535) {
                    return std::nullopt;
                }
                port = static_cast<std::uint16_t>(p);
            }
        } else {
            const auto firstColon = text.find(':');
            const auto lastColon = text.rfind(':');
            if (firstColon != text.npos && firstColon == lastColon) {
                host = std::string(text.substr(0, firstColon));
                const auto pStr = text.substr(firstColon + 1);
                unsigned p = 0;
                const auto [ptr, ec] = std::from_chars(pStr.data(), pStr.data() + pStr.size(), p);
                if (ec != std::errc{} || ptr != pStr.data() + pStr.size() || p == 0 || p > 65535) {
                    return std::nullopt;
                }
                port = static_cast<std::uint16_t>(p);
            } else {
                host = std::string(text);
            }
        }

        IPhoneEndpoint ep;
        auto* sin = reinterpret_cast<sockaddr_in*>(&ep.addr);
        auto* sin6 = reinterpret_cast<sockaddr_in6*>(&ep.addr);
        if (InetPtonA(AF_INET, host.c_str(), &sin->sin_addr) == 1) {
            sin->sin_family = AF_INET;
            sin->sin_port = htons(port);
            ep.addrLen = sizeof(sockaddr_in);
            ep.port = port;
            ep.isIpv4 = true;
            ep.display = host + ":" + std::to_string(port);
            return ep;
        }
        if (InetPtonA(AF_INET6, host.c_str(), &sin6->sin6_addr) == 1) {
            sin6->sin6_family = AF_INET6;
            sin6->sin6_port = htons(port);
            ep.addrLen = sizeof(sockaddr_in6);
            ep.port = port;
            ep.isIpv4 = false;
            ep.display = "[" + host + "]:" + std::to_string(port);
            return ep;
        }
        return std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

sync::apple::Bytes buildMdnsPtrQuery(std::string_view qname, bool unicastResponse) {
    return buildMdnsDnsQuery(qname, 12, unicastResponse);
}

std::vector<MdnsParsedService> parseMdnsResponsePacket(std::span<const std::uint8_t> pkt, std::string_view service) {
    const std::string serviceKey(service), instanceSuffix = "." + serviceKey;
    if (pkt.size() < 12) return {};
    auto readU16 = [&](std::size_t off) -> std::uint16_t {
        return static_cast<std::uint16_t>((static_cast<std::uint16_t>(pkt[off]) << 8) | pkt[off + 1]);
    };
    auto readU32 = [&](std::size_t off) -> std::uint32_t {
        return (static_cast<std::uint32_t>(pkt[off]) << 24) |
               (static_cast<std::uint32_t>(pkt[off + 1]) << 16) |
               (static_cast<std::uint32_t>(pkt[off + 2]) << 8) |
               static_cast<std::uint32_t>(pkt[off + 3]);
    };

    const std::uint16_t flags = readU16(2);
    if ((flags & 0x8000u) == 0) return {}; // Responses only

    const std::uint16_t qd = readU16(4);
    const std::uint16_t an = readU16(6);
    const std::uint16_t ns = readU16(8);
    const std::uint16_t ar = readU16(10);
    if (static_cast<std::uint32_t>(qd) + an + ns + ar > 128u) return {};

    std::size_t off = 12;
    std::string tmpName;
    for (std::uint16_t i = 0; i < qd; ++i) {
        if (!parseDnsName(pkt, off, tmpName) || off + 4 > pkt.size()) return {};
        off += 4;
    }

    struct SrvEntry {
        std::string instanceName;
        std::string targetHost;
        std::uint16_t port = 0;
    };
    struct TxtEntry {
        std::string identifier;
        std::string authTagB64;
    };

    std::vector<std::string> ptrTargets;
    std::vector<std::string> instanceOrder;
    std::set<std::string> seenInstanceKeys;
    std::unordered_map<std::string, SrvEntry> srvMap;
    std::unordered_map<std::string, TxtEntry> txtMap;
    std::unordered_map<std::string, std::vector<in_addr>> aMap;
    std::unordered_map<std::string, std::vector<in6_addr>> aaaaMap;

    auto registerInstance = [&](std::string_view key, std::string_view display) {
        if (!key.empty() && seenInstanceKeys.emplace(key).second) {
            instanceOrder.emplace_back(display);
        }
    };

    const std::uint32_t rrTotal = static_cast<std::uint32_t>(an) + ns + ar;
    for (std::uint32_t i = 0; i < rrTotal; ++i) {
        std::string rrName;
        if (!parseDnsName(pkt, off, rrName) || off + 10 > pkt.size()) break;
        const std::uint16_t rtype = readU16(off);
        const std::uint32_t ttl = readU32(off + 4);
        const std::uint16_t rdlen = readU16(off + 8);
        off += 10;
        if (off + rdlen > pkt.size()) break;
        const std::size_t rdataOff = off;
        off += rdlen;

        if (ttl == 0) continue;
        const std::string nameKey = asciiLowerTrimDot(rrName);

        if (rtype == 12) { // PTR
            std::size_t targetOff = rdataOff;
            std::string ptrTarget;
            if (parseDnsName(pkt.subspan(0, off), targetOff, ptrTarget) &&
                nameKey == serviceKey) {
                const std::string instKey = asciiLowerTrimDot(ptrTarget);
                ptrTargets.push_back(ptrTarget);
                registerInstance(instKey, ptrTarget);
            }
        } else if (rtype == 33 && rdlen >= 6) { // SRV
            const std::uint16_t port = readU16(rdataOff + 4);
            std::size_t targetOff = rdataOff + 6;
            std::string targetHost;
            if (port != 0 && parseDnsName(pkt.subspan(0, off), targetOff, targetHost)) {
                srvMap[nameKey] = SrvEntry{rrName, targetHost, port};
                if (nameKey.ends_with(instanceSuffix)) {
                    registerInstance(nameKey, rrName);
                }
            }
        } else if (rtype == 16) { // TXT
            TxtEntry txt;
            bool ok = true;
            std::size_t p = 0;
            while (p < rdlen) {
                const std::uint8_t itemLen = pkt[rdataOff + p];
                ++p;
                if (p + itemLen > rdlen) { ok = false; break; }
                const std::string_view entry(
                    reinterpret_cast<const char*>(pkt.data() + rdataOff + p), itemLen);
                p += itemLen;
                const std::size_t eq = entry.find('=');
                if (eq == std::string_view::npos || eq == 0) continue;
                const std::string keyLower = asciiLowerTrimDot(entry.substr(0, eq));
                const std::string_view val = entry.substr(eq + 1);
                std::string* target = nullptr;
                if (keyLower == "identifier") target = &txt.identifier;
                else if (keyLower == "authtag") target = &txt.authTagB64;
                if (!target) continue;
                if (!target->empty() || val.empty() || val.size() > 255) { ok = false; break; }
                for (unsigned char ch : val) {
                    if (ch < 33 || ch > 126) { ok = false; break; }
                }
                if (!ok) break;
                *target = std::string(val);
            }
            if (ok && (!txt.identifier.empty() || !txt.authTagB64.empty())) {
                txtMap[nameKey] = std::move(txt);
                if (nameKey.ends_with(instanceSuffix)) {
                    registerInstance(nameKey, rrName);
                }
            }
        } else if (rtype == 1 && rdlen == 4) { // A
            in_addr v4{};
            std::memcpy(&v4.s_addr, pkt.data() + rdataOff, 4);
            aMap[nameKey].push_back(v4);
        } else if (rtype == 28 && rdlen == 16) { // AAAA
            in6_addr v6{};
            std::memcpy(&v6.u.Byte, pkt.data() + rdataOff, 16);
            aaaaMap[nameKey].push_back(v6);
        }
    }

    (void)ptrTargets;
    std::vector<MdnsParsedService> out;
    out.reserve(instanceOrder.size());
    for (const auto& instName : instanceOrder) {
        const std::string instKey = asciiLowerTrimDot(instName);
        MdnsParsedService svc;
        svc.instanceName = instName;
        if (const auto srvIt = srvMap.find(instKey); srvIt != srvMap.end()) {
            svc.targetHost = srvIt->second.targetHost;
            svc.port = srvIt->second.port;
        }
        if (const auto txtIt = txtMap.find(instKey); txtIt != txtMap.end()) {
            svc.identifier = txtIt->second.identifier;
            svc.authTagB64 = txtIt->second.authTagB64;
        }
        if (!svc.targetHost.empty()) {
            const std::string hostKey = asciiLowerTrimDot(svc.targetHost);
            if (const auto aIt = aMap.find(hostKey); aIt != aMap.end()) {
                svc.ipv4s = aIt->second;
            }
            if (const auto aaaaIt = aaaaMap.find(hostKey); aaaaIt != aaaaMap.end()) {
                svc.ipv6s = aaaaIt->second;
            }
        }
        out.push_back(std::move(svc));
    }
    return out;
}

std::vector<IPhoneEndpoint> findPairedIPhoneEndpoints(
    int timeoutMs, const std::atomic_bool* cancel, IPhoneDiscoveryDiagnostics* outDiag) noexcept {
    IPhoneDiscoveryDiagnostics diag;
    auto writeDiag = [&] {
        if (outDiag) *outDiag = diag;
    };
    try {
        ensureWinsock();
        auto state = std::make_shared<PairingDiscovery>();
        if (!loadAnyDiscoveryKey(state->key)) {
            writeDiag();
            return {};
        }

        const auto ifaces = activeLanInterfaces();
        diag.lanInterfaceCount = static_cast<int>(ifaces.size());
        if (ifaces.empty()) {
            writeDiag();
            return {};
        }

        std::vector<std::unique_ptr<DnsRequest>> browsers;
        for (const auto& iface : ifaces) {
            auto req = std::make_unique<DnsRequest>(L"_remotepairing._tcp.local", iface, state, true);
            DNS_SERVICE_BROWSE_REQUEST browse{};
            browse.Version = DNS_QUERY_REQUEST_VERSION1;
            browse.InterfaceIndex = iface.ipv4Index;
            browse.QueryName = req->name.c_str();
            browse.pBrowseCallback = browseCompleted;
            browse.pQueryContext = reinterpret_cast<void*>(req->context);
            req->pending = DnsServiceBrowse(&browse, &req->cancellation) == DNS_REQUEST_PENDING;
            if (req->pending) browsers.push_back(std::move(req));
        }
        diag.dnsServiceBrowseStarted = static_cast<int>(browsers.size());

        const auto rxBefore = sumActiveLanMulticastPkts(ifaces);

        // Concurrently run both ephemeral-port QU (0x8001) and port-5353 QM (0x0001) multicast
        // UDP sockets on every active NIC so multicast responses arrive even if Windows Firewall
        // drops unicast replies to ephemeral ports or Dnscache drops Public-profile responses.
        std::vector<RawMdnsSocket> rawSockets;
        const auto ptrQueryQu = buildMdnsPtrQuery("_remotepairing._tcp.local", true);
        const auto ptrQueryQm = buildMdnsPtrQuery("_remotepairing._tcp.local", false);
        for (const auto& iface : ifaces) {
            for (const in_addr v4 : iface.ipv4Addrs) {
                // 1) Ephemeral QU socket
                {
                    SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
                    if (s != INVALID_SOCKET) {
                        BOOL reuse = TRUE;
                        ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
                        sockaddr_in bindAddr{};
                        bindAddr.sin_family = AF_INET;
                        bindAddr.sin_addr = v4;
                        bindAddr.sin_port = 0;
                        in_addr mif = v4;
                        DWORD ttl = 255;
                        u_long nb = 1;
                        if (::bind(s, reinterpret_cast<const sockaddr*>(&bindAddr), sizeof(bindAddr)) == 0 &&
                            ::setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<const char*>(&mif), sizeof(mif)) == 0 &&
                            ::setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, reinterpret_cast<const char*>(&ttl), sizeof(ttl)) == 0 &&
                            ::ioctlsocket(s, FIONBIO, &nb) == 0) {
                            RawMdnsSocket rs;
                            rs.sock = s;
                            rs.iface = iface;
                            rs.isIpv6 = false;
                            rs.isPort5353 = false;
                            if (rs.sendMdnsQuery(ptrQueryQu)) ++diag.rawMdnsQueriesSent;
                            rawSockets.push_back(std::move(rs));
                        } else {
                            ::closesocket(s);
                        }
                    }
                }
                // 2) Multicast port 5353 QM listener + sender socket
                {
                    SOCKET s5353 = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
                    if (s5353 != INVALID_SOCKET) {
                        BOOL reuse = TRUE;
                        ::setsockopt(s5353, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
                        sockaddr_in bindAddr{};
                        bindAddr.sin_family = AF_INET;
                        bindAddr.sin_addr.s_addr = htonl(INADDR_ANY);
                        bindAddr.sin_port = htons(5353);
                        ip_mreq mreq{};
                        mreq.imr_multiaddr.s_addr = htonl(0xE00000FBu); // 224.0.0.251
                        mreq.imr_interface = v4;
                        in_addr mif = v4;
                        DWORD ttl = 255;
                        u_long nb = 1;
                        if (::bind(s5353, reinterpret_cast<const sockaddr*>(&bindAddr), sizeof(bindAddr)) == 0 &&
                            ::setsockopt(s5353, IPPROTO_IP, IP_ADD_MEMBERSHIP, reinterpret_cast<const char*>(&mreq), sizeof(mreq)) == 0 &&
                            ::setsockopt(s5353, IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<const char*>(&mif), sizeof(mif)) == 0 &&
                            ::setsockopt(s5353, IPPROTO_IP, IP_MULTICAST_TTL, reinterpret_cast<const char*>(&ttl), sizeof(ttl)) == 0 &&
                            ::ioctlsocket(s5353, FIONBIO, &nb) == 0) {
                            RawMdnsSocket rs;
                            rs.sock = s5353;
                            rs.iface = iface;
                            rs.isIpv6 = false;
                            rs.isPort5353 = true;
                            ++diag.multicastPort5353Sockets;
                            if (rs.sendMdnsQuery(ptrQueryQm)) ++diag.rawMdnsQueriesSent;
                            rawSockets.push_back(std::move(rs));
                        } else {
                            ::closesocket(s5353);
                        }
                    }
                }
            }
            for (const in6_addr& v6 : iface.ipv6LinkLocals) {
                // 1) Ephemeral QU IPv6 socket
                {
                    SOCKET s = ::socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
                    if (s != INVALID_SOCKET) {
                        BOOL reuse = TRUE;
                        ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
                        sockaddr_in6 bindAddr{};
                        bindAddr.sin6_family = AF_INET6;
                        bindAddr.sin6_addr = v6;
                        bindAddr.sin6_scope_id = iface.ipv6Index;
                        DWORD ifIdx = iface.ipv6Index;
                        DWORD hops = 255;
                        u_long nb = 1;
                        if (::bind(s, reinterpret_cast<const sockaddr*>(&bindAddr), sizeof(bindAddr)) == 0 &&
                            ::setsockopt(s, IPPROTO_IPV6, IPV6_MULTICAST_IF, reinterpret_cast<const char*>(&ifIdx), sizeof(ifIdx)) == 0 &&
                            ::setsockopt(s, IPPROTO_IPV6, IPV6_MULTICAST_HOPS, reinterpret_cast<const char*>(&hops), sizeof(hops)) == 0 &&
                            ::ioctlsocket(s, FIONBIO, &nb) == 0) {
                            RawMdnsSocket rs;
                            rs.sock = s;
                            rs.iface = iface;
                            rs.isIpv6 = true;
                            rs.isPort5353 = false;
                            if (rs.sendMdnsQuery(ptrQueryQu)) ++diag.rawMdnsQueriesSent;
                            rawSockets.push_back(std::move(rs));
                        } else {
                            ::closesocket(s);
                        }
                    }
                }
                // 2) Multicast port 5353 QM IPv6 socket
                {
                    SOCKET s5353 = ::socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
                    if (s5353 != INVALID_SOCKET) {
                        BOOL reuse = TRUE;
                        ::setsockopt(s5353, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
                        sockaddr_in6 bindAddr{};
                        bindAddr.sin6_family = AF_INET6;
                        bindAddr.sin6_port = htons(5353);
                        ipv6_mreq mreq6{};
                        mreq6.ipv6mr_multiaddr.u.Byte[0] = 0xFF;
                        mreq6.ipv6mr_multiaddr.u.Byte[1] = 0x02;
                        mreq6.ipv6mr_multiaddr.u.Byte[15] = 0xFB;
                        mreq6.ipv6mr_interface = iface.ipv6Index;
                        DWORD ifIdx = iface.ipv6Index;
                        DWORD hops = 255;
                        u_long nb = 1;
                        if (::bind(s5353, reinterpret_cast<const sockaddr*>(&bindAddr), sizeof(bindAddr)) == 0 &&
                            ::setsockopt(s5353, IPPROTO_IPV6, IPV6_ADD_MEMBERSHIP, reinterpret_cast<const char*>(&mreq6), sizeof(mreq6)) == 0 &&
                            ::setsockopt(s5353, IPPROTO_IPV6, IPV6_MULTICAST_IF, reinterpret_cast<const char*>(&ifIdx), sizeof(ifIdx)) == 0 &&
                            ::setsockopt(s5353, IPPROTO_IPV6, IPV6_MULTICAST_HOPS, reinterpret_cast<const char*>(&hops), sizeof(hops)) == 0 &&
                            ::ioctlsocket(s5353, FIONBIO, &nb) == 0) {
                            RawMdnsSocket rs;
                            rs.sock = s5353;
                            rs.iface = iface;
                            rs.isIpv6 = true;
                            rs.isPort5353 = true;
                            ++diag.multicastPort5353Sockets;
                            if (rs.sendMdnsQuery(ptrQueryQm)) ++diag.rawMdnsQueriesSent;
                            rawSockets.push_back(std::move(rs));
                        } else {
                            ::closesocket(s5353);
                        }
                    }
                }
            }
        }

        if (browsers.empty() && rawSockets.empty()) {
            writeDiag();
            return {};
        }

        const auto startAt = std::chrono::steady_clock::now();
        const auto hardDeadline = startAt + std::chrono::milliseconds(timeoutMs);
        auto waitUntil = hardDeadline;
        bool sawFirst = false;
        bool retriedRaw = false;

        auto pollRawSockets = [&] {
            std::array<std::uint8_t, 4096> pktBuf{};
            for (auto& rs : rawSockets) {
                for (int reads = 0; reads < 32; ++reads) {
                    if (cancel && cancel->load()) return;
                    sockaddr_storage from{};
                    int fromLen = sizeof(from);
                    const int n = ::recvfrom(
                        rs.sock, reinterpret_cast<char*>(pktBuf.data()),
                        static_cast<int>(pktBuf.size()), 0,
                        reinterpret_cast<sockaddr*>(&from), &fromLen);
                    if (n <= 0) break;

                    const auto parsed = parseMdnsResponsePacket(
                        std::span<const std::uint8_t>(pktBuf.data(), static_cast<std::size_t>(n)));
                    for (const auto& svc : parsed) {
                        const std::string instKey = asciiLowerTrimDot(svc.instanceName);
                        {
                            std::lock_guard slock(state->mutex);
                            if (!instKey.empty()) state->seenInstances.insert(instKey);
                            MdnsParsedService obs = svc;
                            if (obs.port != 0 && !obs.identifier.empty() && obs.authTagB64.size() == 8) {
                                obs.authTagMatched = matchesBase64DiscoveryTag(state->key, obs.identifier, obs.authTagB64);
                            }
                            recordObservedServiceLocked(*state, std::move(obs));
                        }
                        if ((svc.port == 0 || svc.identifier.empty() || svc.authTagB64.empty()) &&
                            !instKey.empty() && rs.probedInstances.insert(instKey).second) {
                            const auto anyQ = buildMdnsDnsQuery(svc.instanceName, 255, !rs.isPort5353);
                            if (rs.sendMdnsQuery(anyQ)) ++diag.rawMdnsQueriesSent;
                            continue;
                        }
                        if (svc.port == 0 || svc.identifier.empty() || svc.authTagB64.size() != 8) continue;

                        if (!matchesBase64DiscoveryTag(state->key, svc.identifier, svc.authTagB64)) {
                            std::lock_guard slock(state->mutex);
                            state->mismatchedInstances.insert(
                                std::to_string(rs.iface.ipv4Index) + "|" + svc.identifier);
                            continue;
                        }

                        std::vector<IPhoneEndpoint> found;
                        for (const in_addr v4 : svc.ipv4s) {
                            appendValidIpv4Endpoint(v4, svc.port, found);
                        }
                        for (const in6_addr& v6 : svc.ipv6s) {
                            appendValidIpv6Endpoint(v6, svc.port, rs.iface.ipv6Index, found);
                        }
                        if (found.empty()) {
                            if (from.ss_family == AF_INET) {
                                appendValidIpv4Endpoint(
                                    reinterpret_cast<const sockaddr_in*>(&from)->sin_addr, svc.port, found);
                            } else if (from.ss_family == AF_INET6) {
                                appendValidIpv6Endpoint(
                                    reinterpret_cast<const sockaddr_in6*>(&from)->sin6_addr,
                                    svc.port, rs.iface.ipv6Index, found);
                            }
                        }
                        if (!found.empty()) {
                            std::lock_guard slock(state->mutex);
                            state->matchedViaRaw = true;
                            for (auto& ep : found) {
                                if (state->seenEndpoints.insert(ep.display).second) {
                                    state->matches.push_back(std::move(ep));
                                }
                            }
                            state->changed.notify_all();
                        }
                    }
                }
            }
        };

        std::unique_lock lock(state->mutex);
        while (std::chrono::steady_clock::now() < waitUntil && !(cancel && cancel->load())) {
            lock.unlock();
            pollRawSockets();
            if (!retriedRaw &&
                std::chrono::steady_clock::now() - startAt >= std::chrono::milliseconds(1200)) {
                retriedRaw = true;
                bool emptyNow = false;
                {
                    std::lock_guard qlock(state->mutex);
                    emptyNow = state->matches.empty();
                }
                if (emptyNow) {
                    for (const auto& rs : rawSockets) {
                        if (rs.sendMdnsQuery(rs.isPort5353 ? ptrQueryQm : ptrQueryQu)) ++diag.rawMdnsQueriesSent;
                    }
                }
            }
            lock.lock();
            const bool hasV4 = std::any_of(state->matches.begin(), state->matches.end(),
                                           [](const IPhoneEndpoint& ep) { return ep.isIpv4; });
            if (hasV4) break;
            if (!state->matches.empty() && !sawFirst) {
                sawFirst = true;
                waitUntil = std::min(hardDeadline,
                                     std::chrono::steady_clock::now() + std::chrono::milliseconds(750));
            }
            state->changed.wait_for(lock, std::chrono::milliseconds(80));
        }

        auto result = state->matches;
        diag.sawRemotePairingServices = static_cast<int>(state->seenInstances.size());
        diag.authTagMismatches = static_cast<int>(state->mismatchedInstances.size());
        diag.matchedViaRawMdns = state->matchedViaRaw;
        diag.observedServices = state->observedServices;
        lock.unlock();
        rawSockets.clear();
        browsers.clear();
        {
            std::lock_guard rlock(state->mutex);
            state->resolvers.clear();
        }
        const auto rxAfter = sumActiveLanMulticastPkts(ifaces);
        diag.rxMulticastDelta = rxAfter >= rxBefore ? (rxAfter - rxBefore) : 0;
        diag.multicastBlockedSuspected =
            (diag.sawRemotePairingServices == 0 && diag.rxMulticastDelta == 0 && diag.rawMdnsQueriesSent > 0);
        std::stable_sort(result.begin(), result.end(),
                         [](const IPhoneEndpoint& a, const IPhoneEndpoint& b) {
                             return a.isIpv4 && !b.isIpv4;
                         });
        diag.matchedEndpoints = static_cast<int>(result.size());
        writeDiag();
        return result;
    } catch (...) {
        writeDiag();
        return {};
    }
}

IPhoneDiscoveryResult discoverPairedIPhoneOnLan() noexcept {
    using Result = IPhoneDiscoveryResult;
    try {
        sync::apple::DiscoveryKey key{};
        if (!loadAnyDiscoveryKey(key)) return Result::missingPairing;
        SecureZeroMemory(key.data(), key.size());
        if (activeLanInterfaces().empty()) return Result::noLocalNetwork;
        const auto found = findPairedIPhoneEndpoints(5000);
        return found.empty() ? Result::noMatch : Result::candidateFound;
    } catch (...) {
        return Result::noMatch;
    }
}

std::unique_ptr<sync::apple::IByteStream> connectWinsockStreamEx(
    const IPhoneEndpoint& endpoint, int timeoutMs, int* outWsaError,
    const std::atomic_bool* cancel) noexcept {
    if (outWsaError) *outWsaError = 0;
    auto setErr = [&](int code) {
        if (outWsaError) *outWsaError = code;
    };
    try {
        if (!ensureWinsock() || endpoint.addrLen <= 0 || (cancel && cancel->load())) {
            setErr(WSAEINVAL);
            return nullptr;
        }
        const SOCKET s = ::socket(endpoint.addr.ss_family, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) {
            setErr(WSAGetLastError());
            return nullptr;
        }
        u_long nonBlocking = 1;
        if (ioctlsocket(s, FIONBIO, &nonBlocking) != 0) {
            setErr(WSAGetLastError());
            ::closesocket(s);
            return nullptr;
        }
        BOOL noDelay = TRUE;
        ::setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));

        if (::connect(s, reinterpret_cast<const sockaddr*>(&endpoint.addr), endpoint.addrLen) == SOCKET_ERROR) {
            const int wsaErr = WSAGetLastError();
            if (wsaErr != WSAEWOULDBLOCK) {
                setErr(wsaErr);
                ::closesocket(s);
                return nullptr;
            }
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
            for (;;) {
                if (cancel && cancel->load()) {
                    setErr(WSAECANCELLED);
                    ::closesocket(s);
                    return nullptr;
                }
                auto leftUs = std::chrono::duration_cast<std::chrono::microseconds>(
                    deadline - std::chrono::steady_clock::now()).count();
                if (leftUs <= 0) {
                    setErr(WSAETIMEDOUT);
                    ::closesocket(s);
                    return nullptr;
                }
                leftUs = std::min<decltype(leftUs)>(leftUs, 100000);
                timeval tv{static_cast<long>(leftUs / 1000000), static_cast<long>(leftUs % 1000000)};
                fd_set writable, errors;
                FD_ZERO(&writable);
                FD_ZERO(&errors);
                FD_SET(s, &writable);
                FD_SET(s, &errors);
                const int n = ::select(0, nullptr, &writable, &errors, &tv);
                if (n == SOCKET_ERROR || FD_ISSET(s, &errors)) {
                    int soError = 0;
                    int optLen = sizeof(soError);
                    if (::getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soError), &optLen) == 0 && soError != 0) {
                        setErr(soError);
                    } else {
                        setErr(n == SOCKET_ERROR ? WSAGetLastError() : WSAECONNREFUSED);
                    }
                    ::closesocket(s);
                    return nullptr;
                }
                if (n > 0 && FD_ISSET(s, &writable)) break;
            }
            int soError = 0;
            int optLen = sizeof(soError);
            if (::getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soError), &optLen) != 0 ||
                soError != 0) {
                setErr(soError != 0 ? soError : WSAGetLastError());
                ::closesocket(s);
                return nullptr;
            }
        }
        return std::make_unique<WinsockByteStream>(s, cancel);
    } catch (...) {
        setErr(WSAEFAULT);
        return nullptr;
    }
}

std::unique_ptr<sync::apple::IByteStream> connectWinsockStream(
    const IPhoneEndpoint& endpoint, int timeoutMs, const std::atomic_bool* cancel) noexcept {
    return connectWinsockStreamEx(endpoint, timeoutMs, nullptr, cancel);
}


// ---------------- Staggered Wi-Fi dialing ----------------

struct StaggeredTcpDialer::Pending {
    SOCKET sock = INVALID_SOCKET;
    IPhoneEndpoint endpoint;
    std::chrono::steady_clock::time_point started{};
    ~Pending() {
        if (sock != INVALID_SOCKET) ::closesocket(sock);
    }
};

StaggeredTcpDialer::StaggeredTcpDialer(const std::atomic_bool* cancel) noexcept
    : StaggeredTcpDialer(cancel, Options{}) {}

StaggeredTcpDialer::StaggeredTcpDialer(const std::atomic_bool* cancel, Options options) noexcept
    : cancel_(cancel), options_(options) {
    if (options_.staggerMs < 0) options_.staggerMs = 0;
    if (options_.perEndpointMs < 100) options_.perEndpointMs = 100;
    if (options_.totalMs < options_.perEndpointMs) options_.totalMs = options_.perEndpointMs;
    if (options_.maxInFlight == 0) options_.maxInFlight = 1;
    // select() is bounded by FD_SETSIZE (64 on Windows).
    if (options_.maxInFlight > 48) options_.maxInFlight = 48;
    ensureWinsock();
}

StaggeredTcpDialer::~StaggeredTcpDialer() = default;

void StaggeredTcpDialer::add(const IPhoneEndpoint& endpoint) noexcept {
    try {
        if (endpoint.addrLen <= 0 || endpoint.display.empty()) return;
        std::lock_guard lock(mutex_);
        if (finished_) return;
        incoming_.push_back(endpoint);
    } catch (...) {
    }
}

void StaggeredTcpDialer::finishAdding() noexcept {
    std::lock_guard lock(mutex_);
    finished_ = true;
}

StaggeredTcpDialer::Stats StaggeredTcpDialer::stats() const noexcept {
    std::lock_guard lock(mutex_);
    return stats_;
}

void StaggeredTcpDialer::drainIncoming() {
    std::vector<IPhoneEndpoint> batch;
    {
        std::lock_guard lock(mutex_);
        batch.swap(incoming_);
    }
    for (auto& ep : batch) {
        if (addresses_.size() >= options_.maxAddresses) break;
        auto known = std::find_if(addresses_.begin(), addresses_.end(),
                                  [&](const IPhoneEndpoint& e) { return e.display == ep.display; });
        if (known != addresses_.end()) {
            // mDNS confirmed an address that was only cached: it is no longer a guess.
            if (!ep.speculative && known->speculative) {
                known->speculative = false;
                for (auto& p : pending_) {
                    if (p->endpoint.display == ep.display) p->endpoint.speculative = false;
                }
                for (auto& c : ready_) {
                    if (c.endpoint.display == ep.display) c.endpoint.speculative = false;
                }
            }
            continue;
        }
        if (!deadlineArmed_) {
            deadlineArmed_ = true;
            deadline_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(options_.totalMs);
        }
        addresses_.push_back(std::move(ep));
        std::lock_guard lock(mutex_);
        ++stats_.added;
    }
}

void StaggeredTcpDialer::launchDue(std::chrono::steady_clock::time_point now) {
    // Never start a new dial while a connected backup is already waiting.
    while (nextIndex_ < addresses_.size() && ready_.empty() &&
           pending_.size() < options_.maxInFlight &&
           (pending_.empty() || now >= nextLaunch_)) {
        const IPhoneEndpoint& ep = addresses_[nextIndex_++];
        auto p = std::make_unique<Pending>();
        p->endpoint = ep;
        p->started = now;
        nextLaunch_ = now + std::chrono::milliseconds(options_.staggerMs);
        {
            std::lock_guard lock(mutex_);
            ++stats_.dialed;
        }
        p->sock = ::socket(ep.addr.ss_family, SOCK_STREAM, IPPROTO_TCP);
        if (p->sock == INVALID_SOCKET) {
            std::lock_guard lock(mutex_);
            stats_.lastError = WSAGetLastError();
            continue;
        }
        u_long nonBlocking = 1;
        BOOL noDelay = TRUE;
        ::setsockopt(p->sock, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));
        if (ioctlsocket(p->sock, FIONBIO, &nonBlocking) != 0) {
            std::lock_guard lock(mutex_);
            stats_.lastError = WSAGetLastError();
            continue;
        }
        if (::connect(p->sock, reinterpret_cast<const sockaddr*>(&ep.addr), ep.addrLen) == 0) {
            Connected c;
            c.endpoint = ep;
            c.stream = std::make_unique<WinsockByteStream>(p->sock, cancel_);
            p->sock = INVALID_SOCKET;
            ready_.push_back(std::move(c));
            std::lock_guard lock(mutex_);
            ++stats_.connected;
            continue;
        }
        const int err = WSAGetLastError();
        if (err != WSAEWOULDBLOCK) {
            std::lock_guard lock(mutex_);
            stats_.lastError = err;
            if (err == WSAECONNREFUSED) ++stats_.refused;
            continue;
        }
        pending_.push_back(std::move(p));
        // Only stagger after a dial that is actually in flight.
        if (pending_.size() == 1) nextLaunch_ = now + std::chrono::milliseconds(options_.staggerMs);
    }
}

void StaggeredTcpDialer::reapPending(std::chrono::steady_clock::time_point now) {
    if (pending_.empty()) return;
    fd_set writable, errors;
    FD_ZERO(&writable);
    FD_ZERO(&errors);
    for (const auto& p : pending_) {
        FD_SET(p->sock, &writable);
        FD_SET(p->sock, &errors);
    }
    timeval tv{0, 0};
    const int n = ::select(0, nullptr, &writable, &errors, &tv);
    std::vector<std::unique_ptr<Pending>> still;
    still.reserve(pending_.size());
    for (auto& p : pending_) {
        bool done = false;
        if (n > 0 && (FD_ISSET(p->sock, &writable) || FD_ISSET(p->sock, &errors))) {
            int soError = 0;
            int optLen = sizeof(soError);
            const bool optOk = ::getsockopt(p->sock, SOL_SOCKET, SO_ERROR,
                                            reinterpret_cast<char*>(&soError), &optLen) == 0;
            if (optOk && soError == 0 && FD_ISSET(p->sock, &writable) && !FD_ISSET(p->sock, &errors)) {
                Connected c;
                c.endpoint = p->endpoint;
                c.dialMs = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now - p->started).count());
                c.stream = std::make_unique<WinsockByteStream>(p->sock, cancel_);
                p->sock = INVALID_SOCKET;
                ready_.push_back(std::move(c));
                std::lock_guard lock(mutex_);
                ++stats_.connected;
            } else {
                std::lock_guard lock(mutex_);
                stats_.lastError = soError ? soError : WSAECONNREFUSED;
                if (stats_.lastError == WSAECONNREFUSED) ++stats_.refused;
            }
            done = true;
        } else if (now - p->started >= std::chrono::milliseconds(options_.perEndpointMs) ||
                   (deadlineArmed_ && now >= deadline_)) {
            std::lock_guard lock(mutex_);
            stats_.lastError = WSAETIMEDOUT;
            ++stats_.timedOut;
            done = true;
        }
        if (!done) still.push_back(std::move(p));
    }
    pending_.swap(still);
}

std::optional<StaggeredTcpDialer::Connected> StaggeredTcpDialer::next() noexcept {
    try {
        for (;;) {
            if (cancel_ && cancel_->load(std::memory_order_acquire)) return std::nullopt;
            drainIncoming();
            const auto now = std::chrono::steady_clock::now();
            if (deadlineArmed_ && now >= deadline_) {
                pending_.clear();
                // A socket that connected just before the deadline is still usable.
                if (ready_.empty()) return std::nullopt;
            }
            if (!(deadlineArmed_ && now >= deadline_)) {
                reapPending(now);
                launchDue(now);
            }
            if (!ready_.empty()) {
                Connected c = std::move(ready_.front());
                ready_.erase(ready_.begin());
                return c;
            }
            bool finished = false;
            bool incoming = false;
            {
                std::lock_guard lock(mutex_);
                finished = finished_;
                incoming = !incoming_.empty();
            }
            if (finished && !incoming && pending_.empty() && nextIndex_ >= addresses_.size()) {
                return std::nullopt;
            }
            // Wait for a dial to complete, the next stagger slot or new
            // addresses from discovery, in slices short enough to see both.
            int waitMs = 50;
            if (!pending_.empty()) {
                fd_set writable, errors;
                FD_ZERO(&writable);
                FD_ZERO(&errors);
                for (const auto& p : pending_) {
                    FD_SET(p->sock, &writable);
                    FD_SET(p->sock, &errors);
                }
                if (nextIndex_ < addresses_.size()) {
                    const auto untilLaunch = std::chrono::duration_cast<std::chrono::milliseconds>(nextLaunch_ - now).count();
                    if (untilLaunch < waitMs) waitMs = static_cast<int>(untilLaunch < 1 ? 1 : untilLaunch);
                }
                timeval tv{0, waitMs * 1000};
                ::select(0, nullptr, &writable, &errors, &tv);
            } else {
                Sleep(static_cast<DWORD>(waitMs > 20 ? 20 : waitMs));
            }
        }
    } catch (...) {
        return std::nullopt;
    }
}

// ---------------- mDNS announcement watcher ----------------

bool IPhoneAnnouncementWatcher::start(std::function<void()> onSeen) noexcept {
    try {
        if (thread_.joinable() || !onSeen || !ensureWinsock()) return false;
        sync::apple::DiscoveryKey probeKey{};
        if (!loadAnyDiscoveryKey(probeKey)) return false;
        SecureZeroMemory(probeKey.data(), probeKey.size());
        std::vector<std::uintptr_t> sockets;
        for (const auto& iface : activeLanInterfaces()) {
            for (const in_addr v4 : iface.ipv4Addrs) {
                SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
                if (s == INVALID_SOCKET) continue;
                BOOL reuse = TRUE;
                ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
                sockaddr_in bindAddr{};
                bindAddr.sin_family = AF_INET;
                bindAddr.sin_addr.s_addr = htonl(INADDR_ANY);
                bindAddr.sin_port = htons(5353);
                ip_mreq mreq{};
                mreq.imr_multiaddr.s_addr = htonl(0xE00000FBu);
                mreq.imr_interface = v4;
                if (::bind(s, reinterpret_cast<const sockaddr*>(&bindAddr), sizeof(bindAddr)) == 0 &&
                    ::setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, reinterpret_cast<const char*>(&mreq), sizeof(mreq)) == 0) {
                    sockets.push_back(static_cast<std::uintptr_t>(s));
                } else {
                    ::closesocket(s);
                }
            }
            if (iface.ipv6Index != 0 && !iface.ipv6LinkLocals.empty()) {
                SOCKET s = ::socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
                if (s == INVALID_SOCKET) continue;
                BOOL reuse = TRUE;
                ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
                sockaddr_in6 bindAddr{};
                bindAddr.sin6_family = AF_INET6;
                bindAddr.sin6_port = htons(5353);
                ipv6_mreq mreq6{};
                mreq6.ipv6mr_multiaddr.u.Byte[0] = 0xFF;
                mreq6.ipv6mr_multiaddr.u.Byte[1] = 0x02;
                mreq6.ipv6mr_multiaddr.u.Byte[15] = 0xFB;
                mreq6.ipv6mr_interface = iface.ipv6Index;
                if (::bind(s, reinterpret_cast<const sockaddr*>(&bindAddr), sizeof(bindAddr)) == 0 &&
                    ::setsockopt(s, IPPROTO_IPV6, IPV6_ADD_MEMBERSHIP, reinterpret_cast<const char*>(&mreq6), sizeof(mreq6)) == 0) {
                    sockets.push_back(static_cast<std::uintptr_t>(s));
                } else {
                    ::closesocket(s);
                }
            }
            if (sockets.size() >= 24) break;
        }
        if (sockets.empty()) return false;
        HANDLE stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!stopEvent) {
            for (auto s : sockets) ::closesocket(static_cast<SOCKET>(s));
            return false;
        }
        stopEvent_ = stopEvent;
        thread_ = std::thread([this, sockets = std::move(sockets), onSeen = std::move(onSeen)]() mutable {
            run(std::move(sockets), std::move(onSeen));
        });
        return true;
    } catch (...) {
        return false;
    }
}

void IPhoneAnnouncementWatcher::stop() noexcept {
    if (stopEvent_) SetEvent(static_cast<HANDLE>(stopEvent_));
    if (thread_.joinable()) thread_.join();
    if (stopEvent_) {
        CloseHandle(static_cast<HANDLE>(stopEvent_));
        stopEvent_ = nullptr;
    }
}

void IPhoneAnnouncementWatcher::run(std::vector<std::uintptr_t> sockets, std::function<void()> onSeen) {
    std::vector<WSAEVENT> events;
    try {
        sync::apple::DiscoveryKey key{};
        if (!loadAnyDiscoveryKey(key)) throw std::runtime_error("key");
        std::vector<HANDLE> handles;
        handles.push_back(static_cast<HANDLE>(stopEvent_));
        for (auto s : sockets) {
            WSAEVENT ev = WSACreateEvent();
            if (ev == WSA_INVALID_EVENT) continue;
            if (WSAEventSelect(static_cast<SOCKET>(s), ev, FD_READ) != 0) {
                WSACloseEvent(ev);
                continue;
            }
            events.push_back(ev);
            handles.push_back(ev);
            if (handles.size() >= MAXIMUM_WAIT_OBJECTS) break;
        }
        std::array<std::uint8_t, 9000> buf{};
        for (;;) {
            const DWORD w = WaitForMultipleObjects(static_cast<DWORD>(handles.size()), handles.data(), FALSE, INFINITE);
            if (w == WAIT_OBJECT_0 || w == WAIT_FAILED) break;
            bool seen = false;
            for (std::size_t i = 0; i < events.size(); ++i) {
                WSAResetEvent(events[i]);
                for (int reads = 0; reads < 32; ++reads) {
                    const int n = ::recv(static_cast<SOCKET>(sockets[i]), reinterpret_cast<char*>(buf.data()),
                                         static_cast<int>(buf.size()), 0);
                    if (n <= 0) break;
                    for (const auto& svc : parseMdnsResponsePacket(
                             std::span<const std::uint8_t>(buf.data(), static_cast<std::size_t>(n)))) {
                        if (svc.port != 0 && !svc.identifier.empty() && svc.authTagB64.size() == 8 &&
                            matchesBase64DiscoveryTag(key, svc.identifier, svc.authTagB64)) {
                            seen = true;
                        }
                    }
                }
            }
            if (seen) onSeen();
        }
        SecureZeroMemory(key.data(), key.size());
    } catch (...) {
    }
    for (auto ev : events) WSACloseEvent(ev);
    for (auto s : sockets) ::closesocket(static_cast<SOCKET>(s));
}

namespace {

struct PendingTcpProbe {
    SOCKET sock = INVALID_SOCKET;
    in_addr addr{};
    bool open = false;
};

// Non-blocking connect() fan-out; select() is limited to FD_SETSIZE sockets,
// so probe in batches. Sockets are closed immediately: this only checks that
// something listens on the port, it never sends application data.
void probeTcpBatch(std::vector<PendingTcpProbe>& batch, std::uint16_t port, int timeoutMs,
                   const std::atomic_bool* cancel) noexcept {
    for (auto& p : batch) {
        p.sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (p.sock == INVALID_SOCKET) continue;
        u_long nonBlocking = 1;
        if (ioctlsocket(p.sock, FIONBIO, &nonBlocking) != 0) {
            ::closesocket(p.sock);
            p.sock = INVALID_SOCKET;
            continue;
        }
        sockaddr_in sin{};
        sin.sin_family = AF_INET;
        sin.sin_addr = p.addr;
        sin.sin_port = htons(port);
        if (::connect(p.sock, reinterpret_cast<const sockaddr*>(&sin), sizeof(sin)) == 0) {
            p.open = true;
        } else if (WSAGetLastError() != WSAEWOULDBLOCK) {
            ::closesocket(p.sock);
            p.sock = INVALID_SOCKET;
        }
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        if (cancel && cancel->load()) break;
        fd_set writable, errors;
        FD_ZERO(&writable);
        FD_ZERO(&errors);
        int pending = 0;
        for (const auto& p : batch) {
            if (p.sock == INVALID_SOCKET || p.open) continue;
            FD_SET(p.sock, &writable);
            FD_SET(p.sock, &errors);
            ++pending;
        }
        if (pending == 0) break;
        auto leftUs = std::chrono::duration_cast<std::chrono::microseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (leftUs <= 0) break;
        leftUs = std::min<decltype(leftUs)>(leftUs, 100000);
        timeval tv{static_cast<long>(leftUs / 1000000), static_cast<long>(leftUs % 1000000)};
        const int n = ::select(0, nullptr, &writable, &errors, &tv);
        if (n == SOCKET_ERROR) break;
        if (n == 0) continue;
        for (auto& p : batch) {
            if (p.sock == INVALID_SOCKET || p.open) continue;
            if (FD_ISSET(p.sock, &errors)) {
                ::closesocket(p.sock);
                p.sock = INVALID_SOCKET;
            } else if (FD_ISSET(p.sock, &writable)) {
                int soError = 0;
                int optLen = sizeof(soError);
                if (::getsockopt(p.sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soError), &optLen) == 0 &&
                    soError == 0) {
                    p.open = true;
                } else {
                    ::closesocket(p.sock);
                    p.sock = INVALID_SOCKET;
                }
            }
        }
    }
    for (auto& p : batch) {
        if (p.sock != INVALID_SOCKET) {
            ::closesocket(p.sock);
            p.sock = INVALID_SOCKET;
        }
    }
}

std::vector<in_addr> probeTcpHosts(const std::vector<in_addr>& hosts, std::uint16_t port, int timeoutMs,
                                   const std::atomic_bool* cancel) noexcept {
    constexpr std::size_t kBatch = (FD_SETSIZE < 64 ? FD_SETSIZE : 64);
    std::vector<in_addr> open;
    try {
        for (std::size_t i = 0; i < hosts.size(); i += kBatch) {
            if (cancel && cancel->load()) break;
            std::vector<PendingTcpProbe> batch;
            for (std::size_t j = i; j < hosts.size() && j < i + kBatch; ++j) {
                PendingTcpProbe p;
                p.addr = hosts[j];
                batch.push_back(p);
            }
            probeTcpBatch(batch, port, timeoutMs, cancel);
            for (const auto& p : batch) {
                if (p.open) open.push_back(p.addr);
            }
        }
    } catch (...) {
    }
    return open;
}

bool isUsableUnicastV4(std::uint32_t hostOrder) noexcept {
    const std::uint8_t top = static_cast<std::uint8_t>(hostOrder >> 24);
    const std::uint8_t low = static_cast<std::uint8_t>(hostOrder & 0xffu);
    const bool isLinkLocal = ((hostOrder >> 16) == 0xa9feu);
    return !(top == 0 || top == 127 || top >= 224 || isLinkLocal || low == 0 || low == 255);
}

} // namespace

std::vector<IPhoneEndpoint> findIPhoneEndpointsBySubnetProbe(
    std::uint16_t port, bool allowSweep, int connectTimeoutMs, const std::atomic_bool* cancel,
    IPhoneSubnetScanStats* outStats) noexcept {
    IPhoneSubnetScanStats stats;
    std::vector<IPhoneEndpoint> result;
    try {
        if (!ensureWinsock() || port == 0) {
            if (outStats) *outStats = stats;
            return result;
        }
        // Own IPv4 addresses with their real on-link prefix. Enterprise WLANs
        // (NTUSECURE hands out a /16) are far wider than a /24, so neighbour
        // filtering must use the interface prefix, not a fixed /24.
        struct OwnNet {
            NET_IFINDEX ifIndex = 0;
            std::uint32_t addr = 0;
            std::uint32_t mask = 0;
        };
        // Physical NICs only: Hyper-V/WSL switches, VPN and tunnel adapters
        // never carry the phone and would only multiply the probe.
        std::set<ULONG> lanIfaces;
        for (const auto& lan : activeLanInterfaces()) {
            if (lan.ipv4Addrs.empty()) continue;
            MIB_IF_ROW2 ifRow{};
            ifRow.InterfaceIndex = lan.ipv4Index;
            if (GetIfEntry2(&ifRow) != NO_ERROR) continue;
            if (!ifRow.InterfaceAndOperStatusFlags.HardwareInterface) continue;
            if (ifRow.Type != IF_TYPE_IEEE80211 && ifRow.Type != IF_TYPE_ETHERNET_CSMACD) continue;
            lanIfaces.insert(lan.ipv4Index);
        }
        std::vector<OwnNet> own;
        std::set<std::uint32_t> ownAddrs;
        PMIB_UNICASTIPADDRESS_TABLE uni = nullptr;
        if (GetUnicastIpAddressTable(AF_INET, &uni) == NO_ERROR && uni) {
            for (ULONG i = 0; i < uni->NumEntries; ++i) {
                const auto& row = uni->Table[i];
                if (lanIfaces.count(row.InterfaceIndex) == 0) continue;
                const std::uint32_t h = ntohl(row.Address.Ipv4.sin_addr.s_addr);
                const unsigned prefix = row.OnLinkPrefixLength;
                if (!isUsableUnicastV4(h) || prefix < 16 || prefix > 30) continue;
                OwnNet n;
                n.ifIndex = row.InterfaceIndex;
                n.addr = h;
                n.mask = prefix == 0 ? 0u : (0xffffffffu << (32 - prefix));
                own.push_back(n);
                ownAddrs.insert(h);
            }
            FreeMibTable(uni);
        }
        if (own.empty()) {
            if (outStats) *outStats = stats;
            return result;
        }
        auto onLink = [&](NET_IFINDEX ifIndex, std::uint32_t h) {
            return std::any_of(own.begin(), own.end(), [&](const OwnNet& n) {
                return n.ifIndex == ifIndex && (h & n.mask) == (n.addr & n.mask) &&
                       (h & ~n.mask) != 0 && (h | n.mask) != 0xffffffffu;
            });
        };

        // 1. Ethernet/Wi-Fi ARP neighbours on those prefixes, most recently
        //    confirmed first. Capped so a busy campus LAN stays a small probe.
        constexpr std::size_t kMaxNeighbours = 256;
        std::vector<std::pair<int, in_addr>> ranked;
        std::set<std::uint32_t> seen;
        PMIB_IPNET_TABLE2 table = nullptr;
        if (GetIpNetTable2(AF_INET, &table) == NO_ERROR && table) {
            for (ULONG i = 0; i < table->NumEntries; ++i) {
                const auto& row = table->Table[i];
                if (row.State == NlnsUnreachable || row.State == NlnsIncomplete ||
                    row.State == NlnsPermanent) {
                    continue;
                }
                if (row.PhysicalAddressLength != 6) continue;
                const std::uint32_t h = ntohl(row.Address.Ipv4.sin_addr.s_addr);
                if (!isUsableUnicastV4(h) || ownAddrs.count(h) != 0) continue;
                if (!onLink(row.InterfaceIndex, h)) continue;
                if (!seen.insert(h).second) continue;
                in_addr a{};
                a.s_addr = htonl(h);
                const int rank = row.State == NlnsReachable ? 0 : (row.State == NlnsStale ? 2 : 1);
                ranked.emplace_back(rank, a);
            }
            FreeMibTable(table);
        }
        std::stable_sort(ranked.begin(), ranked.end(),
                         [](const auto& x, const auto& y) { return x.first < y.first; });
        std::vector<in_addr> neighbours;
        for (const auto& r : ranked) {
            if (neighbours.size() >= kMaxNeighbours) break;
            neighbours.push_back(r.second);
        }
        stats.arpNeighbors = static_cast<int>(neighbours.size());
        stats.probedHosts += static_cast<int>(neighbours.size());
        auto open = probeTcpHosts(neighbours, port, connectTimeoutMs, cancel);

        // 2. Sweep of the /24 around each own address (bounded to 254 hosts per
        //    address), only when explicitly allowed and rate-limited by caller.
        if (open.empty() && allowSweep && !(cancel && cancel->load())) {
            std::vector<in_addr> sweep;
            std::set<std::uint32_t> sweepNets;
            for (const auto& n : own) {
                const std::uint32_t net24 = n.addr & 0xffffff00u;
                if (!sweepNets.insert(net24).second) continue;
                for (std::uint32_t host = 1; host < 255; ++host) {
                    const std::uint32_t h = net24 | host;
                    if (ownAddrs.count(h) != 0 || seen.count(h) != 0) continue;
                    if (!onLink(n.ifIndex, h)) continue;
                    in_addr a{};
                    a.s_addr = htonl(h);
                    sweep.push_back(a);
                }
            }
            stats.sweptSubnet = true;
            stats.probedHosts += static_cast<int>(sweep.size());
            open = probeTcpHosts(sweep, port, connectTimeoutMs, cancel);
        }

        for (const auto& a : open) {
            appendValidIpv4Endpoint(a, port, result);
        }
        for (auto& ep : result) ep.speculative = true;
        stats.openHosts = static_cast<int>(result.size());
    } catch (...) {
    }
    if (outStats) *outStats = stats;
    return result;
}

IPhoneWifiProbeTrace probeIPhoneOverWifiDetailed(
    std::string_view explicitEndpoint, int discoveryTimeoutMs) noexcept {
    IPhoneWifiProbeTrace trace;
    auto addStep = [&](std::string stage, bool ok, int errCode,
                       std::chrono::steady_clock::time_point t0, std::string detail = {}) {
        const int ms = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0).count());
        trace.steps.push_back({std::move(stage), ok, errCode, ms, std::move(detail)});
    };
    try {
        const auto tPair = std::chrono::steady_clock::now();
        const auto path = sync::apple::defaultPairingRecordPath();
        sync::apple::IPhonePairingRecord rec;
        const auto loadSt = sync::apple::loadPairingRecord(path, rec);
        if (loadSt != sync::apple::PairingLoadStatus::ok) {
            addStep("load_pairing_record", false, static_cast<int>(loadSt), tPair,
                    loadSt == sync::apple::PairingLoadStatus::notFound ? "missing_pairing" : "legacy_or_invalid");
            trace.finalResult = loadSt == sync::apple::PairingLoadStatus::notFound
                ? "missingPairing" : "legacyPairingNeedsRepair";
            return trace;
        }
        addStep("load_pairing_record", true, 0, tPair, rec.deviceName);

        const auto tEp = std::chrono::steady_clock::now();
        std::vector<IPhoneEndpoint> candidates;
        std::string epSource = "explicit";
        if (!explicitEndpoint.empty()) {
            auto parsed = parseIPhoneEndpoint(explicitEndpoint, 49152);
            if (!parsed) {
                addStep("resolve_endpoint", false, WSAEINVAL, tEp, "invalid_explicit_endpoint");
                trace.finalResult = "noEndpoint";
                return trace;
            }
            candidates.push_back(std::move(*parsed));
        } else {
            epSource = "mdns";
            candidates = findPairedIPhoneEndpoints(discoveryTimeoutMs, nullptr, &trace.discovery);
            if (candidates.empty() && !rec.lastEndpoint.empty()) {
                if (auto cached = parseIPhoneEndpoint(rec.lastEndpoint, 49152)) {
                    epSource = "cached_last_endpoint";
                    candidates.push_back(std::move(*cached));
                }
            }
            if (trace.discovery.matchedEndpoints == 0) {
                const auto tScan = std::chrono::steady_clock::now();
                IPhoneSubnetScanStats scan;
                auto scanned = findIPhoneEndpointsBySubnetProbe(
                    49152, trace.discovery.multicastBlockedSuspected, 400, nullptr, &scan);
                addStep("subnet_probe_49152", !scanned.empty(), scan.probedHosts, tScan,
                        "arp=" + std::to_string(scan.arpNeighbors) + ",open=" + std::to_string(scan.openHosts) +
                        (scan.sweptSubnet ? ",swept_24" : ""));
                for (auto& ep : scanned) {
                    const bool dup = std::any_of(candidates.begin(), candidates.end(),
                                                 [&](const IPhoneEndpoint& c) { return c.display == ep.display; });
                    if (!dup) candidates.push_back(std::move(ep));
                }
                if (epSource == "mdns" && !candidates.empty()) epSource = "subnet_probe";
            }
        }
        if (candidates.empty()) {
            addStep("resolve_endpoint", false, 0, tEp,
                    trace.discovery.multicastBlockedSuspected ? "no_endpoint_multicast_blocked" : "no_endpoint");
            trace.finalResult = "noEndpoint";
            return trace;
        }
        addStep("resolve_endpoint", true, 0, tEp, epSource + ":" + candidates.front().display);

        for (const auto& ep : candidates) {
            trace.resolvedEndpoint = ep.display;

            const auto tTcpCtrl = std::chrono::steady_clock::now();
            int wsaErr = 0;
            auto controlStream = connectWinsockStreamEx(ep, 4000, &wsaErr, nullptr);
            if (!controlStream) {
                addStep("tcp_connect_control", false, wsaErr, tTcpCtrl, ep.display);
                continue;
            }
            addStep("tcp_connect_control", true, 0, tTcpCtrl, ep.display);

            const auto tVerify = std::chrono::steady_clock::now();
            sync::apple::JsonRpPairingTransport rpTx(*controlStream);
            sync::apple::AppleRemotePairingClient rpClient;
            const auto verifySt = rpClient.pairVerify(rpTx, rec, 6000);
            if (verifySt != sync::apple::PairVerifyStatus::ok) {
                addStep("pair_verify", false, static_cast<int>(verifySt), tVerify,
                        verifySt == sync::apple::PairVerifyStatus::deviceIdentityMismatch ? "deviceIdentityMismatch"
                        : verifySt == sync::apple::PairVerifyStatus::deviceRejected ? "deviceRejected"
                        : verifySt == sync::apple::PairVerifyStatus::cryptoError ? "cryptoError" : "transportError");
                controlStream->close();
                if (!ep.speculative &&
                    (verifySt == sync::apple::PairVerifyStatus::deviceIdentityMismatch ||
                     verifySt == sync::apple::PairVerifyStatus::deviceRejected)) {
                    trace.finalResult = "deviceIdentityMismatch";
                    return trace;
                }
                continue;
            }
            addStep("pair_verify", true, 0, tVerify, "ok");

            const auto tListener = std::chrono::steady_clock::now();
            const auto tunnelPort = rpClient.createTcpListener(rpTx, GetCurrentProcessId(), 5000);
            if (!tunnelPort) {
                addStep("create_tcp_listener", false, -1, tListener, "createTcpListener_failed");
                controlStream->close();
                trace.finalResult = "tunnelFailed";
                return trace;
            }
            addStep("create_tcp_listener", true, 0, tListener, "port=" + std::to_string(*tunnelPort));

            IPhoneEndpoint dataEp = ep;
            dataEp.port = *tunnelPort;
            if (dataEp.addr.ss_family == AF_INET) {
                reinterpret_cast<sockaddr_in*>(&dataEp.addr)->sin_port = htons(*tunnelPort);
            } else {
                reinterpret_cast<sockaddr_in6*>(&dataEp.addr)->sin6_port = htons(*tunnelPort);
            }

            const auto tTcpData = std::chrono::steady_clock::now();
            int dataErr = 0;
            auto dataStream = connectWinsockStreamEx(dataEp, 4000, &dataErr, nullptr);
            if (!dataStream) {
                addStep("tcp_connect_data", false, dataErr, tTcpData, std::to_string(*tunnelPort));
                controlStream->close();
                trace.finalResult = "tunnelFailed";
                return trace;
            }
            addStep("tcp_connect_data", true, 0, tTcpData, std::to_string(*tunnelPort));

            const auto tTls = std::chrono::steady_clock::now();
            sync::apple::AppleTlsPskTunnel tunnel(*dataStream);
            if (!tunnel.connect(rpClient.encryptionKey(), 8000)) {
                addStep("tls_psk_handshake", false, -1, tTls, tunnel.lastRecvFailure());
                tunnel.close();
                controlStream->close();
                trace.finalResult = "tunnelFailed";
                return trace;
            }
            addStep("tls_psk_handshake", true, 0, tTls,
                    tunnel.info().serverAddress + " rsdPort=" + std::to_string(tunnel.info().serverRsdPort));

            const auto tStack = std::chrono::steady_clock::now();
            TlsCarrier carrier(tunnel);
            sync::apple::UserspaceTcpStack stack(
                carrier, tunnel.info().clientAddress, tunnel.info().serverAddress,
                tunnel.info().mtu, true);
            if (!stack.valid()) {
                addStep("userspace_tcp_init", false, -1, tStack, "stack_invalid");
                tunnel.close();
                controlStream->close();
                trace.finalResult = "tunnelFailed";
                return trace;
            }
            addStep("userspace_tcp_init", true, 0, tStack, "mtu=" + std::to_string(tunnel.info().mtu));

            const auto tRsd = std::chrono::steady_clock::now();
            auto rsdStream = stack.connect(tunnel.info().serverRsdPort, 5000);
            if (!rsdStream) {
                addStep("rsd_handshake", false, -1, tRsd, "rsd_tcp_connect_failed");
                stack.stop();
                tunnel.close();
                controlStream->close();
                trace.finalResult = "rsdFailed";
                return trace;
            }
            const auto rsd = sync::apple::performRsdHandshake(
                *rsdStream, sync::apple::defaultRsdHostUuid(), 6000);
            rsdStream->close();
            stack.stop();
            tunnel.close();
            controlStream->close();
            if (!rsd) {
                addStep("rsd_handshake", false, -1, tRsd, "rsd_protocol_failed");
                trace.finalResult = "rsdFailed";
                return trace;
            }
            for (const auto& svc : rsd->services) {
                trace.rsdServices.push_back(svc.first + ":" + std::to_string(svc.second.port));
            }
            addStep("rsd_handshake", true, 0, tRsd,
                    "services=" + std::to_string(rsd->services.size()));

            const auto tDdi = std::chrono::steady_clock::now();
            const bool hasCore = hasCoreDeviceServices(*rsd);
            addStep("ddi_check", hasCore, hasCore ? 0 : -1, tDdi,
                    hasCore ? "coredevice_present" : "ddi_required");
            if (!hasCore) {
                trace.finalResult = "ddiRequired";
                return trace;
            }

            const auto tPb = std::chrono::steady_clock::now();
            const bool hasPasteboard =
                rsd->services.find("com.apple.coredevice.pasteboardservice") != rsd->services.end();
            const bool hasNotify =
                rsd->services.find("com.apple.mobile.notification_proxy.shim.remote") != rsd->services.end();
            const bool pbOk = hasPasteboard && hasNotify;
            addStep("pasteboard_and_notify_check", pbOk, pbOk ? 0 : -1, tPb,
                    std::string("pasteboard=") + (hasPasteboard ? "1" : "0") +
                    " notify=" + (hasNotify ? "1" : "0"));
            if (!pbOk) {
                trace.finalResult = "pasteboardUnavailable";
                return trace;
            }

            trace.ok = true;
            trace.finalResult = "verified";
            return trace;
        }

        trace.finalResult = "tcpConnectFailed";
        return trace;
    } catch (...) {
        trace.finalResult = "exception";
        return trace;
    }
}

IPhoneWifiVerifyResult verifyIPhoneOverWifi(
    std::string_view explicitEndpoint, IPhoneDiscoveryDiagnostics* outDiag) noexcept {
    using Result = IPhoneWifiVerifyResult;
    try {
        const auto path = sync::apple::defaultPairingRecordPath();
        sync::apple::IPhonePairingRecord rec;
        const auto loadSt = sync::apple::loadPairingRecord(path, rec);
        if (loadSt == sync::apple::PairingLoadStatus::notFound) return Result::missingPairing;
        if (loadSt != sync::apple::PairingLoadStatus::ok) return Result::legacyPairingNeedsRepair;

        std::vector<IPhoneEndpoint> candidates;
        if (!explicitEndpoint.empty()) {
            auto parsed = parseIPhoneEndpoint(explicitEndpoint, 49152);
            if (!parsed) return Result::noEndpoint;
            candidates.push_back(std::move(*parsed));
        } else {
            candidates = findPairedIPhoneEndpoints(5000, nullptr, outDiag);
            if (candidates.empty() && !rec.lastEndpoint.empty()) {
                if (auto cached = parseIPhoneEndpoint(rec.lastEndpoint, 49152)) {
                    candidates.push_back(std::move(*cached));
                }
            }
        }
        if (candidates.empty()) return Result::noEndpoint;

        for (const auto& ep : candidates) {
            auto controlStream = connectWinsockStream(ep, 4000);
            if (!controlStream) continue;

            sync::apple::JsonRpPairingTransport rpTx(*controlStream);
            sync::apple::AppleRemotePairingClient rpClient;
            const auto verifySt = rpClient.pairVerify(rpTx, rec, 6000);
            if (verifySt == sync::apple::PairVerifyStatus::deviceIdentityMismatch ||
                verifySt == sync::apple::PairVerifyStatus::deviceRejected) {
                controlStream->close();
                return Result::deviceIdentityMismatch;
            }
            if (verifySt != sync::apple::PairVerifyStatus::ok) {
                controlStream->close();
                continue;
            }

            const auto tunnelPort = rpClient.createTcpListener(rpTx, GetCurrentProcessId(), 5000);
            if (!tunnelPort) {
                controlStream->close();
                return Result::tunnelFailed;
            }

            IPhoneEndpoint dataEp = ep;
            dataEp.port = *tunnelPort;
            if (dataEp.addr.ss_family == AF_INET) {
                reinterpret_cast<sockaddr_in*>(&dataEp.addr)->sin_port = htons(*tunnelPort);
            } else {
                reinterpret_cast<sockaddr_in6*>(&dataEp.addr)->sin6_port = htons(*tunnelPort);
            }

            auto dataStream = connectWinsockStream(dataEp, 4000);
            if (!dataStream) {
                controlStream->close();
                return Result::tunnelFailed;
            }

            sync::apple::AppleTlsPskTunnel tunnel(*dataStream);
            if (!tunnel.connect(rpClient.encryptionKey(), 8000)) {
                tunnel.close();
                controlStream->close();
                return Result::tunnelFailed;
            }

            TlsCarrier carrier(tunnel);
            sync::apple::UserspaceTcpStack stack(
                carrier, tunnel.info().clientAddress, tunnel.info().serverAddress,
                tunnel.info().mtu, true);
            if (!stack.valid()) {
                tunnel.close();
                controlStream->close();
                return Result::tunnelFailed;
            }

            auto rsdStream = stack.connect(tunnel.info().serverRsdPort, 5000);
            if (!rsdStream) {
                stack.stop();
                controlStream->close();
                return Result::rsdFailed;
            }

            const auto rsd = sync::apple::performRsdHandshake(
                *rsdStream, sync::apple::defaultRsdHostUuid(), 6000);
            rsdStream->close();
            stack.stop();
            controlStream->close();

            if (!rsd) return Result::rsdFailed;
            {
                // Diagnostics only: service names carry no keys or clipboard data.
                wchar_t tracePath[MAX_PATH]{};
                const DWORD n = GetEnvironmentVariableW(L"DASTE_IPHONE_RSD_TRACE", tracePath, MAX_PATH);
                if (n > 0 && n < MAX_PATH) {
                    std::ofstream trace(tracePath, std::ios::binary | std::ios::trunc);
                    for (const auto& service : rsd->services) trace << service.first << '\n';
                }
            }
            if (!hasCoreDeviceServices(*rsd)) return Result::ddiRequired;
            const bool hasPasteboard =
                rsd->services.find("com.apple.coredevice.pasteboardservice") != rsd->services.end();
            const bool hasNotify =
                rsd->services.find("com.apple.mobile.notification_proxy.shim.remote") != rsd->services.end();
            if (!hasPasteboard || !hasNotify) return Result::pasteboardUnavailable;

            rec.lastEndpoint = ep.display;
            sync::apple::savePairingRecord(path, rec);
            return Result::verified;
        }
        return Result::tcpConnectFailed;
    } catch (...) {
        return Result::tunnelFailed;
    }
}

std::optional<IPhoneDdiInstallResult> installCryptexDdiOverUsb(
    const sync::apple::IPhonePairingRecord& rec,
    const std::filesystem::path& cacheDir,
    const sync::apple::DdiProgressCallback& progress,
    const std::atomic_bool* cancel) noexcept {
    using Result = IPhoneDdiInstallResult;
    using DdiSt = sync::apple::DdiInstallStatus;
    try {
        if (cancel && cancel->load(std::memory_order_acquire)) return Result::cancelled;

        sync::apple::UsbOpenOptions opts;
        opts.enableWifiConnections = true;
        opts.timeoutMs = 4000;
        auto opened = sync::apple::openUsbCoreDeviceProxy(opts);
        if (opened.status != sync::apple::UsbCoreDeviceStatus::ok || !opened.proxy) {
            return std::nullopt;
        }

        const auto& info = opened.proxy->info();
        sync::apple::UserspaceTcpStack outerStack(
            *opened.proxy, info.clientAddress, info.serverAddress, info.mtu, true);
        if (!outerStack.valid()) return std::nullopt;

        auto outerRsdStream = outerStack.connect(info.serverRsdPort, 6000);
        if (!outerRsdStream) {
            outerStack.stop();
            return std::nullopt;
        }
        const auto outerRsd = sync::apple::performRsdHandshake(
            *outerRsdStream, sync::apple::defaultRsdHostUuid(), 6000);
        outerRsdStream->close();
        if (!outerRsd) {
            outerStack.stop();
            return std::nullopt;
        }

        if (hasCoreDeviceServices(*outerRsd)) {
            outerStack.stop();
            return Result::alreadyInstalled;
        }

        const auto tsIt = outerRsd->services.find("com.apple.internal.dt.coredevice.untrusted.tunnelservice");
        if (tsIt == outerRsd->services.end()) {
            outerStack.stop();
            return std::nullopt;
        }

        auto tsStream = outerStack.connect(tsIt->second.port, 6000);
        if (!tsStream) {
            outerStack.stop();
            return std::nullopt;
        }
        sync::apple::RemoteXpcSession tsXpc(*tsStream);
        if (!tsXpc.init(6000) || !tsXpc.recvRoot(6000)) {
            tsStream->close();
            outerStack.stop();
            return std::nullopt;
        }

        sync::apple::XpcRpPairingTransport rpTx(tsXpc);
        sync::apple::AppleRemotePairingClient rpClient;
        const auto verifySt = rpClient.pairVerify(rpTx, rec, 6000);
        if (verifySt == sync::apple::PairVerifyStatus::deviceIdentityMismatch ||
            verifySt == sync::apple::PairVerifyStatus::deviceRejected) {
            tsStream->close();
            outerStack.stop();
            return Result::deviceIdentityMismatch;
        }
        if (verifySt != sync::apple::PairVerifyStatus::ok) {
            tsStream->close();
            outerStack.stop();
            return std::nullopt;
        }

        const auto tunnelPort = rpClient.createTcpListener(rpTx, GetCurrentProcessId(), 5000);
        if (!tunnelPort) {
            tsStream->close();
            outerStack.stop();
            return std::nullopt;
        }

        auto dataStream = outerStack.connect(*tunnelPort, 6000);
        if (!dataStream) {
            tsStream->close();
            outerStack.stop();
            return std::nullopt;
        }

        sync::apple::AppleTlsPskTunnel tlsTunnel(*dataStream);
        if (!tlsTunnel.connect(rpClient.encryptionKey(), 8000)) {
            tlsTunnel.close();
            tsStream->close();
            outerStack.stop();
            return std::nullopt;
        }

        TlsCarrier tlsCarrier(tlsTunnel);
        sync::apple::UserspaceTcpStack innerStack(
            tlsCarrier, tlsTunnel.info().clientAddress, tlsTunnel.info().serverAddress,
            tlsTunnel.info().mtu, true);
        if (!innerStack.valid()) {
            tlsTunnel.close();
            tsStream->close();
            outerStack.stop();
            return std::nullopt;
        }

        auto authRsdStream = innerStack.connect(tlsTunnel.info().serverRsdPort, 6000);
        if (!authRsdStream) {
            innerStack.stop();
            tlsTunnel.close();
            tsStream->close();
            outerStack.stop();
            return std::nullopt;
        }
        const auto authRsd = sync::apple::performRsdHandshake(
            *authRsdStream, sync::apple::defaultRsdHostUuid(), 6000);
        authRsdStream->close();
        if (!authRsd) {
            innerStack.stop();
            tlsTunnel.close();
            tsStream->close();
            outerStack.stop();
            return std::nullopt;
        }

        if (hasCoreDeviceServices(*authRsd)) {
            innerStack.stop();
            tlsTunnel.close();
            tsStream->close();
            outerStack.stop();
            return Result::alreadyInstalled;
        }

        if (progress) {
            try { progress("ddi_usb_connected", 48); } catch (...) {}
        }
        const auto ddiSt = sync::apple::installCryptexDdiOverRsd(
            innerStack, *authRsd, cacheDir, progress, cancel);
        innerStack.stop();
        tlsTunnel.close();
        tsStream->close();
        outerStack.stop();

        switch (ddiSt) {
        case DdiSt::ok: return Result::installed;
        case DdiSt::cancelled: return Result::cancelled;
        case DdiSt::badManifest: return Result::badManifest;
        case DdiSt::tssNetworkFailed: return Result::tssNetworkFailed;
        case DdiSt::tssRejected: return Result::tssRejected;
        case DdiSt::cryptexdUnavailable: return Result::cryptexdUnavailable;
        default: return Result::installFailed;
        }
    } catch (...) {
        return std::nullopt;
    }
}

IPhoneDdiInstallResult installIPhoneDdiOverWifi(
    std::string_view explicitEndpoint,
    bool allowDownload,
    const sync::apple::DdiProgressCallback& progress,
    const std::atomic_bool* cancel,
    IPhoneDiscoveryDiagnostics* outDiag) noexcept {
    using Result = IPhoneDdiInstallResult;
    using DdiSt = sync::apple::DdiInstallStatus;
    try {
        const auto path = sync::apple::defaultPairingRecordPath();
        sync::apple::IPhonePairingRecord rec;
        const auto loadSt = sync::apple::loadPairingRecord(path, rec);
        if (loadSt == sync::apple::PairingLoadStatus::notFound) return Result::missingPairing;
        if (loadSt != sync::apple::PairingLoadStatus::ok) return Result::legacyPairingNeedsRepair;

        const auto cacheDir = sync::apple::defaultCryptexDdiCacheDir();
        const auto cacheSt = sync::apple::ensureCryptexDdiCached(cacheDir, allowDownload, progress, cancel);
        switch (cacheSt) {
        case DdiSt::ok: break;
        case DdiSt::cancelled: return Result::cancelled;
        case DdiSt::downloadRequired: return Result::downloadRequired;
        case DdiSt::hashMismatch: return Result::hashMismatch;
        default: return Result::downloadFailed;
        }

        // Prefer direct USB CoreDevice tunnel when connected so campus/enterprise AP isolation
        // or mDNS filtering cannot block Step 3 DDI installation.
        if (explicitEndpoint.empty()) {
            if (const auto usbRes = installCryptexDdiOverUsb(rec, cacheDir, progress, cancel)) {
                return *usbRes;
            }
        }

        std::vector<IPhoneEndpoint> candidates;
        if (!explicitEndpoint.empty()) {
            auto parsed = parseIPhoneEndpoint(explicitEndpoint, 49152);
            if (!parsed) return Result::noEndpoint;
            candidates.push_back(std::move(*parsed));
        } else {
            candidates = findPairedIPhoneEndpoints(5000, cancel, outDiag);
            if (candidates.empty() && !rec.lastEndpoint.empty()) {
                if (auto cached = parseIPhoneEndpoint(rec.lastEndpoint, 49152)) {
                    candidates.push_back(std::move(*cached));
                }
            }
        }
        if (candidates.empty()) return Result::noEndpoint;

        for (const auto& ep : candidates) {
            if (cancel && cancel->load(std::memory_order_acquire)) return Result::cancelled;
            auto controlStream = connectWinsockStream(ep, 4000, cancel);
            if (!controlStream) continue;

            sync::apple::JsonRpPairingTransport rpTx(*controlStream);
            sync::apple::AppleRemotePairingClient rpClient;
            const auto verifySt = rpClient.pairVerify(rpTx, rec, 6000);
            if (verifySt == sync::apple::PairVerifyStatus::deviceIdentityMismatch ||
                verifySt == sync::apple::PairVerifyStatus::deviceRejected) {
                controlStream->close();
                return Result::deviceIdentityMismatch;
            }
            if (verifySt != sync::apple::PairVerifyStatus::ok) {
                controlStream->close();
                continue;
            }

            const auto tunnelPort = rpClient.createTcpListener(rpTx, GetCurrentProcessId(), 5000);
            if (!tunnelPort) {
                controlStream->close();
                return Result::tunnelFailed;
            }

            IPhoneEndpoint dataEp = ep;
            dataEp.port = *tunnelPort;
            if (dataEp.addr.ss_family == AF_INET) {
                reinterpret_cast<sockaddr_in*>(&dataEp.addr)->sin_port = htons(*tunnelPort);
            } else {
                reinterpret_cast<sockaddr_in6*>(&dataEp.addr)->sin6_port = htons(*tunnelPort);
            }

            auto dataStream = connectWinsockStream(dataEp, 4000, cancel);
            if (!dataStream) {
                controlStream->close();
                return Result::tunnelFailed;
            }

            sync::apple::AppleTlsPskTunnel tunnel(*dataStream);
            if (!tunnel.connect(rpClient.encryptionKey(), 8000)) {
                tunnel.close();
                controlStream->close();
                return Result::tunnelFailed;
            }

            TlsCarrier carrier(tunnel);
            sync::apple::UserspaceTcpStack stack(
                carrier, tunnel.info().clientAddress, tunnel.info().serverAddress,
                tunnel.info().mtu, true);
            if (!stack.valid()) {
                tunnel.close();
                controlStream->close();
                return Result::tunnelFailed;
            }

            auto rsdStream = stack.connect(tunnel.info().serverRsdPort, 5000);
            if (!rsdStream) {
                stack.stop();
                tunnel.close();
                controlStream->close();
                return Result::rsdFailed;
            }

            const auto rsd = sync::apple::performRsdHandshake(
                *rsdStream, sync::apple::defaultRsdHostUuid(), 6000);
            rsdStream->close();
            if (!rsd) {
                stack.stop();
                tunnel.close();
                controlStream->close();
                return Result::rsdFailed;
            }

            if (hasCoreDeviceServices(*rsd)) {
                stack.stop();
                tunnel.close();
                controlStream->close();
                return Result::alreadyInstalled;
            }

            const auto ddiSt = sync::apple::installCryptexDdiOverRsd(
                stack, *rsd, cacheDir, progress, cancel);
            stack.stop();
            tunnel.close();
            controlStream->close();

            switch (ddiSt) {
            case DdiSt::ok:
                rec.lastEndpoint = ep.display;
                sync::apple::savePairingRecord(path, rec);
                return Result::installed;
            case DdiSt::cancelled: return Result::cancelled;
            case DdiSt::badManifest: return Result::badManifest;
            case DdiSt::tssNetworkFailed: return Result::tssNetworkFailed;
            case DdiSt::tssRejected: return Result::tssRejected;
            case DdiSt::cryptexdUnavailable: return Result::cryptexdUnavailable;
            default: return Result::installFailed;
            }
        }
        return Result::tcpConnectFailed;
    } catch (...) {
        return Result::installFailed;
    }
}

bool hasCoreDeviceServices(const sync::apple::RsdHandshakeResult& rsd) noexcept {
    for (const auto& [name, _] : rsd.services) {
        if (name.rfind("com.apple.coredevice.", 0) == 0) return true;
    }
    return false;
}

IPhoneEnvironmentCheck probeIPhoneEnvironment() noexcept {
    IPhoneEnvironmentCheck out;
    try {
        // 1. Native C++20 USB CoreDevice stack (usbmuxd + Schannel/CNG + CDTunnel) is built-in.
        out.ideviceFfiLoadable = true;

        // 2. Check Apple Mobile Device Service (AMDS) status via SCM.
        if (SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT)) {
            SC_HANDLE svc = OpenServiceW(scm, L"Apple Mobile Device Service", SERVICE_QUERY_STATUS);
            if (!svc) svc = OpenServiceW(scm, L"AppleMobileDeviceService", SERVICE_QUERY_STATUS);
            if (svc) {
                out.amdsServiceInstalled = true;
                SERVICE_STATUS_PROCESS ssp{};
                DWORD needed = 0;
                if (QueryServiceStatusEx(
                        svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&ssp),
                        sizeof(ssp), &needed)) {
                    out.amdsServiceRunning = (ssp.dwCurrentState == SERVICE_RUNNING);
                }
                CloseServiceHandle(svc);
            }
            CloseServiceHandle(scm);
        }

        // 3. Check localhost:27015 TCP listener (usbmuxd on Windows).
        DWORD size = 0;
        if (GetExtendedTcpTable(nullptr, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0) ==
            ERROR_INSUFFICIENT_BUFFER && size > 0) {
            std::vector<std::uint8_t> buf(size);
            if (GetExtendedTcpTable(buf.data(), &size, FALSE, AF_INET,
                                    TCP_TABLE_OWNER_PID_LISTENER, 0) == NO_ERROR) {
                const auto* table = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(buf.data());
                for (DWORD i = 0; i < table->dwNumEntries; ++i) {
                    const auto& row = table->table[i];
                    if (row.dwState == MIB_TCP_STATE_LISTEN &&
                        ntohs(static_cast<u_short>(row.dwLocalPort)) == 27015) {
                        out.usbmuxdPortListening = true;
                        break;
                    }
                }
            }
        }

        // 4. Inspect saved DPAPI pairing record (non-sensitive display fields only).
        sync::apple::IPhonePairingRecord rec;
        out.pairingStatus = sync::apple::loadPairingRecord(sync::apple::defaultPairingRecordPath(), rec);
        if (out.pairingStatus == sync::apple::PairingLoadStatus::ok) {
            out.deviceName = rec.deviceName;
            out.deviceModel = rec.deviceModel;
            out.lastEndpoint = rec.lastEndpoint;
        }
    } catch (...) {
    }
    return out;
}

} // namespace dk::win32
