#pragma once
#include "../Core/ClipboardPayload.h"
#include <cstddef>
#include <cstdint>
#include <new>
#include <optional>
#include <vector>

namespace dk::sync {
inline constexpr std::size_t payloadLimit = dk::ClipboardPayload::maxBytes;
inline constexpr std::size_t formatLimit = dk::ClipboardPayload::maxFormats;
inline constexpr std::uint8_t wireMagic[4] = {'D', 'C', 'P', '1'};

inline void put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}
inline bool get32(const std::uint8_t* data, std::size_t size,
                  std::size_t& position, std::uint32_t& value) {
    if (!data || position > size || size - position < 4) return false;
    value = 0;
    for (int i = 0; i < 4; ++i) value = (value << 8) | data[position++];
    return true;
}
// Size of encodeClip's result, with the same acceptance checks, without
// building it. Use it where only "would this encode, and how big" matters.
inline std::optional<std::size_t> encodedClipSize(const dk::ClipboardPayload& payload) noexcept {
    if (!payload.valid() || payload.empty() || payload.formatCount() > formatLimit) return {};
    std::size_t encodedSize = 8;
    for (const auto& item : payload.formats()) {
        if (item.bytes.empty() || item.bytes.size() > payloadLimit ||
            encodedSize > payloadLimit - 10 || item.bytes.size() > payloadLimit - encodedSize - 10)
            return {};
        encodedSize += 10 + item.bytes.size();
    }
    return encodedSize;
}
inline std::optional<std::vector<std::uint8_t>> encodeClip(const dk::ClipboardPayload& payload) {
    const auto size = encodedClipSize(payload);
    if (!size) return {};
    const std::size_t encodedSize = *size;
    try {
        std::vector<std::uint8_t> out;
        out.reserve(encodedSize);
        out.insert(out.end(), wireMagic, wireMagic + 4);
        put32(out, static_cast<std::uint32_t>(payload.formatCount()));
        for (const auto& item : payload.formats()) {
            out.push_back(static_cast<std::uint8_t>(item.format));
            out.push_back(static_cast<std::uint8_t>(item.encoding));
            put32(out, item.codePage);
            put32(out, static_cast<std::uint32_t>(item.bytes.size()));
            out.insert(out.end(), item.bytes.begin(), item.bytes.end());
        }
        return out;
    } catch (const std::bad_alloc&) { return {}; }
}
inline std::optional<dk::ClipboardPayload> decodeClip(const std::uint8_t* data, std::size_t size) {
    if (!data || size < 8 || size > payloadLimit) return {};
    for (std::size_t i = 0; i < 4; ++i) if (data[i] != wireMagic[i]) return {};
    std::size_t position = 4;
    std::uint32_t count = 0;
    if (!get32(data, size, position, count) || count == 0 || count > formatLimit) return {};
    dk::ClipboardPayload payload;
    try {
        for (std::uint32_t i = 0; i < count; ++i) {
            if (position > size || size - position < 10) return {};
            const auto format = static_cast<dk::ClipboardFormatId>(data[position++]);
            const auto encoding = static_cast<dk::ClipboardDataEncoding>(data[position++]);
            std::uint32_t codePage = 0, length = 0;
            if (!get32(data, size, position, codePage) || !get32(data, size, position, length)) return {};
            if (length == 0 || position > size || length > size - position) return {};
            std::vector<std::uint8_t> bytes(data + position, data + position + length);
            position += length;
            if (payload.add(format, std::move(bytes), encoding, codePage) != dk::ClipboardPayloadStatus::ok)
                return {};
        }
    } catch (const std::bad_alloc&) { return {}; }
    if (position != size || !payload.valid()) return {};
    return payload;
}
inline std::optional<dk::ClipboardPayload> decodeClip(const std::vector<std::uint8_t>& input) {
    return decodeClip(input.data(), input.size());
}
}
