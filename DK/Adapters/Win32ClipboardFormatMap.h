#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <ole2.h>
#include <cstdint>
#include <optional>
#include "../Core/ClipboardPayload.h"

namespace dk::win32 {

struct ClipboardFormatMapping {
    ClipboardFormatId format;
    ClipboardDataEncoding encoding;
    std::uint32_t codePage = 0;
};

inline std::optional<ClipboardFormatMapping> mapClipboardFormat(CLIPFORMAT nativeFormat) noexcept {
    if (nativeFormat == CF_UNICODETEXT)
        return ClipboardFormatMapping{ClipboardFormatId::unicodeText, ClipboardDataEncoding::utf16LittleEndian, 0};
    if (nativeFormat == CF_TEXT)
        return ClipboardFormatMapping{ClipboardFormatId::ansiText, ClipboardDataEncoding::legacyCodePage, 0};
    if (nativeFormat == CF_HDROP)
        return ClipboardFormatMapping{ClipboardFormatId::fileDrop, ClipboardDataEncoding::fileDrop, 0};
    if (nativeFormat == CF_DIB)
        return ClipboardFormatMapping{ClipboardFormatId::dib, ClipboardDataEncoding::dib, 0};
    if (nativeFormat == static_cast<CLIPFORMAT>(17))
        return ClipboardFormatMapping{ClipboardFormatId::dibV5, ClipboardDataEncoding::dibV5, 0};

    static const CLIPFORMAT rtf = static_cast<CLIPFORMAT>(::RegisterClipboardFormatW(L"Rich Text Format"));
    static const CLIPFORMAT html = static_cast<CLIPFORMAT>(::RegisterClipboardFormatW(L"HTML Format"));
    static const CLIPFORMAT png = static_cast<CLIPFORMAT>(::RegisterClipboardFormatW(L"PNG"));
    if (rtf != 0 && nativeFormat == rtf)
        return ClipboardFormatMapping{ClipboardFormatId::richText, ClipboardDataEncoding::rtf, 0};
    if (html != 0 && nativeFormat == html)
        return ClipboardFormatMapping{ClipboardFormatId::html, ClipboardDataEncoding::htmlClipboard, 0};
    if (png != 0 && nativeFormat == png)
        return ClipboardFormatMapping{ClipboardFormatId::png, ClipboardDataEncoding::png, 0};
    return {};
}

} // namespace dk::win32
