// Single owner of the embedded panel implementation. The application host
// consumes only the explicit API in EmbeddedPanelApi.h.
#include <winsock2.h>
#include <windows.h>
#include <wtsapi32.h>
#include <sqlite3.h>
#include <shellapi.h>
#include <commdlg.h>
#include <filesystem>
#include "NativeDiagnostics.h"
#include "../Adapters/Win32McpStdio.h"
#include "Win32NativeAppHost.h"
#include "../Adapters/Win32NativeStartupChoice.h"
#include "../Adapters/Win32ClipboardSnapshot.h"
#include "../Adapters/Win32LegacyPreferences.h"
#include "PanelHostServices.h"
#include "EmbeddedHistory.h"

namespace dk_native {
std::size_t panelRowCount() noexcept {return page.rows.size();}
std::size_t panelPinnedCount() noexcept {return page.pinned;}
int settingsPageCount() noexcept {return static_cast<int>(std::size(settingsTabs));}
}
