#include "AppleTlsPskTunnel.h"
#include "AppleCrypto.h"
#include "AppleJson.h"
#include <algorithm>
#include <chrono>
#include <cstring>

namespace dk::sync::apple {
namespace {

constexpr std::uint8_t kCtChangeCipherSpec = 0x14;
constexpr std::uint8_t kCtAlert = 0x15;
constexpr std::uint8_t kCtHandshake = 0x16;
constexpr std::uint8_t kCtApplicationData = 0x17;

constexpr std::uint8_t kHsClientHello = 0x01;
constexpr std::uint8_t kHsServerHello = 0x02;
constexpr std::uint8_t kHsServerHelloDone = 0x0e;
constexpr std::uint8_t kHsClientKeyExchange = 0x10;
constexpr std::uint8_t kHsFinished = 0x14;

constexpr std::size_t kTlsMaxPlaintext = 16384;
constexpr std::string_view kCdTunnelMagic = "CDTunnel";
constexpr std::uint16_t kDefaultMtu = 16000;

void pushBe16(Bytes& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xff));
    out.push_back(static_cast<std::uint8_t>(v & 0xff));
}

void pushBe24(Bytes& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xff));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xff));
    out.push_back(static_cast<std::uint8_t>(v & 0xff));
}

void pushBe64(Bytes& out, std::uint64_t v) {
    for (int i = 7; i >= 0; --i) out.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xff));
}

Bytes makeTlsRecord(std::uint8_t ct, std::span<const std::uint8_t> payload) {
    Bytes rec;
    rec.reserve(5 + payload.size());
    rec.push_back(ct);
    rec.push_back(0x03);
    rec.push_back(0x03);
    pushBe16(rec, static_cast<std::uint16_t>(payload.size()));
    rec.insert(rec.end(), payload.begin(), payload.end());
    return rec;
}

Bytes makeHandshakeMsg(std::uint8_t msgType, std::span<const std::uint8_t> body) {
    Bytes msg;
    msg.reserve(4 + body.size());
    msg.push_back(msgType);
    pushBe24(msg, static_cast<std::uint32_t>(body.size()));
    msg.insert(msg.end(), body.begin(), body.end());
    return msg;
}

} // namespace

AppleTlsPskTunnel::~AppleTlsPskTunnel() {
    crypto::secureZero(keys_.clientMacKey);
    crypto::secureZero(keys_.serverMacKey);
    crypto::secureZero(keys_.clientWriteKey);
    crypto::secureZero(keys_.serverWriteKey);
    crypto::secureZero(decryptedBuf_);
}

void AppleTlsPskTunnel::close() noexcept {
    connected_ = false;
    stream_.close();
}

namespace {
std::optional<Bytes> prfHmac(
    std::span<const std::uint8_t> key,
    std::span<const std::uint8_t> data,
    bool sha384) {
    if (sha384) {
        auto h = crypto::hmacSha384(key, data);
        if (!h) return std::nullopt;
        return Bytes(h->begin(), h->end());
    }
    auto h = crypto::hmacSha256(key, data);
    if (!h) return std::nullopt;
    return Bytes(h->begin(), h->end());
}

std::optional<Bytes> tlsPrf(
    std::span<const std::uint8_t> secret,
    std::string_view label,
    std::span<const std::uint8_t> seed,
    std::size_t outLen,
    bool sha384) {
    Bytes labelSeed;
    labelSeed.reserve(label.size() + seed.size());
    labelSeed.insert(labelSeed.end(), label.begin(), label.end());
    labelSeed.insert(labelSeed.end(), seed.begin(), seed.end());

    auto a = prfHmac(secret, labelSeed, sha384);
    if (!a) return std::nullopt;

    Bytes out;
    out.reserve(outLen);
    while (out.size() < outLen) {
        Bytes input = *a;
        input.insert(input.end(), labelSeed.begin(), labelSeed.end());
        auto block = prfHmac(secret, input, sha384);
        crypto::secureZero(input);
        if (!block) return std::nullopt;
        out.insert(out.end(), block->begin(), block->end());
        a = prfHmac(secret, *a, sha384);
        if (!a) return std::nullopt;
    }
    out.resize(outLen);
    return out;
}

std::optional<Bytes> computeRecordMac(
    std::span<const std::uint8_t> macKey,
    std::uint64_t seq,
    std::uint8_t ct,
    std::span<const std::uint8_t> plaintext,
    bool sha384) {
    Bytes buf;
    buf.reserve(13 + plaintext.size());
    pushBe64(buf, seq);
    buf.push_back(ct);
    buf.push_back(0x03);
    buf.push_back(0x03);
    pushBe16(buf, static_cast<std::uint16_t>(plaintext.size()));
    buf.insert(buf.end(), plaintext.begin(), plaintext.end());
    if (sha384) {
        auto h = crypto::hmacSha384(macKey, buf);
        if (!h) return std::nullopt;
        return Bytes(h->begin(), h->end());
    }
    auto h = crypto::hmacSha1(macKey, buf);
    if (!h) return std::nullopt;
    return Bytes(h->begin(), h->end());
}
} // namespace

std::optional<Bytes> AppleTlsPskTunnel::encryptRecord(
    const KeyBlock& keys, std::uint64_t seq, std::uint8_t ct,
    std::span<const std::uint8_t> plaintext) {
    const bool sha384 = (keys.suite == CipherSuite::Aes256CbcSha384);
    auto mac = computeRecordMac(keys.clientMacKey, seq, ct, plaintext, sha384);
    if (!mac) return std::nullopt;

    Bytes payload(plaintext.begin(), plaintext.end());
    payload.insert(payload.end(), mac->begin(), mac->end());

    const std::size_t padLen = 16 - (payload.size() % 16);
    payload.insert(payload.end(), padLen, static_cast<std::uint8_t>(padLen - 1));

    std::array<std::uint8_t, 16> iv{};
    if (!crypto::randomBytes(iv)) return std::nullopt;

    auto encrypted = crypto::aesCbcEncrypt(keys.clientWriteKey, iv, payload);
    crypto::secureZero(payload);
    if (!encrypted) return std::nullopt;

    Bytes out;
    out.reserve(16 + encrypted->size());
    out.insert(out.end(), iv.begin(), iv.end());
    out.insert(out.end(), encrypted->begin(), encrypted->end());
    return out;
}

std::optional<Bytes> AppleTlsPskTunnel::decryptRecord(
    const KeyBlock& keys, bool isServer, std::uint64_t seq, std::uint8_t ct,
    std::span<const std::uint8_t> encrypted) {
    if (encrypted.size() < 32 || (encrypted.size() % 16) != 0) return std::nullopt;
    std::array<std::uint8_t, 16> iv{};
    std::copy_n(encrypted.begin(), 16, iv.begin());
    const auto& readKey = isServer ? keys.serverWriteKey : keys.clientWriteKey;
    const auto& macKey = isServer ? keys.serverMacKey : keys.clientMacKey;

    auto decrypted = crypto::aesCbcDecrypt(readKey, iv, encrypted.subspan(16));
    if (!decrypted || decrypted->empty()) return std::nullopt;

    const std::size_t padVal = decrypted->back();
    const std::size_t padTotal = padVal + 1;
    const bool sha384 = (keys.suite == CipherSuite::Aes256CbcSha384);
    const std::size_t macLen = sha384 ? 48 : 20;

    if (padVal >= 16 || padTotal > decrypted->size() || decrypted->size() - padTotal < macLen) {
        crypto::secureZero(*decrypted);
        return std::nullopt;
    }
    unsigned padBad = 0;
    for (std::size_t i = decrypted->size() - padTotal; i < decrypted->size(); ++i) {
        padBad |= (*decrypted)[i] ^ static_cast<std::uint8_t>(padVal);
    }
    if (padBad != 0) {
        crypto::secureZero(*decrypted);
        return std::nullopt;
    }

    const std::size_t contentLen = decrypted->size() - padTotal;
    const std::span<const std::uint8_t> ptSpan(decrypted->data(), contentLen - macLen);
    const std::span<const std::uint8_t> rxMac(decrypted->data() + contentLen - macLen, macLen);

    auto expectedMac = computeRecordMac(macKey, seq, ct, ptSpan, sha384);
    if (!expectedMac || !crypto::constantTimeEqual(rxMac, *expectedMac)) {
        crypto::secureZero(*decrypted);
        return std::nullopt;
    }

    Bytes out(ptSpan.begin(), ptSpan.end());
    crypto::secureZero(*decrypted);
    return out;
}

bool AppleTlsPskTunnel::readTlsRecord(
    std::uint8_t& ct, Bytes& payload, int timeoutMs, bool& timedOut) {
    timedOut = false;
    std::array<std::uint8_t, 5> hdr{};
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    std::size_t off = 0;
    while (off < hdr.size()) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) {
            timedOut = (off == 0);
            return false;
        }
        const auto got = stream_.readSome(std::span(hdr).subspan(off), static_cast<int>(left));
        if (!got) {
            timedOut = (off == 0) && (std::chrono::steady_clock::now() >= deadline);
            return false;
        }
        if (*got == 0) return false; // EOF
        off += *got;
    }

    ct = hdr[0];
    const std::size_t len = (std::size_t(hdr[3]) << 8) | hdr[4];
    if (len > 18432) return false;
    payload.resize(len);
    if (len == 0) return true;
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now()).count();
    if (left <= 0) return false;
    return stream_.readExact(payload, static_cast<int>(left));
}

bool AppleTlsPskTunnel::writeEncryptedRecord(
    std::uint8_t ct, std::span<const std::uint8_t> plaintext, int timeoutMs) {
    auto enc = encryptRecord(keys_, writeSeq_, ct, plaintext);
    if (!enc) return false;
    ++writeSeq_;
    return stream_.writeAll(makeTlsRecord(ct, *enc), timeoutMs);
}

bool AppleTlsPskTunnel::writeAppData(std::span<const std::uint8_t> data, int timeoutMs) {
    std::size_t off = 0;
    while (off < data.size()) {
        const std::size_t chunk = std::min<std::size_t>(kTlsMaxPlaintext, data.size() - off);
        if (!writeEncryptedRecord(kCtApplicationData, data.subspan(off, chunk), timeoutMs)) {
            return false;
        }
        off += chunk;
    }
    return true;
}

bool AppleTlsPskTunnel::readExactDecrypted(
    std::span<std::uint8_t> out, int timeoutMs, bool& timedOut) {
    timedOut = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (decryptedBuf_.size() < out.size()) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) {
            timedOut = decryptedBuf_.empty();
            return false;
        }
        std::uint8_t ct = 0;
        Bytes payload;
        bool recTimedOut = false;
        if (!readTlsRecord(ct, payload, static_cast<int>(left), recTimedOut)) {
            timedOut = recTimedOut && decryptedBuf_.empty();
            return false;
        }
        if (ct == kCtAlert) return false;
        if (ct != kCtApplicationData) return false;
        auto plain = decryptRecord(keys_, true, readSeq_, kCtApplicationData, payload);
        if (!plain) return false;
        ++readSeq_;
        decryptedBuf_.insert(decryptedBuf_.end(), plain->begin(), plain->end());
    }
    std::copy_n(decryptedBuf_.begin(), out.size(), out.begin());
    decryptedBuf_.erase(decryptedBuf_.begin(),
                        decryptedBuf_.begin() + static_cast<std::ptrdiff_t>(out.size()));
    return true;
}

bool AppleTlsPskTunnel::performTlsHandshake(
    std::span<const std::uint8_t> psk, int timeoutMs) {
    if (psk.empty()) return false;
    std::array<std::uint8_t, 32> clientRandom{}, serverRandom{};
    if (!crypto::randomBytes(clientRandom)) return false;

    Bytes chBody;
    chBody.push_back(0x03);
    chBody.push_back(0x03);
    chBody.insert(chBody.end(), clientRandom.begin(), clientRandom.end());
    chBody.push_back(0x00); // session_id len
    pushBe16(chBody, 4);    // 2 cipher suites
    chBody.push_back(0x00); chBody.push_back(0xaf); // TLS_PSK_WITH_AES_256_CBC_SHA384
    chBody.push_back(0x00); chBody.push_back(0x8c); // TLS_PSK_WITH_AES_128_CBC_SHA
    chBody.push_back(0x01); chBody.push_back(0x00); // compression: null

    const Bytes ch = makeHandshakeMsg(kHsClientHello, chBody);
    Bytes transcript = ch;
    if (!stream_.writeAll(makeTlsRecord(kCtHandshake, ch), timeoutMs)) return false;

    std::array<std::uint8_t, 2> selectedCipher{};
    bool sawServerHello = false;
    bool sawServerHelloDone = false;

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    Bytes hsBuf;
    while (!sawServerHelloDone) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) return false;
        std::uint8_t ct = 0;
        Bytes payload;
        bool timedOut = false;
        if (!readTlsRecord(ct, payload, static_cast<int>(left), timedOut)) return false;
        if (ct != kCtHandshake) return false;
        transcript.insert(transcript.end(), payload.begin(), payload.end());
        hsBuf.insert(hsBuf.end(), payload.begin(), payload.end());

        while (hsBuf.size() >= 4) {
            const std::uint8_t msgType = hsBuf[0];
            const std::size_t msgLen =
                (std::size_t(hsBuf[1]) << 16) | (std::size_t(hsBuf[2]) << 8) | hsBuf[3];
            if (hsBuf.size() < 4 + msgLen) break;
            if (msgType == kHsServerHello) {
                if (msgLen < 35) return false;
                std::copy_n(hsBuf.begin() + 6, 32, serverRandom.begin());
                const std::size_t sidLen = hsBuf[38];
                if (msgLen < 35 + sidLen + 2) return false;
                selectedCipher[0] = hsBuf[39 + sidLen];
                selectedCipher[1] = hsBuf[40 + sidLen];
                sawServerHello = true;
            } else if (msgType == kHsServerHelloDone) {
                sawServerHelloDone = true;
            }
            hsBuf.erase(hsBuf.begin(), hsBuf.begin() + static_cast<std::ptrdiff_t>(4 + msgLen));
        }
    }
    if (!sawServerHello || !hsBuf.empty()) return false;

    CipherSuite suite{};
    if (selectedCipher[0] == 0x00 && selectedCipher[1] == 0xaf) {
        suite = CipherSuite::Aes256CbcSha384;
    } else if (selectedCipher[0] == 0x00 && selectedCipher[1] == 0x8c) {
        suite = CipherSuite::Aes128CbcSha;
    } else {
        return false;
    }
    const bool sha384 = (suite == CipherSuite::Aes256CbcSha384);

    // PSK premaster secret (RFC 4279 Section 2)
    Bytes premaster;
    pushBe16(premaster, static_cast<std::uint16_t>(psk.size()));
    premaster.insert(premaster.end(), psk.size(), 0);
    pushBe16(premaster, static_cast<std::uint16_t>(psk.size()));
    premaster.insert(premaster.end(), psk.begin(), psk.end());

    Bytes masterSeed;
    masterSeed.insert(masterSeed.end(), clientRandom.begin(), clientRandom.end());
    masterSeed.insert(masterSeed.end(), serverRandom.begin(), serverRandom.end());
    auto master = tlsPrf(premaster, "master secret", masterSeed, 48, sha384);
    crypto::secureZero(premaster);
    if (!master) return false;

    Bytes keySeed;
    keySeed.insert(keySeed.end(), serverRandom.begin(), serverRandom.end());
    keySeed.insert(keySeed.end(), clientRandom.begin(), clientRandom.end());
    const std::size_t macLen = sha384 ? 48 : 20;
    const std::size_t encLen = sha384 ? 32 : 16;
    auto kb = tlsPrf(*master, "key expansion", keySeed, macLen * 2 + encLen * 2, sha384);
    if (!kb) {
        crypto::secureZero(*master);
        return false;
    }

    keys_.suite = suite;
    std::size_t pos = 0;
    keys_.clientMacKey.assign(kb->begin() + pos, kb->begin() + pos + macLen); pos += macLen;
    keys_.serverMacKey.assign(kb->begin() + pos, kb->begin() + pos + macLen); pos += macLen;
    keys_.clientWriteKey.assign(kb->begin() + pos, kb->begin() + pos + encLen); pos += encLen;
    keys_.serverWriteKey.assign(kb->begin() + pos, kb->begin() + pos + encLen);
    crypto::secureZero(*kb);

    // ClientKeyExchange (empty PSK identity)
    const std::array<std::uint8_t, 2> emptyId{0x00, 0x00};
    const Bytes cke = makeHandshakeMsg(kHsClientKeyExchange, emptyId);
    transcript.insert(transcript.end(), cke.begin(), cke.end());
    if (!stream_.writeAll(makeTlsRecord(kCtHandshake, cke), timeoutMs)) {
        crypto::secureZero(*master);
        return false;
    }

    // ChangeCipherSpec
    const std::array<std::uint8_t, 1> ccs{0x01};
    if (!stream_.writeAll(makeTlsRecord(kCtChangeCipherSpec, ccs), timeoutMs)) {
        crypto::secureZero(*master);
        return false;
    }

    auto hashTranscript = [&](std::span<const std::uint8_t> data) -> std::optional<Bytes> {
        if (sha384) {
            auto d = crypto::sha384(data);
            if (!d) return std::nullopt;
            return Bytes(d->begin(), d->end());
        }
        auto d = crypto::sha256(data);
        if (!d) return std::nullopt;
        return Bytes(d->begin(), d->end());
    };

    const auto th1 = hashTranscript(transcript);
    if (!th1) {
        crypto::secureZero(*master);
        return false;
    }
    const auto clientVd = tlsPrf(*master, "client finished", *th1, 12, sha384);
    if (!clientVd) {
        crypto::secureZero(*master);
        return false;
    }
    const Bytes clientFin = makeHandshakeMsg(kHsFinished, *clientVd);
    transcript.insert(transcript.end(), clientFin.begin(), clientFin.end());

    writeSeq_ = 0;
    if (!writeEncryptedRecord(kCtHandshake, clientFin, timeoutMs)) {
        crypto::secureZero(*master);
        return false;
    }

    bool sawServerCcs = false;
    readSeq_ = 0;
    while (true) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) {
            crypto::secureZero(*master);
            return false;
        }
        std::uint8_t ct = 0;
        Bytes payload;
        bool timedOut = false;
        if (!readTlsRecord(ct, payload, static_cast<int>(left), timedOut)) {
            crypto::secureZero(*master);
            return false;
        }
        if (ct == kCtChangeCipherSpec) {
            sawServerCcs = true;
            continue;
        }
        if (!sawServerCcs || (ct != kCtHandshake && ct != kCtApplicationData)) {
            crypto::secureZero(*master);
            return false;
        }
        auto plain = decryptRecord(keys_, true, readSeq_, kCtHandshake, payload);
        if (!plain || plain->size() != 16 || (*plain)[0] != kHsFinished) {
            crypto::secureZero(*master);
            return false;
        }
        ++readSeq_;
        const auto th2 = hashTranscript(transcript);
        if (!th2) {
            crypto::secureZero(*master);
            return false;
        }
        const auto expectedServerVd = tlsPrf(*master, "server finished", *th2, 12, sha384);
        crypto::secureZero(*master);
        if (!expectedServerVd ||
            !crypto::constantTimeEqual(std::span(*plain).subspan(4, 12), *expectedServerVd)) {
            return false;
        }
        return true;
    }
}

bool AppleTlsPskTunnel::performCdTunnelHandshake(int timeoutMs) {
    JsonValue::Object req;
    req.emplace_back("type", "clientHandshakeRequest");
    req.emplace_back("mtu", static_cast<std::int64_t>(kDefaultMtu));
    const std::string body = JsonValue(std::move(req)).dump();

    Bytes pkt(kCdTunnelMagic.begin(), kCdTunnelMagic.end());
    pushBe16(pkt, static_cast<std::uint16_t>(body.size()));
    pkt.insert(pkt.end(), body.begin(), body.end());
    if (!writeAppData(pkt, timeoutMs)) return false;

    std::array<std::uint8_t, 10> hdr{};
    bool timedOut = false;
    if (!readExactDecrypted(hdr, timeoutMs, timedOut)) return false;
    if (!std::equal(kCdTunnelMagic.begin(), kCdTunnelMagic.end(), hdr.begin())) return false;
    const std::size_t len = (std::size_t(hdr[8]) << 8) | hdr[9];
    if (len == 0 || len > 65535) return false;
    Bytes resp(len);
    if (!readExactDecrypted(resp, timeoutMs, timedOut)) return false;

    const auto parsed = JsonValue::parse(
        std::string_view(reinterpret_cast<const char*>(resp.data()), resp.size()));
    if (!parsed) return false;
    const auto* clientParams = parsed->find("clientParameters");
    const auto* clientAddr = clientParams ? clientParams->find("address") : nullptr;
    const auto* serverAddr = parsed->find("serverAddress");
    if (!clientAddr || !clientAddr->asString() || !serverAddr || !serverAddr->asString()) {
        return false;
    }

    info_.clientAddress = *clientAddr->asString();
    info_.serverAddress = *serverAddr->asString();
    if (const auto* nm = clientParams->find("netmask"); nm && nm->asString()) {
        info_.netmask = *nm->asString();
    }
    if (const auto* m = clientParams->find("mtu"); m && m->asInt()) {
        info_.mtu = static_cast<std::uint16_t>(std::clamp<std::int64_t>(*m->asInt(), 576, 65535));
    }
    if (const auto* p = parsed->find("serverRSDPort"); p && p->asInt()) {
        info_.serverRsdPort = static_cast<std::uint16_t>(*p->asInt());
    }
    return info_.serverRsdPort != 0;
}

bool AppleTlsPskTunnel::connect(std::span<const std::uint8_t> psk, int timeoutMs) {
    if (!performTlsHandshake(psk, timeoutMs)) return false;
    if (!performCdTunnelHandshake(timeoutMs)) return false;
    connected_ = true;
    return true;
}

bool AppleTlsPskTunnel::sendIpv6Packet(std::span<const std::uint8_t> packet, int timeoutMs) {
    if (!connected_ || packet.size() < 40) return false;
    return writeAppData(packet, timeoutMs);
}

bool AppleTlsPskTunnel::pumpOneRecord(int timeoutMs, bool& timedOut) {
    timedOut = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        if (rawRecordBuf_.size() >= 5) {
            const std::size_t len = (std::size_t(rawRecordBuf_[3]) << 8) | rawRecordBuf_[4];
            if (len > 18432) { lastRecvFailure_ = "recordTooLarge"; return false; }
            if (rawRecordBuf_.size() >= 5 + len) {
                const std::uint8_t ct = rawRecordBuf_[0];
                Bytes payload(rawRecordBuf_.begin() + 5,
                              rawRecordBuf_.begin() + 5 + static_cast<std::ptrdiff_t>(len));
                rawRecordBuf_.erase(rawRecordBuf_.begin(),
                                    rawRecordBuf_.begin() + 5 + static_cast<std::ptrdiff_t>(len));
                if (ct != kCtApplicationData) {
                    lastRecvFailure_ = ct == kCtAlert ? "tlsAlert" : "unexpectedRecordType";
                    return false;
                }
                auto plain = decryptRecord(keys_, true, readSeq_, kCtApplicationData, payload);
                if (!plain) { lastRecvFailure_ = "decryptFailed"; return false; }
                ++readSeq_;
                decryptedBuf_.insert(decryptedBuf_.end(), plain->begin(), plain->end());
                return true;
            }
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) {
            timedOut = true; // partial bytes stay buffered for the next call
            return false;
        }
        std::array<std::uint8_t, 16384> chunk{};
        std::size_t want = chunk.size();
        if (rawRecordBuf_.size() >= 5) {
            const std::size_t len = (std::size_t(rawRecordBuf_[3]) << 8) | rawRecordBuf_[4];
            want = std::min(want, 5 + len - rawRecordBuf_.size());
        } else {
            want = 5 - rawRecordBuf_.size();
        }
        const auto got = stream_.readSome(std::span(chunk).first(want), static_cast<int>(left));
        if (!got) {
            // readSome got a millisecond-truncated budget, so its own deadline can
            // fall just before ours: allow a small margin before calling it an error.
            if (std::chrono::steady_clock::now() + std::chrono::milliseconds(5) >= deadline) {
                timedOut = true;
            } else {
                lastRecvFailure_ = "socketError";
            }
            return false;
        }
        if (*got == 0) { lastRecvFailure_ = "peerClosed"; return false; } // EOF
        rawRecordBuf_.insert(rawRecordBuf_.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(*got));
    }
}

bool AppleTlsPskTunnel::recvIpv6Packet(Bytes& outPacket, int timeoutMs, bool& timedOut) {
    timedOut = false;
    if (!connected_) return false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        if (decryptedBuf_.size() >= 40) {
            const std::size_t payloadLen = (std::size_t(decryptedBuf_[4]) << 8) | decryptedBuf_[5];
            const std::size_t total = 40 + payloadLen;
            if (decryptedBuf_.size() >= total) {
                outPacket.assign(decryptedBuf_.begin(), decryptedBuf_.begin() + static_cast<std::ptrdiff_t>(total));
                decryptedBuf_.erase(decryptedBuf_.begin(), decryptedBuf_.begin() + static_cast<std::ptrdiff_t>(total));
                return true;
            }
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) {
            timedOut = true; // incomplete packet stays in decryptedBuf_
            return false;
        }
        if (!pumpOneRecord(static_cast<int>(left), timedOut)) return false;
    }
}

} // namespace dk::sync::apple
