#include "AppleUserspaceTcp.h"
#include "AppleCrypto.h"
#include <cassert>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

using namespace dk::sync::apple;

namespace {

class MemoryPacketLink {
    struct Queue {
        std::mutex m;
        std::condition_variable cv;
        std::deque<Bytes> pkts;
        bool closed = false;
    };

    class Carrier final : public IIpv6PacketCarrier {
    public:
        Carrier(std::shared_ptr<Queue> rx, std::shared_ptr<Queue> tx)
            : rx_(std::move(rx)), tx_(std::move(tx)) {}

        bool sendPacket(std::span<const std::uint8_t> packet, int) override {
            std::lock_guard lk(tx_->m);
            if (tx_->closed) return false;
            tx_->pkts.emplace_back(packet.begin(), packet.end());
            tx_->cv.notify_all();
            return true;
        }

        bool recvPacket(Bytes& outPacket, int timeoutMs, bool& timedOut) override {
            timedOut = false;
            std::unique_lock lk(rx_->m);
            if (rx_->pkts.empty() && !rx_->closed) {
                rx_->cv.wait_for(lk, std::chrono::milliseconds(timeoutMs),
                                 [&] { return !rx_->pkts.empty() || rx_->closed; });
            }
            if (!rx_->pkts.empty()) {
                outPacket = std::move(rx_->pkts.front());
                rx_->pkts.pop_front();
                return true;
            }
            if (rx_->closed) return false;
            timedOut = true;
            return false;
        }

        void closeCarrier() noexcept override {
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
        std::shared_ptr<Queue> rx_;
        std::shared_ptr<Queue> tx_;
    };

public:
    MemoryPacketLink() {
        auto aToB = std::make_shared<Queue>();
        auto bToA = std::make_shared<Queue>();
        a = std::make_unique<Carrier>(bToA, aToB);
        b = std::make_unique<Carrier>(aToB, bToA);
    }

    std::unique_ptr<IIpv6PacketCarrier> a;
    std::unique_ptr<IIpv6PacketCarrier> b;
};

void testMultiplexedBigTransferAndFin() {
    MemoryPacketLink link;
    UserspaceTcpStack client(*link.a, "fd00::1", "fd00::2", 1500, true);
    UserspaceTcpStack server(*link.b, "fd00::2", "fd00::1", 1500, true);
    assert(client.valid() && server.valid());
    assert(server.listen(5000));
    assert(server.listen(6000));

    // 32 KiB payload across many MSS segments + concurrent second stream.
    Bytes payload(32768);
    assert(crypto::randomBytes(payload));

    std::thread serverWorker1([&] {
        auto s = server.accept(5000, 3000);
        assert(s != nullptr);
        Bytes rx(payload.size());
        assert(s->readExact(rx, 4000));
        assert(rx == payload);
        assert(s->writeAll(rx, 4000));
        s->close();
    });

    std::thread serverWorker2([&] {
        auto s = server.accept(6000, 3000);
        assert(s != nullptr);
        std::array<std::uint8_t, 5> buf{};
        assert(s->readExact(buf, 3000));
        assert(std::string_view(reinterpret_cast<char*>(buf.data()), 5) == "hello");
        assert(s->writeAll({reinterpret_cast<const std::uint8_t*>("world"), 5}, 3000));
        s->close();
    });

    auto c1 = client.connect(5000, 3000);
    auto c2 = client.connect(6000, 3000);
    assert(c1 && c2);

    assert(c2->writeAll({reinterpret_cast<const std::uint8_t*>("hello"), 5}, 3000));
    std::array<std::uint8_t, 5> pong{};
    assert(c2->readExact(pong, 3000));
    assert(std::string_view(reinterpret_cast<char*>(pong.data()), 5) == "world");
    // Expect EOF after server closes stream 2.
    std::array<std::uint8_t, 8> eofBuf{};
    auto eofRead = c2->readSome(eofBuf, 2000);
    assert(eofRead.has_value() && *eofRead == 0);

    assert(c1->writeAll(payload, 4000));
    Bytes echo(payload.size());
    assert(c1->readExact(echo, 4000));
    assert(echo == payload);

    serverWorker1.join();
    serverWorker2.join();
    c1->close();
    c2->close();
    client.stop();
    server.stop();
}

void testSingleThreadSteppingModeAndDisconnectWakeup() {
    MemoryPacketLink link;
    // Client in single-thread stepping mode (like USB CoreDeviceProxy), server pumped.
    UserspaceTcpStack client(*link.a, "fd00::1", "fd00::2", 4096, false);
    UserspaceTcpStack server(*link.b, "fd00::2", "fd00::1", 4096, true);
    assert(server.listen(7000));

    std::thread srv([&] {
        auto s = server.accept(7000, 3000);
        assert(s != nullptr);
        std::array<std::uint8_t, 4> req{};
        assert(s->readExact(req, 3000));
        assert(s->writeAll({reinterpret_cast<const std::uint8_t*>("PONG"), 4}, 3000));
        // Abruptly close carrier to verify wakeup on disconnect.
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        server.stop();
    });

    auto c = client.connect(7000, 3000);
    assert(c != nullptr);
    assert(c->writeAll({reinterpret_cast<const std::uint8_t*>("PING"), 4}, 3000));
    std::array<std::uint8_t, 4> resp{};
    assert(c->readExact(resp, 3000));
    assert(std::string_view(reinterpret_cast<char*>(resp.data()), 4) == "PONG");

    // Next read should wake up with EOF (0) instead of hanging.
    std::array<std::uint8_t, 16> tail{};
    auto r = c->readSome(tail, 3000);
    assert(r.has_value() && *r == 0);

    srv.join();
    client.stop();
}

} // namespace

int main() {
    testMultiplexedBigTransferAndFin();
    testSingleThreadSteppingModeAndDisconnectWakeup();
    return 0;
}
