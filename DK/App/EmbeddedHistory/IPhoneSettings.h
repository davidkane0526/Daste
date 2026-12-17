#pragma once
#include <windows.h>
#include <string>

namespace dk_native {
bool iphoneSyncReadOnly(int i);
bool iphoneSyncToggle(int i, bool& on);
std::wstring iphoneSettingValue(int i);
void iphoneSetting(HWND hwnd, int choice);
} // namespace dk_native
