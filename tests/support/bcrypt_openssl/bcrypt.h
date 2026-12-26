// See windows.h in this folder. Windows' CNG calls that Daste uses, on OpenSSL 3.
#pragma once
#include "windows.h"
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/param_build.h>
#include <openssl/rand.h>
#include <openssl/rsa.h>
#include <cstring>
#include <cwchar>
#include <memory>
#include <string>
#include <vector>

#define BCRYPT_SHA1_ALGORITHM L"SHA1"
#define BCRYPT_SHA256_ALGORITHM L"SHA256"
#define BCRYPT_SHA384_ALGORITHM L"SHA384"
#define BCRYPT_SHA512_ALGORITHM L"SHA512"
#define BCRYPT_AES_ALGORITHM L"AES"
#define BCRYPT_RSA_ALGORITHM L"RSA"
#define BCRYPT_CHAINING_MODE L"ChainingMode"
#define BCRYPT_CHAIN_MODE_CBC L"ChainingModeCBC"
#define BCRYPT_CHAIN_MODE_GCM L"ChainingModeGCM"
#define BCRYPT_RSAPUBLIC_BLOB L"RSAPUBLICBLOB"
#define BCRYPT_RSAPRIVATE_BLOB L"RSAPRIVATEBLOB"
constexpr ULONG BCRYPT_ALG_HANDLE_HMAC_FLAG = 8, BCRYPT_USE_SYSTEM_PREFERRED_RNG = 2;
constexpr ULONG BCRYPT_PAD_PKCS1 = 2, BCRYPT_PAD_PSS = 8;
constexpr ULONG BCRYPT_RSAPUBLIC_MAGIC = 0x31415352, BCRYPT_RSAPRIVATE_MAGIC = 0x32415352;

struct BCRYPT_RSAKEY_BLOB { ULONG Magic, BitLength, cbPublicExp, cbModulus, cbPrime1, cbPrime2; };
struct BCRYPT_PKCS1_PADDING_INFO { LPCWSTR pszAlgId; };
struct BCRYPT_PSS_PADDING_INFO { LPCWSTR pszAlgId; ULONG cbSalt; };
struct BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO {
    ULONG cbSize, dwInfoVersion;
    PUCHAR pbNonce; ULONG cbNonce;
    PUCHAR pbAuthData; ULONG cbAuthData;
    PUCHAR pbTag; ULONG cbTag;
    PUCHAR pbMacContext; ULONG cbMacContext, cbAAD;
    std::uint64_t cbData; ULONG dwFlags;
};
#define BCRYPT_INIT_AUTH_MODE_INFO(x) ((x) = BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO{sizeof(x), 1})

struct ShimAlgorithm { std::wstring name; bool hmac = false, gcm = false; };
struct ShimHash { const EVP_MD* md; bool hmac; std::string key, data; };
struct ShimKey { std::string aes; bool gcm = false; EVP_PKEY* rsa = nullptr; ~ShimKey() { EVP_PKEY_free(rsa); } };
using BCRYPT_ALG_HANDLE = ShimAlgorithm*;
using BCRYPT_HASH_HANDLE = ShimHash*;
using BCRYPT_KEY_HANDLE = ShimKey*;
constexpr NTSTATUS kShimError = static_cast<NTSTATUS>(0xC0000001);

inline const EVP_MD* shimDigest(LPCWSTR name) {
    const std::wstring n(name);
    return n == L"SHA1" ? EVP_sha1() : n == L"SHA256" ? EVP_sha256() : n == L"SHA384" ? EVP_sha384() : EVP_sha512();
}
inline NTSTATUS BCryptOpenAlgorithmProvider(BCRYPT_ALG_HANDLE* out, LPCWSTR name, LPCWSTR, ULONG flags) {
    *out = new ShimAlgorithm{name, (flags & BCRYPT_ALG_HANDLE_HMAC_FLAG) != 0};
    return 0;
}
inline NTSTATUS BCryptCloseAlgorithmProvider(BCRYPT_ALG_HANDLE h, ULONG) { delete h; return 0; }
inline NTSTATUS BCryptSetProperty(BCRYPT_ALG_HANDLE h, LPCWSTR, PUCHAR value, ULONG, ULONG) {
    h->gcm = std::wcscmp(reinterpret_cast<const wchar_t*>(value), BCRYPT_CHAIN_MODE_GCM) == 0;
    return 0;
}
inline NTSTATUS BCryptGenRandom(BCRYPT_ALG_HANDLE, PUCHAR out, ULONG size, ULONG) {
    return RAND_bytes(out, static_cast<int>(size)) == 1 ? 0 : kShimError;
}
inline NTSTATUS BCryptCreateHash(BCRYPT_ALG_HANDLE a, BCRYPT_HASH_HANDLE* out, PUCHAR, ULONG, PUCHAR key, ULONG size, ULONG) {
    *out = new ShimHash{shimDigest(a->name.c_str()), a->hmac, key ? std::string(reinterpret_cast<char*>(key), size) : std::string(), {}};
    return 0;
}
inline NTSTATUS BCryptHashData(BCRYPT_HASH_HANDLE h, PUCHAR data, ULONG size, ULONG) {
    h->data.append(reinterpret_cast<char*>(data), size);
    return 0;
}
inline NTSTATUS BCryptFinishHash(BCRYPT_HASH_HANDLE h, PUCHAR out, ULONG, ULONG) {
    unsigned n = 0;
    const auto* data = reinterpret_cast<const unsigned char*>(h->data.data());
    if (h->hmac) return HMAC(h->md, h->key.data(), static_cast<int>(h->key.size()), data, h->data.size(), out, &n) ? 0 : kShimError;
    return EVP_Digest(data, h->data.size(), out, &n, h->md, nullptr) == 1 ? 0 : kShimError;
}
inline NTSTATUS BCryptDestroyHash(BCRYPT_HASH_HANDLE h) { delete h; return 0; }
inline NTSTATUS BCryptDestroyKey(BCRYPT_KEY_HANDLE h) { delete h; return 0; }
inline NTSTATUS BCryptGenerateSymmetricKey(BCRYPT_ALG_HANDLE a, BCRYPT_KEY_HANDLE* out, PUCHAR, ULONG, PUCHAR key, ULONG size, ULONG) {
    *out = new ShimKey{std::string(reinterpret_cast<char*>(key), size), a->gcm};
    return 0;
}
inline NTSTATUS shimAes(bool encrypt, BCRYPT_KEY_HANDLE k, PUCHAR in, ULONG size, void* extra, PUCHAR iv, PUCHAR out, ULONG* written) {
    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> c(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    const auto* key = reinterpret_cast<const unsigned char*>(k->aes.data());
    int n = 0, tail = 0;
    if (!k->gcm) {
        EVP_CipherInit_ex(c.get(), k->aes.size() == 16 ? EVP_aes_128_cbc() : EVP_aes_256_cbc(), nullptr, key, iv, encrypt);
        EVP_CIPHER_CTX_set_padding(c.get(), 0);
        if (EVP_CipherUpdate(c.get(), out, &n, in, static_cast<int>(size)) != 1 || EVP_CipherFinal_ex(c.get(), out + n, &tail) != 1) return kShimError;
        *written = static_cast<ULONG>(n + tail);
        return 0;
    }
    auto& info = *static_cast<BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO*>(extra);
    if (info.cbNonce != 12 || info.cbTag != 16) return kShimError;
    unsigned char none[16];
    EVP_CipherInit_ex(c.get(), k->aes.size() == 16 ? EVP_aes_128_gcm() : EVP_aes_256_gcm(), nullptr, key, info.pbNonce, encrypt);
    if (info.cbAuthData) EVP_CipherUpdate(c.get(), nullptr, &n, info.pbAuthData, static_cast<int>(info.cbAuthData));
    n = 0;
    if (size && EVP_CipherUpdate(c.get(), out, &n, in, static_cast<int>(size)) != 1) return kShimError;
    if (!encrypt) EVP_CIPHER_CTX_ctrl(c.get(), EVP_CTRL_GCM_SET_TAG, 16, info.pbTag);
    if (EVP_CipherFinal_ex(c.get(), none, &tail) != 1) return kShimError;
    if (encrypt) EVP_CIPHER_CTX_ctrl(c.get(), EVP_CTRL_GCM_GET_TAG, 16, info.pbTag);
    *written = static_cast<ULONG>(n);
    return 0;
}
inline NTSTATUS BCryptEncrypt(BCRYPT_KEY_HANDLE k, PUCHAR in, ULONG size, void* extra, PUCHAR iv, ULONG, PUCHAR out, ULONG, ULONG* written, ULONG) {
    return shimAes(true, k, in, size, extra, iv, out, written);
}
inline NTSTATUS BCryptDecrypt(BCRYPT_KEY_HANDLE k, PUCHAR in, ULONG size, void* extra, PUCHAR iv, ULONG, PUCHAR out, ULONG, ULONG* written, ULONG) {
    return shimAes(false, k, in, size, extra, iv, out, written);
}
inline NTSTATUS BCryptGenerateKeyPair(BCRYPT_ALG_HANDLE, BCRYPT_KEY_HANDLE* out, ULONG bits, ULONG) {
    *out = new ShimKey;
    (*out)->rsa = EVP_RSA_gen(bits);
    return (*out)->rsa ? 0 : kShimError;
}
inline NTSTATUS BCryptFinalizeKeyPair(BCRYPT_KEY_HANDLE, ULONG) { return 0; }
inline std::string shimNumber(EVP_PKEY* key, const char* name) {
    BIGNUM* n = nullptr;
    if (EVP_PKEY_get_bn_param(key, name, &n) != 1) return {};
    std::string out(static_cast<std::size_t>(BN_num_bytes(n)), '\0');
    BN_bn2bin(n, reinterpret_cast<unsigned char*>(out.data()));
    BN_free(n);
    return out;
}
inline NTSTATUS BCryptExportKey(BCRYPT_KEY_HANDLE k, BCRYPT_KEY_HANDLE, LPCWSTR type, PUCHAR out, ULONG room, ULONG* size, ULONG) {
    const bool whole = std::wcscmp(type, BCRYPT_RSAPRIVATE_BLOB) == 0;
    const auto e = shimNumber(k->rsa, OSSL_PKEY_PARAM_RSA_E), n = shimNumber(k->rsa, OSSL_PKEY_PARAM_RSA_N);
    const auto p = whole ? shimNumber(k->rsa, OSSL_PKEY_PARAM_RSA_FACTOR1) : "", q = whole ? shimNumber(k->rsa, OSSL_PKEY_PARAM_RSA_FACTOR2) : "";
    const BCRYPT_RSAKEY_BLOB head{whole ? BCRYPT_RSAPRIVATE_MAGIC : BCRYPT_RSAPUBLIC_MAGIC, static_cast<ULONG>(n.size() * 8),
        static_cast<ULONG>(e.size()), static_cast<ULONG>(n.size()), static_cast<ULONG>(p.size()), static_cast<ULONG>(q.size())};
    const std::string blob = std::string(reinterpret_cast<const char*>(&head), sizeof head) + e + n + p + q;
    *size = static_cast<ULONG>(blob.size());
    if (!out) return 0;
    if (room < blob.size()) return kShimError;
    std::memcpy(out, blob.data(), blob.size());
    return 0;
}
inline NTSTATUS BCryptImportKeyPair(BCRYPT_ALG_HANDLE, BCRYPT_KEY_HANDLE, LPCWSTR type, BCRYPT_KEY_HANDLE* out, PUCHAR data, ULONG size, ULONG) {
    BCRYPT_RSAKEY_BLOB head{};
    if (size < sizeof head) return kShimError;
    std::memcpy(&head, data, sizeof head);
    const bool whole = std::wcscmp(type, BCRYPT_RSAPRIVATE_BLOB) == 0;
    if (head.Magic != (whole ? BCRYPT_RSAPRIVATE_MAGIC : BCRYPT_RSAPUBLIC_MAGIC) ||
        size != sizeof head + head.cbPublicExp + head.cbModulus + (whole ? head.cbPrime1 + head.cbPrime2 : 0)) return kShimError;
    const auto* at = data + sizeof head;
    const auto number = [&](ULONG count) { BIGNUM* n = BN_bin2bn(at, static_cast<int>(count), nullptr); at += count; return n; };
    auto* build = OSSL_PARAM_BLD_new();
    BIGNUM *e = number(head.cbPublicExp), *n = number(head.cbModulus), *d = nullptr, *p = nullptr, *q = nullptr;
    OSSL_PARAM_BLD_push_BN(build, OSSL_PKEY_PARAM_RSA_E, e);
    OSSL_PARAM_BLD_push_BN(build, OSSL_PKEY_PARAM_RSA_N, n);
    if (whole) {
        p = number(head.cbPrime1);
        q = number(head.cbPrime2);
        auto* c = BN_CTX_new();
        BIGNUM *p1 = BN_dup(p), *q1 = BN_dup(q), *phi = BN_new();
        BN_sub_word(p1, 1);
        BN_sub_word(q1, 1);
        BN_mul(phi, p1, q1, c);
        d = BN_mod_inverse(nullptr, e, phi, c);
        OSSL_PARAM_BLD_push_BN(build, OSSL_PKEY_PARAM_RSA_D, d);
        OSSL_PARAM_BLD_push_BN(build, OSSL_PKEY_PARAM_RSA_FACTOR1, p);
        OSSL_PARAM_BLD_push_BN(build, OSSL_PKEY_PARAM_RSA_FACTOR2, q);
        BN_free(p1); BN_free(q1); BN_free(phi); BN_CTX_free(c);
    }
    auto* params = OSSL_PARAM_BLD_to_param(build);
    auto* c = EVP_PKEY_CTX_new_from_name(nullptr, "RSA", nullptr);
    EVP_PKEY* key = nullptr;
    EVP_PKEY_fromdata_init(c);
    const bool ok = EVP_PKEY_fromdata(c, &key, whole ? EVP_PKEY_KEYPAIR : EVP_PKEY_PUBLIC_KEY, params) == 1;
    EVP_PKEY_CTX_free(c); OSSL_PARAM_free(params); OSSL_PARAM_BLD_free(build);
    for (auto* v : {e, n, d, p, q}) BN_free(v);
    if (!ok) return kShimError;
    *out = new ShimKey;
    (*out)->rsa = key;
    return 0;
}
inline bool shimPadding(EVP_PKEY_CTX* c, void* info, ULONG flags) {
    const bool pss = flags == BCRYPT_PAD_PSS;
    const auto* md = shimDigest(*static_cast<LPCWSTR*>(info));
    return EVP_PKEY_CTX_set_rsa_padding(c, pss ? RSA_PKCS1_PSS_PADDING : RSA_PKCS1_PADDING) == 1 && EVP_PKEY_CTX_set_signature_md(c, md) == 1 &&
        (!pss || EVP_PKEY_CTX_set_rsa_pss_saltlen(c, static_cast<int>(static_cast<BCRYPT_PSS_PADDING_INFO*>(info)->cbSalt)) == 1);
}
inline NTSTATUS BCryptSignHash(BCRYPT_KEY_HANDLE k, void* info, PUCHAR hash, ULONG hashSize, PUCHAR out, ULONG room, ULONG* size, ULONG flags) {
    std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)> c(EVP_PKEY_CTX_new(k->rsa, nullptr), EVP_PKEY_CTX_free);
    std::size_t n = room;
    if (EVP_PKEY_sign_init(c.get()) != 1 || !shimPadding(c.get(), info, flags) || EVP_PKEY_sign(c.get(), out, &n, hash, hashSize) != 1) return kShimError;
    *size = static_cast<ULONG>(n);
    return 0;
}
inline NTSTATUS BCryptVerifySignature(BCRYPT_KEY_HANDLE k, void* info, PUCHAR hash, ULONG hashSize, PUCHAR sig, ULONG sigSize, ULONG flags) {
    std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)> c(EVP_PKEY_CTX_new(k->rsa, nullptr), EVP_PKEY_CTX_free);
    return EVP_PKEY_verify_init(c.get()) == 1 && shimPadding(c.get(), info, flags) &&
        EVP_PKEY_verify(c.get(), sig, sigSize, hash, hashSize) == 1 ? 0 : kShimError;
}
