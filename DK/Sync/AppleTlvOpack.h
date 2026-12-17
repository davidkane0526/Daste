#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace dk::sync::apple {
using Bytes = std::vector<std::uint8_t>;

enum class TlvType : std::uint8_t {
    Method = 0x00,
    Identifier = 0x01,
    Salt = 0x02,
    PublicKey = 0x03,
    Proof = 0x04,
    EncryptedData = 0x05,
    State = 0x06,
    Error = 0x07,
    RetryDelay = 0x08,
    Certificate = 0x09,
    Signature = 0x0a,
    Permissions = 0x0b,
    FragmentData = 0x0c,
    FragmentLast = 0x0d,
    SessionId = 0x0e,
    Ttl = 0x0f,
    ExtraData = 0x10,
    Info = 0x11,
    Separator = 0xff
};

struct TlvEntry {
    std::uint8_t type = 0;
    Bytes data;
};

inline Bytes encodeTlv8(std::span<const TlvEntry> entries) {
    Bytes out;
    for (const auto& entry : entries) {
        if (entry.data.empty()) {
            out.push_back(entry.type);
            out.push_back(0);
            continue;
        }
        std::size_t offset = 0;
        while (offset < entry.data.size()) {
            const std::size_t chunk = std::min<std::size_t>(255, entry.data.size() - offset);
            out.push_back(entry.type);
            out.push_back(static_cast<std::uint8_t>(chunk));
            out.insert(out.end(),
                       entry.data.begin() + static_cast<std::ptrdiff_t>(offset),
                       entry.data.begin() + static_cast<std::ptrdiff_t>(offset + chunk));
            offset += chunk;
        }
    }
    return out;
}

inline std::optional<std::vector<TlvEntry>> decodeTlv8(std::span<const std::uint8_t> input) {
    std::vector<TlvEntry> entries;
    std::size_t index = 0;
    while (index < input.size()) {
        if (input.size() - index < 2) return std::nullopt;
        const std::uint8_t type = input[index];
        const std::size_t len = input[index + 1];
        index += 2;
        if (input.size() - index < len) return std::nullopt;
        entries.push_back({type, Bytes(input.begin() + static_cast<std::ptrdiff_t>(index),
                                       input.begin() + static_cast<std::ptrdiff_t>(index + len))});
        index += len;
    }
    return entries;
}

inline bool hasTlv(std::span<const TlvEntry> entries, TlvType type) noexcept {
    const auto raw = static_cast<std::uint8_t>(type);
    return std::any_of(entries.begin(), entries.end(),
                       [raw](const TlvEntry& e) { return e.type == raw; });
}

inline Bytes collectTlv(std::span<const TlvEntry> entries, TlvType type) {
    const auto raw = static_cast<std::uint8_t>(type);
    Bytes out;
    for (const auto& e : entries) {
        if (e.type == raw) out.insert(out.end(), e.data.begin(), e.data.end());
    }
    return out;
}

// ---------------- Apple OPACK codec ----------------

struct OpackValue {
    using Array = std::vector<OpackValue>;
    using Dict = std::vector<std::pair<std::string, OpackValue>>;
    using Variant = std::variant<bool, std::int64_t, std::uint64_t, double, std::string, Bytes, Array, Dict>;

    Variant value;

    OpackValue() : value(false) {}
    OpackValue(bool v) : value(v) {}
    OpackValue(int v) : value(static_cast<std::int64_t>(v)) {}
    OpackValue(std::int64_t v) : value(v) {}
    OpackValue(std::uint64_t v) : value(v) {}
    OpackValue(double v) : value(v) {}
    OpackValue(const char* v) : value(std::string(v)) {}
    OpackValue(std::string v) : value(std::move(v)) {}
    OpackValue(Bytes v) : value(std::move(v)) {}
    OpackValue(Array v) : value(std::move(v)) {}
    OpackValue(Dict v) : value(std::move(v)) {}

    bool operator==(const OpackValue&) const = default;

    const std::string* asString() const noexcept {
        return std::get_if<std::string>(&value);
    }
    const Bytes* asData() const noexcept {
        return std::get_if<Bytes>(&value);
    }
    const Dict* asDict() const noexcept {
        return std::get_if<Dict>(&value);
    }
    const OpackValue* find(std::string_view key) const noexcept {
        const auto* d = asDict();
        if (!d) return nullptr;
        for (const auto& [k, v] : *d) {
            if (k == key) return &v;
        }
        return nullptr;
    }
};

namespace detail {
inline void encodeOpackInner(const OpackValue& node, Bytes& buf) {
    struct Visitor {
        Bytes& buf;
        void operator()(bool b) const {
            buf.push_back(b ? 0x01 : 0x02);
        }
        void operator()(std::int64_t v) const {
            if (v >= 0) {
                (*this)(static_cast<std::uint64_t>(v));
                return;
            }
            buf.push_back(0x33);
            const auto u = static_cast<std::uint64_t>(v);
            for (int i = 0; i < 8; ++i) buf.push_back(static_cast<std::uint8_t>((u >> (8 * i)) & 0xff));
        }
        void operator()(std::uint64_t v) const {
            if (v <= 0x27) {
                buf.push_back(static_cast<std::uint8_t>(v + 8));
            } else if (v <= 0xff) {
                buf.push_back(0x30);
                buf.push_back(static_cast<std::uint8_t>(v));
            } else if (v <= 0xffffffffULL) {
                buf.push_back(0x32);
                for (int i = 0; i < 4; ++i) buf.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xff));
            } else {
                buf.push_back(0x33);
                for (int i = 0; i < 8; ++i) buf.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xff));
            }
        }
        void operator()(double d) const {
            buf.push_back(0x36);
            std::uint64_t bits = 0;
            std::memcpy(&bits, &d, 8);
            for (int i = 7; i >= 0; --i) buf.push_back(static_cast<std::uint8_t>((bits >> (8 * i)) & 0xff));
        }
        void operator()(const std::string& s) const {
            const std::size_t len = s.size();
            if (len <= 0x20) {
                buf.push_back(static_cast<std::uint8_t>(0x40 + len));
            } else if (len <= 0xff) {
                buf.push_back(0x61);
                buf.push_back(static_cast<std::uint8_t>(len));
            } else if (len <= 0xffff) {
                buf.push_back(0x62);
                buf.push_back(static_cast<std::uint8_t>(len & 0xff));
                buf.push_back(static_cast<std::uint8_t>((len >> 8) & 0xff));
            } else {
                buf.push_back(0x63);
                for (int i = 0; i < 4; ++i) buf.push_back(static_cast<std::uint8_t>((len >> (8 * i)) & 0xff));
            }
            buf.insert(buf.end(), s.begin(), s.end());
        }
        void operator()(const Bytes& data) const {
            const std::size_t len = data.size();
            if (len <= 0x20) {
                buf.push_back(static_cast<std::uint8_t>(0x70 + len));
            } else if (len <= 0xff) {
                buf.push_back(0x91);
                buf.push_back(static_cast<std::uint8_t>(len));
            } else if (len <= 0xffff) {
                buf.push_back(0x92);
                buf.push_back(static_cast<std::uint8_t>(len & 0xff));
                buf.push_back(static_cast<std::uint8_t>((len >> 8) & 0xff));
            } else {
                buf.push_back(0x93);
                for (int i = 0; i < 4; ++i) buf.push_back(static_cast<std::uint8_t>((len >> (8 * i)) & 0xff));
            }
            buf.insert(buf.end(), data.begin(), data.end());
        }
        void operator()(const OpackValue::Array& arr) const {
            if (arr.size() < 15) {
                buf.push_back(static_cast<std::uint8_t>(0xd0 + arr.size()));
            } else {
                buf.push_back(0xdf);
            }
            for (const auto& item : arr) encodeOpackInner(item, buf);
            if (arr.size() >= 15) buf.push_back(0x03);
        }
        void operator()(const OpackValue::Dict& dict) const {
            if (dict.size() < 15) {
                buf.push_back(static_cast<std::uint8_t>(0xe0 + dict.size()));
            } else {
                buf.push_back(0xef);
            }
            for (const auto& [k, v] : dict) {
                (*this)(k);
                encodeOpackInner(v, buf);
            }
            if (dict.size() >= 15) buf.push_back(0x03);
        }
    };
    std::visit(Visitor{buf}, node.value);
}

inline std::optional<OpackValue> decodeOpackInner(
    std::span<const std::uint8_t> bytes,
    std::size_t& offset,
    std::vector<OpackValue>& objects,
    int depth) {
    if (depth > 32 || offset >= bytes.size()) return std::nullopt;
    const std::uint8_t tag = bytes[offset++];

    auto readLe = [&](std::size_t n) -> std::optional<std::uint64_t> {
        if (bytes.size() - offset < n) return std::nullopt;
        std::uint64_t v = 0;
        for (std::size_t i = 0; i < n; ++i) {
            v |= static_cast<std::uint64_t>(bytes[offset++]) << (8 * i);
        }
        return v;
    };
    auto remember = [&](OpackValue v) -> OpackValue {
        if (std::find(objects.begin(), objects.end(), v) == objects.end()) {
            objects.push_back(v);
        }
        return v;
    };

    if (tag == 0x01) return OpackValue(true);
    if (tag == 0x02) return OpackValue(false);
    if (tag >= 0x08 && tag <= 0x2f) return OpackValue(static_cast<std::uint64_t>(tag - 8));
    if (tag >= 0x30 && tag <= 0x33) {
        const std::size_t width = std::size_t{1} << (tag - 0x30);
        const auto v = readLe(width);
        if (!v) return std::nullopt;
        return remember(OpackValue(*v));
    }
    if (tag == 0x35) {
        if (bytes.size() - offset < 4) return std::nullopt;
        std::uint32_t bits = 0;
        for (int i = 0; i < 4; ++i) bits = (bits << 8) | bytes[offset++];
        float f = 0;
        std::memcpy(&f, &bits, 4);
        return remember(OpackValue(static_cast<double>(f)));
    }
    if (tag == 0x36) {
        if (bytes.size() - offset < 8) return std::nullopt;
        std::uint64_t bits = 0;
        for (int i = 0; i < 8; ++i) bits = (bits << 8) | bytes[offset++];
        double d = 0;
        std::memcpy(&d, &bits, 8);
        return remember(OpackValue(d));
    }
    if (tag >= 0x40 && tag <= 0x64) {
        std::size_t len = 0;
        if (tag <= 0x60) len = tag - 0x40;
        else {
            const auto v = readLe(std::size_t{1} << (tag - 0x61));
            if (!v || *v > bytes.size() - offset) return std::nullopt;
            len = static_cast<std::size_t>(*v);
        }
        if (bytes.size() - offset < len) return std::nullopt;
        std::string s(reinterpret_cast<const char*>(bytes.data() + offset), len);
        offset += len;
        return remember(OpackValue(std::move(s)));
    }
    if (tag >= 0x70 && tag <= 0x94) {
        std::size_t len = 0;
        if (tag <= 0x90) len = tag - 0x70;
        else {
            const auto v = readLe(std::size_t{1} << (tag - 0x91));
            if (!v || *v > bytes.size() - offset) return std::nullopt;
            len = static_cast<std::size_t>(*v);
        }
        if (bytes.size() - offset < len) return std::nullopt;
        Bytes d(bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                bytes.begin() + static_cast<std::ptrdiff_t>(offset + len));
        offset += len;
        return remember(OpackValue(std::move(d)));
    }
    if (tag >= 0xa0 && tag <= 0xc0) {
        const std::size_t idx = tag - 0xa0;
        if (idx >= objects.size()) return std::nullopt;
        return objects[idx];
    }
    if (tag >= 0xc1 && tag <= 0xc4) {
        const auto idx = readLe(std::size_t{1} << (tag - 0xc1));
        if (!idx || *idx >= objects.size()) return std::nullopt;
        return objects[static_cast<std::size_t>(*idx)];
    }
    if (tag >= 0xd0 && tag <= 0xdf) {
        OpackValue::Array arr;
        if (tag == 0xdf) {
            while (offset < bytes.size() && bytes[offset] != 0x03) {
                auto item = decodeOpackInner(bytes, offset, objects, depth + 1);
                if (!item) return std::nullopt;
                arr.push_back(std::move(*item));
            }
            if (offset >= bytes.size() || bytes[offset] != 0x03) return std::nullopt;
            ++offset;
        } else {
            const std::size_t count = tag - 0xd0;
            arr.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                auto item = decodeOpackInner(bytes, offset, objects, depth + 1);
                if (!item) return std::nullopt;
                arr.push_back(std::move(*item));
            }
        }
        return OpackValue(std::move(arr));
    }
    if (tag >= 0xe0 && tag <= 0xef) {
        OpackValue::Dict dict;
        auto readEntry = [&]() -> bool {
            auto k = decodeOpackInner(bytes, offset, objects, depth + 1);
            if (!k) return false;
            const auto* ks = k->asString();
            if (!ks) return false;
            auto v = decodeOpackInner(bytes, offset, objects, depth + 1);
            if (!v) return false;
            dict.emplace_back(*ks, std::move(*v));
            return true;
        };
        if (tag == 0xef) {
            while (offset < bytes.size() && bytes[offset] != 0x03) {
                if (!readEntry()) return std::nullopt;
            }
            if (offset >= bytes.size() || bytes[offset] != 0x03) return std::nullopt;
            ++offset;
        } else {
            const std::size_t count = tag - 0xe0;
            dict.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                if (!readEntry()) return std::nullopt;
            }
        }
        return OpackValue(std::move(dict));
    }
    return std::nullopt;
}
} // namespace detail

inline Bytes encodeOpack(const OpackValue& root) {
    Bytes out;
    detail::encodeOpackInner(root, out);
    return out;
}

inline std::optional<OpackValue> decodeOpack(std::span<const std::uint8_t> bytes) {
    std::size_t offset = 0;
    std::vector<OpackValue> objects;
    auto val = detail::decodeOpackInner(bytes, offset, objects, 0);
    if (!val || offset != bytes.size()) return std::nullopt;
    return val;
}

} // namespace dk::sync::apple
