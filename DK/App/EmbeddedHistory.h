#pragma once
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "imm32.lib")
#include <imm.h>
#include <commdlg.h>
#pragma comment(lib,"comdlg32.lib")
// Shared by the standalone Win32 entry point and staged compatibility host.
#include "../UI/Renderer/D2DRenderer.h"
#include "../UI/Renderer/FrameRecovery.h"
#include "../UI/Renderer/PanelTheme.h"
#include "../UI/Renderer/NativeMenu.h"
#include "../UI/Renderer/NativePrompt.h"
#include "../UI/Renderer/NameDialog.h"
#include "../UI/Renderer/HotkeyEditor.h"
#include "../UI/Renderer/GlobalHotkeyDialog.h"
#include "../UI/Renderer/AcrylicTuningDialog.h"
#include "../UI/Renderer/WindowsOwnerIcon.h"
#include <uxtheme.h>
#pragma comment(lib,"uxtheme.lib")
#include "../UI/Renderer/ReadableHtml.h"
#include "../UI/Renderer/SafeTextRtf.h"
#include "../UI/Renderer/PreviewContent.h"
#include "../Services/AiTextClient.h"
#include "../UI/Renderer/OwnedTextSurface.h"
#include <richedit.h>
#include "PanelHostServices.h"
#ifdef DASTE_NATIVE_BACKEND_ONLY
#include "../Adapters/Win32CardFileDrag.h"
#endif
#include <dwmapi.h>
#pragma comment(lib,"dwmapi.lib")
#include "../UI/Layout/CardLayout.h"
#include "../UI/Layout/PanelGeometry.h"
#include "../UI/Layout/UiConfigWatch.h"
#include "../UI/Layout/UiRemoteUpdate.h"
#include "../UI/Layout/NativeUpdater.h"
#include "../UI/Layout/PanelTransition.h"
#include "../UI/Layout/PageSelection.h"
#include "../UI/Layout/CardDrag.h"
#include "../Services/NativeTrialArchiveContract.h"
#include "../Adapters/WindowsNativeTrialArchiveContract.h"
#include "../UI/Layout/BoardGrid.h"
#include "../UI/Localization.h"
#include "../Core/SyncSetup.h"
#include "../UI/Renderer/WindowsDisplayCapability.h"
#include "../UI/Accessibility/PanelAccessible.h"
#include <windowsx.h>
#include <mmsystem.h>
#pragma comment(lib,"winmm.lib")
#define DASTE_EMBEDDED_SQLITE 1
#include "../Adapters/HistoryReader.h"
#undef DASTE_EMBEDDED_SQLITE
#include "../Storage/HistoryViewRepository.h"
#include "../Adapters/ExistingDittoDb.h"
#include <commdlg.h>
#pragma comment(lib,"Comdlg32.lib")
#include "../Adapters/Win32PasteTarget.h"
#include "../Services/SearchSyntax.h"
#include "../Adapters/Win32TrayCommandPort.h"
// The host supplies the selected backend and native shell capabilities.
#include "../Services/LatestQuery.h"
#include "../Services/FocusPastePolicy.h"
#include "../Services/BackgroundTask.h"
#include "../Services/WindowsSyncSettingsJob.h"
#include "../Services/PeerConnectionContract.h"
#include "../Services/SyncServiceFleet.h"
#include "../Services/StartupSyncConfig.h"
#include "../Services/SyncDeviceConfig.h"
#include "../Services/PairingInvite.h"
#include "../Services/SyncBackupChannel.h"
#include "../Services/AutoCaptureMailbox.h"
#include "../Adapters/DatabaseMergeJob.h"
#include "../Adapters/PreviewOverwriteJob.h"
#include "../Services/ClipMutationRequest.h"
#include "../Services/HistoryCommitted.h"
#include "../Services/DasteHotkeyManager.h"
#include <shellapi.h>
#include <string>
#include <vector>
#include <memory>
#include <stdexcept>
#include <iterator>
#include <ctime>
#include <future>
#include <chrono>
#include <regex>
#include <unordered_map>
#include <commctrl.h>
// The dk_native panel implementation is split by area; keep this order.
#include "EmbeddedPanelApi.h"
#include "EmbeddedHistory/State.h"
#include "EmbeddedHistory/PanelWindow.h"
#include "EmbeddedHistory/Search.h"
#include "EmbeddedHistory/ClipActions.h"
#include "EmbeddedHistory/Preview.h"
#include "EmbeddedHistory/PanelActions.h"
#include "EmbeddedHistory/Settings.h"
#include "EmbeddedHistory/SyncSettings.h"
#include "EmbeddedHistory/McpSettings.h"
#include "EmbeddedHistory/McpSelection.h"
#include "EmbeddedHistory/SettingsDispatch.h"
#include "EmbeddedHistory/Drawing.h"
#include "EmbeddedHistory/BoardsAndCards.h"
#include "EmbeddedHistory/WindowProc.h"
#include "EmbeddedHistory/Lifecycle.h"
