#pragma once
#include <windows.h>
#include <string>

namespace dk_native {
bool iphoneSyncReadOnly(int i);
bool iphoneSyncToggle(int i, bool& on);
std::wstring iphoneSettingValue(int i);
void iphoneSetting(HWND hwnd, int choice);
// Puts a report without content or keys on the clipboard, outside history.
bool copyDiagnosticText(HWND owner, const std::wstring& text) noexcept;
// "Send to iPhone" for one file card. iphoneCanSendFile: sync is connected.
bool iphoneCanSendFile() noexcept;
bool iphoneSendFile(const std::wstring& path) noexcept;
} // namespace dk_native
