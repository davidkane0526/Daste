#include <windows.h>
#include <bcrypt.h>
#include "AppleRemoteXpc.h"
#include <algorithm>
#include <charconv>
#include <cstring>

namespace dk::sync::apple {
namespace {

constexpr std::uint32_t kXpcObjectMagic = 0x42133742u;
constexpr std::uint32_t kXpcObjectVersion = 0x00000005u;
constexpr std::uint32_t kXpcMessageMagic = 0x29b00b92u;
constexpr std::size_t kXpcWrapperLen = 24;

constexpr std::uint32_t kTypeNull = 0x00001000u;
constexpr std::uint32_t kTypeBool = 0x00002000u;
constexpr std::uint32_t kTypeInt64 = 0x00003000u;
constexpr std::uint32_t kTypeUInt64 = 0x00004000u;
constexpr std::uint32_t kTypeDouble = 0x00005000u;
constexpr std::uint32_t kTypeDate = 0x00007000u;
constexpr std::uint32_t kTypeData = 0x00008000u;
constexpr std::uint32_t kTypeString = 0x00009000u;
constexpr std::uint32_t kTypeUuid = 0x0000a000u;
constexpr std::uint32_t kTypeArray = 0x0000e000u;
constexpr std::uint32_t kTypeDictionary = 0x0000f000u;
constexpr std::uint32_t kTypeFileTransfer = 0x0001a000u;

constexpr std::string_view kHttp2Preface = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";

void pushLe32(Bytes& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xff));
}

void pushLe64(Bytes& out, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xff));
}

void pushBe32(Bytes& out, std::uint32_t v) {
    for (int i = 3; i >= 0; --i) out.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xff));
}

std::uint32_t readLe32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint64_t readLe64(const std::uint8_t* p) noexcept {
    std::uint64_t v = 0;
    for (unsigned i = 0; i < 8; ++i) v |= static_cast<std::uint64_t>(p[i]) << (8 * i);
    return v;
}

std::uint32_t readBe32(const std::uint8_t* p) noexcept {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

std::size_t pad4(std::size_t len) noexcept {
    return (4 - (len % 4)) % 4;
}

bool encodeObject(const XpcValue& node, Bytes& buf, int depth) {
    if (depth > 32) return false;
    struct Visitor {
        Bytes& buf;
        int depth;
        bool operator()(XpcNull) const {
            pushLe32(buf, kTypeNull);
            return true;
        }
        bool operator()(bool v) const {
            pushLe32(buf, kTypeBool);
            buf.push_back(v ? 1 : 0);
            buf.push_back(0);
            buf.push_back(0);
            buf.push_back(0);
            return true;
        }
        bool operator()(std::int64_t v) const {
            pushLe32(buf, kTypeInt64);
            pushLe64(buf, static_cast<std::uint64_t>(v));
            return true;
        }
        bool operator()(std::uint64_t v) const {
            pushLe32(buf, kTypeUInt64);
            pushLe64(buf, v);
            return true;
        }
        bool operator()(double v) const {
            pushLe32(buf, kTypeDouble);
            std::uint64_t bits = 0;
            std::memcpy(&bits, &v, 8);
            pushLe64(buf, bits);
            return true;
        }
        bool operator()(XpcDate v) const {
            pushLe32(buf, kTypeDate);
            pushLe64(buf, v.nanosSinceEpoch);
            return true;
        }
        bool operator()(const std::string& s) const {
            pushLe32(buf, kTypeString);
            const std::size_t l = s.size() + 1;
            pushLe32(buf, static_cast<std::uint32_t>(l));
            buf.insert(buf.end(), s.begin(), s.end());
            buf.push_back(0);
            buf.insert(buf.end(), pad4(l), 0);
            return true;
        }
        bool operator()(const Bytes& d) const {
            pushLe32(buf, kTypeData);
            pushLe32(buf, static_cast<std::uint32_t>(d.size()));
            buf.insert(buf.end(), d.begin(), d.end());
            buf.insert(buf.end(), pad4(d.size()), 0);
            return true;
        }
        bool operator()(const XpcUuid& u) const {
            pushLe32(buf, kTypeUuid);
            buf.insert(buf.end(), u.bytes.begin(), u.bytes.end());
            return true;
        }
        bool operator()(const XpcValue::Array& arr) const {
            pushLe32(buf, kTypeArray);
            Bytes content;
            pushLe32(content, static_cast<std::uint32_t>(arr.size()));
            for (const auto& item : arr) {
                if (!encodeObject(item, content, depth + 1)) return false;
            }
            pushLe32(buf, static_cast<std::uint32_t>(content.size()));
            buf.insert(buf.end(), content.begin(), content.end());
            return true;
        }
        bool operator()(const XpcValue::Dict& dict) const {
            pushLe32(buf, kTypeDictionary);
            Bytes content;
            pushLe32(content, static_cast<std::uint32_t>(dict.size()));
            for (const auto& [k, v] : dict) {
                content.insert(content.end(), k.begin(), k.end());
                content.push_back(0);
                content.insert(content.end(), pad4(k.size() + 1), 0);
                if (!encodeObject(v, content, depth + 1)) return false;
            }
            pushLe32(buf, static_cast<std::uint32_t>(content.size()));
            buf.insert(buf.end(), content.begin(), content.end());
            return true;
        }
        bool operator()(const XpcValue::FileTransfer& ft) const {
            pushLe32(buf, kTypeFileTransfer);
            pushLe64(buf, ft.msgId);
            if (!ft.data) return false;
            return encodeObject(*ft.data, buf, depth + 1);
        }
    };
    return std::visit(Visitor{buf, depth}, node.value);
}

std::optional<XpcValue> decodeObject(
    std::span<const std::uint8_t> buf, std::size_t& off, int depth) {
    if (depth > 32 || buf.size() - off < 4) return std::nullopt;
    const std::uint32_t type = readLe32(buf.data() + off);
    off += 4;

    switch (type) {
    case kTypeNull:
        return XpcValue(XpcNull{});
    case kTypeBool: {
        if (buf.size() - off < 4) return std::nullopt;
        const bool v = buf[off] != 0;
        off += 4;
        return XpcValue(v);
    }
    case kTypeInt64: {
        if (buf.size() - off < 8) return std::nullopt;
        const auto v = static_cast<std::int64_t>(readLe64(buf.data() + off));
        off += 8;
        return XpcValue(v);
    }
    case kTypeUInt64: {
        if (buf.size() - off < 8) return std::nullopt;
        const auto v = readLe64(buf.data() + off);
        off += 8;
        return XpcValue(v);
    }
    case kTypeDouble: {
        if (buf.size() - off < 8) return std::nullopt;
        const auto bits = readLe64(buf.data() + off);
        off += 8;
        double d = 0;
        std::memcpy(&d, &bits, 8);
        return XpcValue(d);
    }
    case kTypeDate: {
        if (buf.size() - off < 8) return std::nullopt;
        const auto nanos = readLe64(buf.data() + off);
        off += 8;
        return XpcValue(XpcDate{nanos});
    }
    case kTypeData: {
        if (buf.size() - off < 4) return std::nullopt;
        const std::size_t l = readLe32(buf.data() + off);
        off += 4;
        const std::size_t p = pad4(l);
        if (l > buf.size() - off || p > buf.size() - off - l) return std::nullopt;
        Bytes d(buf.begin() + static_cast<std::ptrdiff_t>(off),
                buf.begin() + static_cast<std::ptrdiff_t>(off + l));
        off += l + p;
        return XpcValue(std::move(d));
    }
    case kTypeString: {
        if (buf.size() - off < 4) return std::nullopt;
        const std::size_t l = readLe32(buf.data() + off);
        off += 4;
        const std::size_t p = pad4(l);
        if (l == 0 || l > buf.size() - off || p > buf.size() - off - l) return std::nullopt;
        std::string s(reinterpret_cast<const char*>(buf.data() + off), l - 1);
        off += l + p;
        return XpcValue(std::move(s));
    }
    case kTypeUuid: {
        if (buf.size() - off < 16) return std::nullopt;
        XpcUuid u{};
        std::copy_n(buf.begin() + static_cast<std::ptrdiff_t>(off), 16, u.bytes.begin());
        off += 16;
        return XpcValue(u);
    }
    case kTypeArray: {
        if (buf.size() - off < 8) return std::nullopt;
        const std::size_t contentLen = readLe32(buf.data() + off);
        const std::size_t count = readLe32(buf.data() + off + 4);
        off += 8;
        if (contentLen < 4 || contentLen - 4 > buf.size() - off) return std::nullopt;
        const std::size_t endOff = off + (contentLen - 4);
        XpcValue::Array arr;
        arr.reserve(std::min<std::size_t>(count, 4096));
        for (std::size_t i = 0; i < count; ++i) {
            auto item = decodeObject(buf, off, depth + 1);
            if (!item) return std::nullopt;
            arr.push_back(std::move(*item));
        }
        if (off > endOff) return std::nullopt;
        off = endOff;
        return XpcValue(std::move(arr));
    }
    case kTypeDictionary: {
        if (buf.size() - off < 8) return std::nullopt;
        const std::size_t contentLen = readLe32(buf.data() + off);
        const std::size_t count = readLe32(buf.data() + off + 4);
        off += 8;
        if (contentLen < 4 || contentLen - 4 > buf.size() - off) return std::nullopt;
        const std::size_t endOff = off + (contentLen - 4);
        XpcValue::Dict dict;
        dict.reserve(std::min<std::size_t>(count, 4096));
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t keyStart = off;
            while (off < endOff && buf[off] != 0) ++off;
            if (off >= endOff) return std::nullopt;
            std::string key(reinterpret_cast<const char*>(buf.data() + keyStart), off - keyStart);
            ++off; // NUL
            const std::size_t p = pad4(key.size() + 1);
            if (p > endOff - off) return std::nullopt;
            off += p;
            auto val = decodeObject(buf, off, depth + 1);
            if (!val) return std::nullopt;
            dict.emplace_back(std::move(key), std::move(*val));
        }
        if (off > endOff) return std::nullopt;
        off = endOff;
        return XpcValue(std::move(dict));
    }
    case kTypeFileTransfer: {
        if (buf.size() - off < 8) return std::nullopt;
        const std::uint64_t msgId = readLe64(buf.data() + off);
        off += 8;
        auto inner = decodeObject(buf, off, depth + 1);
        if (!inner) return std::nullopt;
        return XpcValue(XpcValue::FileTransfer{msgId, std::make_shared<XpcValue>(std::move(*inner))});
    }
    default:
        return std::nullopt;
    }
}

std::string uuidToString(const std::array<std::uint8_t, 16>& b) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(36);
    for (std::size_t i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) out.push_back('-');
        out.push_back(hex[b[i] >> 4]);
        out.push_back(hex[b[i] & 0xf]);
    }
    return out;
}

} // namespace

std::optional<std::int64_t> XpcValue::asSigned() const noexcept {
    if (const auto* v = std::get_if<std::int64_t>(&value)) return *v;
    if (const auto* v = std::get_if<std::uint64_t>(&value)) {
        if (*v <= static_cast<std::uint64_t>(INT64_MAX)) return static_cast<std::int64_t>(*v);
    }
    if (const auto* s = std::get_if<std::string>(&value)) {
        std::int64_t parsed = 0;
        const auto [ptr, ec] = std::from_chars(s->data(), s->data() + s->size(), parsed);
        if (ec == std::errc{} && ptr == s->data() + s->size()) return parsed;
    }
    return std::nullopt;
}

std::optional<std::uint64_t> XpcValue::asUnsigned() const noexcept {
    if (const auto* v = std::get_if<std::uint64_t>(&value)) return *v;
    if (const auto* v = std::get_if<std::int64_t>(&value)) {
        if (*v >= 0) return static_cast<std::uint64_t>(*v);
    }
    if (const auto* s = std::get_if<std::string>(&value)) {
        std::uint64_t parsed = 0;
        const auto [ptr, ec] = std::from_chars(s->data(), s->data() + s->size(), parsed);
        if (ec == std::errc{} && ptr == s->data() + s->size()) return parsed;
    }
    return std::nullopt;
}

const XpcValue* XpcValue::find(std::string_view key) const noexcept {
    const auto* d = asDict();
    if (!d) return nullptr;
    for (const auto& [k, v] : *d) {
        if (k == key) return &v;
    }
    return nullptr;
}

std::optional<Bytes> XpcValue::encode() const {
    Bytes buf;
    pushLe32(buf, kXpcObjectMagic);
    pushLe32(buf, kXpcObjectVersion);
    if (!encodeObject(*this, buf, 0)) return std::nullopt;
    return buf;
}

std::optional<XpcValue> XpcValue::decode(std::span<const std::uint8_t> buf) {
    if (buf.size() < 8) return std::nullopt;
    if (readLe32(buf.data()) != kXpcObjectMagic) return std::nullopt;
    if (readLe32(buf.data() + 4) != kXpcObjectVersion) return std::nullopt;
    std::size_t off = 8;
    return decodeObject(buf, off, 0);
}

std::optional<Bytes> XpcMessage::encode() const {
    Bytes payload;
    if (body) {
        auto encoded = body->encode();
        if (!encoded) return std::nullopt;
        payload = std::move(*encoded);
    }
    Bytes out;
    out.reserve(kXpcWrapperLen + payload.size());
    pushLe32(out, kXpcMessageMagic);
    pushLe32(out, flags);
    pushLe64(out, payload.size());
    pushLe64(out, messageId);
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

std::optional<std::pair<XpcMessage, std::size_t>> XpcMessage::tryDecode(
    std::span<const std::uint8_t> buf, bool& malformed) {
    malformed = false;
    if (buf.size() < kXpcWrapperLen) return std::nullopt;
    if (readLe32(buf.data()) != kXpcMessageMagic) {
        malformed = true;
        return std::nullopt;
    }
    const std::uint32_t flags = readLe32(buf.data() + 4);
    const std::uint64_t bodyLen = readLe64(buf.data() + 8);
    const std::uint64_t msgId = readLe64(buf.data() + 16);
    if (bodyLen > 64ULL * 1024ULL * 1024ULL) {
        malformed = true;
        return std::nullopt;
    }
    const std::size_t total = kXpcWrapperLen + static_cast<std::size_t>(bodyLen);
    if (buf.size() < total) return std::nullopt;

    XpcMessage msg;
    msg.flags = flags;
    msg.messageId = msgId;
    if (bodyLen > 0) {
        auto obj = XpcValue::decode(buf.subspan(kXpcWrapperLen, static_cast<std::size_t>(bodyLen)));
        if (!obj) {
            malformed = true;
            return std::nullopt;
        }
        msg.body = std::move(*obj);
    }
    return std::pair<XpcMessage, std::size_t>{std::move(msg), total};
}

// ---------------- Http2StreamClient ----------------

bool Http2StreamClient::sendFrame(
    std::uint8_t type, std::uint8_t flags, std::uint32_t streamId,
    std::span<const std::uint8_t> body, int timeoutMs) {
    if (body.size() > 0xffffffu) return false;
    Bytes frame;
    frame.reserve(9 + body.size());
    const std::uint32_t len = static_cast<std::uint32_t>(body.size());
    frame.push_back(static_cast<std::uint8_t>((len >> 16) & 0xff));
    frame.push_back(static_cast<std::uint8_t>((len >> 8) & 0xff));
    frame.push_back(static_cast<std::uint8_t>(len & 0xff));
    frame.push_back(type);
    frame.push_back(flags);
    pushBe32(frame, streamId);
    frame.insert(frame.end(), body.begin(), body.end());
    return stream_.writeAll(frame, timeoutMs);
}

std::int64_t& Http2StreamClient::streamSendWindow(std::uint32_t streamId) {
    auto [it, inserted] = streamSendWindows_.emplace(streamId, peerInitialWindow_);
    return it->second;
}

bool Http2StreamClient::init(int timeoutMs) {
    if (!stream_.writeAll({reinterpret_cast<const std::uint8_t*>(kHttp2Preface.data()), kHttp2Preface.size()},
                          timeoutMs)) {
        return false;
    }
    // SETTINGS: MaxConcurrentStreams(0x03)=100, InitialWindowSize(0x04)=1048576
    Bytes settings;
    settings.push_back(0x00); settings.push_back(0x03); pushBe32(settings, 100);
    settings.push_back(0x00); settings.push_back(0x04); pushBe32(settings, 1048576);
    if (!sendFrame(0x04, 0x00, 0, settings, timeoutMs)) return false;

    Bytes winUpdate;
    pushBe32(winUpdate, 983041);
    return sendFrame(0x08, 0x00, 0, winUpdate, timeoutMs);
}

bool Http2StreamClient::openStream(std::uint32_t streamId, int timeoutMs) {
    cache_[streamId];
    return sendFrame(0x01, 0x04 /* END_HEADERS */, streamId, {}, timeoutMs);
}

bool Http2StreamClient::sendData(
    std::uint32_t streamId, std::span<const std::uint8_t> payload,
    bool endStream, int timeoutMs) {
    constexpr std::size_t kMaxFrame = 16384;
    if (payload.empty()) {
        return sendFrame(0x00, endStream ? 0x01 : 0x00, streamId, {}, timeoutMs);
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    std::size_t offset = 0;
    while (offset < payload.size()) {
        const std::size_t chunkLen = std::min<std::size_t>(kMaxFrame, payload.size() - offset);
        const std::int64_t need = static_cast<std::int64_t>(chunkLen);
        while (connSendWindow_ < need || streamSendWindow(streamId) < need) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now()).count();
            if (left <= 0 || !pump(static_cast<int>(left))) return false;
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) return false;
        const bool isLast = (offset + chunkLen == payload.size());
        const std::uint8_t flags = (endStream && isLast) ? 0x01 : 0x00;
        if (!sendFrame(0x00, flags, streamId, payload.subspan(offset, chunkLen), static_cast<int>(left))) {
            return false;
        }
        connSendWindow_ -= need;
        streamSendWindow(streamId) -= need;
        offset += chunkLen;
    }
    return true;
}

bool Http2StreamClient::pump(int timeoutMs) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        if (recvBuf_.size() >= 9) {
            const std::uint32_t frameLen =
                (static_cast<std::uint32_t>(recvBuf_[0]) << 16) |
                (static_cast<std::uint32_t>(recvBuf_[1]) << 8) |
                static_cast<std::uint32_t>(recvBuf_[2]);
            const std::uint8_t frameType = recvBuf_[3];
            const std::uint8_t flags = recvBuf_[4];
            const std::uint32_t streamId = readBe32(recvBuf_.data() + 5) & 0x7fffffffu;
            if (frameLen > 16U * 1024U * 1024U) return false;
            const std::size_t total = 9 + frameLen;
            if (recvBuf_.size() >= total) {
                Bytes body(recvBuf_.begin() + 9, recvBuf_.begin() + static_cast<std::ptrdiff_t>(total));
                recvBuf_.erase(recvBuf_.begin(), recvBuf_.begin() + static_cast<std::ptrdiff_t>(total));

                const auto leftMs = [&]() {
                    return static_cast<int>(std::max<std::int64_t>(
                        1, std::chrono::duration_cast<std::chrono::milliseconds>(
                               deadline - std::chrono::steady_clock::now()).count()));
                };

                switch (frameType) {
                case 0x00: { // DATA
                    std::span<const std::uint8_t> dataSpan(body);
                    if (flags & 0x08) { // PADDED
                        if (dataSpan.empty()) return false;
                        const std::size_t padLen = dataSpan[0];
                        if (1 + padLen > dataSpan.size()) return false;
                        dataSpan = dataSpan.subspan(1, dataSpan.size() - 1 - padLen);
                    }
                    cache_[streamId].emplace_back(dataSpan.begin(), dataSpan.end());
                    if (!body.empty()) {
                        Bytes wu;
                        pushBe32(wu, static_cast<std::uint32_t>(body.size()));
                        if (!sendFrame(0x08, 0x00, 0, wu, leftMs())) return false;
                        if (streamId != 0 && !sendFrame(0x08, 0x00, streamId, wu, leftMs())) return false;
                    }
                    return true;
                }
                case 0x01: // HEADERS
                    return true;
                case 0x03: // RST_STREAM
                    return false;
                case 0x04: { // SETTINGS
                    if ((flags & 0x01) == 0) {
                        for (std::size_t i = 0; i + 6 <= body.size(); i += 6) {
                            const std::uint16_t id =
                                static_cast<std::uint16_t>((body[i] << 8) | body[i + 1]);
                            const std::uint32_t val = readBe32(body.data() + i + 2);
                            if (id == 0x04) {
                                const std::int64_t delta = static_cast<std::int64_t>(val) - peerInitialWindow_;
                                peerInitialWindow_ = static_cast<std::int64_t>(val);
                                for (auto& [sid, w] : streamSendWindows_) w += delta;
                            }
                        }
                        if (!sendFrame(0x04, 0x01 /* ACK */, streamId, {}, leftMs())) return false;
                    }
                    return true;
                }
                case 0x06: { // PING
                    if ((flags & 0x01) == 0 && body.size() == 8) {
                        if (!sendFrame(0x06, 0x01 /* ACK */, 0, body, leftMs())) return false;
                    }
                    return true;
                }
                case 0x07: // GOAWAY
                    return false;
                case 0x08: { // WINDOW_UPDATE
                    if (body.size() != 4) return false;
                    const std::uint32_t inc = readBe32(body.data()) & 0x7fffffffu;
                    if (streamId == 0) connSendWindow_ += inc;
                    else streamSendWindow(streamId) += inc;
                    return true;
                }
                default:
                    return true;
                }
            }
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) return false;
        std::array<std::uint8_t, 16384> tmp{};
        const auto got = stream_.readSome(tmp, static_cast<int>(left));
        if (!got || *got == 0) return false;
        recvBuf_.insert(recvBuf_.end(), tmp.begin(), tmp.begin() + static_cast<std::ptrdiff_t>(*got));
    }
}

std::optional<Bytes> Http2StreamClient::readStreamChunk(std::uint32_t streamId, int timeoutMs) {
    auto& queue = cache_[streamId];
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (queue.empty()) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0 || !pump(static_cast<int>(left))) return std::nullopt;
    }
    auto chunk = std::move(queue.front());
    queue.pop_front();
    return chunk;
}

std::optional<std::pair<std::uint32_t, Bytes>> Http2StreamClient::readAnyChunk(
    std::span<const std::uint32_t> streamIds, int timeoutMs) {
    for (auto id : streamIds) cache_[id];
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        for (auto id : streamIds) {
            auto& queue = cache_[id];
            if (!queue.empty()) {
                auto chunk = std::move(queue.front());
                queue.pop_front();
                return std::pair<std::uint32_t, Bytes>{id, std::move(chunk)};
            }
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0 || !pump(static_cast<int>(left))) return std::nullopt;
    }
}

// ---------------- RemoteXpcSession ----------------

bool RemoteXpcSession::sendMessage(std::uint32_t channel, const XpcMessage& msg, int timeoutMs) {
    const auto encoded = msg.encode();
    if (!encoded) return false;
    return h2_.sendData(channel, *encoded, false, timeoutMs);
}

bool RemoteXpcSession::init(int timeoutMs) {
    if (!h2_.init(timeoutMs)) return false;
    if (!h2_.openStream(RootChannel, timeoutMs)) return false;
    if (!sendMessage(RootChannel,
                     XpcMessage{xpc_flags::AlwaysSet, rootId_, XpcValue(XpcValue::Dict{})},
                     timeoutMs)) {
        return false;
    }
    if (!h2_.openStream(ReplyChannel, timeoutMs)) return false;
    if (!sendMessage(ReplyChannel,
                     XpcMessage{xpc_flags::InitHandshake | xpc_flags::AlwaysSet, rootId_, std::nullopt},
                     timeoutMs)) {
        return false;
    }
    return sendMessage(RootChannel, XpcMessage{0x201u, rootId_, std::nullopt}, timeoutMs);
}

bool RemoteXpcSession::sendDeviceHandshake(
    const std::array<std::uint8_t, 16>& hostUuid, int timeoutMs) {
    XpcValue::Dict props;
    props.emplace_back("RemoteXPCVersionFlags", std::uint64_t{0x0100000000000006ULL});
    props.emplace_back("SensitivePropertiesVisible", true);

    XpcValue::Dict msg;
    msg.emplace_back("MessageType", "Handshake");
    msg.emplace_back("MessagingProtocolVersion", std::uint64_t{7});
    msg.emplace_back("UUID", XpcUuid{hostUuid});
    msg.emplace_back("Properties", std::move(props));
    msg.emplace_back("Services", XpcValue::Dict{});

    return sendObject(XpcValue(std::move(msg)), false, timeoutMs);
}

bool RemoteXpcSession::sendObject(const XpcValue& obj, bool expectReply, int timeoutMs) {
    std::uint32_t flags = xpc_flags::DataFlag | xpc_flags::AlwaysSet;
    if (expectReply) flags |= xpc_flags::WantingReply;
    return sendMessage(RootChannel, XpcMessage{flags, rootId_, obj}, timeoutMs);
}

bool RemoteXpcSession::sendFileTransfer(
    std::uint64_t transferId, std::span<const std::uint8_t> data, int timeoutMs) {
    const std::uint32_t streamId = nextOutboundFileStream_;
    nextOutboundFileStream_ += 2;
    if (!h2_.openStream(streamId, timeoutMs)) return false;

    const auto preamble = XpcMessage{
        xpc_flags::FileTxStreamRequest | xpc_flags::AlwaysSet, transferId, std::nullopt}.encode();
    if (!preamble) return false;
    if (!h2_.sendData(streamId, *preamble, false, timeoutMs)) return false;
    if (!data.empty()) {
        return h2_.sendData(streamId, data, true, timeoutMs);
    }
    return h2_.sendData(streamId, {}, true, timeoutMs);
}

std::optional<XpcMessage> RemoteXpcSession::takeBuffered(std::uint32_t channel, bool& malformed) {
    malformed = false;
    auto& buf = partial_[channel];
    auto decoded = XpcMessage::tryDecode(buf, malformed);
    if (!decoded) return std::nullopt;
    buf.erase(buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(decoded->second));
    return std::move(decoded->first);
}

std::optional<XpcValue> RemoteXpcSession::recvFromChannel(std::uint32_t channel, int timeoutMs) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        bool malformed = false;
        if (auto msg = takeBuffered(channel, malformed)) {
            if (msg->body && !msg->body->isEmptyDict()) {
                return std::move(*msg->body);
            }
            continue;
        }
        if (malformed) return std::nullopt;
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) return std::nullopt;
        auto chunk = h2_.readStreamChunk(channel, static_cast<int>(left));
        if (!chunk) return std::nullopt;
        auto& buf = partial_[channel];
        buf.insert(buf.end(), chunk->begin(), chunk->end());
    }
}

std::optional<XpcValue> RemoteXpcSession::recvRoot(int timeoutMs) {
    return recvFromChannel(RootChannel, timeoutMs);
}

std::optional<XpcValue> RemoteXpcSession::recvReply(int timeoutMs) {
    return recvFromChannel(ReplyChannel, timeoutMs);
}

std::optional<XpcValue> RemoteXpcSession::recvAny(int timeoutMs) {
    static constexpr std::array<std::uint32_t, 2> kChannels{RootChannel, ReplyChannel};
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        for (auto ch : kChannels) {
            bool malformed = false;
            if (auto msg = takeBuffered(ch, malformed)) {
                if (msg->body && !msg->body->isEmptyDict()) {
                    return std::move(*msg->body);
                }
            }
            if (malformed) return std::nullopt;
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) return std::nullopt;
        auto chunk = h2_.readAnyChunk(kChannels, static_cast<int>(left));
        if (!chunk) return std::nullopt;
        auto& buf = partial_[chunk->first];
        buf.insert(buf.end(), chunk->second.begin(), chunk->second.end());
    }
}

std::array<std::uint8_t, 16> defaultRsdHostUuid() noexcept {
    // Deterministic UUIDv3(NAMESPACE_DNS, COMPUTERNAME), matching idevice's RemoteXpcClient.
    static constexpr std::array<std::uint8_t, 16> kNamespaceDns{
        0x6b, 0xa7, 0xb8, 0x10, 0x9d, 0xad, 0x11, 0xd1,
        0x80, 0xb4, 0x00, 0xc0, 0x4f, 0xd4, 0x30, 0xc8};
    char nameBuf[256]{};
    DWORD len = static_cast<DWORD>(sizeof(nameBuf));
    std::string host = "Daste-Windows";
    if (GetComputerNameA(nameBuf, &len) && len > 0) {
        host.assign(nameBuf, len);
    }

    std::array<std::uint8_t, 16> out{};
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_MD5_ALGORITHM, nullptr, 0) == 0) {
        if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) == 0) {
            BCryptHashData(hHash, const_cast<PUCHAR>(kNamespaceDns.data()),
                           static_cast<ULONG>(kNamespaceDns.size()), 0);
            BCryptHashData(hHash, reinterpret_cast<PUCHAR>(host.data()),
                           static_cast<ULONG>(host.size()), 0);
            BCryptFinishHash(hHash, out.data(), static_cast<ULONG>(out.size()), 0);
            BCryptDestroyHash(hHash);
        }
        BCryptCloseAlgorithmProvider(hAlg, 0);
    }
    out[6] = static_cast<std::uint8_t>((out[6] & 0x0f) | 0x30); // version 3
    out[8] = static_cast<std::uint8_t>((out[8] & 0x3f) | 0x80); // RFC 4122 variant
    return out;
}

std::optional<RsdHandshakeResult> performRsdHandshake(
    IByteStream& stream,
    const std::array<std::uint8_t, 16>& hostUuid,
    int timeoutMs) {
    RemoteXpcSession xpc(stream);
    if (!xpc.init(timeoutMs)) return std::nullopt;
    if (!xpc.sendDeviceHandshake(hostUuid, timeoutMs)) return std::nullopt;
    auto root = xpc.recvRoot(timeoutMs);
    if (!root) return std::nullopt;

    const auto* servicesVal = root->find("Services");
    const auto* servicesDict = servicesVal ? servicesVal->asDict() : nullptr;
    if (!servicesDict) return std::nullopt;

    RsdHandshakeResult res;
    for (const auto& [name, val] : *servicesDict) {
        const auto* svc = val.asDict();
        if (!svc) continue;
        const auto* entVal = val.find("Entitlement");
        const auto* portVal = val.find("Port");
        const auto* ent = entVal ? entVal->asString() : nullptr;
        const auto portNum = portVal ? portVal->asUnsigned() : std::nullopt;
        if (!ent || !portNum || *portNum == 0 || *portNum > 65535) continue;

        bool usesXpc = false;
        if (const auto* props = val.find("Properties")) {
            if (const auto* ux = props->find("UsesRemoteXPC")) {
                if (const auto* b = ux->asBool()) usesXpc = *b;
            }
        }
        res.services.emplace(name, RsdServiceEntry{
            *ent, static_cast<std::uint16_t>(*portNum), usesXpc});
    }

    if (const auto* uuidVal = root->find("UUID")) {
        if (const auto* u = uuidVal->asUuid()) res.uuid = uuidToString(u->bytes);
        else if (const auto* s = uuidVal->asString()) res.uuid = *s;
    }
    if (const auto* props = root->find("Properties")) {
        if (const auto* v = props->find("UniqueDeviceID")) {
            if (const auto* s = v->asString()) res.udid = *s;
        }
        if (const auto* v = props->find("ProductType")) {
            if (const auto* s = v->asString()) res.productType = *s;
        }
        if (const auto* v = props->find("DeviceName")) {
            if (const auto* s = v->asString()) res.deviceName = *s;
        }
    }
    return res;
}

} // namespace dk::sync::apple
