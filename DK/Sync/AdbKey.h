#pragma once
#include "AppleCrypto.h"
#include <memory>

namespace dk::sync::adb {
using Bytes = apple::crypto::Bytes;

// The RSA-2048 key a phone remembers after wireless-debugging pairing. It
// belongs to Daste alone; keys of an installed adb are never read or used.
class AdbKey {
public:
    static std::unique_ptr<AdbKey> generate();
    // `blob` is what exportPrivate() returned. The caller protects it at rest.
    static std::unique_ptr<AdbKey> import(std::span<const std::uint8_t> blob);
    ~AdbKey();
    AdbKey(const AdbKey&) = delete;
    AdbKey& operator=(const AdbKey&) = delete;

    std::optional<Bytes> exportPrivate() const;
    // Self-signed X.509 certificate for the TLS handshake (DER).
    const Bytes& certificate() const noexcept { return certificate_; }
    // Android's public key line: base64 of its RSAPublicKey struct, space, name.
    std::string androidPublicKey(std::string_view name) const;
    std::optional<Bytes> signPssSha256(std::span<const std::uint8_t> message) const;

private:
    struct Impl;
    explicit AdbKey(std::unique_ptr<Impl> impl);
    bool makeCertificate();
    std::unique_ptr<Impl> impl_;
    Bytes certificate_;
};

// The RSA public key of a DER certificate, for checking a handshake signature.
struct RsaPublicKey {
    Bytes modulus;   // big-endian, no leading zero
    Bytes exponent;
};
std::optional<RsaPublicKey> rsaKeyOfCertificate(std::span<const std::uint8_t> der);
bool verifyPssSha256(const RsaPublicKey& key, std::span<const std::uint8_t> message,
                     std::span<const std::uint8_t> signature);
} // namespace dk::sync::adb
