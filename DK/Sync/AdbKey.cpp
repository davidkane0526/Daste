#include <windows.h>
#include <bcrypt.h>
#include "AdbKey.h"
#include <algorithm>
#include <cstring>

namespace dk::sync::adb {
using apple::crypto::base64Encode;
using apple::crypto::secureZero;
using apple::crypto::sha256;

namespace {
constexpr std::size_t kModulus = 256;

struct Algorithm {
    BCRYPT_ALG_HANDLE h = nullptr;
    Algorithm() { if (BCryptOpenAlgorithmProvider(&h, BCRYPT_RSA_ALGORITHM, nullptr, 0) != 0) h = nullptr; }
    ~Algorithm() { if (h) BCryptCloseAlgorithmProvider(h, 0); }
    Algorithm(const Algorithm&) = delete;
    Algorithm& operator=(const Algorithm&) = delete;
};

struct Key {
    BCRYPT_KEY_HANDLE h = nullptr;
    Key() = default;
    ~Key() { if (h) BCryptDestroyKey(h); }
    Key(const Key&) = delete;
    Key& operator=(const Key&) = delete;
};

std::optional<Bytes> exportKey(BCRYPT_KEY_HANDLE key, LPCWSTR type) {
    ULONG size = 0;
    if (BCryptExportKey(key, nullptr, type, nullptr, 0, &size, 0) != 0 || !size || size > 4096) return {};
    Bytes out(size);
    if (BCryptExportKey(key, nullptr, type, out.data(), size, &size, 0) != 0) {
        secureZero(out);
        return {};
    }
    out.resize(size);
    return out;
}

// ---- the little DER this needs ----

Bytes der(std::uint8_t tag, std::initializer_list<std::span<const std::uint8_t>> parts) {
    std::size_t size = 0;
    for (const auto& part : parts) size += part.size();
    Bytes out{tag};
    if (size < 0x80) {
        out.push_back(static_cast<std::uint8_t>(size));
    } else if (size < 0x100) {
        out.insert(out.end(), {0x81, static_cast<std::uint8_t>(size)});
    } else {
        out.insert(out.end(), {0x82, static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>(size)});
    }
    for (const auto& part : parts) out.insert(out.end(), part.begin(), part.end());
    return out;
}

Bytes derInteger(std::span<const std::uint8_t> bigEndian) {
    static constexpr std::uint8_t zero[]{0};
    if (!bigEndian.empty() && (bigEndian[0] & 0x80)) return der(0x02, {zero, bigEndian});
    return der(0x02, {bigEndian});
}

Bytes derText(std::uint8_t tag, std::string_view text) {
    return der(tag, {std::span(reinterpret_cast<const std::uint8_t*>(text.data()), text.size())});
}

struct Reader {
    std::span<const std::uint8_t> rest;
    // Takes one element with this tag and returns its content.
    std::optional<std::span<const std::uint8_t>> take(std::uint8_t tag) {
        if (rest.size() < 2 || rest[0] != tag) return {};
        std::size_t size = rest[1], head = 2;
        if (size & 0x80) {
            const std::size_t count = size & 0x7f;
            if (count < 1 || count > 3 || rest.size() < 2 + count) return {};
            size = 0;
            for (std::size_t i = 0; i < count; ++i) size = size << 8 | rest[2 + i];
            head += count;
        }
        if (rest.size() - head < size) return {};
        const auto body = rest.subspan(head, size);
        rest = rest.subspan(head + size);
        return body;
    }
};

Bytes positiveInteger(std::span<const std::uint8_t> value) {
    while (!value.empty() && value[0] == 0) value = value.subspan(1);
    return Bytes(value.begin(), value.end());
}

constexpr std::uint8_t kSha256WithRsa[]{0x06, 0x09, 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x0b, 0x05, 0x00};
constexpr std::uint8_t kRsaEncryption[]{0x06, 0x09, 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x01, 0x05, 0x00};
constexpr std::uint8_t kCommonName[]{0x06, 0x03, 0x55, 0x04, 0x03};
} // namespace

struct AdbKey::Impl {
    Algorithm algorithm;
    Key key;
    Bytes modulus;   // big-endian
    Bytes exponent;

    bool readPublic() {
        const auto blob = exportKey(key.h, BCRYPT_RSAPUBLIC_BLOB);
        if (!blob || blob->size() < sizeof(BCRYPT_RSAKEY_BLOB)) return false;
        BCRYPT_RSAKEY_BLOB head{};
        std::memcpy(&head, blob->data(), sizeof head);
        if (head.BitLength != 2048 || head.cbModulus != kModulus || !head.cbPublicExp || head.cbPublicExp > 4 ||
            blob->size() < sizeof head + head.cbPublicExp + head.cbModulus) return false;
        const auto e = blob->begin() + sizeof head;
        const auto n = e + static_cast<std::ptrdiff_t>(head.cbPublicExp);
        exponent = positiveInteger({&*e, head.cbPublicExp});
        modulus.assign(n, n + static_cast<std::ptrdiff_t>(kModulus));
        return modulus[0] >= 0x80 && (modulus.back() & 1) && !exponent.empty();
    }
};

AdbKey::AdbKey(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
AdbKey::~AdbKey() = default;

std::unique_ptr<AdbKey> AdbKey::generate() {
    auto impl = std::make_unique<Impl>();
    if (!impl->algorithm.h || BCryptGenerateKeyPair(impl->algorithm.h, &impl->key.h, 2048, 0) != 0 ||
        BCryptFinalizeKeyPair(impl->key.h, 0) != 0 || !impl->readPublic()) return {};
    std::unique_ptr<AdbKey> out(new AdbKey(std::move(impl)));
    if (!out->makeCertificate()) return {};
    return out;
}

std::unique_ptr<AdbKey> AdbKey::import(std::span<const std::uint8_t> blob) {
    auto impl = std::make_unique<Impl>();
    if (!impl->algorithm.h || blob.empty() || blob.size() > 4096 ||
        BCryptImportKeyPair(impl->algorithm.h, nullptr, BCRYPT_RSAPRIVATE_BLOB, &impl->key.h,
                            const_cast<PUCHAR>(blob.data()), static_cast<ULONG>(blob.size()), 0) != 0 ||
        !impl->readPublic()) return {};
    std::unique_ptr<AdbKey> out(new AdbKey(std::move(impl)));
    if (!out->makeCertificate()) return {};
    return out;
}

std::optional<Bytes> AdbKey::exportPrivate() const { return exportKey(impl_->key.h, BCRYPT_RSAPRIVATE_BLOB); }

bool AdbKey::makeCertificate() {
    // The phone takes only the public key from this; names and dates are not checked.
    static constexpr std::uint8_t one[]{1}, version3[]{0xa0, 3, 2, 1, 2}, noUnusedBits[]{0};
    const auto algorithm = der(0x30, {kSha256WithRsa});
    const auto nameValue = derText(0x0c, "Daste");
    const auto name = der(0x30, {der(0x31, {der(0x30, {kCommonName, nameValue})})});
    const auto validity = der(0x30, {derText(0x17, "200101000000Z"), derText(0x18, "20991231235959Z")});
    const auto publicKey = der(0x30, {derInteger(impl_->modulus), derInteger(impl_->exponent)});
    const auto subjectKey = der(0x30, {der(0x30, {kRsaEncryption}), der(0x03, {noUnusedBits, publicKey})});
    const auto body = der(0x30, {version3, derInteger(one), algorithm, name, validity, name, subjectKey});
    const auto digest = sha256(body);
    if (!digest) return false;
    BCRYPT_PKCS1_PADDING_INFO padding{BCRYPT_SHA256_ALGORITHM};
    Bytes signature(kModulus);
    ULONG size = 0;
    if (BCryptSignHash(impl_->key.h, &padding, const_cast<PUCHAR>(digest->data()), static_cast<ULONG>(digest->size()),
                       signature.data(), static_cast<ULONG>(signature.size()), &size, BCRYPT_PAD_PKCS1) != 0 ||
        size != kModulus) return false;
    certificate_ = der(0x30, {body, algorithm, der(0x03, {noUnusedBits, signature})});
    return true;
}

std::string AdbKey::androidPublicKey(std::string_view name) const {
    constexpr std::size_t words = kModulus / 4;
    std::array<std::uint32_t, words> n{}, rr{};
    for (std::size_t i = 0; i < words; ++i) {
        const auto* p = impl_->modulus.data() + kModulus - 4 * (i + 1);
        n[i] = std::uint32_t{p[0]} << 24 | std::uint32_t{p[1]} << 16 | std::uint32_t{p[2]} << 8 | p[3];
    }
    // -1/n[0] mod 2^32 by Newton's method.
    std::uint32_t inverse = 1;
    for (int i = 0; i < 5; ++i) inverse *= 2 - n[0] * inverse;
    // rr = 2^4096 mod n, doubling from 1.
    rr[0] = 1;
    for (int i = 0; i < 4096; ++i) {
        const std::uint32_t top = rr[words - 1] >> 31;
        for (std::size_t j = words; j-- > 1;) rr[j] = rr[j] << 1 | rr[j - 1] >> 31;
        rr[0] <<= 1;
        bool atLeast = top != 0;
        if (!atLeast) {
            atLeast = true;
            for (std::size_t j = words; j-- > 0;) {
                if (rr[j] != n[j]) { atLeast = rr[j] > n[j]; break; }
            }
        }
        if (!atLeast) continue;
        std::uint64_t borrow = 0;
        for (std::size_t j = 0; j < words; ++j) {
            const std::uint64_t d = std::uint64_t{rr[j]} - n[j] - borrow;
            rr[j] = static_cast<std::uint32_t>(d);
            borrow = d >> 63;
        }
    }
    Bytes out;
    const auto word = [&](std::uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> 8 * i)); };
    word(static_cast<std::uint32_t>(words));
    word(0u - inverse);
    for (auto v : n) word(v);
    for (auto v : rr) word(v);
    std::uint32_t e = 0;
    for (auto b : impl_->exponent) e = e << 8 | b;
    word(e);
    return base64Encode(out) + " " + std::string(name);
}

std::optional<Bytes> AdbKey::signPssSha256(std::span<const std::uint8_t> message) const {
    const auto digest = sha256(message);
    if (!digest) return {};
    BCRYPT_PSS_PADDING_INFO padding{BCRYPT_SHA256_ALGORITHM, 32};
    Bytes signature(kModulus);
    ULONG size = 0;
    if (BCryptSignHash(impl_->key.h, &padding, const_cast<PUCHAR>(digest->data()), static_cast<ULONG>(digest->size()),
                       signature.data(), static_cast<ULONG>(signature.size()), &size, BCRYPT_PAD_PSS) != 0 ||
        size != kModulus) return {};
    return signature;
}

std::optional<RsaPublicKey> rsaKeyOfCertificate(std::span<const std::uint8_t> certificate) {
    Reader outer{certificate};
    const auto whole = outer.take(0x30);
    if (!whole) return {};
    Reader in{*whole};
    const auto body = in.take(0x30);
    if (!body) return {};
    Reader fields{*body};
    fields.take(0xa0);  // version, absent in v1
    // serial, signature algorithm, issuer, validity, subject
    if (!fields.take(0x02) || !fields.take(0x30) || !fields.take(0x30) || !fields.take(0x30) || !fields.take(0x30)) return {};
    const auto info = fields.take(0x30);
    if (!info) return {};
    Reader key{*info};
    const auto algorithm = key.take(0x30);
    const auto bits = key.take(0x03);
    if (!algorithm || !bits || bits->empty() || (*bits)[0] != 0 ||
        !std::equal(algorithm->begin(), algorithm->end(), std::begin(kRsaEncryption), std::end(kRsaEncryption))) return {};
    Reader pair{bits->subspan(1)};
    const auto numbers = pair.take(0x30);
    if (!numbers) return {};
    Reader values{*numbers};
    const auto n = values.take(0x02), e = values.take(0x02);
    if (!n || !e) return {};
    RsaPublicKey out{positiveInteger(*n), positiveInteger(*e)};
    if (out.modulus.size() < 256 || out.modulus.size() > 512 || out.exponent.empty() || out.exponent.size() > 4) return {};
    return out;
}

bool verifyPssSha256(const RsaPublicKey& key, std::span<const std::uint8_t> message,
                     std::span<const std::uint8_t> signature) {
    const auto digest = sha256(message);
    if (!digest || key.modulus.empty() || signature.size() != key.modulus.size()) return false;
    BCRYPT_RSAKEY_BLOB head{};
    head.Magic = BCRYPT_RSAPUBLIC_MAGIC;
    head.BitLength = static_cast<ULONG>(key.modulus.size() * 8);
    head.cbPublicExp = static_cast<ULONG>(key.exponent.size());
    head.cbModulus = static_cast<ULONG>(key.modulus.size());
    Bytes blob(sizeof head);
    std::memcpy(blob.data(), &head, sizeof head);
    blob.insert(blob.end(), key.exponent.begin(), key.exponent.end());
    blob.insert(blob.end(), key.modulus.begin(), key.modulus.end());
    Algorithm algorithm;
    Key imported;
    if (!algorithm.h || BCryptImportKeyPair(algorithm.h, nullptr, BCRYPT_RSAPUBLIC_BLOB, &imported.h,
                                            blob.data(), static_cast<ULONG>(blob.size()), 0) != 0) return false;
    BCRYPT_PSS_PADDING_INFO padding{BCRYPT_SHA256_ALGORITHM, 32};
    return BCryptVerifySignature(imported.h, &padding, const_cast<PUCHAR>(digest->data()), static_cast<ULONG>(digest->size()),
                                 const_cast<PUCHAR>(signature.data()), static_cast<ULONG>(signature.size()), BCRYPT_PAD_PSS) == 0;
}
} // namespace dk::sync::adb
