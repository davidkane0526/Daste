#include "PhoneClipText.h"
#include <windows.h>
#include <cstring>

namespace dk::win32 {
namespace {
constexpr std::string_view kDasteWirePrefix = "DASTE2|";
}

std::optional<std::string> utf16LeBytesToUtf8(std::span<const std::uint8_t> utf16Le) {
    if (utf16Le.empty() || (utf16Le.size() % 2) != 0) return std::nullopt;
    const int wcharCount = static_cast<int>(utf16Le.size() / 2);
    const wchar_t* src = reinterpret_cast<const wchar_t*>(utf16Le.data());
    for (int i = 0; i < wcharCount; ++i) {
        if (src[i] == L'\0') return std::nullopt;
    }
    const int utf8Len = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, src, wcharCount, nullptr, 0, nullptr, nullptr);
    if (utf8Len <= 0 || static_cast<std::size_t>(utf8Len) > kMaxPhoneText) {
        return std::nullopt;
    }
    std::string utf8(static_cast<std::size_t>(utf8Len), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, src, wcharCount,
                            utf8.data(), utf8Len, nullptr, nullptr) != utf8Len) {
        return std::nullopt;
    }
    if (utf8.find('\0') != std::string::npos || utf8.find(kDasteWirePrefix) != std::string::npos) {
        return std::nullopt;
    }
    return utf8;
}

bool isOnlyWhitespaceOrObjectReplacement(std::string_view utf8) noexcept {
    std::size_t i = 0;
    while (i < utf8.size()) {
        const unsigned char c = static_cast<unsigned char>(utf8[i]);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            ++i;
            continue;
        }
        if (i + 2 < utf8.size() && c == 0xEF &&
            static_cast<unsigned char>(utf8[i + 1]) == 0xBF &&
            static_cast<unsigned char>(utf8[i + 2]) == 0xBC) {
            i += 3;
            continue;
        }
        return false;
    }
    return true;
}

std::optional<std::wstring> utf8ToStrictWide(std::string_view utf8) {
    if (utf8.empty() || utf8.size() > kMaxPhoneText ||
        utf8.find('\0') != std::string::npos || utf8.find(kDasteWirePrefix) != std::string::npos) {
        return std::nullopt;
    }
    const int wlen = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (wlen <= 0) return std::nullopt;
    std::wstring wide(static_cast<std::size_t>(wlen), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                            utf8.data(), static_cast<int>(utf8.size()),
                            wide.data(), wlen) != wlen) {
        return std::nullopt;
    }
    return wide;
}

bool setClipboardDwordFormat(UINT format, DWORD value) noexcept {
    if (!format) return false;
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
    if (!mem) return false;
    void* locked = GlobalLock(mem);
    if (!locked) {
        GlobalFree(mem);
        return false;
    }
    std::memcpy(locked, &value, sizeof(DWORD));
    GlobalUnlock(mem);
    if (!SetClipboardData(format, mem)) {
        GlobalFree(mem);
        return false;
    }
    return true;
}

bool writeWindowsClipboardText(std::wstring_view wide) noexcept {
    if (wide.empty()) return false;
    HWND owner = CreateWindowExW(
        0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!owner) return false;

    bool opened = false;
    for (int attempt = 0; attempt < 6; ++attempt) {
        if (OpenClipboard(owner)) {
            opened = true;
            break;
        }
        Sleep(15);
    }
    if (!opened) {
        DestroyWindow(owner);
        return false;
    }

    const bool emptied = EmptyClipboard() != FALSE;
    bool ok = false;
    if (emptied) {
        static const UINT cfIgnore = RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
        static const UINT cfExclude = RegisterClipboardFormatW(
            L"ExcludeClipboardContentFromMonitorProcessing");
        static const UINT cfCloud = RegisterClipboardFormatW(L"CanUploadToCloudClipboard");
        const std::size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
        HGLOBAL textMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (textMem) {
            void* dst = GlobalLock(textMem);
            if (dst) {
                std::memcpy(dst, wide.data(), wide.size() * sizeof(wchar_t));
                reinterpret_cast<wchar_t*>(dst)[wide.size()] = L'\0';
                GlobalUnlock(textMem);
                if (setClipboardDwordFormat(cfIgnore, 1) &&
                    setClipboardDwordFormat(cfExclude, 1) &&
                    setClipboardDwordFormat(cfCloud, 0) &&
                    SetClipboardData(CF_UNICODETEXT, textMem)) {
                    ok = true;
                } else {
                    GlobalFree(textMem);
                }
            } else {
                GlobalFree(textMem);
            }
        }
    }
    CloseClipboard();
    DestroyWindow(owner);
    return ok;
}

std::string phoneHistorySource(std::string_view kind, std::string_view deviceName, std::string_view fallback) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string name(deviceName.substr(0, 64));
    if (name.empty()) name = fallback;
    // Same encoding as "win32:%xx..." sources: every byte as %xx, so the id
    // never holds a space, colon or control character.
    std::string out(kind);
    out.push_back(':');
    for (unsigned char c : name) {
        out.push_back('%');
        out.push_back(hex[c >> 4]);
        out.push_back(hex[c & 15]);
    }
    return out;
}
} // namespace dk::win32
