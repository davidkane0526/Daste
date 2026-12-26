#include "AdbTls.h"
#include <algorithm>
#include <chrono>

namespace dk::sync::adb {
using namespace apple::crypto;

namespace {
using View = std::span<const std::uint8_t>;
using Hash = std::array<std::uint8_t, 32>;

constexpr std::uint8_t kChangeCipherSpec = 20, kAlert = 21, kHandshake = 22, kData = 23;
constexpr std::uint8_t kServerHello = 2, kNewTicket = 4, kEncryptedExtensions = 8, kCertificate = 11,
    kCertificateRequest = 13, kCertificateVerify = 15, kFinished = 20, kKeyUpdate = 24;
constexpr std::uint16_t kRsaPssSha256 = 0x0804, kAes128GcmSha256 = 0x1301, kX25519 = 0x001d, kTls13 = 0x0304;
constexpr std::size_t kMaxPlain = 16384, kMaxHandshake = 128 * 1024;
// Well inside the AES-GCM limit of 2^24.5 full records for one key.
constexpr std::uint64_t kRekeyAfter = 1ull << 22;

View bytes(std::string_view text) { return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()}; }
void append(Bytes& out, View data) { out.insert(out.end(), data.begin(), data.end()); }
void put16(Bytes& out, std::size_t v) {
    out.push_back(static_cast<std::uint8_t>(v >> 8));
    out.push_back(static_cast<std::uint8_t>(v));
}
void put24(Bytes& out, std::size_t v) {
    out.push_back(static_cast<std::uint8_t>(v >> 16));
    put16(out, v);
}
void extension(Bytes& out, std::uint16_t type, View body) {
    put16(out, type);
    put16(out, body.size());
    append(out, body);
}
Bytes message(std::uint8_t type, View body) {
    Bytes out{type};
    put24(out, body.size());
    append(out, body);
    return out;
}

std::optional<Bytes> expandLabel(std::span<const std::uint8_t, 32> secret, std::string_view label, View context, std::size_t size) {
    Bytes info;
    put16(info, size);
    info.push_back(static_cast<std::uint8_t>(6 + label.size()));
    append(info, bytes("tls13 "));
    append(info, bytes(label));
    info.push_back(static_cast<std::uint8_t>(context.size()));
    append(info, context);
    return hkdfExpandSha256(secret, info, size);
}

// Derive-Secret with an already hashed transcript.
bool derive(Hash& out, std::span<const std::uint8_t, 32> secret, std::string_view label, View hash) {
    auto value = expandLabel(secret, label, hash, 32);
    if (!value) return false;
    std::copy(value->begin(), value->end(), out.begin());
    secureZero(*value);
    return true;
}

struct Reader {
    View rest;
    bool ok = true;
    View take(std::size_t count) {
        if (!ok || rest.size() < count) { ok = false; return {}; }
        const auto out = rest.first(count);
        rest = rest.subspan(count);
        return out;
    }
    std::size_t number(std::size_t width) {
        std::size_t v = 0;
        for (const auto b : take(width)) v = v << 8 | b;
        return v;
    }
    View block(std::size_t width) { return take(number(width)); }
};

struct Deadline {
    std::chrono::steady_clock::time_point end;
    explicit Deadline(int ms) : end(std::chrono::steady_clock::now() + std::chrono::milliseconds(std::max(ms, 0))) {}
    int left() const {
        return static_cast<int>(std::max<long long>(0, std::chrono::duration_cast<std::chrono::milliseconds>(
            end - std::chrono::steady_clock::now()).count()));
    }
};
} // namespace

bool AdbTls::Direction::set(std::span<const std::uint8_t, 32> value) {
    std::copy(value.begin(), value.end(), secret.begin());
    auto k = expandLabel(secret, "key", {}, key.size()), v = expandLabel(secret, "iv", {}, iv.size());
    if (!k || !v) return false;
    std::copy(k->begin(), k->end(), key.begin());
    std::copy(v->begin(), v->end(), iv.begin());
    secureZero(*k);
    sequence = 0;
    return true;
}

bool AdbTls::Direction::next() {
    Hash following{};
    return derive(following, secret, "traffic upd", {}) && set(following);
}

std::array<std::uint8_t, 12> AdbTls::Direction::nonce() const {
    auto out = iv;
    for (std::size_t i = 0; i < 8; ++i) out[4 + i] ^= static_cast<std::uint8_t>(sequence >> 8 * (7 - i));
    return out;
}

AdbTls::Direction::~Direction() {
    secureZero(secret);
    secureZero(key);
}

AdbTls::~AdbTls() {
    close();
    secureZero(exporter_);
    secureZero(plain_);
}

std::unique_ptr<AdbTls> AdbTls::connect(std::unique_ptr<apple::IByteStream> transport, const AdbKey& key, int timeoutMs) {
    if (!transport) return {};
    std::unique_ptr<AdbTls> out(new AdbTls(std::move(transport)));
    if (!out->handshake(key, timeoutMs)) return {};
    return out;
}

bool AdbTls::sendPlain(std::uint8_t type, View body, int timeoutMs) {
    Bytes record{type, 3, 3};
    put16(record, body.size());
    append(record, body);
    return transport_->writeAll(record, timeoutMs);
}

// Caller holds writeMutex_ once the handshake is over.
bool AdbTls::sendSealed(std::uint8_t type, View body, int timeoutMs) {
    Bytes inner(body.begin(), body.end());
    inner.push_back(type);
    Bytes record{kData, 3, 3};
    put16(record, inner.size() + 16);
    const auto sealed = aes128GcmEncrypt(write_.key, write_.nonce(), record, inner);
    secureZero(inner);
    if (!sealed) return false;
    ++write_.sequence;
    append(record, *sealed);
    return transport_->writeAll(record, timeoutMs);
}

std::optional<AdbTls::Record> AdbTls::readRecord(int timeoutMs) {
    const Deadline deadline(timeoutMs);
    while (!failed_) {
        if (incoming_.size() >= 5) {
            const std::size_t size = std::size_t{incoming_[3]} << 8 | incoming_[4];
            if (incoming_[1] != 3 || !size || size > kMaxPlain + 256) break;
            if (incoming_.size() >= 5 + size) {
                Record out{incoming_[0], Bytes(incoming_.begin() + 5, incoming_.begin() + 5 + static_cast<std::ptrdiff_t>(size))};
                const std::array<std::uint8_t, 5> head{incoming_[0], incoming_[1], incoming_[2], incoming_[3], incoming_[4]};
                incoming_.erase(incoming_.begin(), incoming_.begin() + 5 + static_cast<std::ptrdiff_t>(size));
                // Middlebox compatibility: a meaningless record during the handshake.
                if (out.type == kChangeCipherSpec) {
                    if (out.body != Bytes{1}) break;
                    continue;
                }
                if (!sealedReads_) return out;
                if (out.type != kData) break;
                auto opened = aes128GcmDecrypt(read_.key, read_.nonce(), head, out.body);
                if (!opened) break;
                ++read_.sequence;
                while (!opened->empty() && opened->back() == 0) opened->pop_back();
                if (opened->empty()) break;
                out.type = opened->back();
                opened->pop_back();
                if (opened->size() > kMaxPlain) break;
                out.body = std::move(*opened);
                return out;
            }
        }
        std::array<std::uint8_t, 16 * 1024> chunk;
        const auto left = deadline.left();
        if (!left) return {};
        const auto got = transport_->readSome(chunk, left);
        if (!got) return {};
        if (!*got) {
            ended_ = true;
            return {};
        }
        incoming_.insert(incoming_.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(*got));
    }
    failed_ = true;
    return {};
}

bool AdbTls::handshake(const AdbKey& key, int timeoutMs) {
    const Deadline deadline(timeoutMs);
    std::array<std::uint8_t, 32> random{}, session{}, mine{}, share{}, shared{};
    if (!randomBytes(random) || !randomBytes(session) || !x25519GenerateKeypair(mine, share)) return false;

    Bytes extensions;
    extension(extensions, 43, Bytes{2, 3, 4});             // supported_versions: TLS 1.3 only
    extension(extensions, 10, Bytes{0, 2, 0, 0x1d});       // supported_groups: x25519
    extension(extensions, 13, Bytes{0, 2, 0x08, 0x04});    // signature_algorithms: rsa_pss_rsae_sha256
    Bytes shares{0, 36, 0, 0x1d, 0, 32};
    append(shares, share);
    extension(extensions, 51, shares);
    Bytes hello{3, 3};
    append(hello, random);
    hello.push_back(32);
    append(hello, session);
    append(hello, Bytes{0, 2, 0x13, 0x01, 1, 0});
    put16(hello, extensions.size());
    append(hello, extensions);
    Bytes transcript = message(1, hello);
    if (!sendPlain(kHandshake, transcript, deadline.left())) return false;

    Bytes buffered;
    // Returns a whole handshake message including its header.
    const auto nextMessage = [&]() -> std::optional<Bytes> {
        for (;;) {
            if (buffered.size() >= 4) {
                const std::size_t size = 4 + (std::size_t{buffered[1]} << 16 | std::size_t{buffered[2]} << 8 | buffered[3]);
                if (size > kMaxHandshake) return {};
                if (buffered.size() >= size) {
                    Bytes out(buffered.begin(), buffered.begin() + static_cast<std::ptrdiff_t>(size));
                    buffered.erase(buffered.begin(), buffered.begin() + static_cast<std::ptrdiff_t>(size));
                    return out;
                }
            }
            const auto record = readRecord(deadline.left());
            if (!record || record->type != kHandshake || record->body.empty()) return {};
            append(buffered, record->body);
        }
    };
    const auto transcriptHash = [&](Hash& out) {
        const auto value = sha256(transcript);
        if (value) out = *value;
        return value.has_value();
    };

    // ServerHello
    const auto answer = nextMessage();
    if (!answer || (*answer)[0] != kServerHello || !buffered.empty()) return false;
    {
        // A HelloRetryRequest is a ServerHello with this fixed random. We offer one
        // group, so there is nothing to retry with.
        static constexpr std::uint8_t retry[4]{0xcf, 0x21, 0xad, 0x74};
        Reader in{View(*answer).subspan(4)};
        if (in.number(2) != 0x0303) return false;
        const auto serverRandom = in.take(32);
        if (!in.ok || std::equal(std::begin(retry), std::end(retry), serverRandom.begin())) return false;
        const auto echoed = in.block(1);
        if (!std::equal(echoed.begin(), echoed.end(), session.begin(), session.end())) return false;
        if (in.number(2) != kAes128GcmSha256 || in.number(1) != 0) return false;
        Reader list{in.block(2)};
        if (!in.ok || !in.rest.empty()) return false;
        bool version = false, exchanged = false;
        while (list.ok && !list.rest.empty()) {
            const auto type = list.number(2);
            Reader body{list.block(2)};
            if (type == 43) {
                version = body.number(2) == kTls13 && body.ok && body.rest.empty();
            } else if (type == 51) {
                const auto group = body.number(2);
                const auto theirs = body.block(2);
                if (!body.ok || group != kX25519 || theirs.size() != 32) return false;
                exchanged = x25519SharedSecret(mine, std::span<const std::uint8_t, 32>(theirs.data(), 32), shared);
            }
        }
        if (!list.ok || !version || !exchanged) return false;
    }
    secureZero(mine);
    append(transcript, *answer);

    // Key schedule, RFC 8446 section 7.1
    const Hash zero{};
    const auto emptyHash = sha256({});
    Hash hash{}, salt{}, clientSecret{}, serverSecret{};
    const auto early = hmacSha256(zero, zero);
    if (!emptyHash || !early || !transcriptHash(hash) || !derive(salt, *early, "derived", *emptyHash)) return false;
    auto handshakeSecret = hmacSha256(salt, shared);
    secureZero(shared);
    if (!handshakeSecret || !derive(clientSecret, *handshakeSecret, "c hs traffic", hash) ||
        !derive(serverSecret, *handshakeSecret, "s hs traffic", hash) ||
        !derive(salt, *handshakeSecret, "derived", *emptyHash)) return false;
    auto master = hmacSha256(salt, zero);
    if (!master || !read_.set(serverSecret) || !write_.set(clientSecret)) return false;
    sealedReads_ = true;

    const auto finished = [&](const Hash& secret, const Hash& over) -> std::optional<Hash> {
        const auto k = expandLabel(secret, "finished", {}, 32);
        return k ? hmacSha256(*k, over) : std::nullopt;
    };

    const auto encrypted = nextMessage();
    if (!encrypted || (*encrypted)[0] != kEncryptedExtensions) return false;
    append(transcript, *encrypted);

    auto next = nextMessage();
    Bytes requestContext;
    bool requested = false;
    if (next && (*next)[0] == kCertificateRequest) {
        Reader in{View(*next).subspan(4)};
        const auto context = in.block(1);
        requestContext.assign(context.begin(), context.end());
        Reader list{in.block(2)};
        while (list.ok && !list.rest.empty()) {
            const auto type = list.number(2);
            Reader body{list.block(2)};
            if (type != 13) continue;
            Reader algorithms{body.block(2)};
            while (algorithms.ok && !algorithms.rest.empty()) requested |= algorithms.number(2) == kRsaPssSha256;
        }
        if (!in.ok || !list.ok) return false;
        append(transcript, *next);
        next = nextMessage();
    }
    if (!requested) return false;  // adbd always asks for our key

    if (!next || (*next)[0] != kCertificate) return false;
    std::optional<RsaPublicKey> serverKey;
    {
        Reader in{View(*next).subspan(4)};
        in.block(1);
        Reader list{in.block(3)};
        serverKey = rsaKeyOfCertificate(list.block(3));
        if (!in.ok || !list.ok || !serverKey) return false;
    }
    append(transcript, *next);

    const auto signedContent = [](std::string_view who, const Hash& over) {
        Bytes out(64, 0x20);
        append(out, bytes(who));
        out.push_back(0);
        append(out, over);
        return out;
    };
    const auto verify = nextMessage();
    if (!verify || (*verify)[0] != kCertificateVerify || !transcriptHash(hash)) return false;
    {
        Reader in{View(*verify).subspan(4)};
        const auto algorithm = in.number(2);
        const auto signature = in.block(2);
        if (!in.ok || algorithm != kRsaPssSha256 ||
            !verifyPssSha256(*serverKey, signedContent("TLS 1.3, server CertificateVerify", hash), signature)) return false;
    }
    append(transcript, *verify);

    const auto serverFinished = nextMessage();
    if (!serverFinished || (*serverFinished)[0] != kFinished || !buffered.empty() || !transcriptHash(hash)) return false;
    const auto expected = finished(serverSecret, hash);
    if (!expected || !constantTimeEqual(View(*serverFinished).subspan(4), *expected)) return false;
    append(transcript, *serverFinished);

    Hash clientData{}, serverData{};
    if (!transcriptHash(hash) || !derive(clientData, *master, "c ap traffic", hash) ||
        !derive(serverData, *master, "s ap traffic", hash) || !derive(exporter_, *master, "exp master", hash)) return false;

    // Our certificate, proof and Finished
    Bytes body{static_cast<std::uint8_t>(requestContext.size())};
    append(body, requestContext);
    put24(body, key.certificate().size() + 5);
    put24(body, key.certificate().size());
    append(body, key.certificate());
    put16(body, 0);
    Bytes flight = message(kCertificate, body);
    append(transcript, flight);
    if (!transcriptHash(hash)) return false;
    const auto signature = key.signPssSha256(signedContent("TLS 1.3, client CertificateVerify", hash));
    if (!signature) return false;
    body.clear();
    put16(body, kRsaPssSha256);
    put16(body, signature->size());
    append(body, *signature);
    const auto proof = message(kCertificateVerify, body);
    append(transcript, proof);
    append(flight, proof);
    if (!transcriptHash(hash)) return false;
    const auto mac = finished(clientSecret, hash);
    if (!mac) return false;
    append(flight, message(kFinished, *mac));
    if (!sendPlain(kChangeCipherSpec, Bytes{1}, deadline.left()) || !sendSealed(kHandshake, flight, deadline.left())) return false;

    const bool ready = write_.set(clientData) && read_.set(serverData);
    for (auto* secret : {&salt, &clientSecret, &serverSecret, &clientData, &serverData, &*handshakeSecret, &*master}) secureZero(*secret);
    return ready;
}

bool AdbTls::afterHandshake(View messages, int timeoutMs) {
    Reader in{messages};
    while (in.ok && !in.rest.empty()) {
        const auto type = in.number(1);
        const auto body = in.block(3);
        if (!in.ok) return false;
        if (type == kNewTicket) continue;  // sessions are never resumed
        if (type != kKeyUpdate || body.size() != 1 || body[0] > 1 || !in.rest.empty()) return false;
        if (!read_.next()) return false;
        if (body[0] == 1) {
            std::lock_guard lock(writeMutex_);
            if (!sendSealed(kHandshake, message(kKeyUpdate, Bytes{0}), timeoutMs) || !write_.next()) return false;
        }
    }
    return in.ok;
}

bool AdbTls::writeAll(View data, int timeoutMs) {
    const Deadline deadline(timeoutMs);
    std::lock_guard lock(writeMutex_);
    while (!data.empty() && !failed_) {
        if (write_.sequence >= kRekeyAfter &&
            (!sendSealed(kHandshake, message(kKeyUpdate, Bytes{0}), deadline.left()) || !write_.next())) break;
        const auto part = data.first(std::min(data.size(), kMaxPlain));
        // A record cut off half way cannot be continued, so any failure ends the connection.
        if (!sendSealed(kData, part, deadline.left())) break;
        data = data.subspan(part.size());
    }
    if (!data.empty()) failed_ = true;
    return data.empty();
}

std::optional<std::size_t> AdbTls::readSome(std::span<std::uint8_t> out, int timeoutMs) {
    const Deadline deadline(timeoutMs);
    while (plainAt_ == plain_.size()) {
        if (ended_) return 0;
        auto record = readRecord(deadline.left());
        if (!record) return ended_ ? std::optional<std::size_t>(0) : std::nullopt;
        if (record->type == kData) {
            secureZero(plain_);
            plain_ = std::move(record->body);
            plainAt_ = 0;
        } else if (record->type == kHandshake) {
            if (!afterHandshake(record->body, std::max(deadline.left(), 1000))) {
                failed_ = true;
                return {};
            }
        } else {
            // close_notify ends the stream; every other alert is an error.
            if (record->type == kAlert && record->body.size() == 2 && record->body[1] == 0) {
                ended_ = true;
                return 0;
            }
            failed_ = true;
            return {};
        }
    }
    const auto count = std::min(out.size(), plain_.size() - plainAt_);
    std::copy_n(plain_.begin() + static_cast<std::ptrdiff_t>(plainAt_), count, out.begin());
    plainAt_ += count;
    return count;
}

void AdbTls::close() noexcept { transport_->close(); }

std::optional<Bytes> AdbTls::exportKey(std::string_view label, std::size_t size) const {
    const auto emptyHash = sha256({});
    Hash secret{};
    if (!emptyHash || !derive(secret, exporter_, label, *emptyHash)) return {};
    auto out = expandLabel(secret, "exporter", *emptyHash, size);
    secureZero(secret);
    return out;
}
} // namespace dk::sync::adb
