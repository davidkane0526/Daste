// Daste - Pure C++20 Apple USB usbmuxd + lockdownd (Schannel TLS) + CoreDeviceProxy (CDTunnel).
// Licensed under GNU GPL v3.0.
#pragma once
#include "AppleRemoteXpc.h"
#include "AppleTlsPskTunnel.h"
#include "AppleUserspaceTcp.h"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dk::sync::apple {

struct UsbDeviceInfo {
    std::uint32_t deviceId = 0;
    std::string udid;
};

struct UsbPairRecord {
    std::string hostId;
    std::string systemBuid;
    std::string hostCertificatePem;
    std::string hostPrivateKeyPem;
    std::string deviceCertificatePem;
    std::string rootCertificatePem;

    ~UsbPairRecord();
};

// Parses an XML pair-record plist returned by usbmuxd ReadPairRecord.
std::optional<UsbPairRecord> parseUsbPairRecordPlist(std::string_view xml);

// Encodes/decodes usbmuxd v1 binary frames (16-byte LE header + XML plist).
std::vector<std::uint8_t> encodeUsbmuxdFrame(std::uint32_t message, std::uint32_t tag, std::string_view xmlBody);
// Converts host-order TCP port into the integer format required by usbmuxd Connect XML plist.
std::uint16_t encodeUsbmuxdConnectPort(std::uint16_t hostOrderPort) noexcept;

// Encodes lockdownd frame (4-byte BE length + XML plist).
std::vector<std::uint8_t> encodeLockdowndFrame(std::string_view xmlBody);

// Decodes PEM certificate / key block body to DER bytes.
std::optional<Bytes> decodePemBlock(std::string_view pem, std::string_view labelHint = {});

enum class UsbCoreDeviceStatus {
    ok,
    serviceUnavailable,
    noUsbDevice,
    multipleUsbDevices,
    missingTrust,
    lockdownFailed,
    tunnelFailed
};

// Windows native CNG + Schannel TLS 1.2 client stream with mandatory peer certificate pinning.
// Supports PKCS#8 ("BEGIN PRIVATE KEY") and PKCS#1 ("BEGIN RSA PRIVATE KEY") host keys.
class SchannelTlsStream final : public IByteStream {
public:
    static std::unique_ptr<SchannelTlsStream> connect(
        std::unique_ptr<IByteStream> underlying,
        std::string_view hostCertPem,
        std::string_view hostPrivateKeyPem,
        std::string_view expectedDeviceCertPem,
        std::string_view expectedRootCertPem,
        int timeoutMs = 8000);

    ~SchannelTlsStream() override;
    SchannelTlsStream(const SchannelTlsStream&) = delete;
    SchannelTlsStream& operator=(const SchannelTlsStream&) = delete;

    bool writeAll(std::span<const std::uint8_t> data, int timeoutMs = 10000) override;
    std::optional<std::size_t> readSome(std::span<std::uint8_t> out, int timeoutMs) override;
    void close() noexcept override;

private:
    struct State;
    explicit SchannelTlsStream(std::unique_ptr<State> state) noexcept;
    std::unique_ptr<State> state_;
};

// Pure C++20 usbmuxd v1 XML-plist client (defaults to 127.0.0.1:27015).
class UsbmuxdClient {
public:
    using StreamFactory = std::function<std::unique_ptr<IByteStream>(std::uint16_t port, int timeoutMs)>;

    explicit UsbmuxdClient(std::uint16_t port = 27015, StreamFactory customDialer = {}) noexcept;

    std::optional<std::vector<UsbDeviceInfo>> listUsbDevices(
        UsbCoreDeviceStatus& outStatus, int timeoutMs = 5000) const;

    std::optional<UsbPairRecord> readPairRecord(
        std::string_view udid, UsbCoreDeviceStatus& outStatus, int timeoutMs = 5000) const;

    std::unique_ptr<IByteStream> connectDevicePort(
        std::uint32_t deviceId, std::uint16_t hostOrderPort,
        UsbCoreDeviceStatus& outStatus, int timeoutMs = 6000) const;

private:
    std::uint16_t port_ = 27015;
    StreamFactory dialer_;
    std::unique_ptr<IByteStream> dialMux(int timeoutMs) const;
};

// Pure C++20 lockdownd client over an established usbmuxd stream.
class LockdowndClient {
public:
    explicit LockdowndClient(std::unique_ptr<IByteStream> stream) noexcept;

    bool startSession(const UsbPairRecord& record, int timeoutMs = 6000);
    bool tryEnableWifiConnections(int timeoutMs = 3000);
    bool startService(
        std::string_view serviceName,
        std::uint16_t& outPort,
        bool& outEnableServiceSsl,
        int timeoutMs = 6000);

private:
    std::optional<Bytes> exchangePlistBytes(std::string_view xml, int timeoutMs);

    std::unique_ptr<IByteStream> stream_;
    bool sessionActive_ = false;
    bool sslActive_ = false;
    std::string sessionId_;
};

// CoreDeviceProxy IPv6 packet carrier over USB lockdownd + CDTunnel framing.
class UsbCoreDeviceProxy final : public IIpv6PacketCarrier {
public:
    UsbCoreDeviceProxy(std::unique_ptr<IByteStream> stream, CdTunnelInfo info) noexcept;
    ~UsbCoreDeviceProxy() override;

    const CdTunnelInfo& info() const noexcept { return info_; }

    bool sendPacket(std::span<const std::uint8_t> packet, int timeoutMs = 10000) override;
    bool recvPacket(Bytes& outPacket, int timeoutMs, bool& timedOut) override;
    void closeCarrier() noexcept override;

private:
    std::unique_ptr<IByteStream> stream_;
    CdTunnelInfo info_;
    Bytes rxBuf_;
};

struct UsbOpenOptions {
    std::uint16_t usbmuxdPort = 27015;
    std::uint16_t lockdowndPort = 62078;
    bool enableWifiConnections = false;
    int timeoutMs = 8000;
    UsbmuxdClient::StreamFactory customMuxDialer;
};

struct UsbOpenResult {
    UsbCoreDeviceStatus status = UsbCoreDeviceStatus::serviceUnavailable;
    std::string udid;
    std::unique_ptr<UsbCoreDeviceProxy> proxy;
};

UsbOpenResult openUsbCoreDeviceProxy(const UsbOpenOptions& opts = {});

} // namespace dk::sync::apple
