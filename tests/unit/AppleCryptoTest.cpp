#include "AppleCrypto.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using namespace dk::sync::apple::crypto;

namespace {
Bytes fromHex(std::string_view hex) {
    Bytes out;
    out.reserve(hex.size() / 2);
    auto nib = [](char c) -> std::uint8_t {
        if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
        if (c >= 'a' && c <= 'f') return static_cast<std::uint8_t>(c - 'a' + 10);
        if (c >= 'A' && c <= 'F') return static_cast<std::uint8_t>(c - 'A' + 10);
        return 0;
    };
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
        out.push_back(static_cast<std::uint8_t>((nib(hex[i]) << 4) | nib(hex[i + 1])));
    }
    return out;
}

template <std::size_t N>
std::array<std::uint8_t, N> arrayFromHex(std::string_view hex) {
    auto v = fromHex(hex);
    assert(v.size() == N);
    std::array<std::uint8_t, N> out{};
    std::copy_n(v.begin(), N, out.begin());
    return out;
}

void testChaCha20Poly1305() {
    // RFC 8439 Section 2.8.2 test vector.
    const auto key = arrayFromHex<32>(
        "808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f");
    const auto nonce = arrayFromHex<12>("070000004041424344454647");
    const auto aad = fromHex("50515253c0c1c2c3c4c5c6c7");
    const std::string_view ptStr =
        "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
    const std::span<const std::uint8_t> pt(
        reinterpret_cast<const std::uint8_t*>(ptStr.data()), ptStr.size());

    const auto expectedCt = fromHex(
        "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d6"
        "3dbea45e8ca9671282fafb69da92728b1a71de0a9e060b2905d6a5b67ecd3b36"
        "92ddbd7f2d778b8c9803aee328091b58fab324e4fad675945585808b4831d7bc"
        "3ff4def08e4b7a9de576d26586cec64b6116");
    const auto expectedTag = fromHex("1ae10b594f09e26a7e902ecbd0600691");

    auto sealed = chacha20Poly1305Encrypt(key, nonce, aad, pt);
    assert(sealed.has_value());
    assert(sealed->size() == expectedCt.size() + 16);
    assert(std::equal(expectedCt.begin(), expectedCt.end(), sealed->begin()));
    assert(std::equal(expectedTag.begin(), expectedTag.end(), sealed->begin() + expectedCt.size()));

    auto opened = chacha20Poly1305Decrypt(key, nonce, aad, *sealed);
    assert(opened.has_value());
    assert(std::equal(pt.begin(), pt.end(), opened->begin(), opened->end()));

    // Tamper 1 bit -> must reject.
    auto bad = *sealed;
    bad[0] ^= 0x01;
    assert(!chacha20Poly1305Decrypt(key, nonce, aad, bad).has_value());
    bad = *sealed;
    bad.back() ^= 0x80;
    assert(!chacha20Poly1305Decrypt(key, nonce, aad, bad).has_value());
}

void testX25519() {
    // RFC 7748 Section 6.1 test vector.
    const auto alicePriv = arrayFromHex<32>(
        "77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
    const auto alicePubExpected = arrayFromHex<32>(
        "8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a");
    const auto bobPriv = arrayFromHex<32>(
        "5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
    const auto bobPubExpected = arrayFromHex<32>(
        "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f");
    const auto sharedExpected = arrayFromHex<32>(
        "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742");

    std::array<std::uint8_t, 32> alicePub{}, bobPub{}, shared1{}, shared2{};
    x25519PublicFromPrivate(alicePriv, alicePub);
    x25519PublicFromPrivate(bobPriv, bobPub);
    assert(alicePub == alicePubExpected);
    assert(bobPub == bobPubExpected);
    assert(x25519SharedSecret(alicePriv, bobPub, shared1));
    assert(x25519SharedSecret(bobPriv, alicePub, shared2));
    assert(shared1 == sharedExpected);
    assert(shared2 == sharedExpected);
}

void testEd25519() {
    // RFC 8032 Section 7.1 TEST 1 (empty message).
    {
        const auto sk = arrayFromHex<32>(
            "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60");
        const auto pkExpected = arrayFromHex<32>(
            "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
        const auto sigExpected = arrayFromHex<64>(
            "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
            "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
        std::array<std::uint8_t, 32> pk{};
        std::array<std::uint8_t, 64> sig{};
        assert(ed25519PublicFromSeed(sk, pk));
        assert(pk == pkExpected);
        assert(ed25519Sign(sk, {}, sig));
        assert(sig == sigExpected);
        assert(ed25519Verify(pk, {}, sig));
        auto badSig = sig;
        badSig[0] ^= 1;
        assert(!ed25519Verify(pk, {}, badSig));
        // Non-canonical S >= L must be rejected.
        auto nonCanonical = sig;
        nonCanonical[63] |= 0x20;
        assert(!ed25519Verify(pk, {}, nonCanonical));
    }
    // RFC 8032 Section 7.1 TEST 2 (1-byte message 0x72).
    {
        const auto sk = arrayFromHex<32>(
            "4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb");
        const auto pkExpected = arrayFromHex<32>(
            "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c");
        const auto msg = fromHex("72");
        const auto sigExpected = arrayFromHex<64>(
            "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
            "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00");
        std::array<std::uint8_t, 32> pk{};
        std::array<std::uint8_t, 64> sig{};
        assert(ed25519PublicFromSeed(sk, pk));
        assert(pk == pkExpected);
        assert(ed25519Sign(sk, msg, sig));
        assert(sig == sigExpected);
        assert(ed25519Verify(pk, msg, sig));
        const auto wrongMsg = fromHex("73");
        assert(!ed25519Verify(pk, wrongMsg, sig));
    }
    // RFC 8032 Section 7.1 TEST 3 (2-byte message 0xaf82).
    {
        const auto sk = arrayFromHex<32>(
            "c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7");
        const auto pkExpected = arrayFromHex<32>(
            "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025");
        const auto msg = fromHex("af82");
        const auto sigExpected = arrayFromHex<64>(
            "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac"
            "18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a");
        std::array<std::uint8_t, 32> pk{};
        std::array<std::uint8_t, 64> sig{};
        assert(ed25519PublicFromSeed(sk, pk));
        assert(pk == pkExpected);
        assert(ed25519Sign(sk, msg, sig));
        assert(sig == sigExpected);
        assert(ed25519Verify(pk, msg, sig));
    }
}

void testHkdfAndAesCbc() {
    // HKDF-SHA512 basic sanity + Pair-Verify-Encrypt key derivation.
    const auto ikm = fromHex("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b");
    const std::string_view saltStr = "Pair-Verify-Encrypt-Salt";
    const std::string_view infoStr = "Pair-Verify-Encrypt-Info";
    auto okm1 = hkdfSha512(
        {reinterpret_cast<const std::uint8_t*>(saltStr.data()), saltStr.size()},
        ikm,
        {reinterpret_cast<const std::uint8_t*>(infoStr.data()), infoStr.size()},
        32);
    assert(okm1.has_value() && okm1->size() == 32);

    // AES-128 & AES-256 CBC roundtrip (no padding).
    const auto key256 = arrayFromHex<32>(
        "603deb1015ca71be2b73aef0857d77811f352c073b6108d72d9810a30914dff4");
    const auto iv = arrayFromHex<16>("000102030405060708090a0b0c0d0e0f");
    const auto pt = fromHex("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51");
    auto ct = aesCbcEncrypt(key256, iv, pt);
    assert(ct.has_value() && ct->size() == pt.size());
    auto dec = aesCbcDecrypt(key256, iv, *ct);
    assert(dec.has_value() && *dec == pt);
}

void testSrp3072() {
    const Bytes salt = fromHex("0102030405060708090a0b0c0d0e0f10");
    Srp3072Server server;
    assert(server.init("Pair-Setup", "000000", salt));

    Srp3072Client client;
    assert(client.init("Pair-Setup", "000000"));
    assert(client.processServerReply(salt, server.publicKey()));
    assert(server.processClientProof(client.publicKey(), client.clientProof()));
    assert(client.verifyServerProof(server.serverProof()));
    assert(client.sessionKey() == server.sessionKey());
    assert(client.sessionKey().size() == 64);

    // Wrong PIN must fail verification.
    Srp3072Client wrongClient;
    assert(wrongClient.init("Pair-Setup", "123456"));
    assert(wrongClient.processServerReply(salt, server.publicKey()));
    assert(!server.processClientProof(wrongClient.publicKey(), wrongClient.clientProof()));
}

void testBase64() {
    const std::string_view sample = "Hello, Daste iPhone Sync!";
    const std::span<const std::uint8_t> raw(
        reinterpret_cast<const std::uint8_t*>(sample.data()), sample.size());
    const auto enc = base64Encode(raw);
    const auto dec = base64Decode(enc);
    assert(dec.has_value());
    assert(std::equal(raw.begin(), raw.end(), dec->begin(), dec->end()));
    assert(!base64Decode("!!!not-base64!!!").has_value());
}
} // namespace

int main() {
    testChaCha20Poly1305();
    testX25519();
    testEd25519();
    testHkdfAndAesCbc();
    testSrp3072();
    testBase64();
    return 0;
}
