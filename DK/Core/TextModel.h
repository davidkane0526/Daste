#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dk::core {
// Stable, platform-independent representation. UTF-16LE is a wire/storage
// encoding, not wchar_t (which has different widths on Windows and Unix).
using Bytes = std::vector<std::uint8_t>;
inline constexpr std::size_t textLimit = 1024 * 1024;
struct TextEvent {
    std::string id, origin, object;
    std::int64_t seq;
    Bytes bytes;
};
inline bool validText(std::span<const std::uint8_t> b) noexcept {
    if (b.size() < 4 || b.size() > textLimit || b.size() % 2 ||
        b[b.size()-1] || b[b.size()-2]) return false;
    for (std::size_t i=0; i+2<b.size(); i+=2) {
        const unsigned u=b[i] | (unsigned(b[i+1])<<8);
        if (!u) return false;
        if (u>=0xd800 && u<=0xdbff) {
            if (i+4>=b.size()) return false;
            const unsigned v=b[i+2] | (unsigned(b[i+3])<<8);
            if (v<0xdc00 || v>0xdfff) return false;
            i+=2;
        } else if (u>=0xdc00 && u<=0xdfff) return false;
    }
    return true;
}
inline bool validWireId(std::string_view s) noexcept {
    if (s.empty() || s.size()>128) return false;
    for (unsigned char c:s)
        if (!((c>='a'&&c<='z') || (c>='A'&&c<='Z') ||
              (c>='0'&&c<='9') || c=='-' || c=='_')) return false;
    return true;
}
inline bool validTextEvent(const TextEvent& e) noexcept {
    return e.seq>0 && validWireId(e.id) && validWireId(e.origin) &&
           validWireId(e.object) && validText(e.bytes);
}
}
