#include <windows.h>
#include "AppleRemotePairing.h"
#include "AppleTlsPskTunnel.h"
#include "WindowsIdentity.h"
#include <array>
#include <cassert>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

using namespace dk::sync::apple;

namespace {

class MemoryBytePipe {
    struct Half {
        std::mutex m;
        std::condition_variable cv;
        std::deque<std::uint8_t> buf;
        bool closed = false;
    };

    class Endpoint final : public IByteStream {
    public:
        Endpoint(std::shared_ptr<Half> rx, std::shared_ptr<Half> tx)
            : rx_(std::move(rx)), tx_(std::move(tx)) {}

        bool writeAll(std::span<const std::uint8_t> data, int) override {
            std::lock_guard lk(tx_->m);
            if (tx_->closed) return false;
            tx_->buf.insert(tx_->buf.end(), data.begin(), data.end());
            tx_->cv.notify_all();
            return true;
        }

        std::optional<std::size_t> readSome(std::span<std::uint8_t> out, int timeoutMs) override {
            std::unique_lock lk(rx_->m);
            if (rx_->buf.empty() && !rx_->closed) {
                rx_->cv.wait_for(lk, std::chrono::milliseconds(timeoutMs),
                                 [&] { return !rx_->buf.empty() || rx_->closed; });
            }
            if (!rx_->buf.empty()) {
                const std::size_t take = std::min<std::size_t>(out.size(), rx_->buf.size());
                for (std::size_t i = 0; i < take; ++i) {
                    out[i] = rx_->buf.front();
                    rx_->buf.pop_front();
                }
                return take;
            }
            if (rx_->closed) return 0;
            return std::nullopt;
        }

        void close() noexcept override {
            {
                std::lock_guard lk(tx_->m);
                tx_->closed = true;
                tx_->cv.notify_all();
            }
            {
                std::lock_guard lk(rx_->m);
                rx_->closed = true;
                rx_->cv.notify_all();
            }
        }

    private:
        std::shared_ptr<Half> rx_;
        std::shared_ptr<Half> tx_;
    };

public:
    MemoryBytePipe() {
        auto aToB = std::make_shared<Half>();
        auto bToA = std::make_shared<Half>();
        a = std::make_unique<Endpoint>(bToA, aToB);
        b = std::make_unique<Endpoint>(aToB, bToA);
    }

    std::unique_ptr<IByteStream> a;
    std::unique_ptr<IByteStream> b;
};

std::span<const std::uint8_t> asBytes(std::string_view s) noexcept {
    return {reinterpret_cast<const std::uint8_t*>(s.data()), s.size()};
}

bool sendRpJson(IByteStream& s, const JsonValue& inner, std::uint64_t seq) {
    JsonValue::Object plain;
    plain.emplace_back("_0", inner);
    JsonValue::Object msg;
    msg.emplace_back("plain", std::move(plain));
    JsonValue::Object env;
    env.emplace_back("message", std::move(msg));
    env.emplace_back("originatedBy", "device");
    env.emplace_back("sequenceNumber", static_cast<std::int64_t>(seq));
    const std::string body = JsonValue(std::move(env)).dump();
    Bytes frame{'R','P','P','a','i','r','i','n','g',
                static_cast<std::uint8_t>((body.size() >> 8) & 0xff),
                static_cast<std::uint8_t>(body.size() & 0xff)};
    frame.insert(frame.end(), body.begin(), body.end());
    return s.writeAll(frame, 2000);
}

bool sendRpEncrypted(IByteStream& s, std::span<const std::uint8_t> ct, std::uint64_t seq) {
    JsonValue::Object se;
    se.emplace_back("_0", crypto::base64Encode(ct));
    JsonValue::Object msg;
    msg.emplace_back("streamEncrypted", std::move(se));
    JsonValue::Object env;
    env.emplace_back("message", std::move(msg));
    env.emplace_back("originatedBy", "device");
    env.emplace_back("sequenceNumber", static_cast<std::int64_t>(seq));
    const std::string body = JsonValue(std::move(env)).dump();
    Bytes frame{'R','P','P','a','i','r','i','n','g',
                static_cast<std::uint8_t>((body.size() >> 8) & 0xff),
                static_cast<std::uint8_t>(body.size() & 0xff)};
    frame.insert(frame.end(), body.begin(), body.end());
    return s.writeAll(frame, 2000);
}

std::optional<JsonValue> recvRp(IByteStream& s) {
    std::array<std::uint8_t, 11> hdr{};
    if (!s.readExact(hdr, 2000)) return std::nullopt;
    const std::size_t len = (std::size_t(hdr[9]) << 8) | hdr[10];
    Bytes body(len);
    if (!s.readExact(body, 2000)) return std::nullopt;
    return JsonValue::parse(std::string_view(reinterpret_cast<const char*>(body.data()), body.size()));
}

JsonValue makeHandshakeReply() {
    JsonValue::Object hs0;
    hs0.emplace_back("wireProtocolVersion", 19);
    JsonValue::Object hs;
    hs.emplace_back("_0", std::move(hs0));
    JsonValue::Object r1;
    r1.emplace_back("handshake", std::move(hs));
    JsonValue::Object resp;
    resp.emplace_back("_1", std::move(r1));
    JsonValue::Object root;
    root.emplace_back("response", std::move(resp));
    return JsonValue(std::move(root));
}

JsonValue makePairingDataEvent(std::span<const std::uint8_t> tlv) {
    JsonValue::Object pd0;
    pd0.emplace_back("data", crypto::base64Encode(tlv));
    JsonValue::Object pd;
    pd.emplace_back("_0", std::move(pd0));
    JsonValue::Object ev0;
    ev0.emplace_back("pairingData", std::move(pd));
    JsonValue::Object ev;
    ev.emplace_back("_0", std::move(ev0));
    JsonValue::Object root;
    root.emplace_back("event", std::move(ev));
    return JsonValue(std::move(root));
}

void runMockPairSetup(IByteStream& dev,
                      std::array<std::uint8_t, 32> devSk,
                      std::array<std::uint8_t, 32> devPk,
                      std::string_view devId,
                      std::array<std::uint8_t, 16> devAltIrk,
                      bool tamperM6Sig) {
    std::uint64_t seq = 0;
    // Handshake
    assert(recvRp(dev).has_value());
    assert(sendRpJson(dev, makeHandshakeReply(), seq++));
    // M1
    assert(recvRp(dev).has_value());
    // Send awaitingUserConsent first to verify consent loop!
    {
        JsonValue::Object ev0;
        ev0.emplace_back("awaitingUserConsent", JsonValue::Object{});
        JsonValue::Object ev;
        ev.emplace_back("_0", std::move(ev0));
        JsonValue::Object root;
        root.emplace_back("event", std::move(ev));
        assert(sendRpJson(dev, JsonValue(std::move(root)), seq++));
    }

    Bytes salt(16);
    assert(crypto::randomBytes(salt));
    crypto::Srp3072Server srp;
    assert(srp.init("Pair-Setup", "000000", salt));
    const Bytes m2 = encodeTlv8(std::array<TlvEntry, 3>{{
        {static_cast<std::uint8_t>(TlvType::State), {0x02}},
        {static_cast<std::uint8_t>(TlvType::Salt), salt},
        {static_cast<std::uint8_t>(TlvType::PublicKey), srp.publicKey()},
    }});
    assert(sendRpJson(dev, makePairingDataEvent(m2), seq++));

    // M3
    auto m3Env = recvRp(dev);
    assert(m3Env.has_value());
    const auto* m3B64 = m3Env->find("message")->find("plain")->find("_0")
                             ->find("event")->find("_0")->find("pairingData")->find("_0")->find("data")->asString();
    auto m3Tlv = decodeTlv8(*crypto::base64Decode(*m3B64));
    assert(m3Tlv.has_value());
    assert(srp.processClientProof(collectTlv(*m3Tlv, TlvType::PublicKey), collectTlv(*m3Tlv, TlvType::Proof)));
    const Bytes m4 = encodeTlv8(std::array<TlvEntry, 2>{{
        {static_cast<std::uint8_t>(TlvType::State), {0x04}},
        {static_cast<std::uint8_t>(TlvType::Proof), srp.serverProof()},
    }});
    assert(sendRpJson(dev, makePairingDataEvent(m4), seq++));

    // M5
    auto m5Env = recvRp(dev);
    assert(m5Env.has_value());
    const auto setupKey = crypto::hkdfSha512(
        asBytes("Pair-Setup-Encrypt-Salt"), srp.sessionKey(), asBytes("Pair-Setup-Encrypt-Info"), 32);
    std::array<std::uint8_t, 32> skArr{};
    std::copy_n(setupKey->begin(), 32, skArr.begin());

    // M6
    const auto accX = crypto::hkdfSha512(
        asBytes("Pair-Setup-Accessory-Sign-Salt"), srp.sessionKey(), asBytes("Pair-Setup-Accessory-Sign-Info"), 32);
    Bytes signBuf;
    signBuf.insert(signBuf.end(), accX->begin(), accX->end());
    signBuf.insert(signBuf.end(), devId.begin(), devId.end());
    signBuf.insert(signBuf.end(), devPk.begin(), devPk.end());
    std::array<std::uint8_t, 64> sig{};
    assert(crypto::ed25519Sign(devSk, signBuf, sig));
    if (tamperM6Sig) sig[0] ^= 0xff;

    OpackValue::Dict info;
    info.emplace_back("altIRK", Bytes(devAltIrk.begin(), devAltIrk.end()));
    info.emplace_back("name", "Test iPhone");
    info.emplace_back("model", "iPhone16,2");
    info.emplace_back("remotepairing_udid", "00008130-MOCK");

    const Bytes m6Plain = encodeTlv8(std::array<TlvEntry, 4>{{
        {static_cast<std::uint8_t>(TlvType::Identifier), Bytes(devId.begin(), devId.end())},
        {static_cast<std::uint8_t>(TlvType::PublicKey), Bytes(devPk.begin(), devPk.end())},
        {static_cast<std::uint8_t>(TlvType::Signature), Bytes(sig.begin(), sig.end())},
        {static_cast<std::uint8_t>(TlvType::Info), encodeOpack(OpackValue(std::move(info)))},
    }});
    static constexpr std::array<std::uint8_t, 12> kPs06{0,0,0,0,'P','S','-','M','s','g','0','6'};
    const auto m6Sealed = crypto::chacha20Poly1305Encrypt(skArr, kPs06, {}, m6Plain);
    const Bytes m6 = encodeTlv8(std::array<TlvEntry, 2>{{
        {static_cast<std::uint8_t>(TlvType::EncryptedData), *m6Sealed},
        {static_cast<std::uint8_t>(TlvType::State), {0x06}},
    }});
    assert(sendRpJson(dev, makePairingDataEvent(m6), seq++));
}

void testPairSetupAndIdentityPinning() {
    std::array<std::uint8_t, 32> devSk{}, devPk{};
    assert(crypto::ed25519GenerateKeypair(devSk, devPk));
    const std::array<std::uint8_t, 16> altIrk{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
    const std::string devId = "DEVICE-ACC-UUID";

    // Valid Pair-Setup
    {
        MemoryBytePipe pipe;
        std::thread srv([&] { runMockPairSetup(*pipe.b, devSk, devPk, devId, altIrk, false); });
        JsonRpPairingTransport tx(*pipe.a);
        AppleRemotePairingClient client;
        IPhonePairingRecord rec;
        assert(client.pairSetup(tx, "Daste-PC", rec, 5000) == PairSetupStatus::ok);
        assert(rec.deviceIdentifier == devId);
        assert(rec.devicePublicKey == devPk);
        assert(rec.altIrk == altIrk);
        assert(rec.deviceName == "Test iPhone");
        assert(rec.deviceModel == "iPhone16,2");
        assert(rec.deviceUdid == "00008130-MOCK");
        pipe.a->close();
        srv.join();
    }

    // Tampered M6 signature must be rejected
    {
        MemoryBytePipe pipe;
        std::thread srv([&] { runMockPairSetup(*pipe.b, devSk, devPk, devId, altIrk, true); });
        JsonRpPairingTransport tx(*pipe.a);
        AppleRemotePairingClient client;
        IPhonePairingRecord rec;
        assert(client.pairSetup(tx, "Daste-PC", rec, 5000) == PairSetupStatus::invalidPeerIdentity);
        pipe.a->close();
        srv.join();
    }
}

void testPairVerifyLegitAndRogue() {
    std::array<std::uint8_t, 32> devSk{}, devPk{}, hostSk{}, hostPk{};
    assert(crypto::ed25519GenerateKeypair(devSk, devPk));
    assert(crypto::ed25519GenerateKeypair(hostSk, hostPk));

    IPhonePairingRecord rec;
    rec.version = 2;
    rec.hostIdentifier = "HOST-UUID";
    rec.hostPrivateKey = hostSk;
    rec.hostPublicKey = hostPk;
    rec.deviceIdentifier = "DEVICE-UUID";
    rec.devicePublicKey = devPk;
    rec.altIrk = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};

    auto runVerifyServer = [&](IByteStream& dev, std::array<std::uint8_t, 32> signKey,
                               std::string_view offeredId, bool expectAbortAfterM2) {
        std::uint64_t seq = 0;
        assert(recvRp(dev).has_value());
        assert(sendRpJson(dev, makeHandshakeReply(), seq++));

        auto m1Env = recvRp(dev);
        assert(m1Env.has_value());
        const auto* m1B64 = m1Env->find("message")->find("plain")->find("_0")
                                 ->find("event")->find("_0")->find("pairingData")->find("_0")->find("data")->asString();
        auto m1Tlv = decodeTlv8(*crypto::base64Decode(*m1B64));
        assert(m1Tlv.has_value());
        const Bytes xPub = collectTlv(*m1Tlv, TlvType::PublicKey);
        assert(xPub.size() == 32);

        std::array<std::uint8_t, 32> yPriv{}, yPub{}, xPubArr{}, shared{};
        std::copy_n(xPub.begin(), 32, xPubArr.begin());
        assert(crypto::x25519GenerateKeypair(yPriv, yPub));
        assert(crypto::x25519SharedSecret(yPriv, xPubArr, shared));

        const auto pvKey = crypto::hkdfSha512(
            asBytes("Pair-Verify-Encrypt-Salt"), shared, asBytes("Pair-Verify-Encrypt-Info"), 32);
        std::array<std::uint8_t, 32> pvKeyArr{};
        std::copy_n(pvKey->begin(), 32, pvKeyArr.begin());

        Bytes signBuf;
        signBuf.insert(signBuf.end(), yPub.begin(), yPub.end());
        signBuf.insert(signBuf.end(), offeredId.begin(), offeredId.end());
        signBuf.insert(signBuf.end(), xPub.begin(), xPub.end());
        std::array<std::uint8_t, 64> sig{};
        assert(crypto::ed25519Sign(signKey, signBuf, sig));

        const Bytes inner = encodeTlv8(std::array<TlvEntry, 2>{{
            {static_cast<std::uint8_t>(TlvType::Identifier), Bytes(offeredId.begin(), offeredId.end())},
            {static_cast<std::uint8_t>(TlvType::Signature), Bytes(sig.begin(), sig.end())},
        }});
        static constexpr std::array<std::uint8_t, 12> kPv02{0,0,0,0,'P','V','-','M','s','g','0','2'};
        const auto sealed = crypto::chacha20Poly1305Encrypt(pvKeyArr, kPv02, {}, inner);
        const Bytes m2 = encodeTlv8(std::array<TlvEntry, 3>{{
            {static_cast<std::uint8_t>(TlvType::State), {0x02}},
            {static_cast<std::uint8_t>(TlvType::PublicKey), Bytes(yPub.begin(), yPub.end())},
            {static_cast<std::uint8_t>(TlvType::EncryptedData), *sealed},
        }});
        assert(sendRpJson(dev, makePairingDataEvent(m2), seq++));

        auto nextMsg = recvRp(dev);
        assert(nextMsg.has_value());
        const auto* ev0 = nextMsg->find("message")->find("plain")->find("_0")->find("event")->find("_0");
        if (expectAbortAfterM2) {
            // Client MUST send pairVerifyFailed and NEVER send M3!
            assert(ev0->find("pairVerifyFailed") != nullptr);
            assert(ev0->find("pairingData") == nullptr);
            return;
        }
        // Legitimate M3 -> verify host signature & reply M4.
        const auto* m3B64 = ev0->find("pairingData")->find("_0")->find("data")->asString();
        auto m3Tlv = decodeTlv8(*crypto::base64Decode(*m3B64));
        assert(m3Tlv.has_value());
        const Bytes m3Sealed = collectTlv(*m3Tlv, TlvType::EncryptedData);
        static constexpr std::array<std::uint8_t, 12> kPv03{0,0,0,0,'P','V','-','M','s','g','0','3'};
        const auto m3Plain = crypto::chacha20Poly1305Decrypt(pvKeyArr, kPv03, {}, m3Sealed);
        assert(m3Plain.has_value());
        const Bytes m4 = encodeTlv8(std::array<TlvEntry, 1>{{
            {static_cast<std::uint8_t>(TlvType::State), {0x04}},
        }});
        assert(sendRpJson(dev, makePairingDataEvent(m4), seq++));

        // Handle createListener encrypted RPC.
        auto clEnv = recvRp(dev);
        assert(clEnv.has_value());
        const auto* ctB64 = clEnv->find("message")->find("streamEncrypted")->find("_0")->asString();
        auto ct = crypto::base64Decode(*ctB64);
        const auto ck = crypto::hkdfSha512({}, shared, asBytes("ClientEncrypt-main"), 32);
        const auto sk = crypto::hkdfSha512({}, shared, asBytes("ServerEncrypt-main"), 32);
        std::array<std::uint8_t, 32> ckArr{}, skArr{};
        std::copy_n(ck->begin(), 32, ckArr.begin());
        std::copy_n(sk->begin(), 32, skArr.begin());
        std::array<std::uint8_t, 12> nonce{};
        auto plainReq = crypto::chacha20Poly1305Decrypt(ckArr, nonce, {}, *ct);
        assert(plainReq.has_value());

        const std::string replyJson = R"({"response":{"_1":{"createListener":{"port":54321}}}})";
        auto replyCt = crypto::chacha20Poly1305Encrypt(skArr, nonce, {}, asBytes(replyJson));
        assert(sendRpEncrypted(dev, *replyCt, seq++));
    };

    // 1. Legitimate device succeeds + createTcpListener returns port 54321.
    {
        MemoryBytePipe pipe;
        std::thread srv([&] { runVerifyServer(*pipe.b, devSk, "DEVICE-UUID", false); });
        JsonRpPairingTransport tx(*pipe.a);
        AppleRemotePairingClient client;
        assert(client.pairVerify(tx, rec, 2000) == PairVerifyStatus::ok);
        assert(client.encryptionKey().size() == 32);
        const auto port = client.createTcpListener(tx, 1234, 2000);
        assert(port.has_value() && *port == 54321);
        pipe.a->close();
        srv.join();
    }

    // 2. Rogue device with wrong Ed25519 key must abort before M3.
    {
        std::array<std::uint8_t, 32> rogueSk{}, roguePk{};
        assert(crypto::ed25519GenerateKeypair(rogueSk, roguePk));
        MemoryBytePipe pipe;
        std::thread srv([&] { runVerifyServer(*pipe.b, rogueSk, "DEVICE-UUID", true); });
        JsonRpPairingTransport tx(*pipe.a);
        AppleRemotePairingClient client;
        assert(client.pairVerify(tx, rec, 2000) == PairVerifyStatus::deviceIdentityMismatch);
        pipe.a->close();
        srv.join();
    }

    // 3. Wrong deviceIdentifier with valid signature must also abort before M3.
    {
        MemoryBytePipe pipe;
        std::thread srv([&] { runVerifyServer(*pipe.b, devSk, "WRONG-DEVICE", true); });
        JsonRpPairingTransport tx(*pipe.a);
        AppleRemotePairingClient client;
        assert(client.pairVerify(tx, rec, 2000) == PairVerifyStatus::deviceIdentityMismatch);
        pipe.a->close();
        srv.join();
    }
}

void testDpapiPersistenceAndLegacyDetection() {
    wchar_t tmpDir[MAX_PATH]{}, tmpName[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH, tmpDir) && GetTempFileNameW(tmpDir, L"rpv", 0, tmpName));
    DeleteFileW(tmpName);
    const std::filesystem::path path(tmpName);
    struct Cleanup {
        std::filesystem::path p;
        ~Cleanup() { std::error_code ec; std::filesystem::remove(p, ec); }
    } cleanup{path};

    IPhonePairingRecord orig;
    orig.hostIdentifier = "HOST-123";
    orig.deviceIdentifier = "DEV-456";
    assert(crypto::ed25519GenerateKeypair(orig.hostPrivateKey, orig.hostPublicKey));
    std::array<std::uint8_t, 32> devSk{};
    assert(crypto::ed25519GenerateKeypair(devSk, orig.devicePublicKey));
    assert(crypto::randomBytes(orig.altIrk));
    orig.deviceName = "iPhone";
    orig.lastEndpoint = "192.168.10.28:49152";

    assert(savePairingRecord(path, orig));
    IPhonePairingRecord loaded;
    assert(loadPairingRecord(path, loaded) == PairingLoadStatus::ok);
    assert(loaded.hostIdentifier == orig.hostIdentifier);
    assert(loaded.deviceIdentifier == orig.deviceIdentifier);
    assert(loaded.hostPrivateKey == orig.hostPrivateKey);
    assert(loaded.devicePublicKey == orig.devicePublicKey);
    assert(loaded.altIrk == orig.altIrk);
    assert(loaded.lastEndpoint == orig.lastEndpoint);

    // Legacy XML plist must be flagged as legacyMissingDeviceKey.
    const std::string legacyXml =
        "<plist><dict><key>alt_irk</key><data>AQIDBAUGBwgJCgsMDQ4PEA==</data></dict></plist>";
    const auto protectedLegacy = dk::sync::win::protect(asBytes(legacyXml), true);
    assert(protectedLegacy.has_value());
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    assert(f != INVALID_HANDLE_VALUE);
    DWORD w = 0;
    assert(WriteFile(f, protectedLegacy->data(), static_cast<DWORD>(protectedLegacy->size()), &w, nullptr));
    CloseHandle(f);

    IPhonePairingRecord dummy;
    assert(loadPairingRecord(path, dummy) == PairingLoadStatus::legacyMissingDeviceKey);
    std::array<std::uint8_t, 16> irk{};
    assert(loadLegacyDiscoveryKeyFromPlist(path, irk));
}

void testTlsPskAndCdTunnel() {
    const Bytes psk(32, 0x5a);
    auto runMockTlsServer = [&](IByteStream& srv, std::span<const std::uint8_t> serverPsk, bool wrongFinished) {
        auto readRec = [&](std::uint8_t& ct, Bytes& payload) -> bool {
            std::array<std::uint8_t, 5> hdr{};
            if (!srv.readExact(hdr, 2000)) return false;
            ct = hdr[0];
            const std::size_t len = (std::size_t(hdr[3]) << 8) | hdr[4];
            payload.resize(len);
            return len == 0 || srv.readExact(payload, 2000);
        };
        auto writeRec = [&](std::uint8_t ct, std::span<const std::uint8_t> payload) -> bool {
            Bytes r{ct, 0x03, 0x03,
                    static_cast<std::uint8_t>((payload.size() >> 8) & 0xff),
                    static_cast<std::uint8_t>(payload.size() & 0xff)};
            r.insert(r.end(), payload.begin(), payload.end());
            return srv.writeAll(r, 2000);
        };
        auto prf384 = [&](std::span<const std::uint8_t> sec, std::string_view label,
                          std::span<const std::uint8_t> seed, std::size_t outLen) -> Bytes {
            Bytes ls(label.begin(), label.end());
            ls.insert(ls.end(), seed.begin(), seed.end());
            auto a = crypto::hmacSha384(sec, ls);
            Bytes out;
            while (out.size() < outLen) {
                Bytes in(a->begin(), a->end());
                in.insert(in.end(), ls.begin(), ls.end());
                auto b = crypto::hmacSha384(sec, in);
                out.insert(out.end(), b->begin(), b->end());
                a = crypto::hmacSha384(sec, *a);
            }
            out.resize(outLen);
            return out;
        };

        std::uint8_t ct = 0;
        Bytes chPayload;
        if (!readRec(ct, chPayload) || ct != 0x16 || chPayload.size() < 38) return;
        std::array<std::uint8_t, 32> clientRandom{}, serverRandom{};
        std::copy_n(chPayload.begin() + 6, 32, clientRandom.begin());
        assert(crypto::randomBytes(serverRandom));

        Bytes transcript = chPayload;
        // ServerHello (0x00AF = TLS_PSK_WITH_AES_256_CBC_SHA384)
        Bytes shBody{0x03, 0x03};
        shBody.insert(shBody.end(), serverRandom.begin(), serverRandom.end());
        shBody.push_back(0x00); // sid len
        shBody.push_back(0x00); shBody.push_back(0xaf);
        shBody.push_back(0x00); // compression null
        Bytes sh{0x02, 0x00, 0x00, static_cast<std::uint8_t>(shBody.size())};
        sh.insert(sh.end(), shBody.begin(), shBody.end());
        Bytes shd{0x0e, 0x00, 0x00, 0x00};
        Bytes flight = sh;
        flight.insert(flight.end(), shd.begin(), shd.end());
        transcript.insert(transcript.end(), flight.begin(), flight.end());
        assert(writeRec(0x16, flight));

        Bytes ckePayload;
        if (!readRec(ct, ckePayload) || ct != 0x16) return;
        transcript.insert(transcript.end(), ckePayload.begin(), ckePayload.end());
        Bytes ccsPayload;
        if (!readRec(ct, ccsPayload) || ct != 0x14) return;
        Bytes finPayload;
        if (!readRec(ct, finPayload) || ct != 0x16) return;

        // Derive master & key block (AES256-CBC-SHA384: 48-byte MAC, 32-byte key)
        Bytes pm{0, static_cast<std::uint8_t>(serverPsk.size())};
        pm.insert(pm.end(), serverPsk.size(), 0);
        pm.push_back(0); pm.push_back(static_cast<std::uint8_t>(serverPsk.size()));
        pm.insert(pm.end(), serverPsk.begin(), serverPsk.end());
        Bytes mSeed(clientRandom.begin(), clientRandom.end());
        mSeed.insert(mSeed.end(), serverRandom.begin(), serverRandom.end());
        const Bytes master = prf384(pm, "master secret", mSeed, 48);

        Bytes kSeed(serverRandom.begin(), serverRandom.end());
        kSeed.insert(kSeed.end(), clientRandom.begin(), clientRandom.end());
        const Bytes kb = prf384(master, "key expansion", kSeed, 48 * 2 + 32 * 2);
        const std::span<const std::uint8_t> cMac(kb.data() + 0, 48);
        const std::span<const std::uint8_t> sMac(kb.data() + 48, 48);
        const std::span<const std::uint8_t> cKey(kb.data() + 96, 32);
        const std::span<const std::uint8_t> sKey(kb.data() + 128, 32);

        auto decrypt = [&](std::uint64_t seq, std::uint8_t rct, std::span<const std::uint8_t> enc) -> std::optional<Bytes> {
            std::array<std::uint8_t, 16> iv{};
            std::copy_n(enc.begin(), 16, iv.begin());
            auto pt = crypto::aesCbcDecrypt(cKey, iv, enc.subspan(16));
            if (!pt || pt->empty()) return std::nullopt;
            const std::size_t pad = pt->back() + 1;
            if (pad > pt->size() || pt->size() - pad < 48) return std::nullopt;
            const std::size_t clen = pt->size() - pad - 48;
            Bytes macIn;
            for (int i = 7; i >= 0; --i) macIn.push_back(static_cast<std::uint8_t>((seq >> (8 * i)) & 0xff));
            macIn.push_back(rct); macIn.push_back(0x03); macIn.push_back(0x03);
            macIn.push_back(static_cast<std::uint8_t>((clen >> 8) & 0xff));
            macIn.push_back(static_cast<std::uint8_t>(clen & 0xff));
            macIn.insert(macIn.end(), pt->begin(), pt->begin() + clen);
            auto exp = crypto::hmacSha384(cMac, macIn);
            if (!crypto::constantTimeEqual({pt->data() + clen, 48}, *exp)) return std::nullopt;
            return Bytes(pt->begin(), pt->begin() + clen);
        };
        auto encrypt = [&](std::uint64_t seq, std::uint8_t rct, std::span<const std::uint8_t> pt) -> Bytes {
            Bytes macIn;
            for (int i = 7; i >= 0; --i) macIn.push_back(static_cast<std::uint8_t>((seq >> (8 * i)) & 0xff));
            macIn.push_back(rct); macIn.push_back(0x03); macIn.push_back(0x03);
            macIn.push_back(static_cast<std::uint8_t>((pt.size() >> 8) & 0xff));
            macIn.push_back(static_cast<std::uint8_t>(pt.size() & 0xff));
            macIn.insert(macIn.end(), pt.begin(), pt.end());
            auto mac = crypto::hmacSha384(sMac, macIn);
            Bytes buf(pt.begin(), pt.end());
            buf.insert(buf.end(), mac->begin(), mac->end());
            const std::size_t padLen = 16 - (buf.size() % 16);
            buf.insert(buf.end(), padLen, static_cast<std::uint8_t>(padLen - 1));
            std::array<std::uint8_t, 16> iv{};
            assert(crypto::randomBytes(iv));
            auto ctOut = crypto::aesCbcEncrypt(sKey, iv, buf);
            Bytes out(iv.begin(), iv.end());
            out.insert(out.end(), ctOut->begin(), ctOut->end());
            return out;
        };

        auto clientFin = decrypt(0, 0x16, finPayload);
        if (!clientFin) {
            if (!wrongFinished) return;
            // Send bogus server CCS + Finished when wrong PSK is tested.
            assert(writeRec(0x14, std::array<std::uint8_t, 1>{0x01}));
            assert(writeRec(0x16, encrypt(0, 0x16, Bytes(16, 0x14))));
            return;
        }
        transcript.insert(transcript.end(), clientFin->begin(), clientFin->end());
        auto th = crypto::sha384(transcript);
        auto svd = prf384(master, "server finished", *th, 12);
        if (wrongFinished) svd[0] ^= 0xff;
        Bytes sFin{0x14, 0x00, 0x00, 0x0c};
        sFin.insert(sFin.end(), svd.begin(), svd.end());
        assert(writeRec(0x14, std::array<std::uint8_t, 1>{0x01}));
        assert(writeRec(0x16, encrypt(0, 0x16, sFin)));

        // CDTunnel handshake
        Bytes cdReqEnc;
        if (!readRec(ct, cdReqEnc) || ct != 0x17) return;
        auto cdReq = decrypt(1, 0x17, cdReqEnc);
        assert(cdReq.has_value() && cdReq->size() > 10);

        const std::string cdRespJson =
            R"({"clientParameters":{"address":"fd00::1","mtu":4096,"netmask":"ffff::"},"serverAddress":"fd00::2","serverRSDPort":58783})";
        Bytes cdResp{'C','D','T','u','n','n','e','l',
                     static_cast<std::uint8_t>((cdRespJson.size() >> 8) & 0xff),
                     static_cast<std::uint8_t>(cdRespJson.size() & 0xff)};
        cdResp.insert(cdResp.end(), cdRespJson.begin(), cdRespJson.end());
        assert(writeRec(0x17, encrypt(1, 0x17, cdResp)));

        // Echo one IPv6 packet back!
        Bytes pktEnc;
        if (!readRec(ct, pktEnc) || ct != 0x17) return;
        auto pkt = decrypt(2, 0x17, pktEnc);
        assert(pkt.has_value() && pkt->size() == 44);
        assert(writeRec(0x17, encrypt(2, 0x17, *pkt)));
    };

    // Valid PSK + CDTunnel + IPv6 packet echo
    {
        MemoryBytePipe pipe;
        std::thread srv([&] { runMockTlsServer(*pipe.b, psk, false); });
        AppleTlsPskTunnel tunnel(*pipe.a);
        assert(tunnel.connect(psk, 2000));
        assert(tunnel.info().clientAddress == "fd00::1");
        assert(tunnel.info().serverAddress == "fd00::2");
        assert(tunnel.info().mtu == 4096);
        assert(tunnel.info().serverRsdPort == 58783);

        Bytes pkt(44, 0xab);
        pkt[0] = 0x60; pkt[4] = 0x00; pkt[5] = 0x04;
        assert(tunnel.sendIpv6Packet(pkt, 2000));
        Bytes rx;
        bool timedOut = false;
        assert(tunnel.recvIpv6Packet(rx, 2000, timedOut));
        assert(rx == pkt);
        tunnel.close();
        srv.join();
    }

    // Wrong PSK must fail handshake
    {
        MemoryBytePipe pipe;
        const Bytes wrongPsk(32, 0x99);
        std::thread srv([&] { runMockTlsServer(*pipe.b, wrongPsk, true); });
        AppleTlsPskTunnel tunnel(*pipe.a);
        assert(!tunnel.connect(psk, 2000));
        tunnel.close();
        srv.join();
    }
}

} // namespace

int main() {
    testPairSetupAndIdentityPinning();
    testPairVerifyLegitAndRogue();
    testDpapiPersistenceAndLegacyDetection();
    testTlsPskAndCdTunnel();
    return 0;
}
