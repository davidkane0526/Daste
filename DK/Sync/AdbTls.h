#pragma once
#include "AdbKey.h"
#include "AppleRemoteXpc.h"
#include <atomic>
#include <memory>
#include <mutex>

namespace dk::sync::adb {
// A TLS 1.3 client (RFC 8446) with exactly what Android's wireless debugging
// speaks: X25519, AES-128-GCM with SHA-256, RSA-PSS and a client certificate.
//
// Windows' own TLS is not used because Windows 10 has no TLS 1.3 and pairing
// needs a key exported under a label that ends in a NUL byte.
//
// The phone's certificate is new on every start, so it cannot identify the
// phone. The handshake signature is checked, but who the phone is must come
// from the pairing password (AdbPairing) or the stored secret (AndroidPhone).
class AdbTls final : public apple::IByteStream {
public:
    static std::unique_ptr<AdbTls> connect(std::unique_ptr<apple::IByteStream> transport,
                                           const AdbKey& key, int timeoutMs);
    ~AdbTls() override;

    // writeAll may be called from several threads, readSome from one.
    bool writeAll(std::span<const std::uint8_t> data, int timeoutMs) override;
    std::optional<std::size_t> readSome(std::span<std::uint8_t> out, int timeoutMs) override;
    void close() noexcept override;

    // RFC 8446 section 7.5 without a context.
    std::optional<Bytes> exportKey(std::string_view label, std::size_t size) const;

private:
    struct Direction {
        std::array<std::uint8_t, 32> secret{};
        std::array<std::uint8_t, 16> key{};
        std::array<std::uint8_t, 12> iv{};
        std::uint64_t sequence = 0;
        bool set(std::span<const std::uint8_t, 32> value);
        bool next();  // KeyUpdate
        std::array<std::uint8_t, 12> nonce() const;
        ~Direction();
    };
    struct Record {
        std::uint8_t type = 0;
        Bytes body;
    };

    explicit AdbTls(std::unique_ptr<apple::IByteStream> transport) : transport_(std::move(transport)) {}
    bool handshake(const AdbKey& key, int timeoutMs);
    bool sendPlain(std::uint8_t type, std::span<const std::uint8_t> body, int timeoutMs);
    bool sendSealed(std::uint8_t type, std::span<const std::uint8_t> body, int timeoutMs);
    std::optional<Record> readRecord(int timeoutMs);
    bool afterHandshake(std::span<const std::uint8_t> messages, int timeoutMs);

    std::unique_ptr<apple::IByteStream> transport_;
    std::mutex writeMutex_;
    Direction write_, read_;
    bool sealedReads_ = false;
    std::array<std::uint8_t, 32> exporter_{};
    Bytes incoming_;   // raw bytes not yet a whole record
    Bytes plain_;      // opened bytes the caller has not taken yet
    std::size_t plainAt_ = 0;
    std::atomic_bool failed_{false};
    bool ended_ = false;
};
} // namespace dk::sync::adb
