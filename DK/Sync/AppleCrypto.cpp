#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include "AppleCrypto.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <memory>

namespace dk::sync::apple::crypto {
namespace {

struct AlgHandle {
    BCRYPT_ALG_HANDLE h = nullptr;
    explicit AlgHandle(LPCWSTR algId, ULONG flags = 0) noexcept {
        if (BCryptOpenAlgorithmProvider(&h, algId, nullptr, flags) != 0) {
            h = nullptr;
        }
    }
    ~AlgHandle() {
        if (h) BCryptCloseAlgorithmProvider(h, 0);
    }
    AlgHandle(const AlgHandle&) = delete;
    AlgHandle& operator=(const AlgHandle&) = delete;
};

struct HashHandle {
    BCRYPT_HASH_HANDLE h = nullptr;
    ~HashHandle() {
        if (h) BCryptDestroyHash(h);
    }
};

struct KeyHandle {
    BCRYPT_KEY_HANDLE h = nullptr;
    ~KeyHandle() {
        if (h) BCryptDestroyKey(h);
    }
};

template <std::size_t DigestLen>
std::optional<std::array<std::uint8_t, DigestLen>> cngHash(
    LPCWSTR algId, std::span<const std::uint8_t> data) noexcept {
    AlgHandle alg(algId, 0);
    if (!alg.h) return std::nullopt;
    HashHandle hash;
    if (BCryptCreateHash(alg.h, &hash.h, nullptr, 0, nullptr, 0, 0) != 0) return std::nullopt;
    if (!data.empty()) {
        if (BCryptHashData(hash.h, const_cast<PUCHAR>(data.data()),
                           static_cast<ULONG>(data.size()), 0) != 0) {
            return std::nullopt;
        }
    }
    std::array<std::uint8_t, DigestLen> out{};
    if (BCryptFinishHash(hash.h, out.data(), static_cast<ULONG>(out.size()), 0) != 0) {
        return std::nullopt;
    }
    return out;
}

template <std::size_t DigestLen>
std::optional<std::array<std::uint8_t, DigestLen>> cngHmac(
    LPCWSTR algId,
    std::span<const std::uint8_t> key,
    std::span<const std::uint8_t> data) noexcept {
    AlgHandle alg(algId, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (!alg.h) return std::nullopt;
    HashHandle hash;
    PUCHAR keyPtr = key.empty() ? nullptr : const_cast<PUCHAR>(key.data());
    if (BCryptCreateHash(alg.h, &hash.h, nullptr, 0, keyPtr,
                         static_cast<ULONG>(key.size()), 0) != 0) {
        return std::nullopt;
    }
    if (!data.empty()) {
        if (BCryptHashData(hash.h, const_cast<PUCHAR>(data.data()),
                           static_cast<ULONG>(data.size()), 0) != 0) {
            return std::nullopt;
        }
    }
    std::array<std::uint8_t, DigestLen> out{};
    if (BCryptFinishHash(hash.h, out.data(), static_cast<ULONG>(out.size()), 0) != 0) {
        return std::nullopt;
    }
    return out;
}

std::uint32_t loadLe32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

void storeLe32(std::uint8_t* p, std::uint32_t v) noexcept {
    p[0] = static_cast<std::uint8_t>(v & 0xff);
    p[1] = static_cast<std::uint8_t>((v >> 8) & 0xff);
    p[2] = static_cast<std::uint8_t>((v >> 16) & 0xff);
    p[3] = static_cast<std::uint8_t>((v >> 24) & 0xff);
}

std::uint64_t loadLe64(const std::uint8_t* p) noexcept {
    std::uint64_t v = 0;
    for (unsigned i = 0; i < 8; ++i) v |= static_cast<std::uint64_t>(p[i]) << (8 * i);
    return v;
}

void storeLe64(std::uint8_t* p, std::uint64_t v) noexcept {
    for (unsigned i = 0; i < 8; ++i) p[i] = static_cast<std::uint8_t>((v >> (8 * i)) & 0xff);
}

// ---------------- ChaCha20 & Poly1305 (RFC 8439) ----------------

inline void quarterRound(std::uint32_t& a, std::uint32_t& b,
                         std::uint32_t& c, std::uint32_t& d) noexcept {
    a += b; d = std::rotl(d ^ a, 16);
    c += d; b = std::rotl(b ^ c, 12);
    a += b; d = std::rotl(d ^ a, 8);
    c += d; b = std::rotl(b ^ c, 7);
}

std::array<std::uint8_t, 64> chacha20Block(
    std::span<const std::uint8_t, 32> key,
    std::uint32_t counter,
    std::span<const std::uint8_t, 12> nonce) noexcept {
    std::array<std::uint32_t, 16> state{
        0x61707865u, 0x3320646eu, 0x79622d32u, 0x6b206574u,
        loadLe32(key.data() + 0), loadLe32(key.data() + 4),
        loadLe32(key.data() + 8), loadLe32(key.data() + 12),
        loadLe32(key.data() + 16), loadLe32(key.data() + 20),
        loadLe32(key.data() + 24), loadLe32(key.data() + 28),
        counter,
        loadLe32(nonce.data() + 0), loadLe32(nonce.data() + 4), loadLe32(nonce.data() + 8)
    };
    auto x = state;
    for (int i = 0; i < 10; ++i) {
        quarterRound(x[0], x[4], x[8], x[12]);
        quarterRound(x[1], x[5], x[9], x[13]);
        quarterRound(x[2], x[6], x[10], x[14]);
        quarterRound(x[3], x[7], x[11], x[15]);
        quarterRound(x[0], x[5], x[10], x[15]);
        quarterRound(x[1], x[6], x[11], x[12]);
        quarterRound(x[2], x[7], x[8], x[13]);
        quarterRound(x[3], x[4], x[9], x[14]);
    }
    std::array<std::uint8_t, 64> out{};
    for (std::size_t i = 0; i < 16; ++i) {
        storeLe32(out.data() + i * 4, x[i] + state[i]);
    }
    secureZero(std::span(reinterpret_cast<std::uint8_t*>(x.data()), sizeof(x)));
    secureZero(std::span(reinterpret_cast<std::uint8_t*>(state.data()), sizeof(state)));
    return out;
}

void chacha20Xor(
    std::span<const std::uint8_t, 32> key,
    std::uint32_t counter,
    std::span<const std::uint8_t, 12> nonce,
    std::span<const std::uint8_t> in,
    std::span<std::uint8_t> out) noexcept {
    std::size_t offset = 0;
    while (offset < in.size()) {
        auto block = chacha20Block(key, counter++, nonce);
        const std::size_t take = std::min<std::size_t>(64, in.size() - offset);
        for (std::size_t i = 0; i < take; ++i) {
            out[offset + i] = in[offset + i] ^ block[i];
        }
        secureZero(block);
        offset += take;
    }
}

class Poly1305 {
public:
    explicit Poly1305(std::span<const std::uint8_t, 32> otk) noexcept {
        const std::uint32_t t0 = loadLe32(otk.data() + 0) & 0x0fffffffu;
        const std::uint32_t t1 = loadLe32(otk.data() + 4) & 0x0ffffffcu;
        const std::uint32_t t2 = loadLe32(otk.data() + 8) & 0x0ffffffcu;
        const std::uint32_t t3 = loadLe32(otk.data() + 12) & 0x0ffffffcu;

        r_[0] = t0 & 0x03ffffffu;
        r_[1] = ((t0 >> 26) | (t1 << 6)) & 0x03ffffffu;
        r_[2] = ((t1 >> 20) | (t2 << 12)) & 0x03ffffffu;
        r_[3] = ((t2 >> 14) | (t3 << 18)) & 0x03ffffffu;
        r_[4] = (t3 >> 8) & 0x00ffffffu;

        for (std::size_t i = 0; i < 4; ++i) {
            pad_[i] = loadLe32(otk.data() + 16 + i * 4);
        }
    }

    ~Poly1305() {
        secureZero(buf_);
        secureZero(std::span(reinterpret_cast<std::uint8_t*>(r_.data()), sizeof(r_)));
        secureZero(std::span(reinterpret_cast<std::uint8_t*>(h_.data()), sizeof(h_)));
        secureZero(std::span(reinterpret_cast<std::uint8_t*>(pad_.data()), sizeof(pad_)));
    }

    void update(std::span<const std::uint8_t> data) noexcept {
        std::size_t off = 0;
        if (leftover_ > 0) {
            const std::size_t want = std::min<std::size_t>(16 - leftover_, data.size());
            std::memcpy(buf_.data() + leftover_, data.data(), want);
            leftover_ += want;
            off += want;
            if (leftover_ < 16) return;
            processBlock(buf_, false);
            leftover_ = 0;
        }
        while (data.size() - off >= 16) {
            processBlock(data.subspan(off, 16), false);
            off += 16;
        }
        if (off < data.size()) {
            leftover_ = data.size() - off;
            std::memcpy(buf_.data(), data.data() + off, leftover_);
        }
    }

    void padZeroTo16() noexcept {
        if (leftover_ > 0) {
            std::array<std::uint8_t, 16> zeros{};
            update(std::span(zeros).first(16 - leftover_));
        }
    }

    std::array<std::uint8_t, 16> finish() noexcept {
        if (leftover_ > 0) {
            buf_[leftover_] = 1;
            for (std::size_t i = leftover_ + 1; i < 16; ++i) buf_[i] = 0;
            processBlock(buf_, true);
        }

        // Full carry chain.
        std::uint32_t c = h_[1] >> 26; h_[1] &= 0x03ffffffu;
        h_[2] += c; c = h_[2] >> 26; h_[2] &= 0x03ffffffu;
        h_[3] += c; c = h_[3] >> 26; h_[3] &= 0x03ffffffu;
        h_[4] += c; c = h_[4] >> 26; h_[4] &= 0x03ffffffu;
        h_[0] += c * 5; c = h_[0] >> 26; h_[0] &= 0x03ffffffu;
        h_[1] += c;

        // Compute h + -p = h + 5 - 2^130.
        std::uint32_t g0 = h_[0] + 5; c = g0 >> 26; g0 &= 0x03ffffffu;
        std::uint32_t g1 = h_[1] + c; c = g1 >> 26; g1 &= 0x03ffffffu;
        std::uint32_t g2 = h_[2] + c; c = g2 >> 26; g2 &= 0x03ffffffu;
        std::uint32_t g3 = h_[3] + c; c = g3 >> 26; g3 &= 0x03ffffffu;
        std::uint32_t g4 = h_[4] + c - (1u << 26);

        const std::uint32_t mask = (g4 >> 31) - 1u;
        g0 &= mask; g1 &= mask; g2 &= mask; g3 &= mask; g4 &= mask;
        const std::uint32_t nmask = ~mask;
        h_[0] = (h_[0] & nmask) | g0;
        h_[1] = (h_[1] & nmask) | g1;
        h_[2] = (h_[2] & nmask) | g2;
        h_[3] = (h_[3] & nmask) | g3;
        h_[4] = (h_[4] & nmask) | g4;

        const std::uint64_t f0 = ((static_cast<std::uint64_t>(h_[0]) | (static_cast<std::uint64_t>(h_[1]) << 26)) & 0xffffffffULL) + pad_[0];
        const std::uint64_t f1 = (((static_cast<std::uint64_t>(h_[1]) >> 6) | (static_cast<std::uint64_t>(h_[2]) << 20)) & 0xffffffffULL) + pad_[1] + (f0 >> 32);
        const std::uint64_t f2 = (((static_cast<std::uint64_t>(h_[2]) >> 12) | (static_cast<std::uint64_t>(h_[3]) << 14)) & 0xffffffffULL) + pad_[2] + (f1 >> 32);
        const std::uint64_t f3 = (((static_cast<std::uint64_t>(h_[3]) >> 18) | (static_cast<std::uint64_t>(h_[4]) << 8)) & 0xffffffffULL) + pad_[3] + (f2 >> 32);

        std::array<std::uint8_t, 16> tag{};
        storeLe32(tag.data() + 0, static_cast<std::uint32_t>(f0));
        storeLe32(tag.data() + 4, static_cast<std::uint32_t>(f1));
        storeLe32(tag.data() + 8, static_cast<std::uint32_t>(f2));
        storeLe32(tag.data() + 12, static_cast<std::uint32_t>(f3));
        return tag;
    }

private:
    void processBlock(std::span<const std::uint8_t> block, bool isFinal) noexcept {
        const std::uint32_t hibit = isFinal ? 0u : (1u << 24);
        const std::uint32_t t0 = loadLe32(block.data() + 0);
        const std::uint32_t t1 = loadLe32(block.data() + 4);
        const std::uint32_t t2 = loadLe32(block.data() + 8);
        const std::uint32_t t3 = loadLe32(block.data() + 12);

        h_[0] += t0 & 0x03ffffffu;
        h_[1] += ((t0 >> 26) | (t1 << 6)) & 0x03ffffffu;
        h_[2] += ((t1 >> 20) | (t2 << 12)) & 0x03ffffffu;
        h_[3] += ((t2 >> 14) | (t3 << 18)) & 0x03ffffffu;
        h_[4] += (t3 >> 8) | hibit;

        const std::uint64_t r0 = r_[0], r1 = r_[1], r2 = r_[2], r3 = r_[3], r4 = r_[4];
        const std::uint64_t s1 = r1 * 5, s2 = r2 * 5, s3 = r3 * 5, s4 = r4 * 5;

        const std::uint64_t d0 = h_[0] * r0 + h_[1] * s4 + h_[2] * s3 + h_[3] * s2 + h_[4] * s1;
        std::uint64_t d1 = h_[0] * r1 + h_[1] * r0 + h_[2] * s4 + h_[3] * s3 + h_[4] * s2;
        std::uint64_t d2 = h_[0] * r2 + h_[1] * r1 + h_[2] * r0 + h_[3] * s4 + h_[4] * s3;
        std::uint64_t d3 = h_[0] * r3 + h_[1] * r2 + h_[2] * r1 + h_[3] * r0 + h_[4] * s4;
        std::uint64_t d4 = h_[0] * r4 + h_[1] * r3 + h_[2] * r2 + h_[3] * r1 + h_[4] * r0;

        std::uint64_t c = d0 >> 26; h_[0] = static_cast<std::uint32_t>(d0) & 0x03ffffffu;
        d1 += c; c = d1 >> 26; h_[1] = static_cast<std::uint32_t>(d1) & 0x03ffffffu;
        d2 += c; c = d2 >> 26; h_[2] = static_cast<std::uint32_t>(d2) & 0x03ffffffu;
        d3 += c; c = d3 >> 26; h_[3] = static_cast<std::uint32_t>(d3) & 0x03ffffffu;
        d4 += c; c = d4 >> 26; h_[4] = static_cast<std::uint32_t>(d4) & 0x03ffffffu;
        h_[0] += static_cast<std::uint32_t>(c) * 5;
        c = h_[0] >> 26; h_[0] &= 0x03ffffffu;
        h_[1] += static_cast<std::uint32_t>(c);
    }

    std::array<std::uint32_t, 5> r_{};
    std::array<std::uint32_t, 5> h_{};
    std::array<std::uint32_t, 4> pad_{};
    std::array<std::uint8_t, 16> buf_{};
    std::size_t leftover_ = 0;
};

std::array<std::uint8_t, 16> computeAeadTag(
    std::span<const std::uint8_t, 32> otk,
    std::span<const std::uint8_t> aad,
    std::span<const std::uint8_t> ciphertext) noexcept {
    Poly1305 poly(otk);
    if (!aad.empty()) {
        poly.update(aad);
        poly.padZeroTo16();
    }
    if (!ciphertext.empty()) {
        poly.update(ciphertext);
        poly.padZeroTo16();
    }
    std::array<std::uint8_t, 16> lengths{};
    storeLe64(lengths.data(), aad.size());
    storeLe64(lengths.data() + 8, ciphertext.size());
    poly.update(lengths);
    return poly.finish();
}

// ---------------- Curve25519 / X25519 / Ed25519 ----------------

using gf = std::array<std::int64_t, 16>;

constexpr gf gfZero{};
constexpr gf gfOne{1};
constexpr gf gf121665{0xDB41, 1};
// d = -121665 / 121666 mod (2^255 - 19)
constexpr gf gfD{0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
               0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
// d2 = 2 * d mod p
constexpr gf gfD2{0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
                0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
// Basepoint X, Y
constexpr gf gfBaseX{0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
                   0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
constexpr gf gfBaseY{0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
                   0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
// sqrt(-1) mod p
constexpr gf gfI{0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
               0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};

void car25519(gf& o) noexcept {
    for (int i = 0; i < 16; ++i) {
        o[i] += 1LL << 16;
        const std::int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c << 16;
    }
}

void sel25519(gf& p, gf& q, int b) noexcept {
    const std::int64_t c = ~(static_cast<std::int64_t>(b) - 1);
    for (int i = 0; i < 16; ++i) {
        const std::int64_t t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

void pack25519(std::uint8_t* o, const gf& n) noexcept {
    gf t = n;
    car25519(t);
    car25519(t);
    car25519(t);
    gf m{};
    for (int j = 0; j < 2; ++j) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; ++i) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        const int b = static_cast<int>((m[15] >> 16) & 1);
        m[14] &= 0xffff;
        sel25519(t, m, 1 - b);
    }
    for (int i = 0; i < 16; ++i) {
        o[2 * i] = static_cast<std::uint8_t>(t[i] & 0xff);
        o[2 * i + 1] = static_cast<std::uint8_t>(t[i] >> 8);
    }
}

void unpack25519(gf& o, const std::uint8_t* n) noexcept {
    for (int i = 0; i < 16; ++i) {
        o[i] = static_cast<std::int64_t>(n[2 * i]) + (static_cast<std::int64_t>(n[2 * i + 1]) << 8);
    }
    o[15] &= 0x7fff;
}

void gfAdd(gf& o, const gf& a, const gf& b) noexcept {
    for (int i = 0; i < 16; ++i) o[i] = a[i] + b[i];
}

void gfSub(gf& o, const gf& a, const gf& b) noexcept {
    for (int i = 0; i < 16; ++i) o[i] = a[i] - b[i];
}

void gfMul(gf& o, const gf& a, const gf& b) noexcept {
    std::array<std::int64_t, 31> t{};
    for (int i = 0; i < 16; ++i) {
        for (int j = 0; j < 16; ++j) {
            t[i + j] += a[i] * b[j];
        }
    }
    for (int i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; ++i) o[i] = t[i];
    car25519(o);
    car25519(o);
}

void gfSq(gf& o, const gf& a) noexcept {
    gfMul(o, a, a);
}

void gfInv(gf& o, const gf& i) noexcept {
    gf c = i;
    for (int a = 253; a >= 0; --a) {
        gfSq(c, c);
        if (a != 2 && a != 4) gfMul(c, c, i);
    }
    o = c;
}

// pow2523(o, i): i^((p - 5) / 8)
void pow2523(gf& o, const gf& i) noexcept {
    gf c = i;
    for (int a = 250; a >= 0; --a) {
        gfSq(c, c);
        if (a != 1) gfMul(c, c, i);
    }
    o = c;
}

int par25519(const gf& a) noexcept {
    std::array<std::uint8_t, 32> d{};
    pack25519(d.data(), a);
    return d[0] & 1;
}

int neq25519(const gf& a, const gf& b) noexcept {
    std::array<std::uint8_t, 32> c{}, d{};
    pack25519(c.data(), a);
    pack25519(d.data(), b);
    return !constantTimeEqual(c, d);
}

void scalarMultX25519(
    std::uint8_t* q, const std::uint8_t* n, const std::uint8_t* p) noexcept {
    std::array<std::uint8_t, 32> z{};
    for (int i = 0; i < 31; ++i) z[i] = n[i];
    z[31] = (n[31] & 127) | 64;
    z[0] &= 248;

    gf x{};
    unpack25519(x, p);
    gf a{}, b = x, c{}, d{}, e{}, f{};
    a[0] = 1;
    d[0] = 1;

    for (int i = 254; i >= 0; --i) {
        const int r = (z[i >> 3] >> (i & 7)) & 1;
        sel25519(a, b, r);
        sel25519(c, d, r);
        gfAdd(e, a, c);
        gfSub(a, a, c);
        gfAdd(c, b, d);
        gfSub(b, b, d);
        gfSq(d, e);
        gfSq(f, a);
        gfMul(a, c, a);
        gfMul(c, b, e);
        gfAdd(e, a, c);
        gfSub(a, a, c);
        gfSq(b, a);
        gfSub(c, d, f);
        gfMul(a, c, gf121665);
        gfAdd(a, a, d);
        gfMul(c, c, a);
        gfMul(a, d, f);
        gfMul(d, b, x);
        gfSq(b, e);
        sel25519(a, b, r);
        sel25519(c, d, r);
    }
    gfInv(c, c);
    gfMul(a, a, c);
    pack25519(q, a);
    secureZero(z);
}

// Ed25519 extended homogeneous coordinates (X, Y, Z, T).
struct EdPoint {
    gf x{};
    gf y{};
    gf z{};
    gf t{};
};

void edAdd(EdPoint& p, const EdPoint& q) noexcept {
    gf a{}, b{}, c{}, d{}, t{}, e{}, f{}, g{}, h{};
    gfSub(a, p.y, p.x);
    gfSub(t, q.y, q.x);
    gfMul(a, a, t);
    gfAdd(b, p.x, p.y);
    gfAdd(t, q.x, q.y);
    gfMul(b, b, t);
    gfMul(c, p.t, q.t);
    gfMul(c, c, gfD2);
    gfMul(d, p.z, q.z);
    gfAdd(d, d, d);
    gfSub(e, b, a);
    gfSub(f, d, c);
    gfAdd(g, d, c);
    gfAdd(h, b, a);

    gfMul(p.x, e, f);
    gfMul(p.y, h, g);
    gfMul(p.z, g, f);
    gfMul(p.t, e, h);
}

void edCswap(EdPoint& p, EdPoint& q, int b) noexcept {
    sel25519(p.x, q.x, b);
    sel25519(p.y, q.y, b);
    sel25519(p.z, q.z, b);
    sel25519(p.t, q.t, b);
}

void edScalarMult(EdPoint& p, const EdPoint& q, const std::uint8_t* s) noexcept {
    p.x = gfZero;
    p.y = gfOne;
    p.z = gfOne;
    p.t = gfZero;
    EdPoint cur = q;
    for (int i = 255; i >= 0; --i) {
        const int b = (s[i / 8] >> (i & 7)) & 1;
        edCswap(p, cur, b);
        edAdd(cur, p);
        edAdd(p, p);
        edCswap(p, cur, b);
    }
}

void edScalarMultBase(EdPoint& p, const std::uint8_t* s) noexcept {
    EdPoint base{};
    base.x = gfBaseX;
    base.y = gfBaseY;
    base.z = gfOne;
    gfMul(base.t, gfBaseX, gfBaseY);
    edScalarMult(p, base, s);
}

void edPack(std::uint8_t* r, const EdPoint& p) noexcept {
    gf tx{}, ty{}, zi{};
    gfInv(zi, p.z);
    gfMul(tx, p.x, zi);
    gfMul(ty, p.y, zi);
    pack25519(r, ty);
    r[31] ^= static_cast<std::uint8_t>(par25519(tx) << 7);
}

bool edUnpackNeg(EdPoint& r, const std::uint8_t* p) noexcept {
    // Reject non-canonical y >= 2^255 - 19 per RFC 8032.
    unpack25519(r.y, p);
    std::array<std::uint8_t, 32> canonical{};
    pack25519(canonical.data(), r.y);
    for (int i = 0; i < 31; ++i) {
        if (canonical[i] != p[i]) return false;
    }
    if ((canonical[31] & 0x7f) != (p[31] & 0x7f)) return false;

    r.z = gfOne;
    gf num{}, den{}, chk{}, tmp{};
    gfSq(num, r.y);
    gfMul(den, num, gfD);
    gfSub(num, num, r.z);
    gfAdd(den, r.z, den);

    // Compute x = num * den^3 * (num * den^7)^((p - 5) / 8).
    gfSq(tmp, den);        // den^2
    gfSq(r.x, tmp);        // den^4
    gfMul(r.x, r.x, tmp);  // den^6
    gfMul(r.x, r.x, den);  // den^7
    gfMul(r.x, r.x, num);  // num * den^7

    pow2523(r.x, r.x);
    gfMul(r.x, r.x, num);
    gfMul(r.x, r.x, den);
    gfMul(r.x, r.x, den);
    gfMul(r.x, r.x, den);

    gfSq(chk, r.x);
    gfMul(chk, chk, den);
    if (neq25519(chk, num)) gfMul(r.x, r.x, gfI);

    gfSq(chk, r.x);
    gfMul(chk, chk, den);
    if (neq25519(chk, num)) return false;

    const int sign = p[31] >> 7;
    std::array<std::uint8_t, 32> xBytes{};
    pack25519(xBytes.data(), r.x);
    bool xIsZero = true;
    for (auto b : xBytes) {
        if (b != 0) { xIsZero = false; break; }
    }
    if (xIsZero && sign == 1) return false;

    if (par25519(r.x) == sign) gfSub(r.x, gfZero, r.x);
    gfMul(r.t, r.x, r.y);
    return true;
}

constexpr std::array<std::uint64_t, 32> kEdL{
    0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58,
    0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10
};

bool isCanonicalScalar(std::span<const std::uint8_t, 32> s) noexcept {
    for (int i = 31; i >= 0; --i) {
        if (s[i] < kEdL[i]) return true;
        if (s[i] > kEdL[i]) return false;
    }
    return false; // equal to L
}

void reduceModL(std::uint8_t* r, std::array<std::int64_t, 64>& x) noexcept {
    for (int i = 63; i >= 32; --i) {
        std::int64_t carry = 0;
        for (int j = i - 32, k = i - 12; j < k; ++j) {
            x[j] += carry - 16 * x[i] * static_cast<std::int64_t>(kEdL[j - (i - 32)]);
            carry = (x[j] + 128) >> 8;
            x[j] -= carry << 8;
        }
        x[i - 12] += carry;
        x[i] = 0;
    }
    std::int64_t carry = 0;
    for (int j = 0; j < 32; ++j) {
        x[j] += carry - (x[31] >> 4) * static_cast<std::int64_t>(kEdL[j]);
        carry = x[j] >> 8;
        x[j] &= 255;
    }
    for (int j = 0; j < 32; ++j) {
        x[j] -= carry * static_cast<std::int64_t>(kEdL[j]);
    }
    for (int i = 0; i < 32; ++i) {
        x[i + 1] += x[i] >> 8;
        r[i] = static_cast<std::uint8_t>(x[i] & 255);
    }
}

void modL(std::uint8_t* r, const std::uint8_t* in64) noexcept {
    std::array<std::int64_t, 64> x{};
    for (int i = 0; i < 64; ++i) x[i] = static_cast<std::int64_t>(in64[i]);
    reduceModL(r, x);
}

// ---------------- BigInt for SRP-3072 ----------------

// RFC 5054 Appendix A 3072-bit safe prime N (384 bytes, big-endian).
constexpr std::string_view kSrpN =
    "FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA6"
    "3B139B22514A08798E3404DDEF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C245"
    "E485B576625E7EC6F44C42E9A637ED6B0BFF5CB6F406B7EDEE386BFB5A899FA5AE9F2411"
    "7C4B1FE649286651ECE45B3DC2007CB8A163BF0598DA48361C55D39A69163FA8FD24CF5F"
    "83655D23DCA3AD961C62F356208552BB9ED529077096966D670C354E4ABC9804F1746C08"
    "CA18217C32905E462E36CE3BE39E772C180E86039B2783A2EC07A28FB5C55DF06F4C52C9"
    "DE2BCBF6955817183995497CEA956AE515D2261898FA051015728E5A8AAAC42DAD33170D"
    "04507A33A85521ABDF1CBA64ECFB850458DBEF0A8AEA71575D060C7DB3970F85A6E1E4C7"
    "ABF5AE8CDB0933D71E8C94E04A25619DCEE3D2261AD2EE6BF12FFA06D98A0864D8760273"
    "3EC86A64521F2B18177B200CBBE117577A615D6C770988C0BAD946E208E24FA074E5AB31"
    "43DB5BFCE0FD108E4B82D120A93AD2CAFFFFFFFFFFFFFFFF";

struct BigUint {
    // Little-endian 32-bit limbs.
    std::vector<std::uint32_t> limbs;

    void trim() noexcept {
        while (!limbs.empty() && limbs.back() == 0) limbs.pop_back();
    }

    bool isZero() const noexcept { return limbs.empty(); }

    static BigUint fromU32(std::uint32_t v) {
        BigUint r;
        if (v) r.limbs.push_back(v);
        return r;
    }

    static BigUint fromBe(std::span<const std::uint8_t> bytes) {
        BigUint r;
        std::size_t first = 0;
        while (first < bytes.size() && bytes[first] == 0) ++first;
        if (first == bytes.size()) return r;
        const std::size_t n = bytes.size() - first;
        r.limbs.resize((n + 3) / 4, 0);
        for (std::size_t i = 0; i < n; ++i) {
            const std::uint8_t b = bytes[bytes.size() - 1 - i];
            r.limbs[i / 4] |= static_cast<std::uint32_t>(b) << ((i % 4) * 8);
        }
        r.trim();
        return r;
    }

    static BigUint fromHex(std::string_view hex) {
        Bytes raw;
        raw.reserve(hex.size() / 2);
        auto nibble = [](char c) -> std::uint8_t {
            if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
            if (c >= 'a' && c <= 'f') return static_cast<std::uint8_t>(c - 'a' + 10);
            if (c >= 'A' && c <= 'F') return static_cast<std::uint8_t>(c - 'A' + 10);
            return 0;
        };
        for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
            raw.push_back(static_cast<std::uint8_t>((nibble(hex[i]) << 4) | nibble(hex[i + 1])));
        }
        return fromBe(raw);
    }

    Bytes toMinimalBe() const {
        if (limbs.empty()) return {0};
        Bytes out;
        out.reserve(limbs.size() * 4);
        bool started = false;
        for (std::size_t i = limbs.size(); i-- > 0;) {
            for (int shift = 24; shift >= 0; shift -= 8) {
                const auto b = static_cast<std::uint8_t>((limbs[i] >> shift) & 0xff);
                if (!started && b == 0) continue;
                started = true;
                out.push_back(b);
            }
        }
        if (out.empty()) out.push_back(0);
        return out;
    }

    Bytes toPaddedBe(std::size_t width) const {
        auto min = toMinimalBe();
        if (min.size() >= width) return min;
        Bytes out(width - min.size(), 0);
        out.insert(out.end(), min.begin(), min.end());
        return out;
    }

    std::size_t bitLength() const noexcept {
        if (limbs.empty()) return 0;
        return (limbs.size() - 1) * 32 + (32 - std::countl_zero(limbs.back()));
    }

    bool bit(std::size_t idx) const noexcept {
        const std::size_t w = idx / 32;
        if (w >= limbs.size()) return false;
        return ((limbs[w] >> (idx % 32)) & 1u) != 0;
    }

    static int cmp(const BigUint& a, const BigUint& b) noexcept {
        if (a.limbs.size() != b.limbs.size()) return a.limbs.size() < b.limbs.size() ? -1 : 1;
        for (std::size_t i = a.limbs.size(); i-- > 0;) {
            if (a.limbs[i] != b.limbs[i]) return a.limbs[i] < b.limbs[i] ? -1 : 1;
        }
        return 0;
    }

    static BigUint add(const BigUint& a, const BigUint& b) {
        const std::size_t n = std::max(a.limbs.size(), b.limbs.size());
        BigUint r;
        r.limbs.resize(n + 1, 0);
        std::uint64_t carry = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const std::uint64_t av = i < a.limbs.size() ? a.limbs[i] : 0;
            const std::uint64_t bv = i < b.limbs.size() ? b.limbs[i] : 0;
            const std::uint64_t sum = av + bv + carry;
            r.limbs[i] = static_cast<std::uint32_t>(sum);
            carry = sum >> 32;
        }
        r.limbs[n] = static_cast<std::uint32_t>(carry);
        r.trim();
        return r;
    }

    // Assumes a >= b.
    static BigUint sub(const BigUint& a, const BigUint& b) {
        BigUint r;
        r.limbs.resize(a.limbs.size(), 0);
        std::int64_t borrow = 0;
        for (std::size_t i = 0; i < a.limbs.size(); ++i) {
            const std::int64_t av = a.limbs[i];
            const std::int64_t bv = i < b.limbs.size() ? b.limbs[i] : 0;
            std::int64_t diff = av - bv - borrow;
            if (diff < 0) {
                diff += (1LL << 32);
                borrow = 1;
            } else {
                borrow = 0;
            }
            r.limbs[i] = static_cast<std::uint32_t>(diff);
        }
        r.trim();
        return r;
    }

    static BigUint mul(const BigUint& a, const BigUint& b) {
        if (a.isZero() || b.isZero()) return {};
        BigUint r;
        r.limbs.assign(a.limbs.size() + b.limbs.size(), 0);
        for (std::size_t i = 0; i < a.limbs.size(); ++i) {
            std::uint64_t carry = 0;
            const std::uint64_t av = a.limbs[i];
            for (std::size_t j = 0; j < b.limbs.size(); ++j) {
                const std::uint64_t prod = av * b.limbs[j] + r.limbs[i + j] + carry;
                r.limbs[i + j] = static_cast<std::uint32_t>(prod);
                carry = prod >> 32;
            }
            r.limbs[i + b.limbs.size()] += static_cast<std::uint32_t>(carry);
        }
        r.trim();
        return r;
    }

    static BigUint shlBits(const BigUint& a, std::size_t bits) {
        if (a.isZero() || bits == 0) return a;
        const std::size_t wordShift = bits / 32;
        const unsigned bitShift = static_cast<unsigned>(bits % 32);
        BigUint r;
        r.limbs.assign(a.limbs.size() + wordShift + 1, 0);
        if (bitShift == 0) {
            std::copy(a.limbs.begin(), a.limbs.end(), r.limbs.begin() + wordShift);
        } else {
            std::uint32_t carry = 0;
            for (std::size_t i = 0; i < a.limbs.size(); ++i) {
                const std::uint64_t v = (static_cast<std::uint64_t>(a.limbs[i]) << bitShift) | carry;
                r.limbs[i + wordShift] = static_cast<std::uint32_t>(v);
                carry = static_cast<std::uint32_t>(v >> 32);
            }
            r.limbs[a.limbs.size() + wordShift] = carry;
        }
        r.trim();
        return r;
    }

    // Knuth Algorithm D (base 2^32) for fast modular reduction.
    static BigUint mod(const BigUint& a, const BigUint& m) {
        if (cmp(a, m) < 0) return a;
        if (m.limbs.size() == 1) {
            const std::uint64_t d = m.limbs[0];
            std::uint64_t rem = 0;
            for (std::size_t i = a.limbs.size(); i-- > 0;) {
                rem = ((rem << 32) | a.limbs[i]) % d;
            }
            return fromU32(static_cast<std::uint32_t>(rem));
        }

        const unsigned shift = static_cast<unsigned>(std::countl_zero(m.limbs.back()));
        BigUint v = shlBits(m, shift);
        BigUint u = shlBits(a, shift);
        const std::size_t n = v.limbs.size();
        if (u.limbs.size() < n + 1) {
            u.limbs.resize(n + 1, 0);
        } else {
            u.limbs.push_back(0);
        }
        const std::size_t mLimbs = u.limbs.size() - n;
        const std::uint64_t vn1 = v.limbs[n - 1];
        const std::uint64_t vn2 = v.limbs[n - 2];
        constexpr std::uint64_t base = 1ULL << 32;

        for (std::size_t j = mLimbs; j-- > 0;) {
            const std::uint64_t num = (static_cast<std::uint64_t>(u.limbs[j + n]) << 32) |
                                      u.limbs[j + n - 1];
            std::uint64_t qhat = num / vn1;
            std::uint64_t rhat = num % vn1;
            while (qhat >= base || (qhat * vn2 > ((rhat << 32) | u.limbs[j + n - 2]))) {
                --qhat;
                rhat += vn1;
                if (rhat >= base) break;
            }

            std::int64_t borrow = 0;
            for (std::size_t i = 0; i < n; ++i) {
                const std::uint64_t p = qhat * v.limbs[i];
                const std::int64_t t = static_cast<std::int64_t>(u.limbs[j + i]) -
                                       static_cast<std::int64_t>(p & 0xffffffffULL) - borrow;
                u.limbs[j + i] = static_cast<std::uint32_t>(t);
                borrow = static_cast<std::int64_t>(p >> 32) - (t >> 32);
            }
            const std::int64_t t = static_cast<std::int64_t>(u.limbs[j + n]) - borrow;
            u.limbs[j + n] = static_cast<std::uint32_t>(t);
            if (t < 0) {
                std::uint64_t carry = 0;
                for (std::size_t i = 0; i < n; ++i) {
                    const std::uint64_t sum = static_cast<std::uint64_t>(u.limbs[j + i]) + v.limbs[i] + carry;
                    u.limbs[j + i] = static_cast<std::uint32_t>(sum);
                    carry = sum >> 32;
                }
                u.limbs[j + n] += static_cast<std::uint32_t>(carry);
            }
        }

        u.limbs.resize(n);
        // Right shift by `shift` bits.
        if (shift > 0) {
            for (std::size_t i = 0; i < n; ++i) {
                std::uint32_t low = u.limbs[i] >> shift;
                std::uint32_t high = (i + 1 < n) ? (u.limbs[i + 1] << (32 - shift)) : 0;
                u.limbs[i] = low | high;
            }
        }
        u.trim();
        return u;
    }

    static BigUint addMod(const BigUint& a, const BigUint& b, const BigUint& m) {
        BigUint s = add(a, b);
        if (cmp(s, m) >= 0) s = mod(s, m);
        return s;
    }

    static BigUint subMod(const BigUint& a, const BigUint& b, const BigUint& m) {
        const BigUint ar = cmp(a, m) >= 0 ? mod(a, m) : a;
        const BigUint br = cmp(b, m) >= 0 ? mod(b, m) : b;
        if (cmp(ar, br) >= 0) return sub(ar, br);
        return sub(add(ar, m), br);
    }

    static BigUint mulMod(const BigUint& a, const BigUint& b, const BigUint& m) {
        return mod(mul(a, b), m);
    }

    static BigUint powMod(const BigUint& base, const BigUint& exp, const BigUint& m) {
        BigUint res = fromU32(1);
        BigUint cur = mod(base, m);
        const std::size_t bits = exp.bitLength();
        for (std::size_t i = 0; i < bits; ++i) {
            if (exp.bit(i)) res = mulMod(res, cur, m);
            if (i + 1 < bits) cur = mulMod(cur, cur, m);
        }
        return res;
    }
};

const BigUint& srpPrimeN() {
    static const BigUint n = BigUint::fromHex(kSrpN);
    return n;
}

const BigUint& srpGeneratorG() {
    static const BigUint g = BigUint::fromU32(5);
    return g;
}

const BigUint& srpMultiplierK() {
    static const BigUint k = [] {
        const auto& n = srpPrimeN();
        const auto& g = srpGeneratorG();
        Bytes buf = n.toMinimalBe();
        const Bytes padG = g.toPaddedBe(384);
        buf.insert(buf.end(), padG.begin(), padG.end());
        const auto digest = sha512(buf);
        return digest ? BigUint::fromBe(*digest) : BigUint{};
    }();
    return k;
}

std::optional<BigUint> srpPasswordHashX(
    std::string_view username, std::string_view password, std::span<const std::uint8_t> salt) {
    Bytes inner;
    inner.reserve(username.size() + 1 + password.size());
    inner.insert(inner.end(), username.begin(), username.end());
    inner.push_back(':');
    inner.insert(inner.end(), password.begin(), password.end());
    const auto hInner = sha512(inner);
    secureZero(inner);
    if (!hInner) return std::nullopt;

    Bytes outer;
    outer.reserve(salt.size() + hInner->size());
    outer.insert(outer.end(), salt.begin(), salt.end());
    outer.insert(outer.end(), hInner->begin(), hInner->end());
    const auto hOuter = sha512(outer);
    secureZero(outer);
    if (!hOuter) return std::nullopt;
    return BigUint::fromBe(*hOuter);
}

std::optional<Bytes> srpSessionProofM1(
    std::string_view username,
    std::span<const std::uint8_t> salt,
    const BigUint& clientPub,
    const BigUint& serverPub,
    std::span<const std::uint8_t> key) {
    const auto& n = srpPrimeN();
    const auto& g = srpGeneratorG();
    const auto hn = sha512(n.toMinimalBe());
    const auto hg = sha512(g.toMinimalBe());
    const auto hi = sha512(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(username.data()), username.size()));
    if (!hn || !hg || !hi) return std::nullopt;

    std::array<std::uint8_t, 64> xorBytes{};
    for (std::size_t i = 0; i < 64; ++i) xorBytes[i] = (*hn)[i] ^ (*hg)[i];

    const Bytes xorMin = BigUint::fromBe(xorBytes).toMinimalBe();
    const Bytes hiMin = BigUint::fromBe(*hi).toMinimalBe();
    const Bytes aMin = clientPub.toMinimalBe();
    const Bytes bMin = serverPub.toMinimalBe();

    Bytes buf;
    buf.reserve(xorMin.size() + hiMin.size() + salt.size() + aMin.size() + bMin.size() + key.size());
    buf.insert(buf.end(), xorMin.begin(), xorMin.end());
    buf.insert(buf.end(), hiMin.begin(), hiMin.end());
    buf.insert(buf.end(), salt.begin(), salt.end());
    buf.insert(buf.end(), aMin.begin(), aMin.end());
    buf.insert(buf.end(), bMin.begin(), bMin.end());
    buf.insert(buf.end(), key.begin(), key.end());

    const auto m1 = sha512(buf);
    secureZero(buf);
    if (!m1) return std::nullopt;
    return Bytes(m1->begin(), m1->end());
}

std::optional<Bytes> srpServerProofM2(
    const BigUint& clientPub,
    std::span<const std::uint8_t> m1,
    std::span<const std::uint8_t> key) {
    const Bytes aMin = clientPub.toMinimalBe();
    Bytes buf;
    buf.reserve(aMin.size() + m1.size() + key.size());
    buf.insert(buf.end(), aMin.begin(), aMin.end());
    buf.insert(buf.end(), m1.begin(), m1.end());
    buf.insert(buf.end(), key.begin(), key.end());
    const auto m2 = sha512(buf);
    secureZero(buf);
    if (!m2) return std::nullopt;
    return Bytes(m2->begin(), m2->end());
}

} // namespace

void secureZero(std::span<std::uint8_t> data) noexcept {
    if (!data.empty()) SecureZeroMemory(data.data(), data.size());
}

bool constantTimeEqual(
    std::span<const std::uint8_t> a, std::span<const std::uint8_t> b) noexcept {
    if (a.size() != b.size()) return false;
    unsigned diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i) diff |= a[i] ^ b[i];
    return diff == 0;
}

bool randomBytes(std::span<std::uint8_t> out) noexcept {
    if (out.empty()) return true;
    return BCryptGenRandom(nullptr, out.data(), static_cast<ULONG>(out.size()),
                           BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}

std::optional<std::array<std::uint8_t, 20>> sha1(std::span<const std::uint8_t> data) noexcept {
    return cngHash<20>(BCRYPT_SHA1_ALGORITHM, data);
}

std::optional<std::array<std::uint8_t, 32>> sha256(std::span<const std::uint8_t> data) noexcept {
    return cngHash<32>(BCRYPT_SHA256_ALGORITHM, data);
}

std::optional<std::array<std::uint8_t, 48>> sha384(std::span<const std::uint8_t> data) noexcept {
    return cngHash<48>(BCRYPT_SHA384_ALGORITHM, data);
}

std::optional<std::array<std::uint8_t, 64>> sha512(std::span<const std::uint8_t> data) noexcept {
    return cngHash<64>(BCRYPT_SHA512_ALGORITHM, data);
}

std::optional<std::array<std::uint8_t, 20>> hmacSha1(
    std::span<const std::uint8_t> key, std::span<const std::uint8_t> data) noexcept {
    return cngHmac<20>(BCRYPT_SHA1_ALGORITHM, key, data);
}

std::optional<std::array<std::uint8_t, 32>> hmacSha256(
    std::span<const std::uint8_t> key, std::span<const std::uint8_t> data) noexcept {
    return cngHmac<32>(BCRYPT_SHA256_ALGORITHM, key, data);
}

std::optional<std::array<std::uint8_t, 48>> hmacSha384(
    std::span<const std::uint8_t> key, std::span<const std::uint8_t> data) noexcept {
    return cngHmac<48>(BCRYPT_SHA384_ALGORITHM, key, data);
}

std::optional<std::array<std::uint8_t, 64>> hmacSha512(
    std::span<const std::uint8_t> key, std::span<const std::uint8_t> data) noexcept {
    return cngHmac<64>(BCRYPT_SHA512_ALGORITHM, key, data);
}

std::optional<Bytes> hkdfSha512(
    std::span<const std::uint8_t> salt,
    std::span<const std::uint8_t> ikm,
    std::span<const std::uint8_t> info,
    std::size_t outLen) noexcept {
    if (outLen > 255 * 64) return std::nullopt;
    if (outLen == 0) return Bytes{};

    std::array<std::uint8_t, 64> zeroSalt{};
    const auto effectiveSalt = salt.empty() ? std::span<const std::uint8_t>(zeroSalt) : salt;
    auto prk = hmacSha512(effectiveSalt, ikm);
    if (!prk) return std::nullopt;

    Bytes okm;
    okm.reserve(outLen);
    std::array<std::uint8_t, 64> prev{};
    std::size_t prevLen = 0;
    std::uint8_t counter = 1;
    Bytes input;
    while (okm.size() < outLen) {
        input.clear();
        input.insert(input.end(), prev.begin(), prev.begin() + prevLen);
        input.insert(input.end(), info.begin(), info.end());
        input.push_back(counter++);
        auto t = hmacSha512(*prk, input);
        secureZero(input);
        if (!t) {
            secureZero(*prk);
            secureZero(prev);
            secureZero(okm);
            return std::nullopt;
        }
        prev = *t;
        prevLen = prev.size();
        const std::size_t take = std::min<std::size_t>(prevLen, outLen - okm.size());
        okm.insert(okm.end(), prev.begin(), prev.begin() + take);
    }
    secureZero(*prk);
    secureZero(prev);
    return okm;
}

std::optional<Bytes> hkdfExpandSha256(
    std::span<const std::uint8_t, 32> prk,
    std::span<const std::uint8_t> info,
    std::size_t outLen) noexcept {
    if (outLen == 0 || outLen > 255 * 32) return std::nullopt;
    Bytes okm, input;
    std::array<std::uint8_t, 32> prev{};
    for (std::uint8_t counter = 1; okm.size() < outLen; ++counter) {
        input.clear();
        if (counter > 1) input.insert(input.end(), prev.begin(), prev.end());
        input.insert(input.end(), info.begin(), info.end());
        input.push_back(counter);
        const auto block = hmacSha256(prk, input);
        secureZero(input);
        if (!block) {
            secureZero(okm);
            return std::nullopt;
        }
        prev = *block;
        okm.insert(okm.end(), prev.begin(),
                   prev.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(prev.size(), outLen - okm.size())));
    }
    secureZero(prev);
    return okm;
}

namespace {
constexpr std::size_t kGcmTag = 16;

std::optional<Bytes> aes128Gcm(
    bool encrypt,
    std::span<const std::uint8_t, 16> key,
    std::span<const std::uint8_t, 12> nonce,
    std::span<const std::uint8_t> aad,
    std::span<const std::uint8_t> input) noexcept {
    if (!encrypt && input.size() < kGcmTag) return std::nullopt;
    AlgHandle alg(BCRYPT_AES_ALGORITHM, 0);
    if (!alg.h) return std::nullopt;
    if (BCryptSetProperty(alg.h, BCRYPT_CHAINING_MODE,
                          reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
                          sizeof(BCRYPT_CHAIN_MODE_GCM), 0) != 0) {
        return std::nullopt;
    }
    KeyHandle hKey;
    if (BCryptGenerateSymmetricKey(alg.h, &hKey.h, nullptr, 0,
                                   const_cast<PUCHAR>(key.data()),
                                   static_cast<ULONG>(key.size()), 0) != 0) {
        return std::nullopt;
    }
    const std::size_t textSize = encrypt ? input.size() : input.size() - kGcmTag;
    std::array<std::uint8_t, kGcmTag> tag{};
    if (!encrypt) std::copy(input.end() - kGcmTag, input.end(), tag.begin());
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = const_cast<PUCHAR>(nonce.data());
    info.cbNonce = static_cast<ULONG>(nonce.size());
    info.pbAuthData = aad.empty() ? nullptr : const_cast<PUCHAR>(aad.data());
    info.cbAuthData = static_cast<ULONG>(aad.size());
    info.pbTag = tag.data();
    info.cbTag = static_cast<ULONG>(tag.size());
    Bytes out(encrypt ? textSize + kGcmTag : textSize);
    ULONG written = 0;
    const auto crypt = encrypt ? BCryptEncrypt : BCryptDecrypt;
    if (crypt(hKey.h, const_cast<PUCHAR>(input.data()), static_cast<ULONG>(textSize), &info,
              nullptr, 0, out.data(), static_cast<ULONG>(textSize), &written, 0) != 0 ||
        written != textSize) {
        secureZero(out);
        return std::nullopt;
    }
    if (encrypt) std::copy(tag.begin(), tag.end(), out.end() - kGcmTag);
    return out;
}
} // namespace

std::optional<Bytes> aes128GcmEncrypt(
    std::span<const std::uint8_t, 16> key,
    std::span<const std::uint8_t, 12> nonce,
    std::span<const std::uint8_t> aad,
    std::span<const std::uint8_t> plaintext) noexcept {
    return aes128Gcm(true, key, nonce, aad, plaintext);
}

std::optional<Bytes> aes128GcmDecrypt(
    std::span<const std::uint8_t, 16> key,
    std::span<const std::uint8_t, 12> nonce,
    std::span<const std::uint8_t> aad,
    std::span<const std::uint8_t> ciphertextWithTag) noexcept {
    return aes128Gcm(false, key, nonce, aad, ciphertextWithTag);
}

std::optional<Bytes> aesCbcEncrypt(
    std::span<const std::uint8_t> key,
    std::span<const std::uint8_t, 16> iv,
    std::span<const std::uint8_t> plaintext) noexcept {
    if ((key.size() != 16 && key.size() != 32) || plaintext.empty() || (plaintext.size() % 16) != 0) {
        return std::nullopt;
    }
    AlgHandle alg(BCRYPT_AES_ALGORITHM, 0);
    if (!alg.h) return std::nullopt;
    if (BCryptSetProperty(alg.h, BCRYPT_CHAINING_MODE,
                          reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_CBC)),
                          sizeof(BCRYPT_CHAIN_MODE_CBC), 0) != 0) {
        return std::nullopt;
    }
    KeyHandle hKey;
    if (BCryptGenerateSymmetricKey(alg.h, &hKey.h, nullptr, 0,
                                   const_cast<PUCHAR>(key.data()),
                                   static_cast<ULONG>(key.size()), 0) != 0) {
        return std::nullopt;
    }
    std::array<std::uint8_t, 16> ivCopy{};
    std::copy(iv.begin(), iv.end(), ivCopy.begin());
    Bytes out(plaintext.size());
    ULONG cbOut = 0;
    const NTSTATUS st = BCryptEncrypt(
        hKey.h,
        const_cast<PUCHAR>(plaintext.data()), static_cast<ULONG>(plaintext.size()),
        nullptr,
        ivCopy.data(), static_cast<ULONG>(ivCopy.size()),
        out.data(), static_cast<ULONG>(out.size()),
        &cbOut, 0);
    secureZero(ivCopy);
    if (st != 0 || cbOut != out.size()) {
        secureZero(out);
        return std::nullopt;
    }
    return out;
}

std::optional<Bytes> aesCbcDecrypt(
    std::span<const std::uint8_t> key,
    std::span<const std::uint8_t, 16> iv,
    std::span<const std::uint8_t> ciphertext) noexcept {
    if ((key.size() != 16 && key.size() != 32) || ciphertext.empty() || (ciphertext.size() % 16) != 0) {
        return std::nullopt;
    }
    AlgHandle alg(BCRYPT_AES_ALGORITHM, 0);
    if (!alg.h) return std::nullopt;
    if (BCryptSetProperty(alg.h, BCRYPT_CHAINING_MODE,
                          reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_CBC)),
                          sizeof(BCRYPT_CHAIN_MODE_CBC), 0) != 0) {
        return std::nullopt;
    }
    KeyHandle hKey;
    if (BCryptGenerateSymmetricKey(alg.h, &hKey.h, nullptr, 0,
                                   const_cast<PUCHAR>(key.data()),
                                   static_cast<ULONG>(key.size()), 0) != 0) {
        return std::nullopt;
    }
    std::array<std::uint8_t, 16> ivCopy{};
    std::copy(iv.begin(), iv.end(), ivCopy.begin());
    Bytes out(ciphertext.size());
    ULONG cbOut = 0;
    const NTSTATUS st = BCryptDecrypt(
        hKey.h,
        const_cast<PUCHAR>(ciphertext.data()), static_cast<ULONG>(ciphertext.size()),
        nullptr,
        ivCopy.data(), static_cast<ULONG>(ivCopy.size()),
        out.data(), static_cast<ULONG>(out.size()),
        &cbOut, 0);
    secureZero(ivCopy);
    if (st != 0 || cbOut != out.size()) {
        secureZero(out);
        return std::nullopt;
    }
    return out;
}

std::optional<Bytes> chacha20Poly1305Encrypt(
    std::span<const std::uint8_t, 32> key,
    std::span<const std::uint8_t, 12> nonce,
    std::span<const std::uint8_t> aad,
    std::span<const std::uint8_t> plaintext) noexcept {
    auto block0 = chacha20Block(key, 0, nonce);
    std::array<std::uint8_t, 32> otk{};
    std::copy_n(block0.begin(), 32, otk.begin());
    secureZero(block0);

    Bytes out(plaintext.size() + 16);
    if (!plaintext.empty()) {
        chacha20Xor(key, 1, nonce, plaintext, std::span(out).first(plaintext.size()));
    }
    const auto tag = computeAeadTag(otk, aad, std::span(out).first(plaintext.size()));
    secureZero(otk);
    std::copy(tag.begin(), tag.end(), out.begin() + plaintext.size());
    return out;
}

std::optional<Bytes> chacha20Poly1305Decrypt(
    std::span<const std::uint8_t, 32> key,
    std::span<const std::uint8_t, 12> nonce,
    std::span<const std::uint8_t> aad,
    std::span<const std::uint8_t> ciphertextWithTag) noexcept {
    if (ciphertextWithTag.size() < 16) return std::nullopt;
    const auto ct = ciphertextWithTag.first(ciphertextWithTag.size() - 16);
    const auto tag = ciphertextWithTag.last(16);

    auto block0 = chacha20Block(key, 0, nonce);
    std::array<std::uint8_t, 32> otk{};
    std::copy_n(block0.begin(), 32, otk.begin());
    secureZero(block0);

    const auto expectedTag = computeAeadTag(otk, aad, ct);
    secureZero(otk);
    if (!constantTimeEqual(expectedTag, tag)) return std::nullopt;

    Bytes out(ct.size());
    if (!ct.empty()) {
        chacha20Xor(key, 1, nonce, ct, out);
    }
    return out;
}

bool x25519GenerateKeypair(
    std::span<std::uint8_t, 32> privateKeyOut,
    std::span<std::uint8_t, 32> publicKeyOut) noexcept {
    if (!randomBytes(privateKeyOut)) return false;
    privateKeyOut[0] &= 248;
    privateKeyOut[31] = (privateKeyOut[31] & 127) | 64;
    x25519PublicFromPrivate(privateKeyOut, publicKeyOut);
    return true;
}

void x25519PublicFromPrivate(
    std::span<const std::uint8_t, 32> privateKey,
    std::span<std::uint8_t, 32> publicKeyOut) noexcept {
    static constexpr std::array<std::uint8_t, 32> kBasepoint{9};
    scalarMultX25519(publicKeyOut.data(), privateKey.data(), kBasepoint.data());
}

bool x25519SharedSecret(
    std::span<const std::uint8_t, 32> privateKey,
    std::span<const std::uint8_t, 32> peerPublicKey,
    std::span<std::uint8_t, 32> sharedSecretOut) noexcept {
    scalarMultX25519(sharedSecretOut.data(), privateKey.data(), peerPublicKey.data());
    std::uint8_t any = 0;
    for (auto b : sharedSecretOut) any |= b;
    return any != 0;
}

bool ed25519GenerateKeypair(
    std::span<std::uint8_t, 32> seedOut,
    std::span<std::uint8_t, 32> publicKeyOut) noexcept {
    if (!randomBytes(seedOut)) return false;
    return ed25519PublicFromSeed(seedOut, publicKeyOut);
}

bool ed25519PublicFromSeed(
    std::span<const std::uint8_t, 32> seed,
    std::span<std::uint8_t, 32> publicKeyOut) noexcept {
    auto d = sha512(seed);
    if (!d) return false;
    (*d)[0] &= 248;
    (*d)[31] = ((*d)[31] & 127) | 64;
    EdPoint p{};
    edScalarMultBase(p, d->data());
    edPack(publicKeyOut.data(), p);
    secureZero(*d);
    return true;
}

bool ed25519Sign(
    std::span<const std::uint8_t, 32> seed,
    std::span<const std::uint8_t> message,
    std::span<std::uint8_t, 64> signatureOut) noexcept {
    auto d = sha512(seed);
    if (!d) return false;
    (*d)[0] &= 248;
    (*d)[31] = ((*d)[31] & 127) | 64;

    EdPoint p{};
    edScalarMultBase(p, d->data());
    std::array<std::uint8_t, 32> pk{};
    edPack(pk.data(), p);

    Bytes rInput;
    rInput.reserve(32 + message.size());
    rInput.insert(rInput.end(), d->begin() + 32, d->end());
    rInput.insert(rInput.end(), message.begin(), message.end());
    auto rHash = sha512(rInput);
    secureZero(rInput);
    if (!rHash) {
        secureZero(*d);
        return false;
    }

    std::array<std::uint8_t, 32> rScalar{};
    modL(rScalar.data(), rHash->data());
    secureZero(*rHash);

    EdPoint rPoint{};
    edScalarMultBase(rPoint, rScalar.data());
    edPack(signatureOut.data(), rPoint);

    Bytes hInput;
    hInput.reserve(64 + message.size());
    hInput.insert(hInput.end(), signatureOut.begin(), signatureOut.begin() + 32);
    hInput.insert(hInput.end(), pk.begin(), pk.end());
    hInput.insert(hInput.end(), message.begin(), message.end());
    auto hHash = sha512(hInput);
    secureZero(hInput);
    if (!hHash) {
        secureZero(*d);
        secureZero(rScalar);
        return false;
    }

    std::array<std::uint8_t, 32> kScalar{};
    modL(kScalar.data(), hHash->data());
    secureZero(*hHash);

    std::array<std::int64_t, 64> x{};
    for (int i = 0; i < 32; ++i) x[i] = static_cast<std::int64_t>(rScalar[i]);
    for (int i = 0; i < 32; ++i) {
        for (int j = 0; j < 32; ++j) {
            x[i + j] += static_cast<std::int64_t>(kScalar[i]) * static_cast<std::int64_t>((*d)[j]);
        }
    }
    reduceModL(signatureOut.data() + 32, x);
    secureZero(*d);
    secureZero(rScalar);
    secureZero(kScalar);
    return true;
}

bool ed25519Verify(
    std::span<const std::uint8_t, 32> publicKey,
    std::span<const std::uint8_t> message,
    std::span<const std::uint8_t, 64> signature) noexcept {
    if (!isCanonicalScalar(signature.last<32>())) return false;

    EdPoint aPoint{};
    if (!edUnpackNeg(aPoint, publicKey.data())) return false;

    EdPoint rExpected{};
    if (!edUnpackNeg(rExpected, signature.data())) return false;

    Bytes hInput;
    hInput.reserve(64 + message.size());
    hInput.insert(hInput.end(), signature.begin(), signature.begin() + 32);
    hInput.insert(hInput.end(), publicKey.begin(), publicKey.end());
    hInput.insert(hInput.end(), message.begin(), message.end());
    auto hHash = sha512(hInput);
    if (!hHash) return false;

    std::array<std::uint8_t, 32> kScalar{};
    modL(kScalar.data(), hHash->data());

    // Verify S*B == R + k*A, equivalently S*B + k*(-A) == R.
    EdPoint p{}, q{};
    edScalarMult(p, aPoint, kScalar.data());
    edScalarMultBase(q, signature.data() + 32);
    edAdd(p, q);

    std::array<std::uint8_t, 32> computedR{};
    edPack(computedR.data(), p);
    return constantTimeEqual(computedR, signature.first<32>());
}

// ---------------- SRP-3072 Client & Server ----------------

namespace {
// BoringSSL's M and N: SHA-256 of "edwards25519 point generation seed (M)" and
// "(N)", read as points. RFC 9382 later chose others for this curve. These are
// not in the prime-order group, which is why the password scalar is adjusted.
constexpr std::array<std::uint8_t, 32> kSpakeM{
    0x5a, 0xda, 0x7e, 0x4b, 0xf6, 0xdd, 0xd9, 0xad, 0xb6, 0x62, 0x6d, 0x32, 0x13, 0x1c, 0x6b, 0x5c,
    0x51, 0xa1, 0xe3, 0x47, 0xa3, 0x47, 0x8f, 0x53, 0xcf, 0xcf, 0x44, 0x1b, 0x88, 0xee, 0xd1, 0x2e};
constexpr std::array<std::uint8_t, 32> kSpakeN{
    0x10, 0xe3, 0xdf, 0x0a, 0xe3, 0x7d, 0x8e, 0x7a, 0x99, 0xb5, 0xfe, 0x74, 0xb4, 0x46, 0x72, 0x10,
    0x3d, 0xbd, 0xdc, 0xbd, 0x06, 0xaf, 0x68, 0x0d, 0x71, 0x32, 0x9a, 0x11, 0x69, 0x3b, 0xc7, 0x78};

void edNegate(EdPoint& p) noexcept {
    gfSub(p.x, gfZero, p.x);
    gfSub(p.t, gfZero, p.t);
}

bool edUnpack(EdPoint& r, const std::uint8_t* p) noexcept {
    if (!edUnpackNeg(r, p)) return false;
    edNegate(r);
    return true;
}
} // namespace

bool Spake2Ed25519::init(
    Role role, std::span<const std::uint8_t> myName, std::span<const std::uint8_t> theirName,
    std::span<const std::uint8_t> password, std::span<const std::uint8_t> fixedPrivate64) noexcept {
    ready_ = false;
    role_ = role;
    myName_.assign(myName.begin(), myName.end());
    theirName_.assign(theirName.begin(), theirName.end());

    std::array<std::uint8_t, 64> secret{};
    if (fixedPrivate64.empty()) {
        if (!randomBytes(secret)) return false;
    } else {
        if (fixedPrivate64.size() != secret.size()) return false;
        std::copy(fixedPrivate64.begin(), fixedPrivate64.end(), secret.begin());
    }
    modL(private_.data(), secret.data());
    secureZero(secret);
    // Multiplying by the cofactor removes any small-order part of the reply.
    unsigned carry = 0;
    for (auto& b : private_) {
        const unsigned v = (static_cast<unsigned>(b) << 3) | carry;
        b = static_cast<std::uint8_t>(v);
        carry = v >> 8;
    }

    const auto hash = sha512(password);
    if (!hash) return false;
    passwordHash_ = *hash;
    modL(passwordScalar_.data(), passwordHash_.data());
    // BoringSSL compatibility: add multiples of the group order until the low
    // three bits are zero, without branching on the password.
    std::array<std::uint32_t, 33> multiple{};
    for (std::size_t i = 0; i < 32; ++i) multiple[i] = static_cast<std::uint32_t>(kEdL[i]);
    for (unsigned bit = 0; bit < 3; ++bit) {
        const std::uint32_t mask = 0u - ((passwordScalar_[0] >> bit) & 1u);
        std::uint32_t c = 0;
        for (std::size_t i = 0; i < 32; ++i) {
            c += passwordScalar_[i] + (multiple[i] & mask);
            passwordScalar_[i] = static_cast<std::uint8_t>(c);
            c >>= 8;
        }
        c = 0;
        for (std::size_t i = 0; i < 32; ++i) {
            c += multiple[i] * 2;
            multiple[i] = c & 0xff;
            c >>= 8;
        }
    }

    EdPoint point{}, base{}, mask{};
    edScalarMultBase(point, private_.data());
    if (!edUnpack(base, role == Role::alice ? kSpakeM.data() : kSpakeN.data())) return false;
    edScalarMult(mask, base, passwordScalar_.data());
    edAdd(point, mask);
    edPack(message_.data(), point);
    ready_ = true;
    return true;
}

std::optional<std::array<std::uint8_t, 64>> Spake2Ed25519::process(
    std::span<const std::uint8_t> theirMessage) noexcept {
    if (!ready_ || theirMessage.size() != 32) return std::nullopt;
    ready_ = false;
    // With -Q* unpacked: -(Q* - w*N) = -Q* + w*N, so the sign is fixed at the end.
    EdPoint point{}, base{}, mask{}, shared{};
    if (!edUnpackNeg(point, theirMessage.data())) return std::nullopt;
    if (!edUnpack(base, role_ == Role::alice ? kSpakeN.data() : kSpakeM.data())) return std::nullopt;
    edScalarMult(mask, base, passwordScalar_.data());
    edAdd(point, mask);
    edScalarMult(shared, point, private_.data());
    edNegate(shared);
    std::array<std::uint8_t, 32> sharedBytes{};
    edPack(sharedBytes.data(), shared);

    Bytes transcript;
    const auto add = [&](std::span<const std::uint8_t> part) {
        std::array<std::uint8_t, 8> size{};
        storeLe64(size.data(), part.size());
        transcript.insert(transcript.end(), size.begin(), size.end());
        transcript.insert(transcript.end(), part.begin(), part.end());
    };
    const bool alice = role_ == Role::alice;
    add(alice ? std::span<const std::uint8_t>(myName_) : theirName_);
    add(alice ? std::span<const std::uint8_t>(theirName_) : myName_);
    add(alice ? std::span<const std::uint8_t>(message_) : theirMessage);
    add(alice ? theirMessage : std::span<const std::uint8_t>(message_));
    add(sharedBytes);
    add(passwordHash_);
    const auto key = sha512(transcript);
    secureZero(transcript);
    secureZero(sharedBytes);
    return key;
}

Spake2Ed25519::~Spake2Ed25519() {
    secureZero(private_);
    secureZero(passwordScalar_);
    secureZero(passwordHash_);
}

bool Srp3072Client::init(
    std::string_view username, std::string_view password,
    std::span<const std::uint8_t> fixedPrivateBe) noexcept {
    try {
        username_ = std::string(username);
        password_ = std::string(password);

        BigUint aPriv;
        if (!fixedPrivateBe.empty()) {
            aPriv = BigUint::fromBe(fixedPrivateBe);
        } else {
            Bytes rnd(128);
            if (!randomBytes(rnd)) return false;
            aPriv = BigUint::fromBe(rnd);
            secureZero(rnd);
        }
        if (aPriv.isZero()) return false;

        const BigUint aPub = BigUint::powMod(srpGeneratorG(), aPriv, srpPrimeN());
        privateKey_ = aPriv.toMinimalBe();
        clientPublic_ = aPub.toMinimalBe();
        return true;
    } catch (...) {
        return false;
    }
}

bool Srp3072Client::processServerReply(
    std::span<const std::uint8_t> salt,
    std::span<const std::uint8_t> serverPublicBe) noexcept {
    try {
        if (salt.empty() || serverPublicBe.empty() || privateKey_.empty()) return false;
        const auto& n = srpPrimeN();
        const auto& g = srpGeneratorG();
        const auto& k = srpMultiplierK();

        const BigUint aPriv = BigUint::fromBe(privateKey_);
        const BigUint aPub = BigUint::fromBe(clientPublic_);
        const BigUint bPub = BigUint::fromBe(serverPublicBe);
        if (BigUint::mod(bPub, n).isZero()) return false;

        // u = H(PAD384(A) || PAD384(B))
        Bytes uBuf = aPub.toPaddedBe(384);
        const Bytes bPad = bPub.toPaddedBe(384);
        uBuf.insert(uBuf.end(), bPad.begin(), bPad.end());
        const auto hu = sha512(uBuf);
        if (!hu) return false;
        const BigUint u = BigUint::fromBe(*hu);
        if (u.isZero()) return false;

        const auto x = srpPasswordHashX(username_, password_, salt);
        if (!x) return false;

        // S = ((B - k * g^x) ^ (a + u*x)) mod N
        const BigUint gx = BigUint::powMod(g, *x, n);
        const BigUint kgx = BigUint::mulMod(k, gx, n);
        const BigUint base = BigUint::subMod(bPub, kgx, n);
        const BigUint exp = BigUint::add(aPriv, BigUint::mul(u, *x));
        const BigUint s = BigUint::powMod(base, exp, n);

        const auto keyDigest = sha512(s.toMinimalBe());
        if (!keyDigest) return false;
        sessionKey_.assign(keyDigest->begin(), keyDigest->end());

        auto m1 = srpSessionProofM1(username_, salt, aPub, bPub, sessionKey_);
        if (!m1) return false;
        clientProof_ = std::move(*m1);

        auto m2 = srpServerProofM2(aPub, clientProof_, sessionKey_);
        if (!m2) return false;
        expectedServerProof_ = std::move(*m2);
        return true;
    } catch (...) {
        return false;
    }
}

bool Srp3072Client::verifyServerProof(std::span<const std::uint8_t> serverProof) const noexcept {
    return !expectedServerProof_.empty() && constantTimeEqual(expectedServerProof_, serverProof);
}

Srp3072Client::~Srp3072Client() {
    secureZero(std::span(reinterpret_cast<std::uint8_t*>(password_.data()), password_.size()));
    secureZero(privateKey_);
    secureZero(sessionKey_);
    secureZero(expectedServerProof_);
}

bool Srp3072Server::init(
    std::string_view username, std::string_view password,
    std::span<const std::uint8_t> salt,
    std::span<const std::uint8_t> fixedPrivateBe) noexcept {
    try {
        username_ = std::string(username);
        salt_.assign(salt.begin(), salt.end());

        const auto& n = srpPrimeN();
        const auto& g = srpGeneratorG();
        const auto& k = srpMultiplierK();

        const auto x = srpPasswordHashX(username_, password, salt_);
        if (!x) return false;
        const BigUint v = BigUint::powMod(g, *x, n);
        verifier_ = v.toMinimalBe();

        BigUint bPriv;
        if (!fixedPrivateBe.empty()) {
            bPriv = BigUint::fromBe(fixedPrivateBe);
        } else {
            Bytes rnd(128);
            if (!randomBytes(rnd)) return false;
            bPriv = BigUint::fromBe(rnd);
            secureZero(rnd);
        }
        if (bPriv.isZero()) return false;
        privateKey_ = bPriv.toMinimalBe();

        const BigUint kv = BigUint::mulMod(k, v, n);
        const BigUint gb = BigUint::powMod(g, bPriv, n);
        const BigUint bPub = BigUint::addMod(kv, gb, n);
        serverPublic_ = bPub.toMinimalBe();
        return true;
    } catch (...) {
        return false;
    }
}

bool Srp3072Server::processClientProof(
    std::span<const std::uint8_t> clientPublicBe,
    std::span<const std::uint8_t> clientProof) noexcept {
    try {
        if (clientPublicBe.empty() || verifier_.empty() || privateKey_.empty()) return false;
        const auto& n = srpPrimeN();
        const BigUint aPub = BigUint::fromBe(clientPublicBe);
        if (BigUint::mod(aPub, n).isZero()) return false;

        const BigUint bPub = BigUint::fromBe(serverPublic_);
        const BigUint bPriv = BigUint::fromBe(privateKey_);
        const BigUint v = BigUint::fromBe(verifier_);

        Bytes uBuf = aPub.toPaddedBe(384);
        const Bytes bPad = bPub.toPaddedBe(384);
        uBuf.insert(uBuf.end(), bPad.begin(), bPad.end());
        const auto hu = sha512(uBuf);
        if (!hu) return false;
        const BigUint u = BigUint::fromBe(*hu);
        if (u.isZero()) return false;

        const BigUint vu = BigUint::powMod(v, u, n);
        const BigUint base = BigUint::mulMod(aPub, vu, n);
        const BigUint s = BigUint::powMod(base, bPriv, n);

        const auto keyDigest = sha512(s.toMinimalBe());
        if (!keyDigest) return false;
        sessionKey_.assign(keyDigest->begin(), keyDigest->end());

        auto expectedM1 = srpSessionProofM1(username_, salt_, aPub, bPub, sessionKey_);
        if (!expectedM1 || !constantTimeEqual(*expectedM1, clientProof)) {
            secureZero(sessionKey_);
            sessionKey_.clear();
            return false;
        }
        auto m2 = srpServerProofM2(aPub, *expectedM1, sessionKey_);
        if (!m2) return false;
        serverProof_ = std::move(*m2);
        return true;
    } catch (...) {
        return false;
    }
}

Srp3072Server::~Srp3072Server() {
    secureZero(verifier_);
    secureZero(privateKey_);
    secureZero(sessionKey_);
}

std::string base64Encode(std::span<const std::uint8_t> data) {
    if (data.empty()) return {};
    constexpr DWORD flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
    DWORD len = 0;
    if (!CryptBinaryToStringA(data.data(), static_cast<DWORD>(data.size()), flags, nullptr, &len)) {
        return {};
    }
    std::string out(len, '\0');
    if (!CryptBinaryToStringA(data.data(), static_cast<DWORD>(data.size()), flags, out.data(), &len)) {
        return {};
    }
    out.resize(len);
    return out;
}

std::optional<Bytes> base64Decode(std::string_view encoded) {
    if (encoded.empty()) return Bytes{};
    constexpr DWORD flags = CRYPT_STRING_BASE64 | CRYPT_STRING_STRICT;
    DWORD len = 0;
    if (!CryptStringToBinaryA(encoded.data(), static_cast<DWORD>(encoded.size()),
                              flags, nullptr, &len, nullptr, nullptr)) {
        return std::nullopt;
    }
    Bytes out(len);
    if (len > 0 &&
        !CryptStringToBinaryA(encoded.data(), static_cast<DWORD>(encoded.size()),
                              flags, out.data(), &len, nullptr, nullptr)) {
        return std::nullopt;
    }
    out.resize(len);
    return out;
}

} // namespace dk::sync::apple::crypto
