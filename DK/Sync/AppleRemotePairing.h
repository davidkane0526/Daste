#pragma once
#include "AppleCrypto.h"
#include "AppleJson.h"
#include "AppleRemoteXpc.h"
#include "AppleTlvOpack.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace dk::sync::apple {

struct IPhonePairingRecord {
    int version = 2;
    std::string hostIdentifier;
    std::array<std::uint8_t, 32> hostPrivateKey{};
    std::array<std::uint8_t, 32> hostPublicKey{};
    std::string deviceIdentifier;
    std::array<std::uint8_t, 32> devicePublicKey{};
    std::array<std::uint8_t, 16> altIrk{};
    std::string deviceUdid;
    std::string deviceName;
    std::string deviceModel;
    std::string lastEndpoint;

    ~IPhonePairingRecord();
};

enum class PairingLoadStatus {
    ok,
    notFound,
    legacyMissingDeviceKey,
    invalid
};

std::filesystem::path defaultPairingRecordPath();
PairingLoadStatus loadPairingRecord(
    const std::filesystem::path& path, IPhonePairingRecord& outRecord) noexcept;
bool loadLegacyDiscoveryKeyFromPlist(
    const std::filesystem::path& path, std::array<std::uint8_t, 16>& outAltIrk) noexcept;
bool savePairingRecord(
    const std::filesystem::path& path, const IPhonePairingRecord& record) noexcept;

class IRpPairingTransport {
public:
    virtual ~IRpPairingTransport() = default;
    virtual bool sendHandshake(int timeoutMs, bool attemptPairVerify = true) = 0;
    virtual std::optional<JsonValue> recvHandshake(int timeoutMs) = 0;
    virtual bool sendPairingData(
        std::string_view kind,
        std::string_view sendingHost,
        bool startNewSession,
        std::span<const std::uint8_t> tlvBytes,
        int timeoutMs) = 0;
    // Returns payload bytes; sets rejected=true on pairingRejectedWithError,
    // awaitingConsent=true on awaitingUserConsent (in which case caller may call again).
    virtual std::optional<Bytes> recvPairingData(
        int timeoutMs, bool& rejected, bool& awaitingConsent) = 0;
    virtual bool sendPairVerifyFailed(int timeoutMs) = 0;
    virtual bool sendEncrypted(std::span<const std::uint8_t> ciphertext, int timeoutMs) = 0;
    virtual std::optional<Bytes> recvEncrypted(int timeoutMs) = 0;
};

class JsonRpPairingTransport final : public IRpPairingTransport {
public:
    explicit JsonRpPairingTransport(IByteStream& stream) noexcept : stream_(stream) {}
    bool sendHandshake(int timeoutMs, bool attemptPairVerify = true) override;
    std::optional<JsonValue> recvHandshake(int timeoutMs) override;
    bool sendPairingData(
        std::string_view kind,
        std::string_view sendingHost,
        bool startNewSession,
        std::span<const std::uint8_t> tlvBytes,
        int timeoutMs) override;
    std::optional<Bytes> recvPairingData(
        int timeoutMs, bool& rejected, bool& awaitingConsent) override;
    bool sendPairVerifyFailed(int timeoutMs) override;
    bool sendEncrypted(std::span<const std::uint8_t> ciphertext, int timeoutMs) override;
    std::optional<Bytes> recvEncrypted(int timeoutMs) override;

private:
    bool sendEnvelope(const JsonValue& messageObj, int timeoutMs);
    std::optional<JsonValue> recvEnvelope(int timeoutMs);

    IByteStream& stream_;
    std::uint64_t seq_ = 0;
};

class XpcRpPairingTransport final : public IRpPairingTransport {
public:
    explicit XpcRpPairingTransport(RemoteXpcSession& xpc) noexcept : xpc_(xpc) {}
    bool sendHandshake(int timeoutMs, bool attemptPairVerify = true) override;
    std::optional<JsonValue> recvHandshake(int timeoutMs) override;
    bool sendPairingData(
        std::string_view kind,
        std::string_view sendingHost,
        bool startNewSession,
        std::span<const std::uint8_t> tlvBytes,
        int timeoutMs) override;
    std::optional<Bytes> recvPairingData(
        int timeoutMs, bool& rejected, bool& awaitingConsent) override;
    bool sendPairVerifyFailed(int timeoutMs) override;
    bool sendEncrypted(std::span<const std::uint8_t> ciphertext, int timeoutMs) override;
    std::optional<Bytes> recvEncrypted(int timeoutMs) override;

private:
    bool sendEnvelope(XpcValue messageVal, int timeoutMs);
    std::optional<XpcValue> recvEnvelopeValue(int timeoutMs);

    RemoteXpcSession& xpc_;
    std::uint64_t seq_ = 0;
};

enum class PairSetupStatus {
    ok,
    transportError,
    rejected,
    cryptoError,
    invalidPeerIdentity
};

enum class PairVerifyStatus {
    ok,
    transportError,
    deviceRejected,
    deviceIdentityMismatch,
    cryptoError
};

class AppleRemotePairingClient {
public:
    ~AppleRemotePairingClient();

    PairSetupStatus pairSetup(
        IRpPairingTransport& transport,
        std::string_view sendingHost,
        IPhonePairingRecord& outRecord,
        int timeoutMs = 60000);

    // Strictly validates device identity in M2 before sending M3.
    // Never falls back to pairSetup.
    PairVerifyStatus pairVerify(
        IRpPairingTransport& transport,
        const IPhonePairingRecord& record,
        int timeoutMs = 8000);

    std::optional<std::uint16_t> createTcpListener(
        IRpPairingTransport& transport,
        std::uint32_t owningPid,
        int timeoutMs = 8000);

    std::span<const std::uint8_t> encryptionKey() const noexcept { return encryptionKey_; }

private:
    Bytes encryptionKey_;
    std::array<std::uint8_t, 32> clientKey_{};
    std::array<std::uint8_t, 32> serverKey_{};
    std::uint64_t encryptedSeq_ = 0;
    bool hasMainCiphers_ = false;

    bool deriveMainCiphers() noexcept;
};

} // namespace dk::sync::apple
