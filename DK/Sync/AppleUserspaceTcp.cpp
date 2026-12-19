#include <winsock2.h>
#include <ws2tcpip.h>
#include "AppleUserspaceTcp.h"
#include "AppleCrypto.h"
#include <algorithm>
#include <chrono>
#include <cstring>

namespace dk::sync::apple {
namespace {

constexpr std::uint8_t kTcpFin = 0x01;
constexpr std::uint8_t kTcpSyn = 0x02;
constexpr std::uint8_t kTcpRst = 0x04;
constexpr std::uint8_t kTcpPsh = 0x08;
constexpr std::uint8_t kTcpAck = 0x10;
constexpr std::size_t kMaxRxBuffer = 256 * 1024;

std::uint16_t readBe16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>((std::uint16_t(p[0]) << 8) | p[1]);
}

std::uint32_t readBe32(const std::uint8_t* p) noexcept {
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) |
           (std::uint32_t(p[2]) << 8) | p[3];
}

void writeBe16(std::uint8_t* p, std::uint16_t v) noexcept {
    p[0] = static_cast<std::uint8_t>((v >> 8) & 0xff);
    p[1] = static_cast<std::uint8_t>(v & 0xff);
}

void writeBe32(std::uint8_t* p, std::uint32_t v) noexcept {
    p[0] = static_cast<std::uint8_t>((v >> 24) & 0xff);
    p[1] = static_cast<std::uint8_t>((v >> 16) & 0xff);
    p[2] = static_cast<std::uint8_t>((v >> 8) & 0xff);
    p[3] = static_cast<std::uint8_t>(v & 0xff);
}

std::uint16_t ipv6TcpChecksum(
    const std::array<std::uint8_t, 16>& src,
    const std::array<std::uint8_t, 16>& dst,
    std::span<const std::uint8_t> tcpSegment) noexcept {
    std::uint32_t sum = 0;
    auto addBytes = [&](std::span<const std::uint8_t> data) {
        std::size_t i = 0;
        for (; i + 1 < data.size(); i += 2) {
            sum += (std::uint32_t(data[i]) << 8) | data[i + 1];
        }
        if (i < data.size()) sum += std::uint32_t(data[i]) << 8;
    };
    addBytes(src);
    addBytes(dst);
    const std::uint32_t len = static_cast<std::uint32_t>(tcpSegment.size());
    sum += (len >> 16) & 0xffff;
    sum += len & 0xffff;
    sum += 6; // next header = TCP
    addBytes(tcpSegment);
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    return static_cast<std::uint16_t>(~sum & 0xffff);
}

bool parseIpv6(std::string_view text, std::array<std::uint8_t, 16>& out) noexcept {
    std::string clean(text);
    const auto zone = clean.find('%');
    if (zone != clean.npos) clean.resize(zone);
    in6_addr addr{};
    if (InetPtonA(AF_INET6, clean.c_str(), &addr) != 1) return false;
    std::memcpy(out.data(), addr.u.Byte, 16);
    return true;
}

std::uint32_t randomSeq() noexcept {
    std::array<std::uint8_t, 4> b{};
    if (!crypto::randomBytes(b)) return 0x12345678u;
    return readBe32(b.data());
}

} // namespace

struct VirtualTcpStream::ControlBlock {
    enum class State { SynSent, SynReceived, Established, FinWait1, FinWait2, CloseWait, TimeWait, Closed };

    std::uint16_t localPort = 0;
    std::uint16_t remotePort = 0;
    State state = State::SynSent;
    std::uint32_t sndUna = 0;
    std::uint32_t sndNxt = 0;
    std::uint32_t rcvNxt = 0;
    std::uint16_t peerWindow = 65535;
    std::uint16_t peerMss = 1440;
    bool peerFin = false;
    bool reset = false;
    bool closedByApp = false;
    std::chrono::steady_clock::time_point closedAt{};
    std::deque<std::uint8_t> rxBuf;

    std::uint16_t localWindow() const noexcept {
        if (closedByApp || state == State::FinWait1 || state == State::FinWait2 ||
            state == State::TimeWait || state == State::Closed || rxBuf.size() >= kMaxRxBuffer) {
            return 0;
        }
        return static_cast<std::uint16_t>(std::min<std::size_t>(65535, kMaxRxBuffer - rxBuf.size()));
    }
};

VirtualTcpStream::VirtualTcpStream(
    UserspaceTcpStack& stack, std::shared_ptr<ControlBlock> cb) noexcept
    : stack_(stack), cb_(std::move(cb)) {}

VirtualTcpStream::~VirtualTcpStream() {
    close();
}

bool VirtualTcpStream::writeAll(std::span<const std::uint8_t> data, int timeoutMs) {
    if (data.empty()) return true;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    std::size_t off = 0;
    while (off < data.size()) {
        Bytes pkt;
        {
            std::lock_guard lk(stack_.mutex_);
            if (stack_.stopped_ || cb_->reset || cb_->closedByApp ||
                (cb_->state != ControlBlock::State::Established &&
                 cb_->state != ControlBlock::State::CloseWait)) {
                return false;
            }
            const std::uint32_t inFlight = cb_->sndNxt - cb_->sndUna;
            const std::uint32_t wnd = std::max<std::uint32_t>(cb_->peerWindow, 1);
            if (cb_->peerWindow > 0 && inFlight < wnd) {
                const std::size_t effMss = std::min<std::size_t>(stack_.mss_, cb_->peerMss);
                const std::size_t avail = static_cast<std::size_t>(wnd - inFlight);
                const std::size_t chunk = std::min<std::size_t>({effMss, avail, data.size() - off});
                pkt = stack_.buildTcpPacket(
                    cb_->localPort, cb_->remotePort,
                    cb_->sndNxt, cb_->rcvNxt,
                    kTcpAck | kTcpPsh, cb_->localWindow(),
                    {}, data.subspan(off, chunk));
                cb_->sndNxt += static_cast<std::uint32_t>(chunk);
                off += chunk;
            }
        }
        if (!pkt.empty()) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now()).count();
            if (left <= 0 || !stack_.sendRawPacket(pkt, static_cast<int>(left))) return false;
            continue;
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) return false;
        if (!stack_.waitStream(*cb_, static_cast<int>(left), [&] {
                if (stack_.stopped_ || cb_->reset || cb_->closedByApp) return true;
                return cb_->peerWindow > 0 && (cb_->sndNxt - cb_->sndUna) < cb_->peerWindow;
            })) {
            return false;
        }
    }
    return true;
}

std::optional<std::size_t> VirtualTcpStream::readSome(std::span<std::uint8_t> out, int timeoutMs) {
    if (out.empty()) return 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        Bytes winAck;
        std::size_t copied = 0;
        bool eof = false;
        {
            std::lock_guard lk(stack_.mutex_);
            if (!cb_->rxBuf.empty()) {
                const std::uint16_t prevWin = cb_->localWindow();
                copied = std::min<std::size_t>(out.size(), cb_->rxBuf.size());
                for (std::size_t i = 0; i < copied; ++i) {
                    out[i] = cb_->rxBuf.front();
                    cb_->rxBuf.pop_front();
                }
                const std::uint16_t newWin = cb_->localWindow();
                if (prevWin < 8192 && newWin >= 32768 && !cb_->closedByApp && !cb_->reset) {
                    winAck = stack_.buildTcpPacket(
                        cb_->localPort, cb_->remotePort,
                        cb_->sndNxt, cb_->rcvNxt,
                        kTcpAck, newWin, {}, {});
                }
            } else if (cb_->peerFin || cb_->reset ||
                       cb_->state == ControlBlock::State::Closed ||
                       cb_->closedByApp || stack_.stopped_) {
                eof = true;
            }
        }
        if (!winAck.empty()) {
            stack_.sendRawPacket(winAck, 1000);
        }
        if (copied > 0) return copied;
        if (eof) return 0;

        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) return std::nullopt;
        if (!stack_.waitStream(*cb_, static_cast<int>(left), [&] {
                return !cb_->rxBuf.empty() || cb_->peerFin || cb_->reset ||
                       cb_->state == ControlBlock::State::Closed ||
                       cb_->closedByApp || stack_.stopped_;
            })) {
            return std::nullopt;
        }
    }
}

void VirtualTcpStream::close() noexcept {
    Bytes finPkt;
    {
        std::lock_guard lk(stack_.mutex_);
        if (cb_->closedByApp) return;
        cb_->closedByApp = true;
        cb_->closedAt = std::chrono::steady_clock::now();
        if ((cb_->state == ControlBlock::State::Established ||
             cb_->state == ControlBlock::State::CloseWait ||
             cb_->state == ControlBlock::State::SynSent) && !stack_.stopped_) {
            const std::uint8_t flags = (cb_->state == ControlBlock::State::SynSent)
                                           ? (kTcpRst | kTcpAck)
                                           : (kTcpFin | kTcpAck);
            finPkt = stack_.buildTcpPacket(
                cb_->localPort, cb_->remotePort,
                cb_->sndNxt, cb_->rcvNxt, flags, 0, {}, {});
            if (flags & kTcpFin) ++cb_->sndNxt;
            if (cb_->state == ControlBlock::State::Established) {
                cb_->state = ControlBlock::State::FinWait1;
            } else if (cb_->state == ControlBlock::State::CloseWait) {
                cb_->state = ControlBlock::State::TimeWait;
            } else {
                cb_->state = ControlBlock::State::Closed;
            }
        }
        // Keep closing/TimeWait control blocks until the 5s sweep so peer FIN/ACK
        // does not get treated as an unknown tuple and answered with a spurious RST.
        if (cb_->state == ControlBlock::State::SynSent) {
            stack_.streams_.erase({cb_->localPort, cb_->remotePort});
        }
        stack_.sweepClosedStreamsLocked();
    }
    stack_.cv_.notify_all();
    if (!finPkt.empty()) {
        stack_.sendRawPacket(finPkt, 1000);
    }
}

// ---------------- UserspaceTcpStack ----------------

UserspaceTcpStack::UserspaceTcpStack(
    IIpv6PacketCarrier& carrier,
    std::string_view localIpv6,
    std::string_view peerIpv6,
    std::uint16_t mtu,
    bool startPumpThread)
    : carrier_(carrier), pumpThreadMode_(startPumpThread) {
    if (!parseIpv6(localIpv6, localAddr_) || !parseIpv6(peerIpv6, peerAddr_)) return;
    const std::uint16_t clampedMtu = std::min<std::uint16_t>(mtu, 8192);
    mss_ = clampedMtu > 60 ? static_cast<std::uint16_t>(clampedMtu - 60) : 512;
    valid_ = true;
    if (pumpThreadMode_) {
        pumpThread_ = std::thread([this] {
            while (!stopped_.load()) {
                if (!stepOnce(50)) break;
            }
            {
                std::lock_guard lk(mutex_);
                stopped_ = true;
                for (auto& [k, cb] : streams_) cb->reset = true;
            }
            cv_.notify_all();
        });
    }
}

UserspaceTcpStack::~UserspaceTcpStack() {
    stop();
    // stop() leaves the pump unjoined only when it runs on the pump itself.
    // A joinable std::thread in a destructor terminates the process, so let
    // it go; nothing on the pump touches the stack after this returns.
    if (pumpThread_.joinable()) {
        try { pumpThread_.detach(); } catch (...) {}
    }
}

void UserspaceTcpStack::stop() noexcept {
    // Several threads can stop the same stack at once: the pusher after a
    // failed send, the coordinator when its session ends, service stop and the
    // destructor. Serialize the whole shutdown on its own lifecycle lock so
    // exactly one caller closes the carrier and joins the pump, and the others
    // wait until that has finished. Two concurrent join() calls on the same
    // std::thread are undefined; MSVC threw std::system_error ("no such
    // process") out of this noexcept function and terminated Daste.
    //
    // stopped_ only says the pump should stop or has stopped by itself (the
    // carrier failed). It does not mean the carrier was closed or the thread
    // joined, so those are tracked separately.
    stopped_.store(true);
    cv_.notify_all();
    std::lock_guard life(lifecycleMutex_);
    if (!carrierClosed_) {
        carrierClosed_ = true;
        carrier_.closeCarrier();
    }
    cv_.notify_all();
    if (!pumpJoined_) {
        if (pumpThread_.joinable()) {
            if (pumpThread_.get_id() == std::this_thread::get_id()) {
                // Never join from the pump itself; a later stop() or the
                // destructor on another thread joins it.
                return;
            }
            // mutex_ is not held here: the pump takes it on its way out.
            try {
                pumpThread_.join();
            } catch (...) {
                if (pumpThread_.joinable()) {
                    try { pumpThread_.detach(); } catch (...) {}
                }
            }
        }
        pumpJoined_ = true;
    }
    std::lock_guard lk(mutex_);
    for (auto& [k, cb] : streams_) cb->reset = true;
    streams_.clear();
    listeners_.clear();
    cv_.notify_all();
}

Bytes UserspaceTcpStack::buildTcpPacket(
    std::uint16_t srcPort, std::uint16_t dstPort,
    std::uint32_t seq, std::uint32_t ack,
    std::uint8_t flags, std::uint16_t window,
    std::span<const std::uint8_t> options,
    std::span<const std::uint8_t> payload) const {
    const std::size_t tcpHdrLen = 20 + options.size();
    const std::size_t tcpLen = tcpHdrLen + payload.size();
    Bytes pkt(40 + tcpLen, 0);

    // IPv6 header
    pkt[0] = 0x60;
    writeBe16(pkt.data() + 4, static_cast<std::uint16_t>(tcpLen));
    pkt[6] = 6;  // TCP
    pkt[7] = 64; // hop limit
    std::copy(localAddr_.begin(), localAddr_.end(), pkt.begin() + 8);
    std::copy(peerAddr_.begin(), peerAddr_.end(), pkt.begin() + 24);

    // TCP header
    std::uint8_t* tcp = pkt.data() + 40;
    writeBe16(tcp + 0, srcPort);
    writeBe16(tcp + 2, dstPort);
    writeBe32(tcp + 4, seq);
    writeBe32(tcp + 8, ack);
    tcp[12] = static_cast<std::uint8_t>((tcpHdrLen / 4) << 4);
    tcp[13] = flags;
    writeBe16(tcp + 14, window);
    if (!options.empty()) std::copy(options.begin(), options.end(), tcp + 20);
    if (!payload.empty()) std::copy(payload.begin(), payload.end(), tcp + tcpHdrLen);

    const std::uint16_t csum = ipv6TcpChecksum(localAddr_, peerAddr_, std::span(pkt).subspan(40));
    writeBe16(tcp + 16, csum);
    return pkt;
}

bool UserspaceTcpStack::sendRawPacket(std::span<const std::uint8_t> pkt, int timeoutMs) {
    std::lock_guard lk(sendMutex_);
    return carrier_.sendPacket(pkt, timeoutMs);
}

void UserspaceTcpStack::sweepClosedStreamsLocked() noexcept {
    const auto now = std::chrono::steady_clock::now();
    for (auto it = streams_.begin(); it != streams_.end();) {
        const auto st = it->second->state;
        const bool terminalOrClosing =
            (st == VirtualTcpStream::ControlBlock::State::TimeWait ||
             st == VirtualTcpStream::ControlBlock::State::Closed ||
             st == VirtualTcpStream::ControlBlock::State::FinWait1 ||
             st == VirtualTcpStream::ControlBlock::State::FinWait2);
        if (terminalOrClosing && it->second->closedAt != std::chrono::steady_clock::time_point{} &&
            (now - it->second->closedAt) >= std::chrono::seconds(5)) {
            it = streams_.erase(it);
        } else {
            ++it;
        }
    }
}

bool UserspaceTcpStack::stepOnce(int timeoutMs) {
    Bytes pkt;
    bool timedOut = false;
    if (!carrier_.recvPacket(pkt, timeoutMs, timedOut)) {
        if (!timedOut) {
            std::lock_guard lk(mutex_);
            stopped_ = true;
            for (auto& [k, cb] : streams_) cb->reset = true;
            cv_.notify_all();
        } else {
            std::lock_guard lk(mutex_);
            sweepClosedStreamsLocked();
        }
        return timedOut; // true = keep running on timeout, false = carrier closed
    }
    handleIncomingPacket(pkt, timeoutMs);
    return true;
}

void UserspaceTcpStack::handleIncomingPacket(std::span<const std::uint8_t> pkt, int timeoutMs) {
    if (pkt.size() < 60) return;
    if ((pkt[0] >> 4) != 6 || pkt[6] != 6) return; // IPv6 + TCP only
    const std::size_t payloadLen = readBe16(pkt.data() + 4);
    if (40 + payloadLen > pkt.size() || payloadLen < 20) return;

    std::array<std::uint8_t, 16> srcIp{}, dstIp{};
    std::copy_n(pkt.begin() + 8, 16, srcIp.begin());
    std::copy_n(pkt.begin() + 24, 16, dstIp.begin());
    if (srcIp != peerAddr_ || dstIp != localAddr_) return;

    const auto tcp = pkt.subspan(40, payloadLen);
    if (ipv6TcpChecksum(srcIp, dstIp, tcp) != 0) return;

    const std::uint16_t remotePort = readBe16(tcp.data() + 0);
    const std::uint16_t localPort = readBe16(tcp.data() + 2);
    const std::uint32_t seq = readBe32(tcp.data() + 4);
    const std::uint32_t ack = readBe32(tcp.data() + 8);
    const std::size_t dataOff = std::size_t((tcp[12] >> 4) & 0x0f) * 4;
    if (dataOff < 20 || dataOff > tcp.size()) return;
    const std::uint8_t flags = tcp[13];
    const std::uint16_t window = readBe16(tcp.data() + 14);
    const auto data = tcp.subspan(dataOff);

    std::uint16_t segMss = 1440;
    for (std::size_t i = 20; i + 1 < dataOff;) {
        const std::uint8_t kind = tcp[i];
        if (kind == 0) break;
        if (kind == 1) { ++i; continue; }
        const std::uint8_t len = tcp[i + 1];
        if (len < 2 || i + len > dataOff) break;
        if (kind == 2 && len == 4) segMss = std::max<std::uint16_t>(512, readBe16(tcp.data() + i + 2));
        i += len;
    }

    Bytes reply;
    bool notify = false;
    {
        std::lock_guard lk(mutex_);
        const StreamKey key{localPort, remotePort};
        auto it = streams_.find(key);
        if (it == streams_.end()) {
            // Check passive listener for SYN.
            auto lit = listeners_.find(localPort);
            if (lit != listeners_.end() && (flags & kTcpSyn) && !(flags & kTcpAck)) {
                auto cb = std::make_shared<VirtualTcpStream::ControlBlock>();
                cb->localPort = localPort;
                cb->remotePort = remotePort;
                cb->state = VirtualTcpStream::ControlBlock::State::Established;
                cb->sndUna = randomSeq();
                cb->sndNxt = cb->sndUna;
                cb->rcvNxt = seq + 1;
                cb->peerWindow = window;
                cb->peerMss = segMss;
                streams_[key] = cb;
                lit->second.push_back(cb);
                const std::array<std::uint8_t, 4> mssOpt{
                    0x02, 0x04, static_cast<std::uint8_t>(mss_ >> 8), static_cast<std::uint8_t>(mss_ & 0xff)};
                reply = buildTcpPacket(localPort, remotePort, cb->sndNxt, cb->rcvNxt,
                                       kTcpSyn | kTcpAck, cb->localWindow(), mssOpt, {});
                ++cb->sndNxt;
                notify = true;
            } else if (!(flags & kTcpRst)) {
                const std::uint32_t rstSeq = (flags & kTcpAck) ? ack : 0;
                const std::uint32_t rstAck = seq + static_cast<std::uint32_t>(data.size()) +
                                             ((flags & (kTcpSyn | kTcpFin)) ? 1u : 0u);
                reply = buildTcpPacket(localPort, remotePort, rstSeq, rstAck, kTcpRst | kTcpAck, 0, {}, {});
            }
        } else {
            auto& cb = *it->second;
            if (flags & kTcpRst) {
                // RFC 5961 RST validation: exact rcvNxt resets; in-window other seq sends challenge ACK;
                // outside window is silently dropped.
                if (seq == cb.rcvNxt) {
                    cb.reset = true;
                    cb.state = VirtualTcpStream::ControlBlock::State::Closed;
                    cb.closedAt = std::chrono::steady_clock::now();
                    notify = true;
                } else if (cb.state != VirtualTcpStream::ControlBlock::State::SynSent) {
                    const std::uint32_t win = std::max<std::uint32_t>(cb.localWindow(), 1u);
                    const std::uint32_t rel = seq - cb.rcvNxt;
                    if (rel > 0 && rel < win) {
                        reply = buildTcpPacket(localPort, remotePort, cb.sndNxt, cb.rcvNxt,
                                               kTcpAck, cb.localWindow(), {}, {});
                    }
                }
            } else if (cb.state == VirtualTcpStream::ControlBlock::State::SynSent) {
                if ((flags & (kTcpSyn | kTcpAck)) == (kTcpSyn | kTcpAck) && ack == cb.sndNxt) {
                    cb.sndUna = ack;
                    cb.rcvNxt = seq + 1;
                    cb.peerWindow = window;
                    cb.peerMss = segMss;
                    cb.state = VirtualTcpStream::ControlBlock::State::Established;
                    reply = buildTcpPacket(localPort, remotePort, cb.sndNxt, cb.rcvNxt,
                                           kTcpAck, cb.localWindow(), {}, {});
                    notify = true;
                }
            } else {
                bool needAck = false;
                if (flags & kTcpAck) {
                    const std::int32_t adv = static_cast<std::int32_t>(ack - cb.sndUna);
                    const std::int32_t rem = static_cast<std::int32_t>(cb.sndNxt - ack);
                    if (adv > 0 && rem >= 0) {
                        cb.sndUna = ack;
                        notify = true;
                    }
                    if (cb.state == VirtualTcpStream::ControlBlock::State::FinWait1 &&
                        cb.sndUna == cb.sndNxt) {
                        cb.state = VirtualTcpStream::ControlBlock::State::FinWait2;
                    }
                    cb.peerWindow = window;
                }
                if (seq != cb.rcvNxt) {
                    // RFC 9293: ACK keepalive probes (seq == rcvNxt - 1, 0 data) and out-of-order segments.
                    if (!data.empty() && !cb.closedByApp) {
                        const std::int32_t rel = static_cast<std::int32_t>(cb.rcvNxt - seq);
                        if (rel >= 0 && static_cast<std::size_t>(rel) < data.size()) {
                            const auto fresh = data.subspan(static_cast<std::size_t>(rel));
                            const std::size_t room = cb.rxBuf.size() < kMaxRxBuffer ? kMaxRxBuffer - cb.rxBuf.size() : 0;
                            const std::size_t take = std::min(fresh.size(), room);
                            cb.rxBuf.insert(cb.rxBuf.end(), fresh.begin(),
                                            fresh.begin() + static_cast<std::ptrdiff_t>(take));
                            cb.rcvNxt += static_cast<std::uint32_t>(take);
                            notify = true;
                        }
                    }
                    needAck = true;
                } else if (!data.empty()) {
                    if (!cb.closedByApp) {
                        const std::size_t room = cb.rxBuf.size() < kMaxRxBuffer ? kMaxRxBuffer - cb.rxBuf.size() : 0;
                        const std::size_t take = std::min(data.size(), room);
                        cb.rxBuf.insert(cb.rxBuf.end(), data.begin(),
                                        data.begin() + static_cast<std::ptrdiff_t>(take));
                        cb.rcvNxt += static_cast<std::uint32_t>(take);
                        notify = true;
                    }
                    needAck = true;
                }
                if (flags & kTcpFin) {
                    const std::uint32_t finSeq = seq + static_cast<std::uint32_t>(data.size());
                    if (!cb.peerFin && finSeq == cb.rcvNxt) {
                        cb.rcvNxt += 1;
                        cb.peerFin = true;
                        if (cb.state == VirtualTcpStream::ControlBlock::State::Established) {
                            cb.state = VirtualTcpStream::ControlBlock::State::CloseWait;
                        } else if (cb.state == VirtualTcpStream::ControlBlock::State::FinWait1 ||
                                   cb.state == VirtualTcpStream::ControlBlock::State::FinWait2) {
                            cb.state = VirtualTcpStream::ControlBlock::State::TimeWait;
                            cb.closedAt = std::chrono::steady_clock::now();
                        }
                        needAck = true;
                        notify = true;
                    } else if (cb.peerFin) {
                        needAck = true;
                    }
                }
                if (needAck) {
                    reply = buildTcpPacket(localPort, remotePort, cb.sndNxt, cb.rcvNxt,
                                           kTcpAck, cb.localWindow(), {}, {});
                }
            }
        }
    }
    if (!reply.empty()) sendRawPacket(reply, timeoutMs);
    if (notify) cv_.notify_all();
}

bool UserspaceTcpStack::waitStream(
    VirtualTcpStream::ControlBlock&, int timeoutMs, const std::function<bool()>& pred) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    if (pumpThreadMode_) {
        std::unique_lock lk(mutex_);
        return cv_.wait_until(lk, deadline, pred);
    }
    while (true) {
        {
            std::lock_guard lk(mutex_);
            if (pred()) return true;
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) return false;
        if (!stepOnce(static_cast<int>(std::min<std::int64_t>(left, 100)))) {
            std::lock_guard lk(mutex_);
            return pred();
        }
    }
}

std::unique_ptr<VirtualTcpStream> UserspaceTcpStack::connect(std::uint16_t remotePort, int timeoutMs) {
    if (!valid_ || remotePort == 0) return nullptr;
    auto cb = std::make_shared<VirtualTcpStream::ControlBlock>();
    cb->remotePort = remotePort;
    cb->sndUna = randomSeq();
    cb->sndNxt = cb->sndUna;
    cb->state = VirtualTcpStream::ControlBlock::State::SynSent;

    Bytes synPkt;
    {
        std::lock_guard lk(mutex_);
        sweepClosedStreamsLocked();
        if (stopped_) return nullptr;
        std::uint16_t chosen = 0;
        for (int tries = 0; tries < 16384; ++tries) {
            const std::uint16_t candidate = nextEphemeral_;
            nextEphemeral_ = (nextEphemeral_ >= 65000) ? 49152 : static_cast<std::uint16_t>(nextEphemeral_ + 1);
            if (streams_.find({candidate, remotePort}) == streams_.end()) {
                chosen = candidate;
                break;
            }
        }
        if (!chosen) return nullptr;
        cb->localPort = chosen;
        streams_[{chosen, remotePort}] = cb;
        const std::array<std::uint8_t, 4> mssOpt{
            0x02, 0x04, static_cast<std::uint8_t>(mss_ >> 8), static_cast<std::uint8_t>(mss_ & 0xff)};
        synPkt = buildTcpPacket(cb->localPort, remotePort, cb->sndNxt, 0,
                                kTcpSyn, cb->localWindow(), mssOpt, {});
        ++cb->sndNxt;
    }

    if (!sendRawPacket(synPkt, timeoutMs)) {
        std::lock_guard lk(mutex_);
        streams_.erase({cb->localPort, remotePort});
        return nullptr;
    }

    const bool ok = waitStream(*cb, timeoutMs, [&] {
        return cb->state == VirtualTcpStream::ControlBlock::State::Established ||
               cb->reset || stopped_;
    });

    std::lock_guard lk(mutex_);
    if (!ok || cb->state != VirtualTcpStream::ControlBlock::State::Established || cb->reset || stopped_) {
        streams_.erase({cb->localPort, remotePort});
        return nullptr;
    }
    return std::make_unique<VirtualTcpStream>(*this, std::move(cb));
}

bool UserspaceTcpStack::listen(std::uint16_t localPort) {
    if (!valid_ || localPort == 0) return false;
    std::lock_guard lk(mutex_);
    listeners_[localPort];
    return true;
}

std::unique_ptr<VirtualTcpStream> UserspaceTcpStack::accept(std::uint16_t localPort, int timeoutMs) {
    if (!valid_ || localPort == 0) return nullptr;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        {
            std::lock_guard lk(mutex_);
            auto it = listeners_.find(localPort);
            if (it == listeners_.end() || stopped_) return nullptr;
            if (!it->second.empty()) {
                auto cb = std::move(it->second.front());
                it->second.pop_front();
                return std::make_unique<VirtualTcpStream>(*this, std::move(cb));
            }
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) return nullptr;
        if (pumpThreadMode_) {
            std::unique_lock lk(mutex_);
            cv_.wait_until(lk, deadline, [&] {
                auto it = listeners_.find(localPort);
                return stopped_ || it == listeners_.end() || !it->second.empty();
            });
        } else {
            if (!stepOnce(static_cast<int>(std::min<std::int64_t>(left, 100)))) return nullptr;
        }
    }
}

} // namespace dk::sync::apple
