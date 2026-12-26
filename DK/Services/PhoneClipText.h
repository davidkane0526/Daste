#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

// Text handling shared by the iPhone and the Android clipboard services.
namespace dk::win32 {
inline constexpr std::size_t kMaxPhoneText = 65536;

// Strict conversions: nothing for invalid Unicode, embedded NULs, empty or
// oversized text, and for Daste's own device-sync frames.
std::optional<std::string> utf16LeBytesToUtf8(std::span<const std::uint8_t> utf16Le);
std::optional<std::wstring> utf8ToStrictWide(std::string_view utf8);
bool isOnlyWhitespaceOrObjectReplacement(std::string_view utf8) noexcept;

// For the clipboard this thread has open.
bool setClipboardDwordFormat(unsigned format, unsigned long value) noexcept;
// Puts text on the Windows clipboard with markers that keep clipboard
// histories, Daste's own capture included, from recording it as a new copy.
bool writeWindowsClipboardText(std::wstring_view wide) noexcept;

// "<kind>:" and the percent-encoded device name, a valid history source id.
std::string phoneHistorySource(std::string_view kind, std::string_view deviceName, std::string_view fallback);
} // namespace dk::win32
