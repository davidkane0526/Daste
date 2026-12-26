#pragma once
// Host/panel boundary. Definitions remain owned by EmbeddedHistory.cpp on
// the UI thread; no duplicated state and no change to window lifetime.
#include <windows.h>
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include "../UI/Layout/UiStyle.h"
#include "../Adapters/Win32PasteTarget.h"
#include "../Services/BackgroundTask.h"
#include "../Services/SyncProgress.h"
#include "../Services/SyncServiceFleet.h"
#include "../Services/ShortcutRegistry.h"
namespace dk { class NativeMenu; }
namespace dk::app { class IMcpSession; }
namespace dk_native {
enum SettingsPage { appearancePage, layoutPage, historyPage, systemPage, capturePage, pastePage, shortcutsPage, statsPage, enginePage, filtersPage, toolsPage, hotkeyDetailsPage, behaviorPage, syncPage, syncDevicesPage, syncDetailsPage, displayPage, mcpPage, iphoneSyncPage, androidSyncPage };
extern HWND panel;
extern bool busy,settingsOpen,previewEditing,historyReady,darkAppearance,favorites;
extern int settingsPage,language,filter;
extern std::int64_t board;
extern std::string query;
extern std::vector<std::int64_t> cursors;
extern dk::NativeMenu* activeMenu;
extern dk::UiStyle uiStyle;
extern dk::PanelTheme palette;
extern dk::BackgroundTaskGate databaseTaskGate;
extern dk::win32::PasteTarget pasteTarget;
extern dk::IPasteTargetPort& pasteTargetPort;
extern dk::sync::SyncServiceFleet liveSync;
extern dk::sync::SyncState lastSyncFailure;
bool show(HWND owner,bool toggle);
bool showSettings(HWND owner);
bool showGlobalHotkeys(HWND owner);
void close();
void shutdownSyncService();
void restoreSyncService(HWND owner) noexcept;
void refreshAccess(HWND hwnd);
void refreshCaptureFeedback();
bool foregroundBelongsToPanel(HWND hwnd);
void parkPanel(HWND hwnd);
bool executeHistoryShortcut(HWND hwnd,const dk::HistoryShortcut& action);
void closeSettings(HWND hwnd);
void requestPage(HWND hwnd);
int prompt(HWND hwnd,const wchar_t* message,const wchar_t* title,UINT flags);
bool syncInput(HWND hwnd,const wchar_t* title,const wchar_t* hint,const std::wstring& initial,std::wstring& out,int maxLength);
void toggleCapture(HWND hwnd);
bool createNewClipDialog(HWND hwnd);
bool importClipFileDialog(HWND hwnd);
void goSettingsPage(HWND hwnd,int pageIndex);
void requestRemoteUi(HWND hwnd,bool manual);
void updateCenter(HWND hwnd);
UINT styledMenu(HWND hwnd,HMENU menu,UINT flags,int x,int y,int reserved,HWND owner,void* unused);
void loadPersistentGlassParameters(bool dark);
int settingCount();
const wchar_t* settingName(int i);
std::wstring settingValue(int i);
bool syncToggle(int i,bool& on);
bool advancedToggle(int i,bool& on);
std::size_t panelRowCount() noexcept;
std::size_t panelPinnedCount() noexcept;
int settingsPageCount() noexcept;
bool mcpStartSavedHttp(dk::app::IMcpSession* session,unsigned port=38473) noexcept;
}
