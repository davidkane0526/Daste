#pragma once
#include <windows.h>
#include <string>

namespace dk_native {
bool androidSyncReadOnly(int i);
bool androidSyncToggle(int i, bool& on);
std::wstring androidSettingValue(int i);
void androidSetting(HWND hwnd, int choice);
} // namespace dk_native
