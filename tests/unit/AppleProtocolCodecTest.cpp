#include "AppleTlvOpack.h"
#include "AppleRemoteXpc.h"
#include <array>
#include <cassert>
#include <condition_variable>
#include <cstdint>
#include <deque>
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

void testTlv8() {
    Bytes big(600);
    for (std::size_t i = 0; i < big.size(); ++i) big[i] = static_cast<std::uint8_t>(i * 7);

    const std::vector<TlvEntry> entries{
        {static_cast<std::uint8_t>(TlvType::State), {0x05}},
        {static_cast<std::uint8_t>(TlvType::EncryptedData), big},
    };
    const auto wire = encodeTlv8(entries);
    // 1 State (3 bytes) + 3 EncryptedData chunks (257 + 257 + 92 = 606 bytes)
    assert(wire.size() == 3 + 257 + 257 + 92);

    const auto decoded = decodeTlv8(wire);
    assert(decoded.has_value());
    assert(hasTlv(*decoded, TlvType::State));
    assert(collectTlv(*decoded, TlvType::State) == Bytes{0x05});
    assert(collectTlv(*decoded, TlvType::EncryptedData) == big);

    // Truncated TLV must fail.
    Bytes bad = wire;
    bad.pop_back();
    assert(!decodeTlv8(bad).has_value());
}

void testOpack() {
    Bytes irk{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
              0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10};
    OpackValue::Dict dict;
    dict.emplace_back("altIRK", irk);
    dict.emplace_back("accountID", "acc-123");
    dict.emplace_back("model", "iPhone16,2");
    dict.emplace_back("name", "My iPhone");
    dict.emplace_back("ok", true);
    dict.emplace_back("count", std::uint64_t{42});
    dict.emplace_back("arr", OpackValue::Array{OpackValue("x"), OpackValue(std::uint64_t{7})});

    const OpackValue root(dict);
    const auto encoded = encodeOpack(root);
    const auto decoded = decodeOpack(encoded);
    assert(decoded.has_value());
    assert(*decoded == root);

    // Test OPACK back-reference (0xA1 points to object index 1: "iPhone16,2").
    // Dict(2): "model"(obj 0) -> "iPhone16,2"(obj 1), "name"(obj 2) -> back-ref(obj 1 = 0xA1)
    const Bytes backRefWire{
        0xE2,
        0x45, 'm', 'o', 'd', 'e', 'l',
        0x4A, 'i', 'P', 'h', 'o', 'n', 'e', '1', '6', ',', '2',
        0x44, 'n', 'a', 'm', 'e',
        0xA1
    };
    const auto decodedRef = decodeOpack(backRefWire);
    assert(decodedRef.has_value());
    assert(*decodedRef->find("model")->asString() == "iPhone16,2");
    assert(*decodedRef->find("name")->asString() == "iPhone16,2");
}

void testXpcValueAndMessage() {
    XpcUuid uuid{};
    for (std::uint8_t i = 0; i < 16; ++i) uuid.bytes[i] = i + 1;

    XpcValue::Dict inner;
    inner.emplace_back("command", "PULL");
    inner.emplace_back("count", std::int64_t{-5});
    inner.emplace_back("flag", true);
    inner.emplace_back("bytes", Bytes{0xde, 0xad, 0xbe, 0xef});
    inner.emplace_back("uuid", uuid);
    inner.emplace_back("items", XpcValue::Array{XpcValue("public.utf8-plain-text"), XpcValue(std::uint64_t{1024})});

    XpcMessage msg;
    msg.flags = xpc_flags::DataFlag | xpc_flags::AlwaysSet | xpc_flags::WantingReply;
    msg.messageId = 7;
    msg.body = XpcValue(inner);

    const auto wire = msg.encode();
    assert(wire.has_value());
    bool malformed = false;
    const auto decoded = XpcMessage::tryDecode(*wire, malformed);
    assert(!malformed && decoded.has_value());
    assert(decoded->second == wire->size());
    assert(decoded->first.flags == msg.flags);
    assert(decoded->first.messageId == 7);
    assert(decoded->first.body == msg.body);
}

void testRsdHandshakeOverHttp2Pipe() {
    MemoryBytePipe pipe;

    // Minimal mock RSD server speaking HTTP/2 + RemoteXPC.
    std::thread server([&] {
        // Read HTTP/2 preface.
        std::array<std::uint8_t, 24> preface{};
        assert(pipe.b->readExact(preface, 2000));

        auto readFrame = [&](std::uint8_t& type, std::uint8_t& flags, std::uint32_t& sid, Bytes& body) -> bool {
            std::array<std::uint8_t, 9> hdr{};
            if (!pipe.b->readExact(hdr, 2000)) return false;
            const std::size_t len = (std::size_t(hdr[0]) << 16) | (std::size_t(hdr[1]) << 8) | hdr[2];
            type = hdr[3];
            flags = hdr[4];
            sid = (std::uint32_t(hdr[5]) << 24) | (std::uint32_t(hdr[6]) << 16) |
                  (std::uint32_t(hdr[7]) << 8) | hdr[8];
            body.resize(len);
            return len == 0 || pipe.b->readExact(body, 2000);
        };
        auto writeData = [&](std::uint32_t sid, std::span<const std::uint8_t> payload) {
            Bytes frame(9 + payload.size());
            const auto len = static_cast<std::uint32_t>(payload.size());
            frame[0] = static_cast<std::uint8_t>((len >> 16) & 0xff);
            frame[1] = static_cast<std::uint8_t>((len >> 8) & 0xff);
            frame[2] = static_cast<std::uint8_t>(len & 0xff);
            frame[3] = 0x00;
            frame[4] = 0x00;
            frame[5] = static_cast<std::uint8_t>((sid >> 24) & 0xff);
            frame[6] = static_cast<std::uint8_t>((sid >> 16) & 0xff);
            frame[7] = static_cast<std::uint8_t>((sid >> 8) & 0xff);
            frame[8] = static_cast<std::uint8_t>(sid & 0xff);
            std::copy(payload.begin(), payload.end(), frame.begin() + 9);
            assert(pipe.b->writeAll(frame, 2000));
        };

        // Read client frames until we receive the Handshake XPC dictionary on stream 1.
        Bytes stream1Buf;
        for (;;) {
            std::uint8_t type = 0, flags = 0;
            std::uint32_t sid = 0;
            Bytes body;
            assert(readFrame(type, flags, sid, body));
            if (type == 0x00 && sid == 1) {
                stream1Buf.insert(stream1Buf.end(), body.begin(), body.end());
                bool malformed = false;
                while (auto dec = XpcMessage::tryDecode(stream1Buf, malformed)) {
                    assert(!malformed);
                    stream1Buf.erase(stream1Buf.begin(),
                                     stream1Buf.begin() + static_cast<std::ptrdiff_t>(dec->second));
                    if (dec->first.body && dec->first.body->find("MessageType")) {
                        // Send RSD Services reply on stream 1.
                        XpcValue::Dict pasteSvc;
                        pasteSvc.emplace_back("Entitlement", "com.apple.coredevice.pasteboardservice");
                        pasteSvc.emplace_back("Port", "61001");
                        XpcValue::Dict pasteProps;
                        pasteProps.emplace_back("UsesRemoteXPC", true);
                        pasteSvc.emplace_back("Properties", std::move(pasteProps));

                        XpcValue::Dict services;
                        services.emplace_back("com.apple.coredevice.pasteboardservice", std::move(pasteSvc));

                        XpcValue::Dict replyProps;
                        replyProps.emplace_back("UniqueDeviceID", "00008130-TEST");
                        replyProps.emplace_back("ProductType", "iPhone16,2");

                        XpcValue::Dict reply;
                        reply.emplace_back("MessageType", "Handshake");
                        reply.emplace_back("MessagingProtocolVersion", std::uint64_t{7});
                        reply.emplace_back("Services", std::move(services));
                        reply.emplace_back("Properties", std::move(replyProps));

                        XpcMessage replyMsg{xpc_flags::DataFlag | xpc_flags::AlwaysSet, 1, XpcValue(std::move(reply))};
                        const auto wire = replyMsg.encode();
                        assert(wire.has_value());
                        writeData(1, *wire);
                        return;
                    }
                }
            }
        }
    });

    const auto rsd = performRsdHandshake(*pipe.a, defaultRsdHostUuid(), 2000);
    assert(rsd.has_value());
    assert(rsd->udid == "00008130-TEST");
    assert(rsd->productType == "iPhone16,2");
    const auto it = rsd->services.find("com.apple.coredevice.pasteboardservice");
    assert(it != rsd->services.end());
    assert(it->second.port == 61001);
    assert(it->second.usesRemoteXpc);

    pipe.a->close();
    server.join();
}

void testSendFileTransfer() {
    MemoryBytePipe pipe;
    std::thread server([&] {
        std::array<std::uint8_t, 24> preface{};
        assert(pipe.b->readExact(preface, 2000));

        auto readFrame = [&](std::uint8_t& type, std::uint8_t& flags, std::uint32_t& sid, Bytes& body) -> bool {
            std::array<std::uint8_t, 9> hdr{};
            if (!pipe.b->readExact(hdr, 2000)) return false;
            const std::size_t len = (std::size_t(hdr[0]) << 16) | (std::size_t(hdr[1]) << 8) | hdr[2];
            type = hdr[3];
            flags = hdr[4];
            sid = (std::uint32_t(hdr[5]) << 24) | (std::uint32_t(hdr[6]) << 16) |
                  (std::uint32_t(hdr[7]) << 8) | hdr[8];
            body.resize(len);
            return len == 0 || pipe.b->readExact(body, 2000);
        };

        auto collectStream = [&](std::uint32_t expectedSid) -> Bytes {
            bool sawHeaders = false;
            Bytes data;
            for (;;) {
                std::uint8_t type = 0, flags = 0;
                std::uint32_t sid = 0;
                Bytes body;
                assert(readFrame(type, flags, sid, body));
                if (sid != expectedSid) continue;
                if (type == 0x01) {
                    assert((flags & 0x04) != 0); // END_HEADERS
                    sawHeaders = true;
                } else if (type == 0x00) {
                    assert(sawHeaders);
                    data.insert(data.end(), body.begin(), body.end());
                    if ((flags & 0x01) != 0) break; // END_STREAM
                }
            }
            return data;
        };

        // 1st file transfer on stream 5
        const Bytes rx5 = collectStream(5);
        bool malformed = false;
        const auto dec5 = XpcMessage::tryDecode(rx5, malformed);
        assert(!malformed && dec5.has_value());
        assert(dec5->first.flags == (xpc_flags::FileTxStreamRequest | xpc_flags::AlwaysSet));
        assert(dec5->first.messageId == 1);
        assert(!dec5->first.body.has_value());
        const Bytes payload5(rx5.begin() + static_cast<std::ptrdiff_t>(dec5->second), rx5.end());
        assert((payload5 == Bytes{10, 20, 30, 40}));

        // 2nd file transfer advances to stream 7
        const Bytes rx7 = collectStream(7);
        const auto dec7 = XpcMessage::tryDecode(rx7, malformed);
        assert(!malformed && dec7.has_value());
        assert(dec7->first.flags == (xpc_flags::FileTxStreamRequest | xpc_flags::AlwaysSet));
        assert(dec7->first.messageId == 2);
        assert(dec7->second == rx7.size()); // empty payload
    });

    RemoteXpcSession xpc(*pipe.a);
    assert(xpc.init(2000));
    const Bytes p1{10, 20, 30, 40};
    assert(xpc.sendFileTransfer(1, p1, 2000));
    assert(xpc.sendFileTransfer(2, {}, 2000));
    pipe.a->close();
    server.join();
}

} // namespace

int main() {
    testTlv8();
    testOpack();
    testXpcValueAndMessage();
    testRsdHandshakeOverHttp2Pipe();
    testSendFileTransfer();
    return 0;
}
