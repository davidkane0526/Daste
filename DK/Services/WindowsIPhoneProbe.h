#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include "../Sync/AppleCryptexDdi.h"
#include "../Sync/AppleRemotePairing.h"
#include "../Sync/AppleRemoteXpc.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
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
    std::string display;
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

std::optional<IPhoneEndpoint> parseIPhoneEndpoint(
    std::string_view text, std::uint16_t defaultPort = 49152) noexcept;

std::vector<IPhoneEndpoint> findPairedIPhoneEndpoints(
    int timeoutMs = 5000, const std::atomic_bool* cancel = nullptr) noexcept;

std::unique_ptr<sync::apple::IByteStream> connectWinsockStream(
    const IPhoneEndpoint& endpoint, int timeoutMs = 4000,
    const std::atomic_bool* cancel = nullptr) noexcept;

IPhoneWifiVerifyResult verifyIPhoneOverWifi(std::string_view explicitEndpoint = {}) noexcept;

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
    const std::atomic_bool* cancel = nullptr) noexcept;
} // namespace dk::win32
