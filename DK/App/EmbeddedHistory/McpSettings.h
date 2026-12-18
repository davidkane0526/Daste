#pragma once
// Owner-thread MCP settings boundary; implementation and credentials stay
// in McpSettings.cpp. The panel forwards only its existing timer/close events.
#include <windows.h>
#include <string>
namespace dk::app { class IMcpSession; }
namespace dk_native {
dk::app::IMcpSession* currentMcp() noexcept;
bool mcpHttpActive();
bool mcpStartSavedHttp(dk::app::IMcpSession* session,unsigned port) noexcept;
std::wstring mcpSettingValue(int i);
void mcpSetting(HWND hwnd,int choice);
bool handleMcpClipboardTimer(HWND hwnd,UINT_PTR timer) noexcept;
void clearMcpSetupClipboard(HWND hwnd) noexcept;
}
