#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dk::sync::apple::crypto {
using Bytes = std::vector<std::uint8_t>;

void secureZero(std::span<std::uint8_t> data) noexcept;
bool constantTimeEqual(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b) noexcept;

bool randomBytes(std::span<std::uint8_t> out) noexcept;

std::optional<std::array<std::uint8_t, 20>> sha1(std::span<const std::uint8_t> data) noexcept;
std::optional<std::array<std::uint8_t, 32>> sha256(std::span<const std::uint8_t> data) noexcept;
std::optional<std::array<std::uint8_t, 48>> sha384(std::span<const std::uint8_t> data) noexcept;
std::optional<std::array<std::uint8_t, 64>> sha512(std::span<const std::uint8_t> data) noexcept;

std::optional<std::array<std::uint8_t, 20>> hmacSha1(
    std::span<const std::uint8_t> key, std::span<const std::uint8_t> data) noexcept;
std::optional<std::array<std::uint8_t, 32>> hmacSha256(
    std::span<const std::uint8_t> key, std::span<const std::uint8_t> data) noexcept;
std::optional<std::array<std::uint8_t, 48>> hmacSha384(
    std::span<const std::uint8_t> key, std::span<const std::uint8_t> data) noexcept;
std::optional<std::array<std::uint8_t, 64>> hmacSha512(
    std::span<const std::uint8_t> key, std::span<const std::uint8_t> data) noexcept;

std::optional<Bytes> hkdfSha512(
    std::span<const std::uint8_t> salt,
    std::span<const std::uint8_t> ikm,
    std::span<const std::uint8_t> info,
    std::size_t outLen) noexcept;

std::optional<Bytes> hkdfExpandSha256(
    std::span<const std::uint8_t, 32> prk,
    std::span<const std::uint8_t> info,
    std::size_t outLen) noexcept;

// AES-128-GCM (ciphertext || 16-byte tag).
std::optional<Bytes> aes128GcmEncrypt(
    std::span<const std::uint8_t, 16> key,
    std::span<const std::uint8_t, 12> nonce,
    std::span<const std::uint8_t> aad,
    std::span<const std::uint8_t> plaintext) noexcept;
std::optional<Bytes> aes128GcmDecrypt(
    std::span<const std::uint8_t, 16> key,
    std::span<const std::uint8_t, 12> nonce,
    std::span<const std::uint8_t> aad,
    std::span<const std::uint8_t> ciphertextWithTag) noexcept;

// Raw AES-CBC without PKCS#7 padding (input length must be a non-zero multiple of 16; key 16 or 32 bytes).
std::optional<Bytes> aesCbcEncrypt(
    std::span<const std::uint8_t> key,
    std::span<const std::uint8_t, 16> iv,
    std::span<const std::uint8_t> plaintext) noexcept;

std::optional<Bytes> aesCbcDecrypt(
    std::span<const std::uint8_t> key,
    std::span<const std::uint8_t, 16> iv,
    std::span<const std::uint8_t> ciphertext) noexcept;

// RFC 8439 ChaCha20-Poly1305 AEAD (ciphertext || 16-byte tag).
std::optional<Bytes> chacha20Poly1305Encrypt(
    std::span<const std::uint8_t, 32> key,
    std::span<const std::uint8_t, 12> nonce,
    std::span<const std::uint8_t> aad,
    std::span<const std::uint8_t> plaintext) noexcept;

std::optional<Bytes> chacha20Poly1305Decrypt(
    std::span<const std::uint8_t, 32> key,
    std::span<const std::uint8_t, 12> nonce,
    std::span<const std::uint8_t> aad,
    std::span<const std::uint8_t> ciphertextWithTag) noexcept;

// RFC 7748 X25519.
bool x25519GenerateKeypair(
    std::span<std::uint8_t, 32> privateKeyOut,
    std::span<std::uint8_t, 32> publicKeyOut) noexcept;
void x25519PublicFromPrivate(
    std::span<const std::uint8_t, 32> privateKey,
    std::span<std::uint8_t, 32> publicKeyOut) noexcept;
bool x25519SharedSecret(
    std::span<const std::uint8_t, 32> privateKey,
    std::span<const std::uint8_t, 32> peerPublicKey,
    std::span<std::uint8_t, 32> sharedSecretOut) noexcept;

// RFC 8032 Ed25519 (seed is 32-byte private key).
bool ed25519GenerateKeypair(
    std::span<std::uint8_t, 32> seedOut,
    std::span<std::uint8_t, 32> publicKeyOut) noexcept;
bool ed25519PublicFromSeed(
    std::span<const std::uint8_t, 32> seed,
    std::span<std::uint8_t, 32> publicKeyOut) noexcept;
bool ed25519Sign(
    std::span<const std::uint8_t, 32> seed,
    std::span<const std::uint8_t> message,
    std::span<std::uint8_t, 64> signatureOut) noexcept;
bool ed25519Verify(
    std::span<const std::uint8_t, 32> publicKey,
    std::span<const std::uint8_t> message,
    std::span<const std::uint8_t, 64> signature) noexcept;

// SPAKE2 over edwards25519 exactly as BoringSSL's SPAKE2_CTX does it, which
// Android uses for wireless-debugging pairing. One instance per attempt.
class Spake2Ed25519 {
public:
    enum class Role { alice, bob };
    bool init(Role role, std::span<const std::uint8_t> myName,
              std::span<const std::uint8_t> theirName,
              std::span<const std::uint8_t> password,
              std::span<const std::uint8_t> fixedPrivate64 = {}) noexcept;
    const std::array<std::uint8_t, 32>& message() const noexcept { return message_; }
    // The 64-byte key. A wrong password gives another key, not an error.
    std::optional<std::array<std::uint8_t, 64>> process(
        std::span<const std::uint8_t> theirMessage) noexcept;
    ~Spake2Ed25519();

private:
    Role role_ = Role::alice;
    Bytes myName_;
    Bytes theirName_;
    std::array<std::uint8_t, 32> private_{};
    std::array<std::uint8_t, 32> passwordScalar_{};
    std::array<std::uint8_t, 64> passwordHash_{};
    std::array<std::uint8_t, 32> message_{};
    bool ready_ = false;
};

// RFC 5054 3072-bit SRP-6a with SHA-512 matching Apple Pair-Setup wire padding.
class Srp3072Client {
public:
    bool init(std::string_view username, std::string_view password,
              std::span<const std::uint8_t> fixedPrivateBe = {}) noexcept;
    const Bytes& publicKey() const noexcept { return clientPublic_; }
    bool processServerReply(
        std::span<const std::uint8_t> salt,
        std::span<const std::uint8_t> serverPublicBe) noexcept;
    const Bytes& clientProof() const noexcept { return clientProof_; }
    const Bytes& sessionKey() const noexcept { return sessionKey_; }
    bool verifyServerProof(std::span<const std::uint8_t> serverProof) const noexcept;
    ~Srp3072Client();

private:
    std::string username_;
    std::string password_;
    Bytes privateKey_;
    Bytes clientPublic_;
    Bytes clientProof_;
    Bytes expectedServerProof_;
    Bytes sessionKey_;
};

// Server counterpart for offline unit tests and protocol verification.
class Srp3072Server {
public:
    bool init(std::string_view username, std::string_view password,
              std::span<const std::uint8_t> salt,
              std::span<const std::uint8_t> fixedPrivateBe = {}) noexcept;
    const Bytes& publicKey() const noexcept { return serverPublic_; }
    bool processClientProof(
        std::span<const std::uint8_t> clientPublicBe,
        std::span<const std::uint8_t> clientProof) noexcept;
    const Bytes& serverProof() const noexcept { return serverProof_; }
    const Bytes& sessionKey() const noexcept { return sessionKey_; }
    ~Srp3072Server();

private:
    std::string username_;
    Bytes salt_;
    Bytes verifier_;
    Bytes privateKey_;
    Bytes serverPublic_;
    Bytes serverProof_;
    Bytes sessionKey_;
};

std::string base64Encode(std::span<const std::uint8_t> data);
std::optional<Bytes> base64Decode(std::string_view encoded);
}
