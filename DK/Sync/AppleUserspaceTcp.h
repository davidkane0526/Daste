#pragma once
#include "AppleRemoteXpc.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>
#include <thread>
#include <unordered_map>

namespace dk::sync::apple {

class IIpv6PacketCarrier {
public:
    virtual ~IIpv6PacketCarrier() = default;
    virtual bool sendPacket(std::span<const std::uint8_t> packet, int timeoutMs = 10000) = 0;
    virtual bool recvPacket(Bytes& outPacket, int timeoutMs, bool& timedOut) = 0;
    virtual void closeCarrier() noexcept {}
};

class UserspaceTcpStack;

class VirtualTcpStream final : public IByteStream {
public:
    struct ControlBlock;

    VirtualTcpStream(UserspaceTcpStack& stack, std::shared_ptr<ControlBlock> cb) noexcept;
    ~VirtualTcpStream() override;

    VirtualTcpStream(const VirtualTcpStream&) = delete;
    VirtualTcpStream& operator=(const VirtualTcpStream&) = delete;

    bool writeAll(std::span<const std::uint8_t> data, int timeoutMs = 10000) override;
    std::optional<std::size_t> readSome(std::span<std::uint8_t> out, int timeoutMs) override;
    void close() noexcept override;

private:
    UserspaceTcpStack& stack_;
    std::shared_ptr<ControlBlock> cb_;
};

class UserspaceTcpStack {
public:
    UserspaceTcpStack(
        IIpv6PacketCarrier& carrier,
        std::string_view localIpv6,
        std::string_view peerIpv6,
        std::uint16_t mtu,
        bool startPumpThread);
    ~UserspaceTcpStack();

    UserspaceTcpStack(const UserspaceTcpStack&) = delete;
    UserspaceTcpStack& operator=(const UserspaceTcpStack&) = delete;

    bool valid() const noexcept { return valid_; }
    bool stopped() const noexcept { return stopped_.load(); }
    std::uint16_t mss() const noexcept { return mss_; }

    std::unique_ptr<VirtualTcpStream> connect(std::uint16_t remotePort, int timeoutMs = 8000);

    // Optional server-side listener for offline loopback tests.
    bool listen(std::uint16_t localPort);
    std::unique_ptr<VirtualTcpStream> accept(std::uint16_t localPort, int timeoutMs = 8000);

    // Used in single-threaded stepping mode (startPumpThread == false), or internally by pump thread.
    bool stepOnce(int timeoutMs);
    void stop() noexcept;

private:
    friend class VirtualTcpStream;

    struct StreamKey {
        std::uint16_t localPort = 0;
        std::uint16_t remotePort = 0;
        bool operator==(const StreamKey&) const = default;
    };
    struct StreamKeyHash {
        std::size_t operator()(const StreamKey& k) const noexcept {
            return (std::size_t(k.localPort) << 16) | k.remotePort;
        }
    };

    Bytes buildTcpPacket(
        std::uint16_t srcPort, std::uint16_t dstPort,
        std::uint32_t seq, std::uint32_t ack,
        std::uint8_t flags, std::uint16_t window,
        std::span<const std::uint8_t> options,
        std::span<const std::uint8_t> payload) const;

    bool sendRawPacket(std::span<const std::uint8_t> pkt, int timeoutMs);
    void handleIncomingPacket(std::span<const std::uint8_t> pkt, int timeoutMs);
    void sweepClosedStreamsLocked() noexcept;
    bool waitStream(VirtualTcpStream::ControlBlock& cb, int timeoutMs, const std::function<bool()>& pred);

    IIpv6PacketCarrier& carrier_;
    std::array<std::uint8_t, 16> localAddr_{};
    std::array<std::uint8_t, 16> peerAddr_{};
    std::uint16_t mss_ = 1440;
    bool valid_ = false;
    bool pumpThreadMode_ = false;

    std::mutex mutex_;
    std::mutex sendMutex_;
    std::condition_variable cv_;
    std::unordered_map<StreamKey, std::shared_ptr<VirtualTcpStream::ControlBlock>, StreamKeyHash> streams_;
    std::unordered_map<std::uint16_t, std::deque<std::shared_ptr<VirtualTcpStream::ControlBlock>>> listeners_;
    std::uint16_t nextEphemeral_ = 49152;
    std::atomic_bool stopped_{false};
    // Shutdown state, guarded by lifecycleMutex_ (never by mutex_, which the
    // pump thread needs to exit).
    std::mutex lifecycleMutex_;
    bool carrierClosed_ = false;
    bool pumpJoined_ = false;
    std::thread pumpThread_;
};

} // namespace dk::sync::apple
