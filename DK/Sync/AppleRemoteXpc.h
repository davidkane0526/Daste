#pragma once
#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace dk::sync::apple {
using Bytes = std::vector<std::uint8_t>;

class IByteStream {
public:
    virtual ~IByteStream() = default;
    virtual bool writeAll(std::span<const std::uint8_t> data, int timeoutMs = 10000) = 0;
    // Returns 0 on EOF, std::nullopt on error or timeout.
    virtual std::optional<std::size_t> readSome(std::span<std::uint8_t> out, int timeoutMs) = 0;
    virtual bool readExact(std::span<std::uint8_t> out, int timeoutMs) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        std::size_t off = 0;
        while (off < out.size()) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now()).count();
            if (left <= 0) return false;
            const auto got = readSome(out.subspan(off), static_cast<int>(left));
            if (!got || *got == 0) return false;
            off += *got;
        }
        return true;
    }
    virtual void close() noexcept = 0;
};

struct XpcNull { bool operator==(const XpcNull&) const = default; };
struct XpcUuid {
    std::array<std::uint8_t, 16> bytes{};
    bool operator==(const XpcUuid&) const = default;
};
struct XpcDate {
    std::uint64_t nanosSinceEpoch = 0;
    bool operator==(const XpcDate&) const = default;
};

struct XpcValue {
    using Array = std::vector<XpcValue>;
    using Dict = std::vector<std::pair<std::string, XpcValue>>;
    struct FileTransfer {
        std::uint64_t msgId = 0;
        std::shared_ptr<XpcValue> data;
        bool operator==(const FileTransfer&) const = default;
    };
    using Variant = std::variant<
        XpcNull, bool, std::int64_t, std::uint64_t, double,
        XpcDate, std::string, Bytes, XpcUuid, Array, Dict, FileTransfer>;

    Variant value;

    XpcValue() : value(XpcNull{}) {}
    XpcValue(XpcNull v) : value(v) {}
    XpcValue(bool v) : value(v) {}
    XpcValue(int v) : value(static_cast<std::int64_t>(v)) {}
    XpcValue(std::int64_t v) : value(v) {}
    XpcValue(std::uint64_t v) : value(v) {}
    XpcValue(double v) : value(v) {}
    XpcValue(XpcDate v) : value(v) {}
    XpcValue(const char* v) : value(std::string(v)) {}
    XpcValue(std::string v) : value(std::move(v)) {}
    XpcValue(Bytes v) : value(std::move(v)) {}
    XpcValue(XpcUuid v) : value(v) {}
    XpcValue(Array v) : value(std::move(v)) {}
    XpcValue(Dict v) : value(std::move(v)) {}
    XpcValue(FileTransfer v) : value(std::move(v)) {}

    bool operator==(const XpcValue&) const = default;

    bool isNull() const noexcept { return std::holds_alternative<XpcNull>(value); }
    const bool* asBool() const noexcept { return std::get_if<bool>(&value); }
    std::optional<std::int64_t> asSigned() const noexcept;
    std::optional<std::uint64_t> asUnsigned() const noexcept;
    const double* asDouble() const noexcept { return std::get_if<double>(&value); }
    const std::string* asString() const noexcept { return std::get_if<std::string>(&value); }
    const Bytes* asData() const noexcept { return std::get_if<Bytes>(&value); }
    const XpcUuid* asUuid() const noexcept { return std::get_if<XpcUuid>(&value); }
    const Array* asArray() const noexcept { return std::get_if<Array>(&value); }
    const Dict* asDict() const noexcept { return std::get_if<Dict>(&value); }
    const XpcValue* find(std::string_view key) const noexcept;
    bool isEmptyDict() const noexcept {
        const auto* d = asDict();
        return d && d->empty();
    }

    std::optional<Bytes> encode() const;
    static std::optional<XpcValue> decode(std::span<const std::uint8_t> buf);
};

namespace xpc_flags {
inline constexpr std::uint32_t AlwaysSet = 0x00000001u;
inline constexpr std::uint32_t DataFlag = 0x00000100u;
inline constexpr std::uint32_t WantingReply = 0x00010000u;
inline constexpr std::uint32_t Reply = 0x00020000u;
inline constexpr std::uint32_t FileTxStreamRequest = 0x00100000u;
inline constexpr std::uint32_t FileTxStreamResponse = 0x00200000u;
inline constexpr std::uint32_t InitHandshake = 0x00400000u;
} // namespace xpc_flags

struct XpcMessage {
    std::uint32_t flags = xpc_flags::AlwaysSet;
    std::uint64_t messageId = 0;
    std::optional<XpcValue> body;

    std::optional<Bytes> encode() const;
    // Returns nullopt if buffer doesn't hold a full message yet (sets malformed=true on bad magic/body).
    static std::optional<std::pair<XpcMessage, std::size_t>> tryDecode(
        std::span<const std::uint8_t> buf, bool& malformed);
};

class Http2StreamClient {
public:
    explicit Http2StreamClient(IByteStream& stream) noexcept : stream_(stream) {}

    bool init(int timeoutMs = 10000);
    bool openStream(std::uint32_t streamId, int timeoutMs = 10000);
    bool sendData(std::uint32_t streamId, std::span<const std::uint8_t> payload,
                  bool endStream = false, int timeoutMs = 10000);
    std::optional<Bytes> readStreamChunk(std::uint32_t streamId, int timeoutMs = 10000);
    std::optional<std::pair<std::uint32_t, Bytes>> readAnyChunk(
        std::span<const std::uint32_t> streamIds, int timeoutMs = 10000);

private:
    bool pump(int timeoutMs);
    bool sendFrame(std::uint8_t type, std::uint8_t flags, std::uint32_t streamId,
                   std::span<const std::uint8_t> body, int timeoutMs);
    std::int64_t& streamSendWindow(std::uint32_t streamId);

    IByteStream& stream_;
    Bytes recvBuf_;
    std::unordered_map<std::uint32_t, std::deque<Bytes>> cache_;
    std::int64_t connSendWindow_ = 65535;
    std::int64_t peerInitialWindow_ = 65535;
    std::unordered_map<std::uint32_t, std::int64_t> streamSendWindows_;
};

class RemoteXpcSession {
public:
    static constexpr std::uint32_t RootChannel = 1;
    static constexpr std::uint32_t ReplyChannel = 3;

    explicit RemoteXpcSession(IByteStream& stream) noexcept : h2_(stream) {}

    bool init(int timeoutMs = 10000);
    bool sendDeviceHandshake(const std::array<std::uint8_t, 16>& hostUuid, int timeoutMs = 10000);
    bool sendObject(const XpcValue& obj, bool expectReply, int timeoutMs = 10000);
    bool sendFileTransfer(std::uint64_t transferId, std::span<const std::uint8_t> data, int timeoutMs = 120000);
    std::optional<XpcValue> recvRoot(int timeoutMs = 10000);
    std::optional<XpcValue> recvReply(int timeoutMs = 10000);
    std::optional<XpcValue> recvAny(int timeoutMs = 10000);

private:
    bool sendMessage(std::uint32_t channel, const XpcMessage& msg, int timeoutMs);
    std::optional<XpcValue> recvFromChannel(std::uint32_t channel, int timeoutMs);
    std::optional<XpcMessage> takeBuffered(std::uint32_t channel, bool& malformed);

    Http2StreamClient h2_;
    std::uint64_t rootId_ = 1;
    std::uint32_t nextOutboundFileStream_ = 5;
    std::unordered_map<std::uint32_t, Bytes> partial_;
};

struct RsdServiceEntry {
    std::string entitlement;
    std::uint16_t port = 0;
    bool usesRemoteXpc = false;
};

struct RsdHandshakeResult {
    std::unordered_map<std::string, RsdServiceEntry> services;
    std::string udid;
    std::string productType;
    std::string deviceName;
    std::string uuid;
};

std::array<std::uint8_t, 16> defaultRsdHostUuid() noexcept;
std::optional<RsdHandshakeResult> performRsdHandshake(
    IByteStream& stream,
    const std::array<std::uint8_t, 16>& hostUuid = defaultRsdHostUuid(),
    int timeoutMs = 10000);

} // namespace dk::sync::apple
