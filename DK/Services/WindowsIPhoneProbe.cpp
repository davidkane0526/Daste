#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shlobj.h>
#include <iphlpapi.h>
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
#include <unordered_map>

// Opaque C ABI types from idevice 0.1.68, commit 49e95846aede47a819177fcd51fcfbf92f1087a1.
// WLAN discovery, Pair-Verify, TLS-PSK CDTunnel, and RemoteXPC run in pure C++20
// without idevice_ffi.dll. The DLL is only used for local USB probing and USB pairing.
struct IdeviceFfiError;
struct UsbmuxdConnectionHandle;
struct UsbmuxdAddrHandle;
struct UsbmuxdDeviceHandle;
struct IdeviceProviderHandle;
struct IdevicePairingFile;
struct AdapterHandle;
struct RsdHandshakeHandle;
struct CoreDeviceProxyHandle;
struct LockdowndClientHandle;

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

struct UsbSdk {
    void (*idevice_set_global_timeout)(std::uint64_t) = nullptr;
    IdeviceFfiError* (*idevice_usbmuxd_new_tcp_connection)(
        const sockaddr*, int, std::uint32_t, UsbmuxdConnectionHandle**) = nullptr;
    void (*idevice_usbmuxd_connection_free)(UsbmuxdConnectionHandle*) = nullptr;
    IdeviceFfiError* (*idevice_usbmuxd_get_devices)(
        UsbmuxdConnectionHandle*, UsbmuxdDeviceHandle***, int*) = nullptr;
    void (*idevice_usbmuxd_device_list_free)(UsbmuxdDeviceHandle**, int) = nullptr;
    std::uint8_t (*idevice_usbmuxd_device_get_connection_type)(const UsbmuxdDeviceHandle*) = nullptr;
    char* (*idevice_usbmuxd_device_get_udid)(const UsbmuxdDeviceHandle*) = nullptr;
    std::uint32_t (*idevice_usbmuxd_device_get_device_id)(const UsbmuxdDeviceHandle*) = nullptr;
    IdeviceFfiError* (*idevice_usbmuxd_get_pair_record)(
        UsbmuxdConnectionHandle*, const char*, IdevicePairingFile**) = nullptr;
    void (*idevice_pairing_file_free)(IdevicePairingFile*) = nullptr;
    IdeviceFfiError* (*idevice_usbmuxd_tcp_addr_new)(
        const sockaddr*, int, UsbmuxdAddrHandle**) = nullptr;
    void (*idevice_usbmuxd_addr_free)(UsbmuxdAddrHandle*) = nullptr;
    IdeviceFfiError* (*usbmuxd_provider_new)(
        UsbmuxdAddrHandle*, std::uint32_t, const char*, std::uint32_t,
        const char*, IdeviceProviderHandle**) = nullptr;
    void (*idevice_provider_free)(IdeviceProviderHandle*) = nullptr;
    IdeviceFfiError* (*tunnel_create_usb)(
        IdeviceProviderHandle*, AdapterHandle**, RsdHandshakeHandle**) = nullptr;
    IdeviceFfiError* (*rsd_service_available)(RsdHandshakeHandle*, const char*, bool*) = nullptr;
    void (*rsd_handshake_free)(RsdHandshakeHandle*) = nullptr;
    void (*adapter_free)(AdapterHandle*) = nullptr;
    void (*idevice_string_free)(char*) = nullptr;
    void (*idevice_error_free)(IdeviceFfiError*) = nullptr;

    // Symbols used for pure-C++20 USB Remote Pairing with CoreDeviceProxy.
    IdeviceFfiError* (*core_device_proxy_connect)(
        IdeviceProviderHandle*, CoreDeviceProxyHandle**) = nullptr;
    void (*core_device_proxy_free)(CoreDeviceProxyHandle*) = nullptr;
    IdeviceFfiError* (*core_device_proxy_send)(
        CoreDeviceProxyHandle*, const std::uint8_t*, std::size_t) = nullptr;
    IdeviceFfiError* (*core_device_proxy_recv)(
        CoreDeviceProxyHandle*, std::uint8_t*, std::size_t*, std::size_t) = nullptr;
    IdeviceFfiError* (*core_device_proxy_get_client_parameters)(
        CoreDeviceProxyHandle*, std::uint16_t*, char**, char**) = nullptr;
    IdeviceFfiError* (*core_device_proxy_get_server_address)(
        CoreDeviceProxyHandle*, char**) = nullptr;
    IdeviceFfiError* (*core_device_proxy_get_server_rsd_port)(
        CoreDeviceProxyHandle*, std::uint16_t*) = nullptr;

    // Optional lockdownd helpers to enable EnableWifiConnections during USB pairing.
    IdeviceFfiError* (*lockdownd_connect)(IdeviceProviderHandle*, LockdowndClientHandle**) = nullptr;
    IdeviceFfiError* (*lockdownd_start_session)(LockdowndClientHandle*, IdevicePairingFile*) = nullptr;
    IdeviceFfiError* (*lockdownd_set_value)(
        LockdowndClientHandle*, const char*, void*, const char*) = nullptr;
    void (*lockdownd_client_free)(LockdowndClientHandle*) = nullptr;
    void* (*plist_new_bool)(std::uint8_t) = nullptr;
    void (*plist_free)(void*) = nullptr;

    template <class Fn>
    static bool resolve(HMODULE module, const char* name, Fn& target) {
        target = reinterpret_cast<Fn>(GetProcAddress(module, name));
        return target != nullptr;
    }

    bool load(bool pair) {
        std::wstring executable(32768, L'\0');
        const auto length = GetModuleFileNameW(
            nullptr, executable.data(), static_cast<DWORD>(executable.size()));
        if (!length || length >= executable.size()) return false;
        executable.resize(length);
        const auto dll = std::filesystem::path(executable).parent_path() / L"idevice_ffi.dll";
        const auto module = LoadLibraryExW(
            dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) return false;

#define DASTE_IOS_SYMBOL(name) resolve(module, #name, name)
        const bool baseOk =
            DASTE_IOS_SYMBOL(idevice_set_global_timeout) &&
            DASTE_IOS_SYMBOL(idevice_usbmuxd_new_tcp_connection) &&
            DASTE_IOS_SYMBOL(idevice_usbmuxd_connection_free) &&
            DASTE_IOS_SYMBOL(idevice_usbmuxd_get_devices) &&
            DASTE_IOS_SYMBOL(idevice_usbmuxd_device_list_free) &&
            DASTE_IOS_SYMBOL(idevice_usbmuxd_device_get_connection_type) &&
            DASTE_IOS_SYMBOL(idevice_usbmuxd_device_get_udid) &&
            DASTE_IOS_SYMBOL(idevice_usbmuxd_device_get_device_id) &&
            DASTE_IOS_SYMBOL(idevice_usbmuxd_get_pair_record) &&
            DASTE_IOS_SYMBOL(idevice_pairing_file_free) &&
            DASTE_IOS_SYMBOL(idevice_usbmuxd_tcp_addr_new) &&
            DASTE_IOS_SYMBOL(idevice_usbmuxd_addr_free) &&
            DASTE_IOS_SYMBOL(usbmuxd_provider_new) &&
            DASTE_IOS_SYMBOL(idevice_provider_free) &&
            DASTE_IOS_SYMBOL(idevice_string_free) &&
            DASTE_IOS_SYMBOL(idevice_error_free);
        if (!baseOk) return false;

        if (!pair) {
            return DASTE_IOS_SYMBOL(tunnel_create_usb) &&
                   DASTE_IOS_SYMBOL(rsd_service_available) &&
                   DASTE_IOS_SYMBOL(rsd_handshake_free) &&
                   DASTE_IOS_SYMBOL(adapter_free);
        }

        // Best-effort optional symbols for EnableWifiConnections.
        DASTE_IOS_SYMBOL(lockdownd_connect);
        DASTE_IOS_SYMBOL(lockdownd_start_session);
        DASTE_IOS_SYMBOL(lockdownd_set_value);
        DASTE_IOS_SYMBOL(lockdownd_client_free);
        DASTE_IOS_SYMBOL(plist_new_bool);
        DASTE_IOS_SYMBOL(plist_free);

        return DASTE_IOS_SYMBOL(core_device_proxy_connect) &&
               DASTE_IOS_SYMBOL(core_device_proxy_free) &&
               DASTE_IOS_SYMBOL(core_device_proxy_send) &&
               DASTE_IOS_SYMBOL(core_device_proxy_recv) &&
               DASTE_IOS_SYMBOL(core_device_proxy_get_client_parameters) &&
               DASTE_IOS_SYMBOL(core_device_proxy_get_server_address) &&
               DASTE_IOS_SYMBOL(core_device_proxy_get_server_rsd_port);
#undef DASTE_IOS_SYMBOL
    }

    bool ok(IdeviceFfiError* error) const noexcept {
        if (!error) return true;
        idevice_error_free(error);
        return false;
    }
};

class UsbProxyCarrier final : public sync::apple::IIpv6PacketCarrier {
public:
    UsbProxyCarrier(const UsbSdk& sdk, CoreDeviceProxyHandle* proxy) noexcept
        : sdk_(sdk), proxy_(proxy) {}

    bool sendPacket(std::span<const std::uint8_t> packet, int) override {
        return sdk_.ok(sdk_.core_device_proxy_send(proxy_, packet.data(), packet.size()));
    }

    bool recvPacket(sync::apple::Bytes& outPacket, int, bool& timedOut) override {
        timedOut = false;
        outPacket.resize(65536);
        std::size_t received = 0;
        if (!sdk_.ok(sdk_.core_device_proxy_recv(proxy_, outPacket.data(), &received, outPacket.size()))) {
            outPacket.clear();
            return false;
        }
        outPacket.resize(received);
        return received > 0;
    }

private:
    const UsbSdk& sdk_;
    CoreDeviceProxyHandle* proxy_;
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

void tryEnableWifiConnections(
    const UsbSdk& sdk, IdeviceProviderHandle* provider, IdevicePairingFile* pairRecord) noexcept {
    if (!sdk.lockdownd_connect || !sdk.lockdownd_start_session ||
        !sdk.lockdownd_set_value || !sdk.lockdownd_client_free ||
        !sdk.plist_new_bool || !sdk.plist_free || !pairRecord) {
        return;
    }
    LockdowndClientHandle* rawClient = nullptr;
    if (!sdk.ok(sdk.lockdownd_connect(provider, &rawClient)) || !rawClient) return;
    const std::unique_ptr<LockdowndClientHandle, decltype(sdk.lockdownd_client_free)> client(
        rawClient, sdk.lockdownd_client_free);
    if (!sdk.ok(sdk.lockdownd_start_session(client.get(), pairRecord))) return;
    void* boolVal = sdk.plist_new_bool(1);
    if (!boolVal) return;
    sdk.ok(sdk.lockdownd_set_value(
        client.get(), "EnableWifiConnections", boolVal, "com.apple.mobile.wireless_lockdown"));
    sdk.plist_free(boolVal);
}

IPhoneProbeResult enrollOverUsb(
    const UsbSdk& sdk, IdeviceProviderHandle* provider, const std::filesystem::path& path) {
    using Result = IPhoneProbeResult;
    const PairingLock lock(path.parent_path());
    if (!lock) return Result::remotePairingSaveFailed;
    if (std::filesystem::exists(path)) return Result::remotePairingAlreadySaved;

    const auto id = sync::win::randomId();
    if (!id) return Result::remotePairingFailed;
    const auto hostName = "Daste Clipboard " + id->substr(0, 12);

    CoreDeviceProxyHandle* rawProxy = nullptr;
    if (!sdk.ok(sdk.core_device_proxy_connect(provider, &rawProxy)) || !rawProxy) {
        return Result::remotePairingFailed;
    }
    const std::unique_ptr<CoreDeviceProxyHandle, decltype(sdk.core_device_proxy_free)> proxy(
        rawProxy, sdk.core_device_proxy_free);

    std::uint16_t mtu = 0;
    char* rawClientAddr = nullptr;
    char* rawNetmask = nullptr;
    char* rawServerAddr = nullptr;
    std::uint16_t rsdPort = 0;
    if (!sdk.ok(sdk.core_device_proxy_get_client_parameters(proxy.get(), &mtu, &rawClientAddr, &rawNetmask)) ||
        !sdk.ok(sdk.core_device_proxy_get_server_address(proxy.get(), &rawServerAddr)) ||
        !sdk.ok(sdk.core_device_proxy_get_server_rsd_port(proxy.get(), &rsdPort))) {
        if (rawClientAddr) sdk.idevice_string_free(rawClientAddr);
        if (rawNetmask) sdk.idevice_string_free(rawNetmask);
        if (rawServerAddr) sdk.idevice_string_free(rawServerAddr);
        return Result::remotePairingFailed;
    }
    const std::unique_ptr<char, decltype(sdk.idevice_string_free)> clientAddr(rawClientAddr, sdk.idevice_string_free);
    const std::unique_ptr<char, decltype(sdk.idevice_string_free)> netmask(rawNetmask, sdk.idevice_string_free);
    const std::unique_ptr<char, decltype(sdk.idevice_string_free)> serverAddr(rawServerAddr, sdk.idevice_string_free);
    if (!clientAddr || !serverAddr || rsdPort == 0) return Result::remotePairingFailed;

    UsbProxyCarrier carrier(sdk, proxy.get());
    sync::apple::UserspaceTcpStack stack(carrier, clientAddr.get(), serverAddr.get(), mtu, false);
    if (!stack.valid()) return Result::remotePairingFailed;

    auto rsdStream = stack.connect(rsdPort, 8000);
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
    if (!sync::apple::savePairingRecord(path, newRecord)) {
        return Result::remotePairingSaveFailed;
    }
    return Result::remotePairingSaved;
}

IPhoneProbeResult runUsb(bool pair) noexcept {
    using Result = IPhoneProbeResult;
    try {
        UsbSdk sdk;
        if (!sdk.load(pair)) return Result::sdkUnavailable;
        std::filesystem::path path;
        if (pair) {
            path = sync::apple::defaultPairingRecordPath();
            if (path.empty()) return Result::remotePairingSaveFailed;
            if (std::filesystem::exists(path)) return Result::remotePairingAlreadySaved;
        }
        sdk.idevice_set_global_timeout(pair ? 15 : 5);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(27015);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        const auto* endpoint = reinterpret_cast<const sockaddr*>(&address);
        constexpr std::uint32_t tag = 1;
        UsbmuxdConnectionHandle* connection = nullptr;
        if (!sdk.ok(sdk.idevice_usbmuxd_new_tcp_connection(endpoint, sizeof(address), tag, &connection))) {
            return Result::appleServiceUnavailable;
        }
        const std::unique_ptr<UsbmuxdConnectionHandle, decltype(sdk.idevice_usbmuxd_connection_free)> mux(
            connection, sdk.idevice_usbmuxd_connection_free);

        struct DeviceList {
            UsbmuxdDeviceHandle** items = nullptr;
            int count = 0;
            const UsbSdk& sdk;
            ~DeviceList() { sdk.idevice_usbmuxd_device_list_free(items, count); }
        } devices{nullptr, 0, sdk};
        if (!sdk.ok(sdk.idevice_usbmuxd_get_devices(mux.get(), &devices.items, &devices.count))) {
            return Result::appleServiceUnavailable;
        }
        UsbmuxdDeviceHandle* selected = nullptr;
        for (int i = 0; i < devices.count; ++i) {
            constexpr std::uint8_t usb = 1;
            if (sdk.idevice_usbmuxd_device_get_connection_type(devices.items[i]) != usb) continue;
            if (selected) return Result::multipleUsbDevices;
            selected = devices.items[i];
        }
        if (!selected) return Result::noUsbDevice;

        const auto deviceId = sdk.idevice_usbmuxd_device_get_device_id(selected);
        const std::unique_ptr<char, decltype(sdk.idevice_string_free)> udid(
            sdk.idevice_usbmuxd_device_get_udid(selected), sdk.idevice_string_free);
        IdevicePairingFile* rawRecord = nullptr;
        if (!udid || !sdk.ok(sdk.idevice_usbmuxd_get_pair_record(mux.get(), udid.get(), &rawRecord))) {
            return Result::missingTrust;
        }
        const std::unique_ptr<IdevicePairingFile, decltype(sdk.idevice_pairing_file_free)> usbTrustRecord(
            rawRecord, sdk.idevice_pairing_file_free);

        UsbmuxdAddrHandle* usbAddress = nullptr;
        if (!sdk.ok(sdk.idevice_usbmuxd_tcp_addr_new(endpoint, sizeof(address), &usbAddress))) {
            return Result::appleServiceUnavailable;
        }
        IdeviceProviderHandle* provider = nullptr;
        if (!sdk.ok(sdk.usbmuxd_provider_new(usbAddress, tag, udid.get(), deviceId, "Daste", &provider))) {
            sdk.idevice_usbmuxd_addr_free(usbAddress);
            return Result::usbTunnelUnavailable;
        }
        const std::unique_ptr<IdeviceProviderHandle, decltype(sdk.idevice_provider_free)> transport(
            provider, sdk.idevice_provider_free);

        if (pair) {
            tryEnableWifiConnections(sdk, transport.get(), usbTrustRecord.get());
            return enrollOverUsb(sdk, transport.get(), path);
        }

        AdapterHandle* adapter = nullptr;
        RsdHandshakeHandle* rsd = nullptr;
        if (!sdk.ok(sdk.tunnel_create_usb(transport.get(), &adapter, &rsd))) {
            return Result::usbTunnelUnavailable;
        }
        const std::unique_ptr<AdapterHandle, decltype(sdk.adapter_free)> scopedAdapter(
            adapter, sdk.adapter_free);
        const std::unique_ptr<RsdHandshakeHandle, decltype(sdk.rsd_handshake_free)> scopedRsd(
            rsd, sdk.rsd_handshake_free);
        bool available = false;
        if (!sdk.ok(sdk.rsd_service_available(
                scopedRsd.get(), "com.apple.coredevice.pasteboardservice", &available))) {
            return Result::usbTunnelUnavailable;
        }
        if (available) return Result::pasteboardAvailable;
        bool hasAnyCoreDevice = false;
        for (const char* probeSvc : {
                 "com.apple.coredevice.deviceinfo",
                 "com.apple.coredevice.appservice",
                 "com.apple.coredevice.diagnosticsservice"}) {
            bool svcOk = false;
            if (sdk.ok(sdk.rsd_service_available(scopedRsd.get(), probeSvc, &svcOk)) && svcOk) {
                hasAnyCoreDevice = true;
                break;
            }
        }
        return hasAnyCoreDevice ? Result::pasteboardUnavailable : Result::ddiRequired;
    } catch (...) {
        return Result::usbTunnelUnavailable;
    }
}

// ---------------- LAN mDNS discovery ----------------

struct LanInterface {
    ULONG ipv4Index = 0;
    ULONG ipv6Index = 0;
};

struct DnsRequest;
struct PairingDiscovery {
    sync::apple::DiscoveryKey key{};
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<IPhoneEndpoint> matches;
    std::set<std::string> seenEndpoints;
    std::set<std::string> startedResolves;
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
            sync::apple::DiscoveryTag tag{};
            DWORD length = static_cast<DWORD>(tag.size());
            if (valid && token.size() == 8 &&
                CryptStringToBinaryA(token.data(), 8, CRYPT_STRING_BASE64 | CRYPT_STRING_STRICT,
                                     tag.data(), &length, nullptr, nullptr) &&
                length == tag.size() &&
                sync::apple::matchesDiscoveryTag(state->key, identifier, tag)) {
                const std::uint16_t port = instance->wPort;
                std::vector<IPhoneEndpoint> found;

                if (instance->ip4Address) {
                    in_addr v4{};
                    std::memcpy(&v4.s_addr, instance->ip4Address, 4);
                    const std::uint32_t hostOrder = ntohl(v4.s_addr);
                    const std::uint8_t top = static_cast<std::uint8_t>(hostOrder >> 24);
                    const bool isLinkLocal = ((hostOrder >> 16) == 0xa9feu);
                    if (top != 0 && top != 127 && top < 224 && !isLinkLocal) {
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
                            found.push_back(std::move(ep));
                        }
                    }
                }
                if (instance->ip6Address) {
                    in6_addr v6{};
                    std::memcpy(&v6.u.Byte, instance->ip6Address, 16);
                    const bool isUnspecified = IN6_IS_ADDR_UNSPECIFIED(&v6);
                    const bool isLoopback = IN6_IS_ADDR_LOOPBACK(&v6);
                    const bool isMulticast = IN6_IS_ADDR_MULTICAST(&v6);
                    const bool isV4Mapped = IN6_IS_ADDR_V4MAPPED(&v6);
                    const bool isLinkLocal = IN6_IS_ADDR_LINKLOCAL(&v6);
                    if (!isUnspecified && !isLoopback && !isMulticast && !isV4Mapped &&
                        (!isLinkLocal || iface.ipv6Index != 0)) {
                        IPhoneEndpoint ep;
                        auto* sin6 = reinterpret_cast<sockaddr_in6*>(&ep.addr);
                        sin6->sin6_family = AF_INET6;
                        sin6->sin6_addr = v6;
                        sin6->sin6_port = htons(port);
                        sin6->sin6_scope_id = isLinkLocal ? iface.ipv6Index : 0;
                        ep.addrLen = sizeof(sockaddr_in6);
                        ep.port = port;
                        ep.isIpv4 = false;
                        char ipBuf[INET6_ADDRSTRLEN]{};
                        if (InetNtopA(AF_INET6, &v6, ipBuf, sizeof(ipBuf))) {
                            ep.display = "[" + std::string(ipBuf) + "]:" + std::to_string(port);
                            found.push_back(std::move(ep));
                        }
                    }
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
                std::string key = std::to_string(iface.ipv4Index) + "|";
                for (std::size_t i = 0; i < wlen; ++i) {
                    key.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(wname[i]))));
                }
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
        result.push_back({idx, adapter->Ipv6IfIndex});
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

std::vector<IPhoneEndpoint> findPairedIPhoneEndpoints(
    int timeoutMs, const std::atomic_bool* cancel) noexcept {
    try {
        ensureWinsock();
        auto state = std::make_shared<PairingDiscovery>();
        if (!loadAnyDiscoveryKey(state->key)) return {};

        const auto ifaces = activeLanInterfaces();
        if (ifaces.empty()) return {};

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
        if (browsers.empty()) return {};

        const auto hardDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        auto waitUntil = hardDeadline;
        bool sawFirst = false;

        std::unique_lock lock(state->mutex);
        while (std::chrono::steady_clock::now() < waitUntil && !(cancel && cancel->load())) {
            const bool hasV4 = std::any_of(state->matches.begin(), state->matches.end(),
                                           [](const IPhoneEndpoint& ep) { return ep.isIpv4; });
            if (hasV4) break;
            if (!state->matches.empty() && !sawFirst) {
                sawFirst = true;
                waitUntil = std::min(hardDeadline,
                                     std::chrono::steady_clock::now() + std::chrono::milliseconds(750));
            }
            state->changed.wait_for(lock, std::chrono::milliseconds(100));
        }

        auto result = state->matches;
        lock.unlock();
        browsers.clear();
        {
            std::lock_guard rlock(state->mutex);
            state->resolvers.clear();
        }
        std::stable_sort(result.begin(), result.end(),
                         [](const IPhoneEndpoint& a, const IPhoneEndpoint& b) {
                             return a.isIpv4 && !b.isIpv4;
                         });
        return result;
    } catch (...) {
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

std::unique_ptr<sync::apple::IByteStream> connectWinsockStream(
    const IPhoneEndpoint& endpoint, int timeoutMs, const std::atomic_bool* cancel) noexcept {
    try {
        if (!ensureWinsock() || endpoint.addrLen <= 0 || (cancel && cancel->load())) return nullptr;
        const SOCKET s = ::socket(endpoint.addr.ss_family, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) return nullptr;
        u_long nonBlocking = 1;
        if (ioctlsocket(s, FIONBIO, &nonBlocking) != 0) {
            ::closesocket(s);
            return nullptr;
        }
        BOOL noDelay = TRUE;
        ::setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));

        if (::connect(s, reinterpret_cast<const sockaddr*>(&endpoint.addr), endpoint.addrLen) == SOCKET_ERROR) {
            if (WSAGetLastError() != WSAEWOULDBLOCK) {
                ::closesocket(s);
                return nullptr;
            }
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
            for (;;) {
                if (cancel && cancel->load()) {
                    ::closesocket(s);
                    return nullptr;
                }
                auto leftUs = std::chrono::duration_cast<std::chrono::microseconds>(
                    deadline - std::chrono::steady_clock::now()).count();
                if (leftUs <= 0) {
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
                    ::closesocket(s);
                    return nullptr;
                }
                if (n > 0 && FD_ISSET(s, &writable)) break;
            }
            int soError = 0;
            int optLen = sizeof(soError);
            if (::getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soError), &optLen) != 0 ||
                soError != 0) {
                ::closesocket(s);
                return nullptr;
            }
        }
        return std::make_unique<WinsockByteStream>(s, cancel);
    } catch (...) {
        return nullptr;
    }
}

IPhoneWifiVerifyResult verifyIPhoneOverWifi(std::string_view explicitEndpoint) noexcept {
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
            candidates = findPairedIPhoneEndpoints(5000);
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

IPhoneDdiInstallResult installIPhoneDdiOverWifi(
    std::string_view explicitEndpoint,
    bool allowDownload,
    const sync::apple::DdiProgressCallback& progress,
    const std::atomic_bool* cancel) noexcept {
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

        std::vector<IPhoneEndpoint> candidates;
        if (!explicitEndpoint.empty()) {
            auto parsed = parseIPhoneEndpoint(explicitEndpoint, 49152);
            if (!parsed) return Result::noEndpoint;
            candidates.push_back(std::move(*parsed));
        } else {
            candidates = findPairedIPhoneEndpoints(5000, cancel);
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
        // 1. Check idevice_ffi.dll next to executable (without calling USB functions).
        std::wstring executable(32768, L'\0');
        const auto length = GetModuleFileNameW(
            nullptr, executable.data(), static_cast<DWORD>(executable.size()));
        if (length > 0 && length < executable.size()) {
            executable.resize(length);
            const auto dll = std::filesystem::path(executable).parent_path() / L"idevice_ffi.dll";
            if (GetFileAttributesW(dll.c_str()) != INVALID_FILE_ATTRIBUTES) {
                HMODULE mod = LoadLibraryExW(
                    dll.c_str(), nullptr,
                    LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
                if (mod) {
                    out.ideviceFfiLoadable = GetProcAddress(mod, "tunnel_create_usb") != nullptr;
                    FreeLibrary(mod);
                }
            }
        }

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
