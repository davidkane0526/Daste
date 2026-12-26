#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include "../Sync/AppleCryptexDdi.h"
#include "../Sync/AppleRemotePairing.h"
#include "../Sync/AppleRemoteXpc.h"
#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <thread>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dk::win32 {
enum class IPhoneProbeResult {
    sdkUnavailable,
    appleServiceUnavailable,
    noUsbDevice,
    multipleUsbDevices,
    missingTrust,
    usbTunnelUnavailable,
    ddiRequired,
    pasteboardUnavailable,
    pasteboardAvailable,
    remotePairingAlreadySaved,
    remotePairingFailed,
    remotePairingSaveFailed,
    remotePairingSaved
};

// Diagnose the already trusted USB path. Never pairs, provisions a developer
// image, starts a wireless connection, or opens the pasteboard service.
IPhoneProbeResult probeIPhoneOverUsb() noexcept;
// Explicit enrollment only. Pins the device's Ed25519 public key and altIRK,
// then protects the pairing record for the Windows user.
IPhoneProbeResult pairIPhoneOverUsb() noexcept;
bool forgetIPhonePairing() noexcept;

enum class IPhoneDiscoveryResult { missingPairing, noLocalNetwork, noMatch, candidateFound };
IPhoneDiscoveryResult discoverPairedIPhoneOnLan() noexcept;

struct IPhoneEndpoint {
    sockaddr_storage addr{};
    int addrLen = 0;
    std::uint16_t port = 0;
    bool isIpv4 = false;
    // True for endpoints found by ARP/subnet probing rather than authenticated
    // mDNS. PairVerify against a foreign Apple device fails for these and the
    // caller must move on to the next candidate instead of treating it as an
    // identity mismatch of the paired phone.
    bool speculative = false;
    std::string display;
};

struct MdnsParsedService {
    std::string instanceName;
    std::string targetHost;
    std::uint16_t port = 0;
    std::string identifier;
    std::string authTagB64;
    std::vector<in_addr> ipv4s;
    std::vector<in6_addr> ipv6s;
    bool authTagMatched = false;
};

struct IPhoneDiscoveryDiagnostics {
    int lanInterfaceCount = 0;
    int dnsServiceBrowseStarted = 0;
    int rawMdnsQueriesSent = 0;
    int multicastPort5353Sockets = 0;
    int sawRemotePairingServices = 0;
    int authTagMismatches = 0;
    int matchedEndpoints = 0;
    bool matchedViaRawMdns = false;
    std::uint64_t rxMulticastDelta = 0;
    bool multicastBlockedSuspected = false;
    std::vector<MdnsParsedService> observedServices;
};

enum class IPhoneWifiVerifyResult {
    missingPairing,
    legacyPairingNeedsRepair,
    noEndpoint,
    tcpConnectFailed,
    deviceIdentityMismatch,
    tunnelFailed,
    rsdFailed,
    ddiRequired,
    pasteboardUnavailable,
    verified
};

struct IPhoneEnvironmentCheck {
    bool ideviceFfiLoadable = false;
    bool amdsServiceInstalled = false;
    bool amdsServiceRunning = false;
    bool usbmuxdPortListening = false;
    sync::apple::PairingLoadStatus pairingStatus = sync::apple::PairingLoadStatus::notFound;
    std::string deviceName;
    std::string deviceModel;
    std::string lastEndpoint;
};

// Pure helper: returns true if RSD announced at least one com.apple.coredevice.* service.
// When false over an authenticated CoreDevice tunnel, iOS needs a Personalized DDI mounted.
bool hasCoreDeviceServices(const sync::apple::RsdHandshakeResult& rsd) noexcept;

// Non-invasive local Windows environment & pairing metadata inspection.
// Never reads keys, altIRK, device IDs, or contacts any network peer.
IPhoneEnvironmentCheck probeIPhoneEnvironment() noexcept;

sync::apple::Bytes buildMdnsPtrQuery(std::string_view qname, bool unicastResponse = true);
// `service` in lower case, without a final dot. Android phones announce others.
std::vector<MdnsParsedService> parseMdnsResponsePacket(
    std::span<const std::uint8_t> pkt, std::string_view service = "_remotepairing._tcp.local");

std::optional<IPhoneEndpoint> parseIPhoneEndpoint(
    std::string_view text, std::uint16_t defaultPort = 49152) noexcept;

std::vector<IPhoneEndpoint> findPairedIPhoneEndpoints(
    int timeoutMs = 5000, const std::atomic_bool* cancel = nullptr,
    IPhoneDiscoveryDiagnostics* outDiag = nullptr) noexcept;

struct IPhoneSubnetScanStats {
    int arpNeighbors = 0;
    int probedHosts = 0;
    int openHosts = 0;
    bool sweptSubnet = false;
};

// mDNS-free fallback for networks that drop multicast (e.g. enterprise WLAN).
// Probes TCP `port` on IPv4 ARP neighbours inside each active LAN interface's
// on-link prefix, and when `allowSweep` is set and no neighbour answers, on the
// /24 around each local address.
// Returned endpoints are `speculative`: only PairVerify proves the identity.
std::vector<IPhoneEndpoint> findIPhoneEndpointsBySubnetProbe(
    std::uint16_t port = 49152, bool allowSweep = false, int connectTimeoutMs = 400,
    const std::atomic_bool* cancel = nullptr,
    IPhoneSubnetScanStats* outStats = nullptr) noexcept;

std::unique_ptr<sync::apple::IByteStream> connectWinsockStreamEx(
    const IPhoneEndpoint& endpoint, int timeoutMs = 4000,
    int* outWsaError = nullptr,
    const std::atomic_bool* cancel = nullptr) noexcept;

// Staggered ("happy eyeballs") TCP dialing for one Wi-Fi attempt, after
// CopiaGo 1.4.1 (wifi_connect.rs, GPL-3.0, (c) CopiaGo authors): start
// another address every `staggerMs` instead of waiting for the previous one,
// give each address `perEndpointMs`, and the whole attempt `totalMs` counted
// from the first address. Addresses may arrive from another thread while
// discovery is still running (add/finishAdding). next() hands out connected
// sockets in completion order; later ones stay queued as backups for the next
// call. Only one connection is ever handed to PairVerify at a time.
class StaggeredTcpDialer {
public:
    struct Options {
        int staggerMs = 250;
        int perEndpointMs = 4000;
        int totalMs = 10000;
        std::size_t maxInFlight = 16;
        std::size_t maxAddresses = 64;
    };
    struct Connected {
        std::unique_ptr<sync::apple::IByteStream> stream;
        IPhoneEndpoint endpoint;
        int dialMs = 0;
    };
    struct Stats {
        int added = 0;
        int dialed = 0;
        int connected = 0;
        int timedOut = 0;
        int refused = 0;
        int lastError = 0;
    };

    explicit StaggeredTcpDialer(const std::atomic_bool* cancel = nullptr) noexcept;
    StaggeredTcpDialer(const std::atomic_bool* cancel, Options options) noexcept;
    ~StaggeredTcpDialer();
    StaggeredTcpDialer(const StaggeredTcpDialer&) = delete;
    StaggeredTcpDialer& operator=(const StaggeredTcpDialer&) = delete;

    // Thread-safe. Duplicate addresses (same display text) are ignored.
    void add(const IPhoneEndpoint& endpoint) noexcept;
    // Thread-safe. No further addresses will arrive.
    void finishAdding() noexcept;
    // Owner thread only. Returns the next connected socket, or nullopt when
    // every address failed, the attempt deadline passed or `cancel` was set.
    std::optional<Connected> next() noexcept;
    Stats stats() const noexcept;

private:
    struct Pending;
    void launchDue(std::chrono::steady_clock::time_point now);
    void reapPending(std::chrono::steady_clock::time_point now);
    void drainIncoming();

    const std::atomic_bool* cancel_ = nullptr;
    Options options_{};
    mutable std::mutex mutex_;
    std::vector<IPhoneEndpoint> incoming_;
    bool finished_ = false;
    std::vector<IPhoneEndpoint> addresses_;
    std::size_t nextIndex_ = 0;
    std::vector<std::unique_ptr<Pending>> pending_;
    std::vector<Connected> ready_;
    std::chrono::steady_clock::time_point nextLaunch_{};
    std::chrono::steady_clock::time_point deadline_{};
    bool deadlineArmed_ = false;
    Stats stats_{};
};

// Listens (without sending anything) for the paired iPhone's own
// `_remotepairing._tcp` mDNS announcements on every active LAN interface and
// calls `onSeen` when one carries the pinned discovery tag. Used while the
// sync coordinator waits between attempts so it can reconnect as soon as the
// phone rejoins the network (CopiaGo connection.rs does the same).
class IPhoneAnnouncementWatcher {
public:
    IPhoneAnnouncementWatcher() = default;
    ~IPhoneAnnouncementWatcher() { stop(); }
    IPhoneAnnouncementWatcher(const IPhoneAnnouncementWatcher&) = delete;
    IPhoneAnnouncementWatcher& operator=(const IPhoneAnnouncementWatcher&) = delete;

    // Returns false when no pairing key or no LAN socket is available.
    bool start(std::function<void()> onSeen) noexcept;
    void stop() noexcept;
    bool running() const noexcept { return thread_.joinable(); }

private:
    void run(std::vector<std::uintptr_t> sockets, std::function<void()> onSeen);
    void* stopEvent_ = nullptr;
    std::thread thread_;
};

std::unique_ptr<sync::apple::IByteStream> connectWinsockStream(
    const IPhoneEndpoint& endpoint, int timeoutMs = 4000,
    const std::atomic_bool* cancel = nullptr) noexcept;

struct IPhoneProbeStep {
    std::string stage;
    bool ok = false;
    int errorCode = 0;
    int elapsedMs = 0;
    std::string detail;
};

struct IPhoneWifiProbeTrace {
    bool ok = false;
    std::string finalResult;
    std::string resolvedEndpoint;
    IPhoneDiscoveryDiagnostics discovery;
    std::vector<IPhoneProbeStep> steps;
    std::vector<std::string> rsdServices;
};

IPhoneWifiProbeTrace probeIPhoneOverWifiDetailed(
    std::string_view explicitEndpoint = {},
    int discoveryTimeoutMs = 3000) noexcept;

IPhoneWifiVerifyResult verifyIPhoneOverWifi(
    std::string_view explicitEndpoint = {},
    IPhoneDiscoveryDiagnostics* outDiag = nullptr) noexcept;

enum class IPhoneDdiInstallResult {
    missingPairing,
    legacyPairingNeedsRepair,
    noEndpoint,
    tcpConnectFailed,
    deviceIdentityMismatch,
    tunnelFailed,
    rsdFailed,
    alreadyInstalled,
    cancelled,
    downloadRequired,
    downloadFailed,
    hashMismatch,
    badManifest,
    tssNetworkFailed,
    tssRejected,
    cryptexdUnavailable,
    installFailed,
    installed
};

IPhoneDdiInstallResult installIPhoneDdiOverWifi(
    std::string_view explicitEndpoint,
    bool allowDownload,
    const sync::apple::DdiProgressCallback& progress = {},
    const std::atomic_bool* cancel = nullptr,
    IPhoneDiscoveryDiagnostics* outDiag = nullptr) noexcept;
} // namespace dk::win32
