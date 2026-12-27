// Wireless-debugging client: key, SPAKE2, TLS 1.3, pairing and ADB streams.
// On Linux the other side is OpenSSL, so the handshake and the exported key are
// checked against an independent implementation. Real Android systems are
// covered by tests/integration/android_adb_probe.cpp on emulators.
#include "AdbConnection.h"
#include "AdbPairing.h"
#include <cassert>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <iostream>
#include <thread>
#ifdef __linux__
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#endif

using namespace dk::sync;
using namespace dk::sync::adb;
using namespace dk::sync::apple::crypto;
using View = std::span<const std::uint8_t>;

namespace {
View bytes(std::string_view s) { return {reinterpret_cast<const std::uint8_t*>(s.data()), s.size()}; }
Bytes hex(std::string_view s) {
    Bytes out;
    for (std::size_t i = 0; i + 1 < s.size(); i += 2) out.push_back(static_cast<std::uint8_t>(std::stoi(std::string(s.substr(i, 2)), nullptr, 16)));
    return out;
}

struct Pipe {
    std::mutex mutex;
    std::condition_variable changed;
    std::deque<std::uint8_t> data;
    bool closed = false;
};
class PipeStream final : public apple::IByteStream {
public:
    PipeStream(std::shared_ptr<Pipe> in, std::shared_ptr<Pipe> out) : in_(std::move(in)), out_(std::move(out)) {}
    ~PipeStream() override { close(); }
    bool writeAll(View data, int) override {
        std::lock_guard lock(out_->mutex);
        if (out_->closed) return false;
        out_->data.insert(out_->data.end(), data.begin(), data.end());
        out_->changed.notify_all();
        return true;
    }
    std::optional<std::size_t> readSome(std::span<std::uint8_t> out, int ms) override {
        std::unique_lock lock(in_->mutex);
        if (!in_->changed.wait_for(lock, std::chrono::milliseconds(ms), [&] { return !in_->data.empty() || in_->closed; })) return {};
        // Short reads on purpose: records and headers arrive in pieces.
        const auto n = std::min<std::size_t>({out.size(), in_->data.size(), 1500});
        std::copy_n(in_->data.begin(), n, out.begin());
        in_->data.erase(in_->data.begin(), in_->data.begin() + static_cast<std::ptrdiff_t>(n));
        return n;
    }
    void close() noexcept override {
        for (const auto& pipe : {in_, out_}) {
            std::lock_guard lock(pipe->mutex);
            pipe->closed = true;
            pipe->changed.notify_all();
        }
    }
private:
    std::shared_ptr<Pipe> in_, out_;
};
std::pair<std::unique_ptr<apple::IByteStream>, std::unique_ptr<apple::IByteStream>> pipePair() {
    auto a = std::make_shared<Pipe>(), b = std::make_shared<Pipe>();
    return {std::make_unique<PipeStream>(a, b), std::make_unique<PipeStream>(b, a)};
}

void testSymmetric() {
    // McGrew and Viega, GCM test case 4 (96-bit nonce, additional data)
    const auto key = hex("feffe9928665731c6d6a8f9467308308"), nonce = hex("cafebabefacedbaddecaf888"),
        aad = hex("feedfacedeadbeeffeedfacedeadbeefabaddad2"),
        plain = hex("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39");
    const auto want = hex("42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e21d514b25466931c7d8f6a5aac84aa051ba30b396a0aac973d58e091"
                          "5bc94fbc3221a5db94fae95ae7121a47");
    const std::span<const std::uint8_t, 16> k(key.data(), 16);
    const std::span<const std::uint8_t, 12> n(nonce.data(), 12);
    auto sealed = aes128GcmEncrypt(k, n, aad, plain);
    assert(sealed && *sealed == want);
    assert(aes128GcmDecrypt(k, n, aad, *sealed) == plain);
    (*sealed)[3] ^= 1;
    assert(!aes128GcmDecrypt(k, n, aad, *sealed));
    assert(!aes128GcmDecrypt(k, n, aad, View(want).first(15)));
    // RFC 5869, test case 1
    const auto prk = hmacSha256(hex("000102030405060708090a0b0c"), hex("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b"));
    assert(prk && hkdfExpandSha256(*prk, hex("f0f1f2f3f4f5f6f7f8f9"), 42) ==
        hex("3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865"));
}

void testSpake2() {
    using S = Spake2Ed25519;
    // Every low-bit pattern of the password scalar turns up in 40 passwords.
    for (int i = 0; i < 40; ++i) {
        const auto password = "password " + std::to_string(i);
        S alice, bob;
        assert(alice.init(S::Role::alice, bytes("a"), bytes("bb"), bytes(password)));
        assert(bob.init(S::Role::bob, bytes("bb"), bytes("a"), bytes(password)));
        const auto fromAlice = alice.message(), fromBob = bob.message();
        const auto one = alice.process(fromBob), two = bob.process(fromAlice);
        assert(one && two && *one == *two);
        assert(!alice.process(fromBob));  // one attempt only
    }
    S alice, bob;
    assert(alice.init(S::Role::alice, bytes("a"), bytes("b"), bytes("123456")));
    assert(bob.init(S::Role::bob, bytes("b"), bytes("a"), bytes("123457")));
    const auto fromAlice = alice.message(), fromBob = bob.message();
    const auto one = alice.process(fromBob), two = bob.process(fromAlice);
    assert(one && two && *one != *two);
    assert(!alice.process(Bytes(31)));
}

void testKey() {
    const auto key = AdbKey::generate();
    assert(key);
    const auto blob = key->exportPrivate();
    assert(blob);
    const auto again = AdbKey::import(*blob);
    assert(again && again->certificate() == key->certificate());
    assert(!AdbKey::import(View(*blob).first(100)));
    const auto line = key->androidPublicKey("Daste@PC");
    const auto space = line.find(' ');
    assert(line.substr(space) == " Daste@PC");
    const auto packed = base64Decode(line.substr(0, space));
    assert(packed && packed->size() == 524 && (*packed)[0] == 64);
    const auto word = [&](std::size_t at) { std::uint32_t v; std::memcpy(&v, packed->data() + at, 4); return v; };
    assert(word(4) * word(8) == 0xffffffffu && word(520) == 65537);
    const auto shown = rsaKeyOfCertificate(key->certificate());
    assert(shown && shown->modulus.size() == 256 && std::equal(shown->modulus.rbegin(), shown->modulus.rend(), packed->begin() + 8));
    const auto signature = again->signPssSha256(bytes("message"));
    assert(signature && verifyPssSha256(*shown, bytes("message"), *signature));
    assert(!verifyPssSha256(*shown, bytes("massage"), *signature));
    for (std::size_t cut = 0; cut < key->certificate().size() - 300; cut += 7) assert(!rsaKeyOfCertificate(View(key->certificate()).first(cut)));
}

#ifdef __linux__
void check(bool ok) {
    if (!ok) ERR_print_errors_fp(stderr);
    assert(ok);
}

// The phone's side of a TLS connection.
class Peer {
public:
    Peer(std::unique_ptr<apple::IByteStream> link, bool acceptKey = true) : link_(std::move(link)) {
        context_ = SSL_CTX_new(TLS_server_method());
        SSL_CTX_set_min_proto_version(context_, TLS1_3_VERSION);
        key_ = EVP_RSA_gen(2048);
        X509* certificate = X509_new();
        X509_set_version(certificate, 2);
        ASN1_INTEGER_set(X509_get_serialNumber(certificate), 1);
        X509_gmtime_adj(X509_getm_notBefore(certificate), 0);
        X509_gmtime_adj(X509_getm_notAfter(certificate), 3600);
        X509_set_pubkey(certificate, key_);
        X509_sign(certificate, key_, EVP_sha256());
        SSL_CTX_use_certificate(context_, certificate);
        SSL_CTX_use_PrivateKey(context_, key_);
        // Like adbd: hints that do not match our certificate must not matter.
        auto* names = sk_X509_NAME_new_null();
        auto* name = X509_NAME_new();
        X509_NAME_add_entry_by_txt(name, "O", MBSTRING_ASC, reinterpret_cast<const unsigned char*>("AdbKey-0"), -1, -1, 0);
        sk_X509_NAME_push(names, name);
        SSL_CTX_set_client_CA_list(context_, names);
        X509_free(certificate);
        SSL_CTX_set_verify(context_, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT, nullptr);
        SSL_CTX_set_cert_verify_callback(context_, [](X509_STORE_CTX* store, void* accept) {
            return accept && EVP_PKEY_get_bits(X509_get0_pubkey(X509_STORE_CTX_get0_cert(store))) == 2048 ? 1 : 0;
        }, acceptKey ? this : nullptr);
        ssl_ = SSL_new(context_);
        in_ = BIO_new(BIO_s_mem());
        out_ = BIO_new(BIO_s_mem());
        SSL_set_bio(ssl_, in_, out_);
        SSL_set_accept_state(ssl_);
    }
    ~Peer() { SSL_free(ssl_); SSL_CTX_free(context_); EVP_PKEY_free(key_); }
    template <class Step> int drive(Step step) {
        for (;;) {
            const int result = step();
            flush();
            if (result > 0) return result;
            const int error = SSL_get_error(ssl_, result);
            if (error != SSL_ERROR_WANT_READ) return result;
            std::array<std::uint8_t, 4096> chunk;
            const auto got = link_->readSome(chunk, 5000);
            if (!got || !*got) return -1;
            BIO_write(in_, chunk.data(), static_cast<int>(*got));
        }
    }
    bool accept() { return drive([&] { return SSL_accept(ssl_); }) == 1; }
    bool read(std::span<std::uint8_t> out) {
        for (std::size_t at = 0; at < out.size();) {
            const int n = drive([&] { return SSL_read(ssl_, out.data() + at, static_cast<int>(out.size() - at)); });
            if (n <= 0) return false;
            at += static_cast<std::size_t>(n);
        }
        return true;
    }
    void write(View data) { check(drive([&] { return SSL_write(ssl_, data.data(), static_cast<int>(data.size())); }) > 0); }
    Bytes exported(std::string_view label) {
        Bytes out(64);
        check(SSL_export_keying_material(ssl_, out.data(), out.size(), label.data(), label.size(), nullptr, 0, 0) == 1);
        return out;
    }
    SSL* ssl() { return ssl_; }
    void flush() {
        std::array<std::uint8_t, 4096> chunk;
        for (int n; (n = BIO_read(out_, chunk.data(), chunk.size())) > 0;) link_->writeAll({chunk.data(), static_cast<std::size_t>(n)}, 5000);
    }
    apple::IByteStream& raw() { return *link_; }
private:
    std::unique_ptr<apple::IByteStream> link_;
    SSL_CTX* context_;
    EVP_PKEY* key_;
    SSL* ssl_;
    BIO *in_, *out_;
};

void testTls() {
    const auto key = AdbKey::generate();
    auto [ours, theirs] = pipePair();
    Peer peer(std::move(theirs));
    Bytes exported;
    std::thread server([&] {
        check(peer.accept());
        check(EVP_PKEY_get_bits(X509_get0_pubkey(SSL_get0_peer_certificate(peer.ssl()))) == 2048);
        exported = peer.exported({"adb-label\0", 10});
        Bytes data(100000);
        for (int round = 0; round < 3; ++round) {
            check(peer.read(data));
            peer.write(data);
            // New keys in both directions while data flows.
            SSL_key_update(peer.ssl(), round ? SSL_KEY_UPDATE_REQUESTED : SSL_KEY_UPDATE_NOT_REQUESTED);
            SSL_do_handshake(peer.ssl());
            peer.flush();
        }
        SSL_shutdown(peer.ssl());
        peer.flush();
    });
    const auto tls = AdbTls::connect(std::move(ours), *key, 5000);
    assert(tls);
    for (int round = 0; round < 3; ++round) {
        Bytes data(100000), back(100000);
        randomBytes(data);
        assert(tls->writeAll(data, 5000) && tls->readExact(back, 5000) && back == data);
    }
    std::array<std::uint8_t, 1> more;
    assert(tls->readSome(more, 5000) == 0u);
    server.join();
    assert(tls->exportKey({"adb-label\0", 10}, 64) == exported);
    assert(tls->exportKey("adb-label", 64) != exported);
}

void testTlsTampering() {
    // One changed byte anywhere in the phone's handshake must stop it.
    const auto key = AdbKey::generate();
    for (std::size_t at = 3; at < 1400; at += 41) {
        auto [ours, middleA] = pipePair();
        auto [middleB, theirs] = pipePair();
        std::thread server([link = std::move(theirs)]() mutable { Peer peer(std::move(link)); peer.accept(); });
        std::atomic_bool changed{false};
        std::thread up([&] { std::array<std::uint8_t, 4096> b; while (const auto n = middleA->readSome(b, 3000)) { if (!*n || !middleB->writeAll({b.data(), *n}, 1000)) break; } middleB->close(); });
        std::thread down([&] {
            std::array<std::uint8_t, 4096> b;
            std::size_t seen = 0;
            while (const auto n = middleB->readSome(b, 3000)) {
                if (!*n) break;
                if (at >= seen && at < seen + *n) { b[at - seen] ^= 0x40; changed = true; }
                seen += *n;
                if (!middleA->writeAll({b.data(), *n}, 1000)) break;
            }
            middleA->close();
        });
        const auto tls = AdbTls::connect(std::move(ours), *key, 3000);
        assert(!changed || !tls);
        middleA->close(); middleB->close();
        server.join(); up.join(); down.join();
    }
}

PairingOutcome pairWith(std::string_view phoneCode, std::string_view typedCode) {
    const auto key = AdbKey::generate();
    auto [ours, theirs] = pipePair();
    std::thread phone([&, link = std::move(theirs)]() mutable {
        Peer peer(std::move(link));
        check(peer.accept());
        auto secret = Bytes(phoneCode.begin(), phoneCode.end());
        const auto extra = peer.exported({"adb-label\0", 10});
        secret.insert(secret.end(), extra.begin(), extra.end());
        Spake2Ed25519 bob;
        assert(bob.init(Spake2Ed25519::Role::bob, bytes({"adb pair server\0", 16}), bytes({"adb pair client\0", 16}), secret));
        std::array<std::uint8_t, 6> head;
        std::array<std::uint8_t, 32> message;
        check(peer.read(head) && peer.read(message));
        assert((head == std::array<std::uint8_t, 6>{1, 0, 0, 0, 0, 32}));
        peer.write(head);
        peer.write(bob.message());
        const auto shared = bob.process(message);
        const auto aes = hkdfExpandSha256(*hmacSha256(Bytes(32), *shared), bytes("adb pairing_auth aes-128-gcm key"), 16);
        const std::span<const std::uint8_t, 16> k(aes->data(), 16);
        Bytes sealed(8192 + 16);
        check(peer.read(head) && peer.read(sealed));
        assert((head == std::array<std::uint8_t, 6>{1, 1, 0, 0, 0x20, 0x10}));
        const std::array<std::uint8_t, 12> nonce{};
        auto info = aes128GcmDecrypt(k, nonce, {}, sealed);
        if (!info) return;  // hangs up like adbd
        assert((*info)[0] == 0 && std::string(info->begin() + 1, std::find(info->begin() + 1, info->end(), 0)) == key->androidPublicKey("Daste@PC"));
        Bytes answer(8192);
        answer[0] = 1;
        const std::string id = "adb-SERIAL-abc123";
        std::copy(id.begin(), id.end(), answer.begin() + 1);
        peer.write(head);
        peer.write(*aes128GcmEncrypt(k, nonce, {}, answer));
    });
    auto out = pairWithPhone(std::move(ours), *key, typedCode, "Daste@PC", 5000);
    phone.join();
    return out;
}

void put32(Bytes& out, std::uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> 8 * i)); }
Bytes adbMessage(const char* name, std::uint32_t a, std::uint32_t b, View body) {
    std::uint32_t what;
    std::memcpy(&what, name, 4);
    Bytes out;
    for (auto v : {what, a, b, static_cast<std::uint32_t>(body.size()), 0u, ~what}) put32(out, v);
    out.insert(out.end(), body.begin(), body.end());
    return out;
}
struct Got { std::string name; std::uint32_t a, b; Bytes body; };
template <class Read> Got adbRead(Read read) {
    std::array<std::uint8_t, 24> h;
    check(read(std::span<std::uint8_t>(h)));
    std::uint32_t v[6];
    std::memcpy(v, h.data(), 24);
    Got out{std::string(reinterpret_cast<char*>(h.data()), 4), v[1], v[2], Bytes(v[3])};
    if (v[3]) check(read(std::span<std::uint8_t>(out.body)));
    return out;
}

void testConnection() {
    const auto key = AdbKey::generate();
    auto [ours, theirs] = pipePair();
    std::thread phone([link = std::move(theirs)]() mutable {
        Peer peer(std::move(link));
        const auto plain = [&](std::span<std::uint8_t> out) { return peer.raw().readExact(out, 5000); };
        const auto read = [&](std::span<std::uint8_t> out) { return peer.read(out); };
        const auto send = [&](const char* name, std::uint32_t a, std::uint32_t b, View body) { peer.write(adbMessage(name, a, b, body)); };
        assert(adbRead(plain).name == "CNXN");
        peer.raw().writeAll(adbMessage("STLS", 0x01000000, 0, {}), 1000);
        assert(adbRead(plain).name == "STLS");
        check(peer.accept());
        send("CNXN", 0x01000001, 8192, bytes("device::ro.product.name=x;ro.product.model=Pixel 99;features=cmd,shell_v2"));
        // shell with input, refused service, unknown stream, then a socket
        auto open = adbRead(read);
        assert(open.name == "OPEN" && std::string(open.body.begin(), open.body.end()) == std::string("shell,v2,raw:cat\0", 17));
        send("OKAY", 77, open.a, {});
        send("OPEN", 5, 0, bytes("tcp:1"));
        Bytes input;
        while (input.empty() || input[input.size() - 5] != 4) {
            auto m = adbRead(read);
            if (m.name == "CLSE") { assert(m.a == 0 && m.b == 5); continue; }
            assert(m.name == "WRTE" && m.a == open.a && m.b == 77 && m.body.size() <= 8192);
            input.insert(input.end(), m.body.begin(), m.body.end());
            send("OKAY", 77, open.a, {});
        }
        send("WRTE", 99, 1234, bytes("nobody"));
        Bytes reply{1};
        put32(reply, 5);
        for (char c : std::string("hello")) reply.push_back(static_cast<std::uint8_t>(c));
        reply.insert(reply.end(), {2, 1, 0, 0, 0, '!', 3, 1, 0, 0, 0, 7});
        send("WRTE", 77, open.a, View(reply).first(3));
        assert(adbRead(read).name == "OKAY");
        // Real phones do not always wait for the OKAY of the block before.
        send("WRTE", 77, open.a, View(reply).subspan(3, 4));
        send("WRTE", 77, open.a, {});
        send("WRTE", 77, open.a, View(reply).subspan(7));
        send("CLSE", 77, open.a, {});
        for (;;) {
            open = adbRead(read);
            if (open.name == "OPEN") break;  // OKAYs for the closed stream may come first
        }
        send("CLSE", 0, open.a, {});
        // Commands that are over before we look: accepted, answered and closed at once.
        for (int i = 0; i < 200; ++i) {
            do open = adbRead(read); while (open.name != "OPEN");
            Bytes all = adbMessage("OKAY", 100 + i, open.a, {});
            for (const auto& part : {adbMessage("WRTE", 100 + i, open.a, Bytes{3, 1, 0, 0, 0, 9}), adbMessage("CLSE", 100 + i, open.a, {})})
                all.insert(all.end(), part.begin(), part.end());
            peer.write(all);
        }
        do open = adbRead(read); while (open.name != "OPEN");
        assert(std::string(open.body.begin(), open.body.end() - 1) == "localabstract:x");
        send("OKAY", 78, open.a, {});
        send("WRTE", 78, open.a, bytes("abc"));
        auto m = adbRead(read);
        assert(m.name == "OKAY");
    });
    AdbFailure failure;
    auto adb = AdbConnection::connect(std::move(ours), *key, 5000, &failure);
    assert(adb && failure == AdbFailure::none && adb->model() == "Pixel 99");
    const auto out = adb->shell("cat", Bytes(20000, 'x'), 5000);
    assert(out && out->exitCode == 7 && out->text == "hello" && out->errors == "!");
    assert(!adb->open("no:", 5000));
    for (int i = 0; i < 200; ++i) {
        const auto quick = adb->shell("exit 9", {}, 5000);
        assert(quick && quick->exitCode == 9);
    }
    const auto stream = adb->open("localabstract:x", 5000);
    assert(stream);
    std::array<std::uint8_t, 3> text;
    assert(stream->readExact(text, 5000) && text == (std::array<std::uint8_t, 3>{'a', 'b', 'c'}));
    phone.join();
    // The phone went away: everything ends promptly.
    assert(stream->readSome(text, 5000) == 0u);
    assert(!adb->alive() && !adb->open("shell:", 1000));
}

void testRefusals() {
    const auto key = AdbKey::generate();
    AdbFailure failure;
    {   // old unencrypted mode
        auto [ours, theirs] = pipePair();
        std::thread phone([&] {
            adbRead([&](std::span<std::uint8_t> out) { return theirs->readExact(out, 5000); });
            theirs->writeAll(adbMessage("CNXN", 0x01000001, 8192, bytes("device::features=shell_v2")), 1000);
        });
        assert(!AdbConnection::connect(std::move(ours), *key, 3000, &failure) && failure == AdbFailure::notWirelessDebugging);
        phone.join();
    }
    {   // our key was removed on the phone
        auto [ours, theirs] = pipePair();
        std::thread phone([link = std::move(theirs)]() mutable {
            Peer peer(std::move(link), false);
            const auto plain = [&](std::span<std::uint8_t> out) { return peer.raw().readExact(out, 5000); };
            adbRead(plain);
            peer.raw().writeAll(adbMessage("STLS", 0x01000000, 0, {}), 1000);
            adbRead(plain);
            assert(!peer.accept());
        });
        assert(!AdbConnection::connect(std::move(ours), *key, 3000, &failure) && failure == AdbFailure::notPaired);
        phone.join();
    }
}
#endif
} // namespace

int main() {
    testSymmetric();
    testSpake2();
    testKey();
#ifdef __linux__
    testTls();
    testTlsTampering();
    const auto good = pairWith("123456", "123456");
    assert(good.result == PairingResult::paired && good.deviceId == "adb-SERIAL-abc123");
    assert(pairWith("123456", "123457").result == PairingResult::wrongPassword);
    testConnection();
    testRefusals();
#endif
    std::cout << "Android wireless-debugging protocol tests passed\n";
}
