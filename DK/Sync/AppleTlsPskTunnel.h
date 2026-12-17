#pragma once
#include "AppleRemoteXpc.h"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace dk::sync::apple {

struct CdTunnelInfo {
    std::string clientAddress;
    std::string netmask;
    std::string serverAddress;
    std::uint16_t mtu = 16000;
    std::uint16_t serverRsdPort = 0;
};

class AppleTlsPskTunnel {
public:
    explicit AppleTlsPskTunnel(IByteStream& stream) noexcept : stream_(stream) {}
    ~AppleTlsPskTunnel();

    AppleTlsPskTunnel(const AppleTlsPskTunnel&) = delete;
    AppleTlsPskTunnel& operator=(const AppleTlsPskTunnel&) = delete;

    // Performs TLS 1.2 PSK handshake followed by CDTunnel handshake.
    bool connect(std::span<const std::uint8_t> psk, int timeoutMs = 10000);

    const CdTunnelInfo& info() const noexcept { return info_; }

    bool sendIpv6Packet(std::span<const std::uint8_t> packet, int timeoutMs = 10000);
    // Returns false on EOF, error, or timeout (sets timedOut=true on timeout only when no partial packet was read).
    bool recvIpv6Packet(Bytes& outPacket, int timeoutMs, bool& timedOut);

    void close() noexcept;

    // Diagnostics: short static reason for the last receive failure (no data content).
    const char* lastRecvFailure() const noexcept { return lastRecvFailure_; }

private:
    enum class CipherSuite {
        Aes128CbcSha,    // 0x008C
        Aes256CbcSha384, // 0x00AF
    };

    struct KeyBlock {
        Bytes clientMacKey;
        Bytes serverMacKey;
        Bytes clientWriteKey;
        Bytes serverWriteKey;
        CipherSuite suite = CipherSuite::Aes256CbcSha384;
    };

    bool performTlsHandshake(std::span<const std::uint8_t> psk, int timeoutMs);
    bool performCdTunnelHandshake(int timeoutMs);
    bool readTlsRecord(std::uint8_t& ct, Bytes& payload, int timeoutMs, bool& timedOut);
    bool writeEncryptedRecord(std::uint8_t ct, std::span<const std::uint8_t> plaintext, int timeoutMs);
    bool writeAppData(std::span<const std::uint8_t> data, int timeoutMs);
    bool readExactDecrypted(std::span<std::uint8_t> out, int timeoutMs, bool& timedOut);
    // Resumable: keeps a partially received record in rawRecordBuf_ across timeouts.
    bool pumpOneRecord(int timeoutMs, bool& timedOut);

    static std::optional<Bytes> decryptRecord(
        const KeyBlock& keys, bool isServer, std::uint64_t seq, std::uint8_t ct,
        std::span<const std::uint8_t> encrypted);
    static std::optional<Bytes> encryptRecord(
        const KeyBlock& keys, std::uint64_t seq, std::uint8_t ct,
        std::span<const std::uint8_t> plaintext);

    IByteStream& stream_;
    KeyBlock keys_;
    std::uint64_t writeSeq_ = 0;
    std::uint64_t readSeq_ = 0;
    Bytes decryptedBuf_;
    Bytes rawRecordBuf_;
    const char* lastRecvFailure_ = "";
    CdTunnelInfo info_;
    bool connected_ = false;
};

} // namespace dk::sync::apple
