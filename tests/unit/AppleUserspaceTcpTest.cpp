#include "AppleUserspaceTcp.h"
#include "AppleCrypto.h"
#include <cassert>
#include <condition_variable>
#include <cstdint>
#include <atomic>
#include <array>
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

Bytes buildRawIpv6Tcp(
    std::array<std::uint8_t, 16> srcIp, std::array<std::uint8_t, 16> dstIp,
    std::uint16_t srcPort, std::uint16_t dstPort,
    std::uint32_t seq, std::uint32_t ack, std::uint8_t flags, std::uint16_t window) {
    Bytes pkt(60, 0);
    pkt[0] = 0x60;
    pkt[5] = 20;
    pkt[6] = 6;
    pkt[7] = 64;
    std::copy(srcIp.begin(), srcIp.end(), pkt.begin() + 8);
    std::copy(dstIp.begin(), dstIp.end(), pkt.begin() + 24);
    auto* tcp = pkt.data() + 40;
    tcp[0] = static_cast<std::uint8_t>(srcPort >> 8);
    tcp[1] = static_cast<std::uint8_t>(srcPort & 0xff);
    tcp[2] = static_cast<std::uint8_t>(dstPort >> 8);
    tcp[3] = static_cast<std::uint8_t>(dstPort & 0xff);
    tcp[4] = static_cast<std::uint8_t>(seq >> 24);
    tcp[5] = static_cast<std::uint8_t>((seq >> 16) & 0xff);
    tcp[6] = static_cast<std::uint8_t>((seq >> 8) & 0xff);
    tcp[7] = static_cast<std::uint8_t>(seq & 0xff);
    tcp[8] = static_cast<std::uint8_t>(ack >> 24);
    tcp[9] = static_cast<std::uint8_t>((ack >> 16) & 0xff);
    tcp[10] = static_cast<std::uint8_t>((ack >> 8) & 0xff);
    tcp[11] = static_cast<std::uint8_t>(ack & 0xff);
    tcp[12] = 0x50;
    tcp[13] = flags;
    tcp[14] = static_cast<std::uint8_t>(window >> 8);
    tcp[15] = static_cast<std::uint8_t>(window & 0xff);
    std::uint32_t sum = 0;
    auto addSpan = [&](const std::uint8_t* p, std::size_t n) {
        for (std::size_t i = 0; i + 1 < n; i += 2) sum += (std::uint32_t(p[i]) << 8) | p[i + 1];
    };
    addSpan(srcIp.data(), 16);
    addSpan(dstIp.data(), 16);
    sum += 20;
    sum += 6;
    addSpan(tcp, 20);
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    const std::uint16_t csum = static_cast<std::uint16_t>(~sum & 0xffff);
    tcp[16] = static_cast<std::uint8_t>(csum >> 8);
    tcp[17] = static_cast<std::uint8_t>(csum & 0xff);
    return pkt;
}

class RawInspectCarrier final : public IIpv6PacketCarrier {
public:
    std::mutex m;
    std::condition_variable cv;
    std::deque<Bytes> rxQueue;
    std::vector<Bytes> txPackets;
    bool closed = false;

    void inject(Bytes pkt) {
        {
            std::lock_guard lk(m);
            rxQueue.push_back(std::move(pkt));
        }
        cv.notify_all();
    }

    bool sendPacket(std::span<const std::uint8_t> packet, int) override {
        {
            std::lock_guard lk(m);
            if (closed) return false;
            txPackets.emplace_back(packet.begin(), packet.end());
        }
        cv.notify_all();
        return true;
    }

    bool recvPacket(Bytes& outPacket, int timeoutMs, bool& timedOut) override {
        timedOut = false;
        std::unique_lock lk(m);
        if (rxQueue.empty() && !closed) {
            cv.wait_for(lk, std::chrono::milliseconds(timeoutMs),
                        [&] { return !rxQueue.empty() || closed; });
        }
        if (!rxQueue.empty()) {
            outPacket = std::move(rxQueue.front());
            rxQueue.pop_front();
            return true;
        }
        if (closed) return false;
        timedOut = true;
        return false;
    }

    void closeCarrier() noexcept override {
        {
            std::lock_guard lk(m);
            closed = true;
        }
        cv.notify_all();
    }
};

void testKeepaliveAckRfc5961RstAndGracefulClose() {
    RawInspectCarrier raw;
    constexpr std::array<std::uint8_t, 16> clientIp{0xfd, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,1};
    constexpr std::array<std::uint8_t, 16> peerIp{0xfd, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,2};
    UserspaceTcpStack client(raw, "fd00::1", "fd00::2", 1500, false);

    // Drive handshake manually using stepOnce() + injected peer SYN|ACK.
    std::unique_ptr<VirtualTcpStream> stream;
    std::thread connector([&] { stream = client.connect(5000, 3000); });
    // Wait for SYN
    std::uint16_t localPort = 0;
    std::uint32_t clientSeq = 0;
    {
        std::unique_lock lk(raw.m);
        assert(raw.cv.wait_for(lk, std::chrono::seconds(2), [&] { return !raw.txPackets.empty(); }));
        const auto& syn = raw.txPackets.front();
        localPort = static_cast<std::uint16_t>((syn[40] << 8) | syn[41]);
        clientSeq = (std::uint32_t(syn[44]) << 24) | (std::uint32_t(syn[45]) << 16) |
                    (std::uint32_t(syn[46]) << 8) | syn[47];
    }
    const std::uint32_t peerSeq0 = 0x50001000u;
    raw.inject(buildRawIpv6Tcp(peerIp, clientIp, 5000, localPort, peerSeq0, clientSeq + 1, 0x12 /*SYN|ACK*/, 65535));
    connector.join();
    assert(stream != nullptr);

    const std::uint32_t rcvNxt = peerSeq0 + 1;
    std::size_t txBefore = raw.txPackets.size();

    // 1) TCP Keepalive probe: seq = rcvNxt - 1, 0 payload, ACK flag -> must reply pure ACK.
    raw.inject(buildRawIpv6Tcp(peerIp, clientIp, 5000, localPort, rcvNxt - 1, clientSeq + 1, 0x10 /*ACK*/, 65535));
    assert(client.stepOnce(500));
    assert(raw.txPackets.size() == txBefore + 1);
    assert((raw.txPackets.back()[53] & 0x17) == 0x10); // ACK only

    // 2) RFC 5961 out-of-window RST -> silently dropped (no tx, stream stays open).
    txBefore = raw.txPackets.size();
    raw.inject(buildRawIpv6Tcp(peerIp, clientIp, 5000, localPort, rcvNxt - 10, 0, 0x04 /*RST*/, 0));
    assert(client.stepOnce(500));
    assert(raw.txPackets.size() == txBefore);

    // 3) RFC 5961 in-window non-exact RST -> challenge ACK, stream still open.
    raw.inject(buildRawIpv6Tcp(peerIp, clientIp, 5000, localPort, rcvNxt + 10, 0, 0x04 /*RST*/, 0));
    assert(client.stepOnce(500));
    assert(raw.txPackets.size() == txBefore + 1);
    assert((raw.txPackets.back()[53] & 0x17) == 0x10); // Challenge ACK

    // 4) Graceful close: client sends FIN|ACK, peer subsequently sends FIN|ACK -> client replies ACK (not RST!).
    txBefore = raw.txPackets.size();
    stream->close();
    assert(raw.txPackets.size() == txBefore + 1);
    assert((raw.txPackets.back()[53] & 0x05) == 0x01); // FIN (no RST)
    raw.inject(buildRawIpv6Tcp(peerIp, clientIp, 5000, localPort, rcvNxt, clientSeq + 2, 0x11 /*FIN|ACK*/, 65535));
    assert(client.stepOnce(500));
    assert(raw.txPackets.size() == txBefore + 2);
    assert((raw.txPackets.back()[53] & 0x04) == 0); // NOT RST
    assert((raw.txPackets.back()[53] & 0x10) == 0x10); // ACK

    // 5) Exact rcvNxt RST resets another stream.
    {
        std::unique_ptr<VirtualTcpStream> stream2;
        std::thread connector2([&] { stream2 = client.connect(5001, 3000); });
        std::uint16_t localPort2 = 0;
        std::uint32_t clientSeq2 = 0;
        {
            std::unique_lock lk(raw.m);
            const std::size_t prevSize = raw.txPackets.size();
            assert(raw.cv.wait_for(lk, std::chrono::seconds(2), [&] {
                return raw.txPackets.size() > prevSize;
            }));
            const auto& syn2 = raw.txPackets.back();
            localPort2 = static_cast<std::uint16_t>((syn2[40] << 8) | syn2[41]);
            clientSeq2 = (std::uint32_t(syn2[44]) << 24) | (std::uint32_t(syn2[45]) << 16) |
                         (std::uint32_t(syn2[46]) << 8) | syn2[47];
        }
        const std::uint32_t peerSeq2 = 0x60002000u;
        raw.inject(buildRawIpv6Tcp(peerIp, clientIp, 5001, localPort2, peerSeq2, clientSeq2 + 1, 0x12 /*SYN|ACK*/, 65535));
        connector2.join();
        assert(stream2 != nullptr);

        // Exact rcvNxt = peerSeq2 + 1 RST must reset the stream cleanly.
        raw.inject(buildRawIpv6Tcp(peerIp, clientIp, 5001, localPort2, peerSeq2 + 1, 0, 0x04 /*RST*/, 0));
        assert(client.stepOnce(500));
        const Bytes oneByte{'x'};
        assert(!stream2->writeAll(oneByte, 200));
        std::array<std::uint8_t, 16> rxBuf{};
        const auto got = stream2->readSome(rxBuf, 200);
        assert(!got || *got == 0);
    }
    client.stop();
}

} // namespace

// A carrier whose recv blocks until it is closed or told to fail, and that
// counts how often the stack closes it.
class CountingCarrier final : public IIpv6PacketCarrier {
public:
    std::atomic<int> closes{0};
    std::atomic<bool> fail{false};
    bool sendPacket(std::span<const std::uint8_t>, int) override { return !closed_.load(); }
    bool recvPacket(Bytes&, int timeoutMs, bool& timedOut) override {
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (std::chrono::steady_clock::now() < until) {
            if (closed_.load() || fail.load()) {
                timedOut = false;
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        timedOut = true;
        return false;
    }
    void closeCarrier() noexcept override {
        ++closes;
        closed_.store(true);
    }

private:
    std::atomic<bool> closed_{false};
};

// Regression: the pusher (failed send), the coordinator (session ended) and
// service stop could all call stop() at once and join the same pump thread;
// MSVC threw std::system_error ("no such process") out of the noexcept stop().
void testConcurrentStopJoinsOnce() {
    for (int round = 0; round < 40; ++round) {
        CountingCarrier carrier;
        auto stack = std::make_unique<UserspaceTcpStack>(carrier, "fd00::1", "fd00::2", 1500, true);
        assert(stack->valid());
        std::atomic<bool> go{false};
        std::vector<std::thread> callers;
        for (int i = 0; i < 6; ++i) {
            callers.emplace_back([&] {
                while (!go.load()) std::this_thread::yield();
                stack->stop();
                assert(stack->stopped());
            });
        }
        go.store(true);
        for (auto& t : callers) t.join();
        assert(carrier.closes.load() == 1);
        stack->stop(); // again, after everyone: still a no-op
        stack.reset(); // destructor stops a third time
        assert(carrier.closes.load() == 1);
    }
}

// The pump can stop by itself when the carrier fails. stopped() is then true,
// but stop() must still close the carrier and join the pump thread.
void testStopAfterPumpExitedByItself() {
    CountingCarrier carrier;
    auto stack = std::make_unique<UserspaceTcpStack>(carrier, "fd00::1", "fd00::2", 1500, true);
    carrier.fail.store(true);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (!stack->stopped() && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    assert(stack->stopped());
    assert(carrier.closes.load() == 0);
    std::thread other([&] { stack->stop(); });
    stack->stop();
    other.join();
    assert(carrier.closes.load() == 1);
    stack.reset();
    assert(carrier.closes.load() == 1);
}

// Stopping while a stream is open and being closed from another thread.
void testStopRacesStreamClose() {
    for (int round = 0; round < 20; ++round) {
        MemoryPacketLink link;
        UserspaceTcpStack server(*link.b, "fd00::2", "fd00::1", 1500, true);
        UserspaceTcpStack client(*link.a, "fd00::1", "fd00::2", 1500, true);
        assert(server.listen(7000));
        std::unique_ptr<VirtualTcpStream> accepted;
        std::thread acceptor([&] { accepted = server.accept(7000, 3000); });
        auto stream = client.connect(7000, 3000);
        acceptor.join();
        assert(stream && accepted);
        std::atomic<bool> go{false};
        std::thread a([&] { while (!go.load()) std::this_thread::yield(); client.stop(); });
        std::thread b([&] { while (!go.load()) std::this_thread::yield(); stream->close(); });
        std::thread c([&] { while (!go.load()) std::this_thread::yield(); client.stop(); });
        go.store(true);
        a.join();
        b.join();
        c.join();
        assert(client.stopped());
        std::array<std::uint8_t, 4> buf{};
        assert(!stream->readSome(buf, 50).value_or(0));
        server.stop();
    }
}

int main() {
    testMultiplexedBigTransferAndFin();
    testSingleThreadSteppingModeAndDisconnectWakeup();
    testKeepaliveAckRfc5961RstAndGracefulClose();
    testConcurrentStopJoinsOnce();
    testStopAfterPumpExitedByItself();
    testStopRacesStreamClose();
    return 0;
}
