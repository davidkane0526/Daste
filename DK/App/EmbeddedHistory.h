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
// The host supplies the selected backend and optional legacy capabilities.
#include "../Services/LatestQuery.h"
#include "../Services/FocusPastePolicy.h"
#include "../Services/BackgroundTask.h"
#include "../Services/WindowsSyncSettingsJob.h"
#include "../Services/PeerConnectionContract.h"
#include "../Services/SyncServiceFleet.h"
#include "../Services/StartupSyncConfig.h"
#include "../Services/SyncDeviceConfig.h"
#include "../Services/PairingInvite.h"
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
namespace dk_native {
dk::D2DRenderer renderer;
dk::UiStyle uiStyle;
dk::UiConfigWatch uiWatch;
dk::UiRemoteWorker remoteUi;
dk::NativeUpdateSession nativeUpdate;
bool updateView=false;int updateSelection=0;float updateDisplay=0.f;
dk::UiRemoteStatus remoteStatus=dk::UiRemoteStatus::idle;
bool remoteAuto=true,remoteManual=false;int remoteHighwater=0,nativeAvailable=-1;
HWINEVENTHOOK foregroundHook=nullptr;
unsigned modalDepth=0;
unsigned uiRevision=0;std::string uiLastText;
dk::CardLayout layout;
dk::PinnedStack pinStack;
std::int64_t pinnedPressId=0;
dk::ScrollMotion motion;
dk::WheelSteps wheelVertical,wheelHorizontal;
dk::VisualProgress pageReveal,selectionReveal;
std::size_t visualSelection=static_cast<std::size_t>(-1);
dk::PageSelection selection;
dk::CardDrag drag;
dk::CardDrop dropTarget=dk::CardDrop::none;
std::size_t reorderTarget=static_cast<std::size_t>(-1);
bool reorderBefore=true;
struct PendingOrder {std::int64_t id=0,scope=0;double rank=0;bool pinned=false;};
PendingOrder pickedOrder;
std::wstring operationNotice;
constexpr UINT_PTR animationTimer=501,transitionTimer=502,hoverTimer=503,visualTimer=504,uiReloadTimer=505,remoteCheckTimer=506,remoteResultTimer=507,historyRefreshTimer=508,pasteFocusTimer=509,focusDismissTimer=510,nativeUpdateTimer=511,materialRetryTimer=512,navigationTimer=513,protectedImportTimer=514,pinStackTimer=517;
 constexpr UINT_PTR frameRecoveryTimer=519,idleCacheTimer=520;
 constexpr UINT idleCacheDelayMs=10000;
 ULONGLONG idleCacheSince=0;
 void cancelIdleCache(HWND hwnd){KillTimer(hwnd,idleCacheTimer);idleCacheSince=0;}
 void scheduleIdleCache(HWND hwnd){cancelIdleCache(hwnd);idleCacheSince=GetTickCount64();if(!SetTimer(hwnd,idleCacheTimer,idleCacheDelayMs,nullptr))idleCacheSince=0;}
 void trimIdleCache(HWND hwnd){
   KillTimer(hwnd,idleCacheTimer);
   if(IsWindowVisible(hwnd)||!idleCacheSince){idleCacheSince=0;return;}
   const auto elapsed=GetTickCount64()-idleCacheSince;
   if(elapsed<idleCacheDelayMs){if(!SetTimer(hwnd,idleCacheTimer,static_cast<UINT>(idleCacheDelayMs-elapsed),nullptr))idleCacheSince=0;return;}
   idleCacheSince=0;
   // Keep the swap chain, material host, window and page. Only disposable
   // render caches are released after a genuinely hidden interval.
   renderer.clearBitmaps();
   SetPropW(hwnd,L"Daste.HeaderLayoutCount",reinterpret_cast<HANDLE>(UINT_PTR(renderer.headerCacheSize()+1)));
   SetPropW(hwnd,L"Daste.BodyLayoutCount",reinterpret_cast<HANDLE>(UINT_PTR(renderer.bodyCacheSize()+1)));
   SetPropW(hwnd,L"Daste.BitmapCacheBytes",reinterpret_cast<HANDLE>(UINT_PTR(renderer.bitmapCacheBytes()+1)));
   SetPropW(hwnd,L"Daste.BitmapCacheCount",reinterpret_cast<HANDLE>(UINT_PTR(renderer.bitmapCacheCount()+1)));
   auto count=reinterpret_cast<UINT_PTR>(GetPropW(hwnd,L"Daste.IdleCacheTrims"));
   SetPropW(hwnd,L"Daste.IdleCacheTrims",reinterpret_cast<HANDLE>(count+1));
 }
 dk::FrameRecovery frameRecovery;
 void resetFrameRecovery(HWND hwnd){KillTimer(hwnd,frameRecoveryTimer);frameRecovery.reset();}
 void scheduleFrameRecovery(HWND hwnd){
   if(!IsWindowVisible(hwnd)||IsIconic(hwnd))return;
   const auto delay=frameRecovery.failureDelay();
   if(delay&&!SetTimer(hwnd,frameRecoveryTimer,delay,nullptr))frameRecovery.cancel();
   SetPropW(hwnd,L"Daste.FrameRecovery",reinterpret_cast<HANDLE>(UINT_PTR(frameRecovery.attempts()+1)));
 }
 unsigned materialRetryAttempts=0;
 bool materialRetryArmed=false;
 void cancelMaterialRetry(HWND hwnd){KillTimer(hwnd,materialRetryTimer);materialRetryArmed=false;}
 void scheduleMaterialRetry(HWND hwnd){
   if(!materialRetryArmed&&materialRetryAttempts<4&&IsWindowVisible(hwnd)&&renderer.materialRetryPending())
      materialRetryArmed=SetTimer(hwnd,materialRetryTimer,150,nullptr)!=0;
 }
 void refreshVisibleMaterial(HWND hwnd){
   if(!IsWindowVisible(hwnd))return;
   cancelMaterialRetry(hwnd);materialRetryAttempts=0;resetFrameRecovery(hwnd);
   renderer.retryMaterialIfNeeded();renderer.ensure(hwnd);
   InvalidateRect(hwnd,nullptr,FALSE);
   UpdateWindow(hwnd);
   scheduleMaterialRetry(hwnd);
 }
dk::PanelTransition transition;
RECT restingRect{};
bool animationPreference=true,materialPreference=true,settingsOpen=false;
constexpr int defaultMaterial=3; // Windows Desktop Acrylic.
int materialMode=defaultMaterial;
long backgroundColor=-1; // RGB, or -1 to follow the current theme.
enum SettingsPage { appearancePage, layoutPage, historyPage, systemPage, capturePage, pastePage, shortcutsPage, statsPage, enginePage, filtersPage, toolsPage, hotkeyDetailsPage, behaviorPage, syncPage, syncDevicesPage, syncDetailsPage, displayPage };
const wchar_t* const settingsTabs[]={L"Appearance",L"Layout",L"History",L"System",L"Capture",L"Paste",L"Shortcuts",L"Statistics",L"Advanced",L"Filters",L"Tools",L"Shortcut behavior",L"Panel behavior",L"Secure sync",L"Pairing preparation",L"Sync details",L"Display and HDR"};
dk::core::SyncSetup syncSetup;
std::wstring syncLocalName;
int settingsSelection=0,settingsPage=appearancePage;
dk::display::Snapshot displayInfo;
void refreshDisplayInfo(HWND hwnd,bool force){
 if(!settingsOpen||settingsPage!=displayPage)return;
 auto monitor=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
 if(!force&&monitor==displayInfo.monitor)return;
 displayInfo=dk::display::query(monitor);
 SetPropW(hwnd,L"Daste.DisplayProbe",reinterpret_cast<HANDLE>(INT_PTR(1)));
 InvalidateRect(hwnd,nullptr,FALSE);
}
bool settingsIndexOpen=false;int settingsIndexSelection=0;
dk::VisualProgress settingsReveal;
int language=0,panelWidthPercent=100,panelHeightDip=0,cardWidthDip=220,cacheMiB=4,uiScalePercent=100;
bool resizingHeight=false;POINT resizeStart{};RECT resizeRect{};
bool highContrast=false,darkAppearance=false,historyReady=false;
int toolbarHover=-1,settingHover=-1,settingTabHover=-1,acrylicTint=12;
 int systemAcrylicTint=12,systemAcrylicLuminosity=65;
std::uint64_t hoverStarted=0;
float hoverStrength=1.f;
const wchar_t* tr(const wchar_t* s){return dk::translate(s,language==1);}
bool boardsOpen=false;
std::size_t boardSelection=0;
struct ViewRow { std::int64_t id; std::wstring summary; int kind; std::wstring time; dk::Thumbnail preview; bool favorite=false; std::wstring ownerExe; std::shared_ptr<const dk::Thumbnail> appIcon; double sortOrder=0,stickyOrder=-2147483647.; std::int64_t bytes=0; int summaryChars=0; std::int64_t crc=0; bool partial=false; std::wstring savedFormats; };
struct ViewPage { std::vector<ViewRow> rows; std::size_t pinned=0;bool pinsMore=false; bool more=false; std::vector<dk::Board> boards; dk::ClipDetail detail; std::uint64_t queryUs=0,thumbnailHits=0,thumbnailMisses=0;std::size_t thumbnailCacheBytes=0; };
struct Request { std::string query; std::int64_t before=0; int kind=0; std::int64_t board=0,detailId=0; bool favorites=false; };
using Worker=dk::LatestQuery<Request,ViewPage>;
std::unique_ptr<Worker> worker;
bool archivePreview=false;
std::shared_ptr<dk::app::INativeTrialSession> nativeTrial;
dk::app::NativeTrialController nativeTrialController;
bool nativeScope(){return nativeTrial||dk::panel::nativeProfile();}
 bool persistSyncProfile(){return !nativeScope()||(!nativeTrial&&dk::panel::services().allowsPersistentNativeSync());}
bool nativeCaptureActive(){return nativeTrial?nativeTrialController.active():dk::panel::backend().captureControl().connected();}
constexpr UINT_PTR nativeCaptureMonitor=527;
void stopLiveSync();
void restoreSyncService(HWND owner);
void chooseDeviceTransfer(HWND hwnd);
bool syncInput(HWND hwnd,const wchar_t* title,const wchar_t* hint,const std::wstring& initial,std::wstring& out,int maxLength);
void requestPreview(HWND hwnd);
ViewPage page;
std::string query;
std::vector<std::int64_t> cursors{0},previousPageCursors;
bool loading=false;
int filter=0;
std::int64_t board=0;
bool favorites=false;
int themeMode=0,accentIndex=0;
constexpr UINT32 accentColors[]={0xff9f0a,0xffb020,0x3b82f6,0x14b8a6,0xa78bfa,0xef5da8};
constexpr const wchar_t* accentNames[]={L"Orange",L"Amber",L"Blue",L"Teal",L"Violet",L"Pink"};
int settingCount(){return settingsPage==layoutPage?6:8;}
bool syncReadOnly(int i);
bool nativeSettingSupported(int){return true;}
bool nativeSettingReadOnly(int i){
 if(syncReadOnly(i))return true;
 if(!dk::panel::nativeProfile())return false;
 return (settingsPage==enginePage&&(i==1||i==2))||
        (settingsPage==historyPage&&i==4)||
        (settingsPage==layoutPage&&i==4)||
        (settingsPage==statsPage&&i<5)||
        (settingsPage==systemPage&&i==6&&!dk::panel::services().allowsPersistentNativeSync());
}
int settingBank(){return (settingsPage/4)*4;}
int settingTabCount(){return (std::min)(4,static_cast<int>(std::size(settingsTabs))-settingBank());}
dk::PanelTheme palette=dk::darkPanel;
HWND host=nullptr;
std::size_t hovered=static_cast<std::size_t>(-1);
dk::VisualProgress actionPulse;
int lastQuickButton=0;
int cardActionHover=0;std::int64_t lastQuickId=0;ULONGLONG lastQuickTick=0;
bool previewing=false,detailLoading=false;
dk::ClipDetail detail;
dk::OwnedTextSurface previewSurface;
HWND previewEdit=nullptr;HWND& previewHost=previewSurface.hwnd;
COLORREF& previewKey=previewSurface.key;bool& previewKeyed=previewSurface.keyed;
bool previewRich=false,previewEditing=false,previewCanOverwrite=false;
int readingMode=0; // 0 original, 11 Markdown, 12 code
dk::AiConfig aiConfig;
std::shared_ptr<dk::AiJob> aiJob;
std::int64_t aiSource=0;
constexpr UINT_PTR aiResultTimer=518,previewSaveTimer=521,clipMutationTimer=522,syncSettingsTimer=524,peerConnectionTimer=525;
dk::BackgroundTaskGate databaseTaskGate;
#ifdef DASTE_NATIVE_BACKEND_ONLY
constexpr UINT_PTR toolTimer=529,dragFileTimer=530;
dk::BackgroundTaskSlot<std::filesystem::path> dragFileJob{databaseTaskGate};
dk::BackgroundTaskSlot<bool> toolJob{databaseTaskGate};
#endif
dk::BackgroundTaskSlot<dk::ClipMutationResult> clipMutation{databaseTaskGate};
constexpr UINT_PTR nativeTrialTimer=526;
dk::BackgroundTaskSlot<dk::app::NativeArchiveResult> nativeTrialTask{databaseTaskGate};
dk::ClipMutationRequest pendingMutation;
bool mutationQuick=false;
dk::BackgroundTaskSlot<dk::PreviewOverwriteResult> previewSave{databaseTaskGate};
dk::BackgroundTaskGate syncSettingsGate;
dk::BackgroundTaskSlot<dk::sync::win::WindowsSyncSettingsResult> syncSettingsTask{syncSettingsGate};
bool syncSettingsLoading=false,syncSettingsReady=false,syncEnabled=false,syncReceiveToClipboard=false;
std::string syncDeviceId,syncCertificatePin;
std::vector<dk::core::PairCandidate> syncTrustedPeers;
dk::BackgroundTaskGate peerConnectionGate;
dk::BackgroundTaskSlot<dk::sync::PeerConnectionResult> peerConnectionTask{peerConnectionGate};
std::shared_ptr<dk::sync::PeerConnectionControl> peerConnectionControl;
dk::sync::PeerConnectionPhase peerConnectionLast=dk::sync::PeerConnectionPhase::idle;
std::wstring peerConnectionHistoryPath;
dk::core::DeviceIdentity peerConnectionPeer;
std::uint16_t peerConnectionPort=0;
std::wstring peerConnectionAddress;
dk::sync::PeerConnectionMode peerConnectionMode=dk::sync::PeerConnectionMode::probe;
// Application lifetime owner. Panel WM_DESTROY must not drain this service.
dk::sync::SyncServiceFleet liveSync;
HWND liveSyncHost=nullptr;
UINT_PTR liveSyncTimer=0;
// Separate host-owned invitation task: survives closing the clipboard panel.
dk::BackgroundTaskGate inviteGate;
dk::BackgroundTaskSlot<dk::sync::InviteResult> inviteTask{inviteGate};
std::shared_ptr<dk::sync::InviteControl> inviteControl;
HWND inviteHost=nullptr;constexpr UINT_PTR inviteTimer=0xDA58;
dk::sync::InviteRequest pendingInvite;
dk::sync::AutoCapturePolicy invitePolicy;
bool inviteResume=false,inviteDisplayPending=false;
std::wstring inviteStatus;

std::string previewSavePath;
std::int64_t previewSaveSource=0;
bool previewSaveCloseOnSuccess=true,previewSaveAiResult=false,previewSaveWasEditing=true,previewSaveIsNew=false;
HBRUSH previewBrush=nullptr;COLORREF previewBrushColor=CLR_INVALID;
constexpr UINT previewCommand=WM_APP+173,visualSearchCommand=WM_APP+174;
constexpr int previewEditId=101;
// Toolbar and card hit regions are derived from PanelGeometry.
HFONT searchFont=nullptr,previewFont=nullptr;
int previewKind=1;
float previewScroll=0.f;
int previewHover=-1;
dk::WheelSteps previewWheel;
dk::Thumbnail brandIcon;
float searchOffset=0.f;DWORD searchAnchor=0;bool searchDragging=false;
dk::VisualProgress searchReveal;bool searchExpanded=false;float searchFrom=0.f,searchFraction=0.f;

const wchar_t* const kinds[]={L"All",L"Text",L"Image",L"Link",L"File",L"Rich text",L"Code"};
constexpr UINT32 accents[]={0x64748b,0x3867c8,0x9059c4,0x158d85,0xb97633,0x536d9e,0x526978};
constexpr int tabWidth=83;
std::wstring timeLabel(std::int64_t seconds){
 if(seconds<=0)return L"Unknown time";
 __time64_t value=seconds;tm t{};wchar_t buf[48]{};
 if(_localtime64_s(&t,&value)!=0||!wcsftime(buf,std::size(buf),L"%m/%d %H:%M",&t))return L"Unknown time";
 return buf;
}
std::uint64_t activeGeneration=0;
std::string path;
std::wstring status=L"Loading...";
dk::OwnedTextSurface searchSurface;
HWND searchBox=nullptr;HWND& searchHost=searchSurface.hwnd;
HBRUSH searchBrush=nullptr;COLORREF searchBrushColor=CLR_INVALID;
bool searchRich=false,searchImeActive=false,searchImeUpdating=false;
bool& searchColorKey=searchSurface.keyed;COLORREF& searchKeyColor=searchSurface.key;
HWND searchOwner(){return searchHost?GetWindow(searchHost,GW_OWNER):nullptr;}
constexpr UINT_PTR searchCommitTimer=515,searchWatchTimer=516;
constexpr DWORD searchImeEventMask=0x10000000u|0x20000000u; // ENM_STARTCOMPOSITION | ENM_ENDCOMPOSITION
constexpr UINT searchImeStart=0x0713,searchImeEnd=0x0714;
HWND panel=nullptr;
dk::win32::PasteTarget pasteTarget;
dk::IPasteTargetPort& pasteTargetPort=pasteTarget;
bool historyDirty=false,liveRefresh=false,pastePending=false;
dk::FocusPastePolicy focusPastePolicy;
std::int64_t refreshSelection=0;unsigned commitEvents=0;DWORD pasteSequence=0;std::vector<std::int64_t> nativePasteIds;
bool busy=false, legacy=false;
UINT uiDpi(HWND hwnd){auto dpi=GetDpiForWindow(hwnd);return static_cast<UINT>((std::max)(1,MulDiv(dpi?dpi:96,uiScalePercent,100)));}
int panelPixels(RECT work,RECT monitor,UINT dpi){return dk::panelHeightPixels(static_cast<int>(work.bottom-work.top),static_cast<int>(monitor.bottom-monitor.top),dpi,panelHeightDip);}
constexpr UINT queryDone=WM_APP+1,accessibleAction=WM_APP+42,uiReload=WM_APP+43;
ULONG_PTR accessSerial=0;
constexpr int searchId=100;
dk::NativeMenu* activeMenu=nullptr;
UINT styledMenu(HWND hwnd,HMENU menu,UINT flags,int x,int y,int,HWND,void*){
 if(activeMenu||highContrast)return TrackPopupMenu(menu,flags,x,y,0,hwnd,nullptr);
 RemovePropW(hwnd,L"Daste.MenuPainted");
 try{dk::NativeMenu style;if(style.prepare(hwnd,menu,palette,language==1,uiStyle.menuFont,uiStyle.menuRow,uiStyle.menuRadius,uiStyle.menuHighlightRadius,materialPreference,darkAppearance,materialMode,acrylicTint)){activeMenu=&style;auto result=style.track(hwnd,flags,x,y);activeMenu=nullptr;return result;}}catch(...){activeMenu=nullptr;}
 return TrackPopupMenu(menu,flags,x,y,0,hwnd,nullptr);
}
int prompt(HWND hwnd,const wchar_t* message,const wchar_t* title,UINT flags){
 struct ModalGuard{ModalGuard(){++modalDepth;}~ModalGuard(){--modalDepth;}} guard;
 return dk::nativePrompt(hwnd,message,title,flags,tr(L"Yes"),tr(L"No"),tr(L"OK"),tr(L"Cancel"),palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode));
}
std::string utf8(std::wstring_view s) {
 if(s.empty()) return {};
 int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0,nullptr,nullptr);
 if(n<=0) throw std::runtime_error("Invalid UTF-16");
 std::string out(n,'\0');
 if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n,nullptr,nullptr)) throw std::runtime_error("Conversion failed");
 return out;
}
std::wstring wide(std::string_view s) {
 if(s.empty()) return {};
 int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
 if(n<=0) return L"[Invalid UTF-8 summary]";
 std::wstring out(n,L'\0');
 if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n)) return L"[Invalid UTF-8 summary]";
 return out;
}
bool animationsAllowed(){return animationPreference;}
float glassLightX=.45f;
dk::VisualProgress navigationTravel;
int navigationTarget=-1;
float navigationStart=0.f;
void resetNavigation(HWND hwnd){
 KillTimer(hwnd,navigationTimer);
 navigationTravel.reset();
 navigationTarget=-1;
}
float navigationPosition(HWND hwnd,int target){
 const auto now=GetTickCount64();
 float position=navigationStart+(navigationTarget-navigationStart)*navigationTravel.value(now);
 if(navigationTarget!=target){
   navigationStart=navigationTarget<0?static_cast<float>(target):position;
   navigationTarget=target;
   navigationTravel.begin(now,animationsAllowed()&&!highContrast&&navigationStart!=target,180);
   if(navigationTravel.active()&&!SetTimer(hwnd,navigationTimer,16,nullptr))navigationTravel.reset();
   position=navigationStart+(target-navigationStart)*navigationTravel.value(now);
 }
 return position;
}

float clientWidth(HWND hwnd);
bool pinMotionAllowed(){
 BOOL enabled=TRUE;
 return animationsAllowed()&&!highContrast&&(!SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0)||enabled);
}
void resetPinStack(HWND hwnd){KillTimer(hwnd,pinStackTimer);pinStack.reset();pinnedPressId=0;}
void syncPinStack(HWND hwnd){pinStack.sync(layout.fixedVisible(clientWidth(hwnd)),layout.stackPins,layout.cardGap);}
void updatePinFront(HWND hwnd){
 syncPinStack(hwnd);
 const auto fixed=layout.fixedVisible(clientWidth(hwnd));
 const auto target=hovered<fixed?hovered:layout.selected<fixed?layout.selected:0;
 pinStack.retarget(target,GetTickCount64(),pinMotionAllowed());
 if(pinStack.active()&&!SetTimer(hwnd,pinStackTimer,16,nullptr))pinStack.advance(GetTickCount64(),false);
 if(!pinStack.active())KillTimer(hwnd,pinStackTimer);
 InvalidateRect(hwnd,nullptr,FALSE);
}
void resetHover(HWND hwnd){KillTimer(hwnd,hoverTimer);hoverStrength=1.f;settingHover=settingTabHover=-1;}
void beginHover(HWND hwnd){KillTimer(hwnd,hoverTimer);hoverStarted=GetTickCount64();hoverStrength=animationsAllowed()?0.f:1.f;if(hoverStrength==0&&!SetTimer(hwnd,hoverTimer,16,nullptr))hoverStrength=1.f;InvalidateRect(hwnd,nullptr,FALSE);}
void resetMotion(HWND hwnd){KillTimer(hwnd,animationTimer);motion.reset(layout.first);}
void resetVisual(HWND hwnd){resetPinStack(hwnd);KillTimer(hwnd,visualTimer);pageReveal.reset();selectionReveal.reset();actionPulse.reset();settingsReveal.reset();searchReveal.reset();searchFraction=searchExpanded?1.f:0.f;visualSelection=static_cast<std::size_t>(-1);}
void startVisualTimer(HWND hwnd){if(!IsWindowVisible(hwnd)||IsIconic(hwnd)||transition.closing()){resetVisual(hwnd);return;}if(!SetTimer(hwnd,visualTimer,16,nullptr))resetVisual(hwnd);}
void animateMotion(HWND hwnd){
 updatePinFront(hwnd);
 if(layout.selected!=visualSelection){
   visualSelection=layout.selected;selectionReveal.begin(GetTickCount64(),animationsAllowed(),uiStyle.revealMs);
   if(selectionReveal.active())startVisualTimer(hwnd);
 }
 motion.retarget(layout.first,GetTickCount64(),animationsAllowed(),uiStyle.scrollMs);
 if(motion.active()){if(!SetTimer(hwnd,animationTimer,16,nullptr))resetMotion(hwnd);}
 else KillTimer(hwnd,animationTimer);
 InvalidateRect(hwnd,nullptr,FALSE);
}
void stopTransition(HWND hwnd){KillTimer(hwnd,transitionTimer);transition.cancel();}
void settleTransition(HWND hwnd){stopTransition(hwnd);SetWindowPos(hwnd,nullptr,restingRect.left,restingRect.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);}
void parkPanel(HWND hwnd){
 resetNavigation(hwnd);
  cancelMaterialRetry(hwnd);
 searchDragging=false;if(GetCapture()==hwnd)ReleaseCapture();KillTimer(hwnd,focusDismissTimer);stopTransition(hwnd);resetMotion(hwnd);resetVisual(hwnd);resetHover(hwnd);renderer.visible(false);if(previewHost)ShowWindow(previewHost,SW_HIDE);ShowWindow(hwnd,SW_HIDE);
}
void requestClose(HWND hwnd){
 if(busy||databaseTaskGate.occupied()||transition.closing())return;
 if(previewEditing)return; // Preserve the draft during external focus changes.
 if(previewHost)ShowWindow(previewHost,SW_HIDE);
 if(searchHost&&IsWindowVisible(searchHost)){if(GetFocus()==searchBox)SetFocus(hwnd);ShowWindow(searchHost,SW_HIDE);}
 drag.cancel();dropTarget=dk::CardDrop::none;if(GetCapture()==hwnd)ReleaseCapture();
 if(!animationsAllowed()){parkPanel(hwnd);return;}
 if(transition.active())settleTransition(hwnd);
 resetMotion(hwnd);resetVisual(hwnd);resetHover(hwnd);GetWindowRect(hwnd,&restingRect);
 transition.begin(MulDiv((std::min)(uiStyle.travel,22),GetDpiForWindow(hwnd),96),GetTickCount64(),true,true,uiStyle.openMs,(std::min)(uiStyle.closeMs,90));
 if(!transition.active()){parkPanel(hwnd);return;}
 if(!SetTimer(hwnd,transitionTimer,16,nullptr))parkPanel(hwnd);
}
// Only top-level activation matters. Child focus, owned menus/dialogs and
// an in-flight paste must never be mistaken for leaving Daste.
bool foregroundBelongsToPanel(HWND hwnd){
 HWND fg=GetForegroundWindow();if(!fg)return false;
 if(fg==hwnd||IsChild(hwnd,fg))return true;
 for(unsigned i=0;fg&&i<32;++i){fg=GetWindow(fg,GW_OWNER);if(fg==hwnd)return true;}
 return false;
}
bool activatePanelWindow(HWND hwnd){
  if(!IsWindow(hwnd))return false;
  const DWORD own=GetCurrentThreadId();HWND foreground=GetForegroundWindow();
  const DWORD other=foreground?GetWindowThreadProcessId(foreground,nullptr):0;
  const bool attached=other&&other!=own&&AttachThreadInput(own,other,TRUE)!=FALSE;
  ShowWindow(hwnd,SW_SHOW);
  SetWindowPos(hwnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW|SWP_NOACTIVATE);
  renderer.visible(true);
  BringWindowToTop(hwnd);AllowSetForegroundWindow(GetCurrentProcessId());
  SetForegroundWindow(hwnd);SetActiveWindow(hwnd);SetFocus(hwnd);
  if(attached)AttachThreadInput(own,other,FALSE);
  return GetForegroundWindow()==hwnd;
}
void focusSearchInput(HWND hwnd){
  if(!IsWindowVisible(hwnd)||settingsOpen||boardsOpen||previewing)return;
  // Keep keyboard navigation on the panel; search expands only after an explicit click.
  SetFocus(hwnd);
  SetPropW(hwnd,L"Daste.ActivationForeground",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(GetForegroundWindow()==hwnd?1:0)));
  SetPropW(hwnd,L"Daste.ActivationSearchFocus",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(searchBox&&GetFocus()==searchBox?1:0)));
  SetPropW(hwnd,L"Daste.HotkeyBound",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(dk::panel::services().hotkeyBound()?1:0)));
  SetPropW(hwnd,L"Daste.HotkeyRegistered",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(dk::panel::services().hotkeyRegistered()?1:0)));
  SetPropW(hwnd,L"Daste.HotkeyError",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(dk::panel::services().hotkeyError())));
  InvalidateRect(hwnd,nullptr,FALSE);
}
void stopForegroundWatch(HWND hwnd){
 if(foregroundHook){UnhookWinEvent(foregroundHook);foregroundHook=nullptr;}
 KillTimer(hwnd,focusDismissTimer);
}
void CALLBACK foregroundChanged(HWINEVENTHOOK hook,DWORD,HWND,LONG,LONG,DWORD,DWORD){
 if(hook==foregroundHook&&panel&&IsWindowVisible(panel))SetTimer(panel,focusDismissTimer,80,nullptr);
}
void watchVisiblePanel(){
 if(!foregroundHook)
   foregroundHook=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,foregroundChanged,0,0,WINEVENT_OUTOFCONTEXT);
}
void checkFocusDismiss(HWND hwnd){
 KillTimer(hwnd,focusDismissTimer);
 if(!IsWindowVisible(hwnd)||pastePending||transition.closing())return;
 if(foregroundBelongsToPanel(hwnd))return;
 if(busy||activeMenu||modalDepth||!IsWindowEnabled(hwnd)||GetCapture()==hwnd){
   SetTimer(hwnd,focusDismissTimer,100,nullptr);return;
 }
 // Do not fight another application's activation or send a paste.
 requestClose(hwnd);
}
void refreshAccess(HWND hwnd);
void setSearchVisible(HWND hwnd,bool visible);
void destroyPreviewSurface(HWND hwnd){
 if(previewHost)previewSurface.destroy();
 else if(previewEdit&&IsWindow(previewEdit))DestroyWindow(previewEdit);
 previewEdit=nullptr;previewKeyed=false;previewKey=CLR_INVALID;
 RemovePropW(hwnd,L"Daste.ReadingMode");RemovePropW(hwnd,L"Daste.PreviewKey");RemovePropW(hwnd,L"Daste.PreviewEdit");RemovePropW(hwnd,L"Daste.PreviewHost");RemovePropW(hwnd,L"Daste.PreviewTransparency");
}
void closePreview(HWND hwnd){
 if(!previewing)return;
 aiSource=0; // Never deliver an earlier preview's AI result to another clip.
 previewing=detailLoading=false;readingMode=0;previewRich=previewEditing=previewCanOverwrite=false;previewScroll=0.f;previewHover=-1;previewWheel.reset();RemovePropW(hwnd,L"Daste.PreviewSaveFailed");RemovePropW(hwnd,L"Daste.PreviewEditing");RemovePropW(hwnd,L"Daste.PreviewCanOverwrite");detail={};activeGeneration=0;refreshAccess(hwnd);renderer.clearBitmaps();resetMotion(hwnd);
 destroyPreviewSurface(hwnd);if(previewFont){DeleteObject(previewFont);previewFont=nullptr;}if(previewBrush){DeleteObject(previewBrush);previewBrush=nullptr;previewBrushColor=CLR_INVALID;}
 setSearchVisible(hwnd,true);
 SetFocus(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
}
void cancelDrag(HWND hwnd){drag.cancel();dropTarget=dk::CardDrop::none;reorderTarget=static_cast<std::size_t>(-1);if(GetCapture()==hwnd)ReleaseCapture();}
void refreshAccess(HWND hwnd){if(++accessSerial==0)++accessSerial;SetPropW(hwnd,L"Daste.AccessToken",reinterpret_cast<HANDLE>(accessSerial));NotifyWinEvent(EVENT_OBJECT_REORDER,hwnd,OBJID_CLIENT,CHILDID_SELF);}
void closeBoards(HWND hwnd){if(!boardsOpen)return;boardsOpen=false;refreshAccess(hwnd);setSearchVisible(hwnd,true);SetFocus(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
std::unique_ptr<Worker> makePanelWorker(HWND hwnd,std::shared_ptr<dk::IHistoryReadSession> repository){
 if(!repository)throw std::invalid_argument("history reader");
 return std::make_unique<Worker>([repository=std::move(repository)](const Request& q,const std::atomic<bool>& cancelled) {
       const auto started=std::chrono::steady_clock::now();
       ViewPage out;auto finish=[&]{const auto stats=repository->stats();out.thumbnailHits=stats.thumbnailHits;out.thumbnailMisses=stats.thumbnailMisses;out.thumbnailCacheBytes=stats.thumbnailBytes;out.queryUs=static_cast<std::uint64_t>((std::max)(std::int64_t(1),std::int64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-started).count())));};
       if(q.detailId){out.detail=repository->detail(q.detailId,cancelled);finish();return out;}
       auto layers=repository->queryLayers(q.query,q.before,48,q.kind,q.board,q.favorites,cancelled);auto& pins=layers.first;auto& result=layers.second;
       out.pinned=pins.rows.size();out.pinsMore=pins.more;out.more=result.more;out.boards=std::move(result.boards);
       auto append=[&](auto& rows){for(auto& row:rows)out.rows.push_back({row.id,wide(row.summary),row.kind,timeLabel(row.date),std::move(row.preview),row.favorite,wide(row.ownerExe),std::move(row.appIcon),row.sortOrder,row.stickyOrder,row.bytes,row.summaryChars,row.crc,row.partial,wide(row.savedFormats)});};out.rows.reserve(pins.rows.size()+result.rows.size());append(pins.rows);append(result.rows);
       finish();return out;
     },[hwnd]() noexcept { PostMessageW(hwnd,queryDone,0,0); });
}
void requestPage(HWND hwnd) {
 if(previewEditing){historyDirty=true;return;} // Never discard a draft during a background refresh.
 previousPageCursors.clear();
 liveRefresh=false;refreshSelection=0;historyDirty=false;KillTimer(hwnd,historyRefreshTimer);
 closeBoards(hwnd);
 if(pickedOrder.id&&(pickedOrder.scope!=board||favorites||filter||!query.empty()))pickedOrder={};
 cancelDrag(hwnd);
 closePreview(hwnd);
 if(!worker) return;
 loading=true;historyReady=false;refreshAccess(hwnd);RemovePropW(hwnd,L"Daste.RenderRows");
 page={};layout.count=0;
 layout.pinned=page.pinned;layout.first=layout.pinned;layout.selected=0;selection.reset(page.rows.size());resetMotion(hwnd);resetVisual(hwnd);wheelVertical.reset();wheelHorizontal.reset();renderer.clearBitmaps();hovered=static_cast<std::size_t>(-1);status=tr(L"Searching...");
 try { activeGeneration=worker->submit(Request{query,cursors.back(),filter,board,0,favorites}); }
 catch(...) { activeGeneration=0; loading=false; status=tr(L"Cannot submit query"); }
 InvalidateRect(hwnd,nullptr,FALSE);
}
bool composing(HWND hwnd);
// Clipboard commits remain durable in the core even while the panel is parked.
void scheduleHistoryRefresh(HWND hwnd,UINT delay){
 if(!IsWindowVisible(hwnd)||IsIconic(hwnd)||transition.closing())return;
 if(SetTimer(hwnd,historyRefreshTimer,delay,nullptr)){
   const auto count=reinterpret_cast<UINT_PTR>(GetPropW(hwnd,L"Daste.HistoryRefreshArms"));
   SetPropW(hwnd,L"Daste.HistoryRefreshArms",reinterpret_cast<HANDLE>(count+1));
 }
}
void refreshCommittedHistory(HWND hwnd){
 if(archivePreview)return;
 if(!historyDirty||!IsWindowVisible(hwnd))return;
 if(boardsOpen||previewing||settingsOpen||transition.closing())return;
 if(busy||loading||drag.armed()||resizingHeight||transition.active()||(searchBox&&GetFocus()==searchBox&&(searchImeActive||composing(searchBox)))){scheduleHistoryRefresh(hwnd,180);return;}
 if(cursors.size()!=1){historyDirty=false;status=tr(L"New clips saved; return to first page");InvalidateRect(hwnd,nullptr,FALSE);return;}
 if(!worker)return;
 // Keep the existing page visible until its replacement is available.
 // A user browsing away from the first card keeps the selected record by ID.
 refreshSelection=layout.selected!=layout.newest()&&layout.selected<page.rows.size()&&selection.size()==1?page.rows[layout.selected].id:0;
 historyDirty=false;liveRefresh=true;loading=true;
 try{activeGeneration=worker->submit(Request{query,0,filter,board,0,favorites});}
 catch(...){liveRefresh=false;loading=false;historyDirty=true;scheduleHistoryRefresh(hwnd,300);}
}
void submit(HWND hwnd) {
 if(!worker || !searchBox) return;
 try {
   wchar_t buffer[1025]{};
   GetWindowTextW(searchBox,buffer,static_cast<int>(std::size(buffer)));
   query=utf8(buffer); cursors.assign(1,0);
   auto count=reinterpret_cast<UINT_PTR>(GetPropW(hwnd,L"Daste.SearchSubmissions"));
   SetPropW(hwnd,L"Daste.SearchSubmissions",reinterpret_cast<HANDLE>(count+1));
   requestPage(hwnd);
 } catch(...) {
   activeGeneration=0; loading=false;historyReady=false; page={};selection.reset(0); layout.count=layout.pinned=0; status=tr(L"Invalid search");
   InvalidateRect(hwnd,nullptr,FALSE);
 }
}
void navigatePage(HWND hwnd,bool next) {
 if(previewing||settingsOpen||transition.closing()||loading) return;
 if(next) {
   if(!page.more || page.rows.size()<=page.pinned || cursors.size()>=10000) return;
   previousPageCursors=cursors;
   cursors.push_back(page.rows.back().id);
 } else {
   if(cursors.size()<=1) return;
   previousPageCursors=cursors;
   cursors.pop_back();
 }
 if(!worker){cursors.swap(previousPageCursors);previousPageCursors.clear();return;}
 // Keep drawing the previous page until the next complete result is ready.
 try{
   activeGeneration=worker->submit(Request{query,cursors.back(),filter,board,0,favorites});
   refreshSelection=layout.selected<page.pinned?page.rows[layout.selected].id:0;
   loading=true;
 }catch(...){cursors.swap(previousPageCursors);previousPageCursors.clear();}

}
float clientWidth(HWND hwnd) {
 RECT r{}; GetClientRect(hwnd,&r);
 auto dpi=uiDpi(hwnd);return (r.right-r.left)*96.f/(dpi?dpi:96);
}
float clientHeight(HWND hwnd){RECT r{};GetClientRect(hwnd,&r);auto dpi=uiDpi(hwnd);return (r.bottom-r.top)*96.f/(dpi?dpi:96);}
dk::PanelGeometry geometry(HWND hwnd){return dk::PanelGeometry(clientWidth(hwnd),clientHeight(hwnd));}
POINT menuPoint(HWND hwnd,std::size_t tab){
 auto r=geometry(hwnd).tabs[tab];auto dpi=uiDpi(hwnd);if(!dpi)dpi=96;
 POINT pt{MulDiv(static_cast<int>(r.left),dpi,96),MulDiv(static_cast<int>(r.bottom+4),dpi,96)};ClientToScreen(hwnd,&pt);return pt;
}
void rebuildPreviewFont(UINT dpi){
 if(!previewEdit||previewRich)return;
 auto font=CreateFontW(-MulDiv(uiStyle.editFont,MulDiv(dpi?dpi:96,uiScalePercent,100),96),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei");
 if(font){SendMessageW(previewEdit,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);if(previewFont)DeleteObject(previewFont);previewFont=font;}
}
void rebuildEditFont(HWND hwnd,UINT dpi){
 // Search follows the same font role as the toolbar, including DPI and UI scale.
 auto font=CreateFontW(-MulDiv(uiStyle.mediumFont,MulDiv(dpi?dpi:96,uiScalePercent,100),96),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei");
 if(!font)return;
 if(searchBox){
   SendMessageW(searchBox,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
   LOGFONTW actual{};if(GetObjectW(font,sizeof(actual),&actual)==sizeof(actual)){
     SetPropW(hwnd,L"Daste.SearchFontPx",reinterpret_cast<HANDLE>(INT_PTR(-actual.lfHeight)));
     SetPropW(hwnd,L"Daste.SearchFontWeight",reinterpret_cast<HANDLE>(INT_PTR(actual.lfWeight)));
   }
 }
 rebuildPreviewFont(dpi);
 if(searchFont)DeleteObject(searchFont);searchFont=font;
}
COLORREF winColor(std::uint32_t c);
std::uint32_t searchSurfaceColor(){return highContrast||backgroundColor<0?palette.bg:static_cast<std::uint32_t>(backgroundColor);}
// Search and preview share the same foreground-only native surface.
bool createSearchHost(HWND owner){
 if(!searchSurface.create(owner,L"DasteSearchSurface"))return false;
 SetPropW(owner,L"Daste.SearchHost",searchHost);return true;
}
// Keep the text host at its final screen coordinates even while collapsed.
bool suppressSearchSurface(HWND edit){auto region=CreateRectRgn(0,0,0,0);if(!region)return false;if(!SetWindowRgn(edit,region,FALSE)){DeleteObject(region);return false;}return true;}
void positionSearchIme(HWND edit){
 if(!edit||GetFocus()!=edit||searchImeUpdating)return;
 RECT bounds{};if(!GetClientRect(edit,&bounds)||bounds.right<=0||bounds.bottom<=0)return;
 HIMC imc=ImmGetContext(edit);if(!imc)return;
 searchImeUpdating=true;
 POINT caret{};GUITHREADINFO gui{sizeof(gui)};
 if(GetGUIThreadInfo(GetCurrentThreadId(),&gui)&&gui.hwndCaret){
   caret={gui.rcCaret.left,gui.rcCaret.top};MapWindowPoints(gui.hwndCaret,edit,&caret,1);
 }else{
   DWORD first=0,last=0;SendMessageW(edit,EM_GETSEL,reinterpret_cast<WPARAM>(&first),reinterpret_cast<LPARAM>(&last));
   if(edit==previewEdit?previewRich:searchRich){POINTL pos{};SendMessageW(edit,EM_POSFROMCHAR,reinterpret_cast<WPARAM>(&pos),last);caret={pos.x,pos.y};}
   else{auto pos=SendMessageW(edit,EM_POSFROMCHAR,last,0);if(pos!=-1)caret={GET_X_LPARAM(pos),GET_Y_LPARAM(pos)};}
 }
 caret.x=(std::max)(0L,(std::min)(bounds.right-1,caret.x));caret.y=(std::max)(0L,(std::min)(bounds.bottom-1,caret.y));
 COMPOSITIONFORM comp{};comp.dwStyle=CFS_POINT;comp.ptCurrentPos=caret;
 ImmSetCompositionWindow(imc,&comp);
 CANDIDATEFORM cand{};cand.dwIndex=0;cand.dwStyle=CFS_EXCLUDE;
 cand.ptCurrentPos={caret.x,bounds.bottom};cand.rcArea=bounds;
 ImmSetCandidateWindow(imc,&cand);
 ImmReleaseContext(edit,imc);searchImeUpdating=false;
}
void placeSearch(HWND hwnd,bool expanding=false) {
 if(!searchBox||!searchHost||settingsOpen||boardsOpen||previewing)return;
 auto r=geometry(hwnd).search;auto dpi=uiDpi(hwnd);if(!dpi)dpi=96;
 const bool expanded=expanding||GetFocus()==searchBox;
 const int l=static_cast<int>(r.left+29),rr=static_cast<int>(r.right-28);
 HDC dc=GetDC(searchBox);TEXTMETRICW tm{};
 if(dc){auto old=searchFont?SelectObject(dc,searchFont):nullptr;GetTextMetricsW(dc,&tm);if(old)SelectObject(dc,old);ReleaseDC(searchBox,dc);}
 const int height=(std::max)(MulDiv(22,dpi,96),static_cast<int>(tm.tmHeight)+6);
 const int y=MulDiv(static_cast<int>((r.top+r.bottom)/2),dpi,96)-height/2;
 const int width=(std::max)(1,MulDiv(rr-l,dpi,96));
 POINT origin{MulDiv(l,dpi,96),y};ClientToScreen(hwnd,&origin);
 if(!expanded){searchSurface.hide();ShowWindow(searchBox,SW_HIDE);suppressSearchSurface(searchBox);}
 const auto change=searchSurface.sync(hwnd,searchBox,origin,width,height);
 if(expanded&&change.valid){if(!IsWindowVisible(searchBox))SetWindowRgn(searchBox,nullptr,TRUE);searchSurface.show(searchBox,change.repaint);}
 positionSearchIme(searchBox);
}
void activateSearch(HWND hwnd){
 if(!searchBox||settingsOpen||boardsOpen||previewing)return;
 // TSF must see the real HWND bounds BEFORE the focus change.
 if(GetFocus()!=searchBox){placeSearch(hwnd,true);SetActiveWindow(searchHost);SetFocus(searchBox);}
 positionSearchIme(searchBox);
 InvalidateRect(hwnd,nullptr,FALSE);
}
void setSearchVisible(HWND hwnd,bool visible){
 if(!searchBox)return;
 if(visible){placeSearch(hwnd);if(historyDirty)scheduleHistoryRefresh(hwnd,90);}
 else{
   searchDragging=false;searchOffset=0.f;if(GetCapture()==hwnd)ReleaseCapture();if(GetFocus()==searchBox)SetFocus(hwnd);
   suppressSearchSurface(searchBox);ShowWindow(searchBox,SW_HIDE);if(searchHost)ShowWindow(searchHost,SW_HIDE);RemovePropW(hwnd,L"Daste.SearchWidth");RemovePropW(hwnd,L"Daste.SearchFocused");
 }
 InvalidateRect(hwnd,nullptr,FALSE);
}
void applySearchColors(){
 if(!searchBox)return;
 const auto fg=winColor(darkAppearance&&!highContrast?0xffffff:palette.foreground);
 const auto solid=winColor(searchSurfaceColor());
 const auto bg=searchSurface.apply(solid,highContrast);
 if(searchRich){
   SendMessageW(searchBox,EM_SETBKGNDCOLOR,FALSE,bg);
   // Clear inherited per-character backgrounds, not the transient IME selection.
   CHARFORMAT2W fmt{};fmt.cbSize=sizeof(fmt);fmt.dwMask=CFM_COLOR|CFM_BACKCOLOR;
   fmt.dwEffects=CFE_AUTOBACKCOLOR;fmt.crTextColor=fg;
   SendMessageW(searchBox,EM_SETCHARFORMAT,SCF_ALL,reinterpret_cast<LPARAM>(&fmt));
 }
 // The hint is drawn once by Daste, not a selected/native gray cue banner.
 SendMessageW(searchBox,EM_SETCUEBANNER,FALSE,reinterpret_cast<LPARAM>(L""));
 if(auto owner=searchOwner()){
   SetPropW(owner,L"Daste.SearchTransparency",reinterpret_cast<HANDLE>(INT_PTR(searchColorKey?1:2)));
   SetPropW(owner,L"Daste.SearchKey",reinterpret_cast<HANDLE>(INT_PTR(searchKeyColor)+1));
 }
 InvalidateRect(searchBox,nullptr,TRUE);
}
// Search is read-only: a native composition session must not block the
// query worker. Never modify the editor text or focus when results arrive.
void submitChangedSearch(HWND hwnd,bool force=false){
 if(!hwnd||!IsWindowVisible(hwnd)||!searchBox||!worker||settingsOpen||boardsOpen||previewing||transition.closing())return;
 try{
   wchar_t text[1025]{};
   GetWindowTextW(searchBox,text,static_cast<int>(std::size(text)));
   if(force||utf8(text)!=query)submit(hwnd);
 }catch(...){status=tr(L"Invalid search");InvalidateRect(hwnd,nullptr,FALSE);}
}
void queueSearchCommit(HWND hwnd){
 if(!hwnd||!IsWindowVisible(hwnd)||transition.closing())return;
 KillTimer(hwnd,searchCommitTimer);
 if(!SetTimer(hwnd,searchCommitTimer,45,nullptr))submitChangedSearch(hwnd);
}
// The native EDIT updates immediately; the worker query is debounced.
// Do not act on a result set belonging to a previous editor value.
bool currentSearchForAction(HWND hwnd){
 if(!searchBox)return true;
 try{
  wchar_t text[1025]{};
  GetWindowTextW(searchBox,text,static_cast<int>(std::size(text)));
  if(utf8(text)==query)return true;
  KillTimer(hwnd,searchCommitTimer);
  submitChangedSearch(hwnd);
 }catch(...){status=tr(L"Invalid search");InvalidateRect(hwnd,nullptr,FALSE);}
 return false;
}
std::vector<std::int64_t> selectedIds(){
 std::vector<std::int64_t> ids;ids.reserve(selection.size());
 for(std::size_t i=0;i<page.rows.size();++i)if(selection.contains(i))ids.push_back(page.rows[i].id);
 return ids;
}
bool sameDatabase(){
 if(archivePreview)return false;
 try{auto current=dk::panel::PanelProfile::GetDBPath();return path==utf8(std::wstring_view(current.c_str(),current.size()))&&(!nativeTrial||nativeTrial->valid());}catch(...){return false;}
}
std::unique_ptr<dk::IClipboardLoadPort> panelClipboardLoader(const std::wstring& script=std::wstring()){
 if(nativeTrial){if(!script.empty())throw std::invalid_argument("native scripts unavailable");return nativeTrial->loader();}
 return dk::panel::clipboardLoader(script);
}
std::wstring nativePathWide(std::string_view value){
 if(value.empty())return {};
 const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
 if(n<=0)throw std::runtime_error("invalid native UTF-8 path");
 std::wstring out(static_cast<std::size_t>(n),L'\0');
 if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),n)!=n)throw std::runtime_error("native path conversion failed");
 return out;
}
std::wstring syncHistoryPath(){return nativeTrial?nativePathWide(nativeTrial->historyPathUtf8()):dk::panel::PanelProfile::GetDBPath();}
std::wstring nativeSidecar(){return nativeTrial?nativePathWide(nativeTrial->sidecarPathUtf8()):syncHistoryPath()+L".sync.db";}
void resetTrialSyncView(HWND hwnd){
 syncSettingsReady=false;syncSettingsLoading=false;syncDeviceId.clear();syncCertificatePin.clear();syncTrustedPeers.clear();syncLocalName.clear();syncEnabled=false;syncReceiveToClipboard=false;syncSetup.clear();
 RemovePropW(hwnd,L"Daste.SyncIdentityReady");RemovePropW(hwnd,L"Daste.SyncDeviceIdLength");RemovePropW(hwnd,L"Daste.SyncCertificatePinLength");
}
void editClip(HWND hwnd){
 if(busy||loading||previewing||settingsOpen||transition.closing()||selection.size()!=1||layout.selected>=page.rows.size()||!selection.contains(layout.selected)||!sameDatabase()||!host||!IsWindow(host))return;
 if(!currentSearchForAction(hwnd))return;
 if(nativeScope()){requestPreview(hwnd);return;}
 auto id=page.rows[layout.selected].id;
 try{if(!dk::panel::engineCompatibility().historyContains(id))return;}catch(...){return;}
 auto owner=host;DestroyWindow(hwnd);
 // The existing Ditto editor handles original formats and persistence.
 dk::panel::requestLegacyEdit(owner,id);
}
std::uint64_t activeActivationDelayMs(){
 const auto v=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeWindowActivationDelay",static_cast<long>(dk::FocusPastePolicy::settleMs));
 return static_cast<std::uint64_t>(v<0?0:v>5000?5000:v);
}
std::wstring liveSyncStatus();
void finishFocusPaste(HWND hwnd);
void showProperties(HWND hwnd){
 if(busy||loading||settingsOpen||selection.size()!=1||layout.selected>=page.rows.size()||!selection.contains(layout.selected))return;
 const auto& row=page.rows[layout.selected];
 const bool fromSync=row.ownerExe.rfind(L"Sync \u00b7 ",0)==0;
 std::wstring value=tr(L"Type: ");value+=tr(kinds[row.kind]);value+=L"\r\n";value+=tr(L"Copied: ");value+=row.time;value+=L"\r\n";value+=tr(L"Clipboard owner: ");value+=row.ownerExe.empty()?tr(L"Unknown"):row.ownerExe.c_str();value+=L"\r\n";value+=tr(L"Stored payload: ");value+=std::to_wstring(row.bytes)+L" bytes\r\n";value+=tr(L"Stored summary: ");value+=std::to_wstring(row.summaryChars)+tr(L" characters");value+=L"\r\n";
 value+=fromSync?(std::wstring(language?L"来源设备：":L"Device: ")+row.ownerExe):std::wstring(tr(L"Device: Local history"));
 value+=L"\r\n";
 value+=liveSync.active()?(std::wstring(language?L"同步状态：":L"Synchronization: ")+liveSyncStatus()):std::wstring(tr(L"Synchronization: Not connected"));
 if(row.partial){
  value+=language?L"\r\n部分剪贴板格式未能保存，粘贴效果可能不同。此条目不参与同步。":L"\r\nSome clipboard formats could not be saved. Paste may differ. Sync disabled.";
  if(!row.savedFormats.empty()){value+=language?L"\r\n已保存的格式：":L"\r\nSaved formats: ";value+=row.savedFormats;}
 }
 if(row.preview.width)value+=L"\r\n"+std::wstring(tr(L"Image dimensions: "))+std::to_wstring(row.preview.originalWidth)+L" x "+std::to_wstring(row.preview.originalHeight);
 if(dk::panel::nativeProfile()&&!path.empty()){
  try{
   dk::NativeHistoryStore inspect(path,false,true);
   const auto formats=inspect.listClipFormats(row.id);
   if(!formats.empty()){
    value+=L"\r\n";value+=tr(L"Stored formats:");
    for(const auto& f:formats){
     value+=L"\r\n  \u2022 "+wide(f.name)+L" ("+std::to_wstring(f.bytes)+L" B)";
    }
   }
  }catch(...){}
 }
 busy=true;prompt(hwnd,value.c_str(),tr(L"Daste - Clip properties"),MB_OK|MB_ICONINFORMATION);busy=false;
}
void removeStoredFormatMenu(HWND hwnd,std::int64_t clipId,POINT pt){
 if(!dk::panel::nativeProfile()||busy||loading||archivePreview||!sameDatabase()||clipId<=0)return;
 std::vector<dk::NativeHistoryStore::StoredClipFormat> formats;
 try{dk::NativeHistoryStore inspect(path,false,true);formats=inspect.listClipFormats(clipId);}catch(...){return;}
 if(formats.size()<2){
  busy=true;prompt(hwnd,language?L"该条目仅包含一种格式，不能删除唯一格式。":L"This clip has only one stored format; the sole format cannot be removed.",L"Daste",MB_OK|MB_ICONINFORMATION);busy=false;return;
 }
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(std::size_t i=0;i<formats.size()&&i<128;++i){
  auto label=wide(formats[i].name)+L"  ("+std::to_wstring(formats[i].bytes)+L" B)";
  for(auto& c:label)if(c==L'&')c=L'+';
  AppendMenuW(menu,MF_STRING,7450+i,label.c_str());
 }
 busy=true;const auto choice=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(choice<7450||choice-7450>=formats.size()||!sameDatabase())return;
 const auto& target=formats[choice-7450];
 const auto confirmMsg=(language?L"从当前历史条目中永久删除以下存储格式？\n":L"Permanently remove this stored format from the clip?\n")+wide(target.name);
 busy=true;const bool approved=prompt(hwnd,confirmMsg.c_str(),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES;busy=false;
 if(!approved||!sameDatabase())return;
 bool ok=false;
 try{dk::NativeHistoryStore store(path,false);ok=store.removeClipFormat(clipId,target.name);}catch(...){}
 status=ok?(language?L"已删除所选存储格式":L"Removed stored format"):(language?L"无法删除该格式":L"Could not remove stored format");
 if(ok){cursors.assign(1,0);requestPage(hwnd);}else InvalidateRect(hwnd,nullptr,FALSE);
}
bool createNewClipDialog(HWND hwnd){
 if(!dk::panel::nativeProfile()||busy||archivePreview||databaseTaskGate.occupied())return false;
 const auto dbPath=dk::panel::PanelProfile::GetDBPath();
 const auto utf8Db=utf8(std::wstring_view(dbPath.c_str(),dbPath.size()));
 if(utf8Db.empty())return false;
 dk::NameDialog d{tr(L"New clip"),tr(L"Clip text"),tr(L"Enter text to save as a new clipboard entry."),tr(L"Create"),tr(L"Cancel"),L"",palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 d.multiline=true;d.preserveWhitespace=true;d.maxLength=32768;d.outlined=true;
 busy=true;const bool accepted=d.run(hwnd);busy=false;
 if(!accepted||d.value.empty())return false;
 dk::ClipId created=0;
 try{dk::NativeHistoryStore store(utf8Db,false);created=store.createTextClip(std::u16string(d.value.begin(),d.value.end()),(panel&&IsWindowVisible(panel))?board:0);}catch(...){}
 if(created<=0){
  busy=true;prompt(hwnd,language?L"无法创建新条目（可能触发内容排除规则或超出大小限制）。":L"Could not create clip (check content exclusions or size limit).",L"Daste",MB_OK|MB_ICONWARNING);busy=false;
  return false;
 }
 dk::historyCommitted();
 if(panel&&IsWindow(panel)){operationNotice=language?L"已创建新条目":L"New clip created";cursors.assign(1,0);requestPage(panel);}
 return true;
}
bool exportClipFileDialog(HWND hwnd,std::int64_t clipId){
 if(!dk::panel::nativeProfile()||busy||loading||clipId<=0||path.empty())return false;
 wchar_t fileBuf[32768]{};
 swprintf_s(fileBuf,L"Daste-clip-%lld.daste",static_cast<long long>(clipId));
 OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=hwnd;ofn.lpstrFile=fileBuf;ofn.nMaxFile=32768;
 ofn.lpstrFilter=language
  ?L"Daste 完整多格式条目 (*.daste)\0*.daste\0UTF-8 文本 (*.txt)\0*.txt\0富文本 (*.rtf)\0*.rtf\0PNG 图片 (*.png)\0*.png\0BMP 位图 (*.bmp)\0*.bmp\0\0"
  :L"Daste full-format clip (*.daste)\0*.daste\0UTF-8 text (*.txt)\0*.txt\0Rich text (*.rtf)\0*.rtf\0PNG image (*.png)\0*.png\0Bitmap (*.bmp)\0*.bmp\0\0";
 ofn.lpstrDefExt=L"daste";ofn.lpstrTitle=tr(L"Export clip file...");
 ofn.Flags=OFN_EXPLORER|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_OVERWRITEPROMPT;
 busy=true;const BOOL picked=GetSaveFileNameW(&ofn);busy=false;
 if(!picked)return false;
 std::filesystem::path target(fileBuf);
 std::wstring ext=target.extension().wstring();
 for(auto& c:ext)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c+32);
 std::vector<std::uint8_t> bytes;
 try{
  dk::NativeHistoryStore store(path,false,true);
  if(ext==L".txt"){
#ifdef DASTE_NATIVE_BACKEND_ONLY
   bytes=dk::win32::tools::exportCopy(store,clipId,dk::win32::tools::Action::text,true).bytes;
#endif
  }else if(ext==L".rtf"){
#ifdef DASTE_NATIVE_BACKEND_ONLY
   bytes=dk::win32::tools::exportCopy(store,clipId,dk::win32::tools::Action::rtf,true).bytes;
#endif
  }else if(ext==L".png"||ext==L".bmp"){
#ifdef DASTE_NATIVE_BACKEND_ONLY
   auto exported=dk::win32::tools::exportCopy(store,clipId,dk::win32::tools::Action::image,true);
   if(exported.extension==ext)bytes=std::move(exported.bytes);
#endif
  }else{
   bytes=store.exportClipContainer(clipId);
  }
 }catch(...){}
 if(bytes.empty()){
  busy=true;prompt(hwnd,language?L"当前条目不包含所选导出文件类型的有效数据。":L"This clip does not contain data matching the selected export format.",L"Daste",MB_OK|MB_ICONWARNING);busy=false;
  return false;
 }
 HANDLE out=CreateFileW(target.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(out==INVALID_HANDLE_VALUE)return false;
 BY_HANDLE_FILE_INFORMATION info{};
 DWORD written=0;
 const bool safe=GetFileInformationByHandle(out,&info)&&!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT);
 const bool ok=safe&&WriteFile(out,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr)&&written==bytes.size();
 CloseHandle(out);
 if(!ok){if(safe)DeleteFileW(target.c_str());return false;}
 status=language?L"条目已导出到文件":L"Clip exported to file";
 InvalidateRect(hwnd,nullptr,FALSE);
 return true;
}
bool importClipFileDialog(HWND hwnd){
 if(!dk::panel::nativeProfile()||busy||archivePreview||databaseTaskGate.occupied())return false;
 const auto dbPath=dk::panel::PanelProfile::GetDBPath();
 const auto utf8Db=utf8(std::wstring_view(dbPath.c_str(),dbPath.size()));
 if(utf8Db.empty())return false;
 wchar_t fileBuf[32768]{};
 OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=hwnd;ofn.lpstrFile=fileBuf;ofn.nMaxFile=32768;
 ofn.lpstrFilter=language
  ?L"剪贴板条目文件 (*.daste;*.txt;*.md;*.json;*.rtf;*.png;*.bmp)\0*.daste;*.txt;*.md;*.json;*.rtf;*.png;*.bmp\0所有文件 (*.*)\0*.*\0\0"
  :L"Clip files (*.daste;*.txt;*.md;*.json;*.rtf;*.png;*.bmp)\0*.daste;*.txt;*.md;*.json;*.rtf;*.png;*.bmp\0All files (*.*)\0*.*\0\0";
 ofn.lpstrTitle=tr(L"Import clip file...");
 ofn.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY;
 busy=true;const BOOL picked=GetOpenFileNameW(&ofn);busy=false;
 if(!picked)return false;
 HANDLE in=CreateFileW(fileBuf,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(in==INVALID_HANDLE_VALUE)return false;
 BY_HANDLE_FILE_INFORMATION info{};
 if(!GetFileInformationByHandle(in,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||info.nFileSizeHigh||info.nFileSizeLow==0||info.nFileSizeLow>dk::ClipboardPayload::maxBytes){
  CloseHandle(in);
  busy=true;prompt(hwnd,language?L"文件无效、为空或超出大小限制。":L"Invalid, empty, or oversized clip file.",L"Daste",MB_OK|MB_ICONWARNING);busy=false;
  return false;
 }
 std::vector<std::uint8_t> raw(info.nFileSizeLow);
 DWORD got=0;const bool readOk=ReadFile(in,raw.data(),info.nFileSizeLow,&got,nullptr)&&got==info.nFileSizeLow;
 CloseHandle(in);
 if(!readOk)return false;
 std::wstring ext=std::filesystem::path(fileBuf).extension().wstring();
 for(auto& c:ext)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c+32);
 dk::ClipId importedId=0;
 const auto destBoard=(panel&&IsWindowVisible(panel))?board:0;
 try{
  dk::NativeHistoryStore store(utf8Db,false);
  if(raw.size()>=16&&std::memcmp(raw.data(),"DASTECLP",8)==0){
   importedId=store.importClipContainer(raw,destBoard);
  }else if(ext==L".png"||(raw.size()>8&&std::memcmp(raw.data(),"\x89PNG\r\n\x1a\n",8)==0)){
   dk::ClipboardPayload p;
   if(p.add(dk::ClipboardFormatId::png,std::move(raw))==dk::ClipboardPayloadStatus::ok){
    dk::LocalClipboardRecord r{std::move(p),"win32:daste.exe",static_cast<std::uint64_t>(std::time(nullptr))*1000};
    r.destinationGroup=destBoard;auto res=store.saveLocal(r);
    if(res.status==dk::LocalSaveStatus::inserted||res.status==dk::LocalSaveStatus::duplicate)importedId=res.id;
   }
  }else if(ext==L".bmp"&&raw.size()>sizeof(BITMAPFILEHEADER)&&raw[0]=='B'&&raw[1]=='M'){
   std::vector<std::uint8_t> dib(raw.begin()+sizeof(BITMAPFILEHEADER),raw.end());
   if(dk::dibThumbnail(dib.data(),dib.size(),1).width>0){
    dk::ClipboardPayload p;
    if(p.add(dk::ClipboardFormatId::dib,std::move(dib))==dk::ClipboardPayloadStatus::ok){
     dk::LocalClipboardRecord r{std::move(p),"win32:daste.exe",static_cast<std::uint64_t>(std::time(nullptr))*1000};
     r.destinationGroup=destBoard;auto res=store.saveLocal(r);
     if(res.status==dk::LocalSaveStatus::inserted||res.status==dk::LocalSaveStatus::duplicate)importedId=res.id;
    }
   }
  }else if(ext==L".rtf"&&raw.size()>=5&&std::memcmp(raw.data(),"{\\rtf",5)==0){
   if(raw.back()!=0)raw.push_back(0);
   dk::ClipboardPayload p;
   if(p.add(dk::ClipboardFormatId::richText,std::move(raw))==dk::ClipboardPayloadStatus::ok){
    dk::LocalClipboardRecord r{std::move(p),"win32:daste.exe",static_cast<std::uint64_t>(std::time(nullptr))*1000};
    r.destinationGroup=destBoard;auto res=store.saveLocal(r);
    if(res.status==dk::LocalSaveStatus::inserted||res.status==dk::LocalSaveStatus::duplicate)importedId=res.id;
   }
  }else{
   std::wstring decoded;
   if(raw.size()>=2&&raw[0]==0xFF&&raw[1]==0xFE&&!(raw.size()%2)){
    decoded.resize((raw.size()-2)/2);
    std::memcpy(decoded.data(),raw.data()+2,raw.size()-2);
   }else{
    std::size_t start=(raw.size()>=3&&raw[0]==0xEF&&raw[1]==0xBB&&raw[2]==0xBF)?3:0;
    const int count=static_cast<int>(raw.size()-start);
    if(count>0){
     const int wlen=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,reinterpret_cast<const char*>(raw.data()+start),count,nullptr,0);
     if(wlen>0){decoded.resize(wlen);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,reinterpret_cast<const char*>(raw.data()+start),count,decoded.data(),wlen);}
    }
   }
   while(!decoded.empty()&&decoded.back()==L'\0')decoded.pop_back();
   if(!decoded.empty()&&decoded.find(L'\0')==decoded.npos)
    importedId=store.createTextClip(std::u16string(decoded.begin(),decoded.end()),destBoard);
  }
 }catch(...){}
 if(importedId<=0){
  busy=true;prompt(hwnd,language?L"无法导入所选文件（格式不受支持或内容已排除）。":L"Could not import clip file (unsupported format or excluded content).",L"Daste",MB_OK|MB_ICONWARNING);busy=false;
  return false;
 }
 dk::historyCommitted();
 if(panel&&IsWindow(panel)){operationNotice=language?L"已导入条目文件":L"Clip file imported";cursors.assign(1,0);requestPage(panel);}
 return true;
}
void pasteTransformedClip(HWND hwnd,std::int64_t clipId,int transformCommand){
 if(!dk::panel::nativeProfile()||busy||loading||archivePreview||!sameDatabase()||clipId<=0)return;
 std::wstring text;
 try{
  dk::NativeHistoryStore store(path,false,true);
  auto plain=store.readPlainPayload(clipId);
  const auto* f=plain.payload.find(dk::ClipboardFormatId::unicodeText);
  if(!f||f->bytes.size()<2||(f->bytes.size()%2)!=0)return;
  text.resize(f->bytes.size()/2);
  std::memcpy(text.data(),f->bytes.data(),f->bytes.size());
  while(!text.empty()&&text.back()==L'\0')text.pop_back();
 }catch(...){return;}
 if(text.empty())return;
 std::wstring out;
 switch(transformCommand){
 case 7401:out=dk::transformSelection(text,dk::TextTransform::upper);break;
 case 7402:out=dk::transformSelection(text,dk::TextTransform::lower);break;
 case 7403:out=dk::transformSelection(text,dk::TextTransform::titleCase);break;
 case 7404:out=dk::transformSelection(text,dk::TextTransform::trim);break;
 case 7405:out=dk::transformSelection(text,dk::TextTransform::singleLine);break;
 case 7406:out=dk::transformSelection(text,dk::TextTransform::slugify);break;
 case 7407:out=dk::transformSelection(text,dk::TextTransform::posixPath);break;
 case 7408:{
  __time64_t nowSec=_time64(nullptr);tm local{};wchar_t stamp[40]{};
  if(_localtime64_s(&local,&nowSec)==0&&wcsftime(stamp,std::size(stamp),L"%Y-%m-%d %H:%M:%S",&local))
   out=text+L" "+stamp;
  else out=text;
  break;
 }
 default:return;
 }
 if(out.empty())return;
 std::vector<std::uint8_t> utf16((out.size()+1)*2,0);
 std::memcpy(utf16.data(),out.data(),out.size()*2);
 dk::ClipboardPayload staged;
 if(staged.add(dk::ClipboardFormatId::unicodeText,std::move(utf16))!=dk::ClipboardPayloadStatus::ok)return;
 busy=true;
 if(!dk::panel::backend().stagePayload(staged)){busy=false;status=tr(L"Cannot load clip");InvalidateRect(hwnd,nullptr,FALSE);return;}
 if(!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection)||!pasteTargetPort.validTarget()){
  busy=false;status=tr(L"Copied without sending paste");InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 nativePasteIds={clipId};pasteSequence=GetClipboardSequenceNumber();focusPastePolicy.begin(GetTickCount64(),activeActivationDelayMs());pastePending=true;
 if(!SetTimer(hwnd,pasteFocusTimer,25,nullptr)){nativePasteIds.clear();pastePending=false;busy=false;InvalidateRect(hwnd,nullptr,FALSE);return;}
 finishFocusPaste(hwnd);
}
void finishFocusPaste(HWND hwnd){
 if(!pastePending)return;
 using Decision=dk::PasteDecision;using Outcome=dk::PasteOutcome;
 // Native target and clipboard identity are checked again on each timer tick.
 const bool targetValid=pasteTargetPort.validTarget();
 const bool intact=GetClipboardSequenceNumber()==pasteSequence;
 const bool released=!dk::win32::modifiersDown()&&!(GetAsyncKeyState(VK_LBUTTON)&0x8000);
 if(dk::FocusPastePolicy::mayHidePanel(targetValid,intact,released)&&IsWindowVisible(hwnd)){
   // Keep the second mouse-up in the panel.
   if(foregroundBelongsToPanel(hwnd)||GetForegroundWindow()==host)pasteTargetPort.activateBoundTarget();
   ShowWindow(hwnd,SW_HIDE);
 }
 const auto decision=focusPastePolicy.observe({targetValid&&pasteTargetPort.validTarget(),
   intact&&GetClipboardSequenceNumber()==pasteSequence,
   released&&!dk::win32::modifiersDown()&&!(GetAsyncKeyState(VK_LBUTTON)&0x8000),
   pasteTargetPort.focusedTarget(),GetTickCount64()});
 if(decision==Decision::wait)return;
 if(decision==Decision::restoreTarget){
   auto foreground=GetForegroundWindow();if(foreground==pasteTarget.hwnd)pasteTargetPort.restoreFocus();
   else if(!foreground||foreground==hwnd||foreground==host)pasteTargetPort.activateBoundTarget();
   return;
 }
 KillTimer(hwnd,pasteFocusTimer);pastePending=false;busy=false;
 Outcome outcome=Outcome::timedOut;
 if(decision==Decision::send){
   // Adapter revalidates sequence, focus and modifiers immediately before input.
   if(pasteTargetPort.sendBoundPaste(pasteSequence)){
     dk::panel::PanelProfile::SetProfileLong(L"DasteLastPasteResult",static_cast<int>(Outcome::sent));
     if(!nativePasteIds.empty()&&dk::panel::nativeProfile()){dk::panel::engineCompatibility().pasteDispatched(nativePasteIds);nativePasteIds.clear();}
     historyDirty=true;parkPanel(hwnd);return;
   }
   outcome=Outcome::sendFailed;
 }else if(decision==Decision::targetInvalid)outcome=Outcome::targetInvalid;
 else if(decision==Decision::clipboardChanged)outcome=Outcome::clipboardChanged;
 dk::panel::PanelProfile::SetProfileLong(L"DasteLastPasteResult",static_cast<int>(outcome));
 nativePasteIds.clear();status=tr(L"Target focus not restored; clip copied only");parkPanel(hwnd);
}
bool startClipMutation(HWND hwnd,dk::ClipMutationKind kind,std::vector<std::int64_t> ids,
                       bool enabled=false,std::int64_t group=0,bool quick=false,
                       std::u16string name={},double sourceRank=0,double targetRank=0){
 if(databaseTaskGate.occupied()||!sameDatabase()||ids.size()>48||(ids.empty()&&kind!=dk::ClipMutationKind::createBoard))return false;
 dk::ClipMutationRequest request{path,kind,std::move(ids),group,enabled,std::move(name),sourceRank,targetRank};
 if(!SetTimer(hwnd,clipMutationTimer,50,nullptr))return false;
 pendingMutation=request;mutationQuick=quick;
 if(!dk::launchBackgroundTask(clipMutation,[request=std::move(request),trial=nativeTrial]{auto repository=trial?trial->repository():dk::panel::panelBackend().history(request.path);
   const auto result=repository->mutate(dk::historyMutation(request));
   return dk::ClipMutationResult{result.committed(),result.count,result.createdId};})){
  KillTimer(hwnd,clipMutationTimer);pendingMutation={};mutationQuick=false;return false;
 }
 busy=true;SetPropW(hwnd,L"Daste.ClipMutationPending",reinterpret_cast<HANDLE>(1));
 InvalidateRect(hwnd,nullptr,FALSE);return true;
}
void completeClipMutation(HWND hwnd){
 if(!clipMutation.valid()||clipMutation.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
 KillTimer(hwnd,clipMutationTimer);
 dk::ClipMutationResult result;try{result=clipMutation.get();}catch(...){}
 auto request=std::move(pendingMutation);pendingMutation={};const bool quick=mutationQuick;mutationQuick=false;
 RemovePropW(hwnd,L"Daste.ClipMutationPending");busy=false;
 if(request.path!=path||!sameDatabase()){historyDirty=true;return;}
 using K=dk::ClipMutationKind;
 if(!result.committed){
  if(request.kind==K::insertOrder||request.kind==K::swapOrder||request.kind==K::insertPinnedOrder){
   pickedOrder={};operationNotice=tr(L"Order changed, tied or too dense; no change");cursors.assign(1,0);requestPage(hwnd);return;
  }
  status=tr(request.kind==K::pin?L"Pin change failed":request.kind==K::remove?L"Delete failed":request.kind==K::removeBoard?L"Delete pinboard failed":request.kind==K::renameBoard?L"Rename failed":request.kind==K::createBoard?L"Create pinboard failed":request.kind==K::moveBoard?L"Move failed":L"Favorites update failed");
  if(request.kind==K::renameBoard){operationNotice=status;cursors.assign(1,0);requestPage(hwnd);}
  else InvalidateRect(hwnd,nullptr,FALSE);
  return;
 }
 const auto id=request.ids.empty()?result.createdId:request.ids.front();
 if(!nativeTrial&&(request.kind==dk::ClipMutationKind::remove||request.kind==dk::ClipMutationKind::removeBoard))dk::panel::notifyHistoryDeleted(id);
 if(!IsWindowVisible(hwnd)||transition.closing()){historyDirty=true;return;}
 if(request.kind==K::createBoard){board=result.createdId;favorites=false;filter=0;cursors.assign(1,0);requestPage(hwnd);return;}
 if(request.kind==K::removeBoard){if(board==id){board=0;favorites=false;filter=0;}operationNotice=tr(L"Empty pinboard removed");cursors.assign(1,0);requestPage(hwnd);return;}
 if(request.kind==K::renameBoard){operationNotice=tr(L"Pinboard renamed");cursors.assign(1,0);requestPage(hwnd);return;}
 if(request.kind==K::moveBoard){operationNotice=std::wstring(tr(L"Moved "))+std::to_wstring(result.count)+L"/"+std::to_wstring(request.ids.size())+tr(L" clips");requestPage(hwnd);return;}
 if(request.kind==K::insertOrder||request.kind==K::swapOrder||request.kind==K::insertPinnedOrder){pickedOrder={};operationNotice=tr(request.kind==K::insertPinnedOrder?L"Pinned order updated":L"Card inserted");cursors.assign(1,0);requestPage(hwnd);return;}
 if(request.kind==dk::ClipMutationKind::favorite&&quick&&!favorites&&!loading){
  for(auto& row:page.rows)if(row.id==id)row.favorite=request.enabled;
  actionPulse.begin(GetTickCount64(),animationsAllowed(),260);if(actionPulse.active())startVisualTimer(hwnd);
  SetPropW(hwnd,L"Daste.QuickFavoriteId",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(id)));
  beginHover(hwnd);
  return;
 }
 if(request.kind==dk::ClipMutationKind::favorite&&!quick)
  operationNotice=std::wstring(tr(L"Favorites updated: "))+std::to_wstring(result.count)+L"/"+std::to_wstring(request.ids.size());
 if(request.kind==dk::ClipMutationKind::pin)cursors.assign(1,0);
 requestPage(hwnd);
 if(quick&&(request.kind==dk::ClipMutationKind::pin||request.kind==dk::ClipMutationKind::favorite))refreshSelection=id;
}

void requestPreview(HWND hwnd);
void dispatchMultiPaste(HWND hwnd,std::vector<dk::ClipId> ids){
    if(!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection)||!pasteTargetPort.validTarget()){busy=false;status=tr(L"Copied without sending paste");InvalidateRect(hwnd,nullptr,FALSE);return;}
    nativePasteIds=std::move(ids);pasteSequence=GetClipboardSequenceNumber();focusPastePolicy.begin(GetTickCount64(),activeActivationDelayMs());pastePending=true;
    if(!SetTimer(hwnd,pasteFocusTimer,25,nullptr)){nativePasteIds.clear();pastePending=false;busy=false;return;}
    finishFocusPaste(hwnd);return;
}
constexpr UINT_PTR imagePasteTimer=528;
dk::BackgroundTaskSlot<dk::ClipboardPayload> imagePasteTask{databaseTaskGate};
std::uint64_t targetGeneration=0;
struct ImagePasteRequest {
 std::vector<dk::ClipId> ids;
 DWORD sequence=0;
 std::uint64_t target=0,history=0;
} imageRequest;
void startImagePaste(HWND hwnd,bool horizontal){
 if(busy||loading||nativeTrial||!sameDatabase()||!currentSearchForAction(hwnd))return;
 auto& provider=dk::panel::backend();
 auto ids=selectedIds();
 const auto seq=GetClipboardSequenceNumber();
 if(!seq||ids.size()<2||!provider.capabilities().imageComposition)return;
 imageRequest={ids,seq,targetGeneration,activeGeneration};
 if(provider.settings().integer(u"DasteNativeReverseMultiPaste",0))std::reverse(ids.begin(),ids.end());
 if(!SetTimer(hwnd,imagePasteTimer,40,nullptr)||
    !dk::launchBackgroundTask(imagePasteTask,[backend=&provider,ids=std::move(ids),horizontal]{
      return backend->composeImages(ids,horizontal);
    })){
  KillTimer(hwnd,imagePasteTimer);imageRequest={};status=tr(L"Multi-copy failed");
 }else busy=true;
 InvalidateRect(hwnd,nullptr,FALSE);
}
void completeImagePaste(HWND hwnd){
 if(!imagePasteTask.valid()||imagePasteTask.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
 KillTimer(hwnd,imagePasteTimer);
 auto request=std::move(imageRequest);
 dk::ClipboardPayload image;
 try{image=imagePasteTask.get();}catch(...){}
 if(!image.empty()&&IsWindowVisible(hwnd)&&GetForegroundWindow()==hwnd&&!transition.closing()&&
    request.target==targetGeneration&&request.history==activeGeneration&&!loading&&!nativeTrial&&
    sameDatabase()&&request.ids==selectedIds()&&request.sequence==GetClipboardSequenceNumber()&&
    dk::panel::backend().stageImage(image)){
  dispatchMultiPaste(hwnd,std::move(request.ids));return;
 }
 busy=false;
 status=image.empty()?(language?L"无法拼接，请检查图片格式和尺寸":L"Check image formats and dimensions"):
  tr(L"Multi-copy failed");
 InvalidateRect(hwnd,nullptr,FALSE);
}
void action(HWND hwnd, int command, bool plain=false,const std::wstring& scriptGuid=std::wstring()) {
 if(archivePreview){if(command==0)requestPreview(hwnd);return;}
 if(busy || loading || previewing || settingsOpen || transition.closing() || layout.selected>=page.rows.size()) return;
 if(!currentSearchForAction(hwnd))return;
 if(selection.size()>1){
   if(dk::panel::nativeProfile()&&command==0){
    if(!sameDatabase()||!scriptGuid.empty())return;auto ids=selectedIds();
    busy=true;std::unique_ptr<dk::IClipboardLoadPort> clipboard;try{clipboard=panelClipboardLoader();}catch(...){busy=false;return;}
    auto loaded=clipboard->load({ids,plain?dk::PasteMode::PlainText:dk::PasteMode::Original});
    if(!plain&&loaded.status==dk::ClipboardLoadStatus::unsupported){
     if(prompt(hwnd,language?L"原始多选格式暂不支持。是否合并为纯文本？":L"Original multi-paste is unavailable for these formats. Combine as plain text instead?",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES)loaded=clipboard->load({ids,dk::PasteMode::PlainText});
    }
    if(!loaded.loaded()){busy=false;status=tr(L"Multi-copy failed");InvalidateRect(hwnd,nullptr,FALSE);return;}
    dispatchMultiPaste(hwnd,std::move(ids));return;
   }
   if(dk::panel::nativeProfile()&&command==2){if(!sameDatabase())return;auto ids=selectedIds();if(!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::confirmDelete)||prompt(hwnd,language?L"删除选中的历史条目？":L"Delete the selected history entries?",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES)startClipMutation(hwnd,dk::ClipMutationKind::remove,std::move(ids));return;}
   if(command!=1){status=tr(L"Select a single card for paste or delete");InvalidateRect(hwnd,nullptr,FALSE);return;}
   if(!sameDatabase())return;
   busy=true;auto ids=selectedIds();std::unique_ptr<dk::IClipboardLoadPort> clipboard;try{clipboard=panelClipboardLoader();}catch(...){busy=false;status=tr(L"Cannot load clip");InvalidateRect(hwnd,nullptr,FALSE);return;}
   const auto loaded=clipboard->load({std::move(ids),plain?dk::PasteMode::PlainText:dk::PasteMode::Original});busy=false;
   status=loaded.loaded()?tr(L"Selected clips copied to clipboard"):tr(L"Multi-copy failed");InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 const auto id=page.rows[layout.selected].id;
 if(!selection.contains(layout.selected))return;
 try {
   auto current=dk::panel::PanelProfile::GetDBPath();
   if(path!=utf8(std::wstring_view(current.c_str(),current.size()))||(nativeTrial&&!nativeTrial->valid())) {
     status=tr(L"Database changed; reopen panel"); InvalidateRect(hwnd,nullptr,FALSE); return;
   }
 } catch(...) { status=tr(L"Database unavailable"); InvalidateRect(hwnd,nullptr,FALSE); return; }
 busy=true;
 if(command==2) {
   if(!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::confirmDelete)||prompt(hwnd,tr(L"Delete this history entry from this device?"),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES) {
     if(startClipMutation(hwnd,dk::ClipMutationKind::remove,{id}))return;
     status=tr(L"Delete failed");
   }
 } else if(command==1) {
   std::unique_ptr<dk::IClipboardLoadPort> clipboard;try{clipboard=panelClipboardLoader();}catch(...){busy=false;status=tr(L"Cannot load clip");InvalidateRect(hwnd,nullptr,FALSE);return;}
   const auto loaded=clipboard->load({{id},plain?dk::PasteMode::PlainText:dk::PasteMode::Original});
   status=loaded.loaded()?tr(nativeScope()?L"Copied to clipboard":L"Ditto reported clipboard load"):tr(L"Copy failed");
 } else {
   std::unique_ptr<dk::IClipboardLoadPort> clipboard;try{clipboard=panelClipboardLoader(scriptGuid);}catch(...){busy=false;status=tr(L"Cannot load clip");InvalidateRect(hwnd,nullptr,FALSE);return;}
   const auto loaded=clipboard->load({{id},plain?dk::PasteMode::PlainText:dk::PasteMode::Original});
   if(!loaded.loaded())status=tr(L"Cannot load clip");
   else if(!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection)){status=tr(L"Copied without sending paste");}
   else if(!pasteTargetPort.validTarget()){
     dk::panel::PanelProfile::SetProfileLong(L"DasteLastPasteResult",2);status=tr(L"Target focus not restored; clip copied only");
   }else{
     if(dk::panel::nativeProfile())nativePasteIds={id};
     pasteSequence=GetClipboardSequenceNumber();focusPastePolicy.begin(GetTickCount64(),activeActivationDelayMs());pastePending=true;
     if(!SetTimer(hwnd,pasteFocusTimer,25,nullptr)){
       pastePending=false;busy=false;status=tr(L"Target focus not restored; clip copied only");
       InvalidateRect(hwnd,nullptr,FALSE);return;
     }
     finishFocusPaste(hwnd);return;
   }
 }
 busy=false; InvalidateRect(hwnd,nullptr,FALSE);
}
// Both scopes use the existing bound-target paste and board capture path.
bool executeHistoryShortcut(HWND hwnd,const dk::HistoryShortcut& v){
 if(!hwnd||archivePreview||!nativeScope()||busy||loading||settingsOpen||previewing||drag.armed()||transition.closing()||!sameDatabase()||!foregroundBelongsToPanel(hwnd)||v.id<=0)return false;
 if(v.action==dk::HistoryShortcutAction::copyToGroup)return v.group&&dk::panel::services().copySelectionToGroup(hwnd,v.id);
 if(v.group){board=v.id;favorites=false;filter=0;cursors.assign(1,0);requestPage(hwnd);return true;}
 busy=true;
 try{
  auto clipboard=panelClipboardLoader();
  if(!clipboard->load({{v.id},dk::PasteMode::Original}).loaded()){busy=false;status=tr(L"Cannot load clip");InvalidateRect(hwnd,nullptr,FALSE);return true;}
  if(!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection)||!pasteTargetPort.validTarget()){busy=false;status=tr(L"Copied without sending paste");InvalidateRect(hwnd,nullptr,FALSE);return true;}
  nativePasteIds={v.id};pasteSequence=GetClipboardSequenceNumber();focusPastePolicy.begin(GetTickCount64(),activeActivationDelayMs());pastePending=true;
  if(!SetTimer(hwnd,pasteFocusTimer,25,nullptr)){nativePasteIds.clear();pastePending=false;busy=false;return true;}
  finishFocusPaste(hwnd);return true;
 }catch(...){busy=false;return true;}
}
bool handleHistoryKey(HWND hwnd,WPARAM key,LPARAM flags,bool fromSearch=false){
 if(!hwnd||!nativeScope()||archivePreview||busy||settingsOpen||previewing||key>255||(flags&(1L<<30)))return false;
 BYTE mods=0;if(GetKeyState(VK_SHIFT)&0x8000)mods|=HOTKEYF_SHIFT;if(GetKeyState(VK_CONTROL)&0x8000)mods|=HOTKEYF_CONTROL;
 if(GetKeyState(VK_MENU)&0x8000)mods|=HOTKEYF_ALT;if((GetKeyState(VK_LWIN)&0x8000)||(GetKeyState(VK_RWIN)&0x8000))mods|=HOTKEYF_EXT;
 // Preserve unmodified typing and IME input in the search field.
 if(fromSearch&&!(mods&(HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_EXT))&&(key<VK_F1||key>VK_F24))return false;
 try{auto v=dk::panel::backend().shortcuts().panelHistoryCommand(MAKEWORD(key,mods));return v&&executeHistoryShortcut(hwnd,*v);}catch(...){return false;}
}
void requestPreview(HWND hwnd){
 if(previewing){if(!previewEditing)closePreview(hwnd);return;}
 if(busy||loading||settingsOpen||transition.closing()||!worker||layout.selected>=page.rows.size())return;
 if(!currentSearchForAction(hwnd))return;
 if(selection.size()!=1||!selection.contains(layout.selected)){status=tr(L"Select one card to preview");InvalidateRect(hwnd,nullptr,FALSE);return;}
 try{resetMotion(hwnd);previewKind=page.rows[layout.selected].kind;previewing=detailLoading=true;detail={};refreshAccess(hwnd);setSearchVisible(hwnd,false);
     activeGeneration=worker->submit(Request{{},0,0,0,page.rows[layout.selected].id,false});
 }catch(...){closePreview(hwnd);return;}
 InvalidateRect(hwnd,nullptr,FALSE);
}
COLORREF winColor(std::uint32_t c);
bool createPreviewHost(HWND owner){
 if(!previewSurface.create(owner,L"DastePreviewSurface",previewCommand))return false;
 SetPropW(owner,L"Daste.PreviewHost",previewHost);return true;
}
void applyPreviewColors(HWND hwnd){
 if(!previewHost)return;
 const auto bg=previewSurface.apply(winColor(palette.bg),highContrast);
 if(previewEdit&&previewRich)SendMessageW(previewEdit,EM_SETBKGNDCOLOR,FALSE,bg);
 SetPropW(hwnd,L"Daste.PreviewTransparency",reinterpret_cast<HANDLE>(INT_PTR(previewKeyed?1:2)));
 SetPropW(hwnd,L"Daste.PreviewKey",reinterpret_cast<HANDLE>(INT_PTR(previewKey)+1));
 RedrawWindow(previewHost,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}
void placePreview(HWND hwnd){
 if(!previewEdit||!previewHost)return;auto dpi=uiDpi(hwnd);RECT rc{};GetClientRect(hwnd,&rc);
 const int width=(std::max)(1,int(rc.right)-MulDiv(60,dpi,96)),height=(std::max)(1,int(rc.bottom)-MulDiv(120,dpi,96));
 POINT origin{MulDiv(30,dpi,96),MulDiv(72,dpi,96)};ClientToScreen(hwnd,&origin);
 const auto change=previewSurface.sync(hwnd,previewEdit,origin,width,height);if(!change.valid)return;
 const int margin=MulDiv(6,dpi,96);
 const DWORD margins=static_cast<DWORD>(SendMessageW(previewEdit,EM_GETMARGINS,0,0));
 if(LOWORD(margins)!=margin||HIWORD(margins)!=margin)
   SendMessageW(previewEdit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(margin,margin));
 if(IsWindowVisible(hwnd)&&!transition.closing())previewSurface.show(previewEdit,change.repaint);
 else previewSurface.hide();
 positionSearchIme(previewEdit);
}
bool composing(HWND hwnd){
 auto imc=ImmGetContext(hwnd);if(!imc)return false;
 auto n=ImmGetCompositionStringW(imc,GCS_COMPSTR,nullptr,0);ImmReleaseContext(hwnd,imc);return n>0;
}
COLORREF winColor(std::uint32_t c);
void previewTextMenu(HWND owner,POINT point);
LRESULT CALLBACK editKeys(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
 if(id==searchId&&(msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN)&&!searchImeActive&&!composing(hwnd)&&handleHistoryKey(searchOwner(),wp,lp,true))return 0;
 if(msg==WM_KEYDOWN&&!(id==searchId&&searchImeActive)&&!composing(hwnd)){
   auto parent=id==searchId?searchOwner():id==previewEditId&&previewHost?GetWindow(previewHost,GW_OWNER):GetParent(hwnd);
   if(wp==VK_ESCAPE||wp==VK_F12||(wp==VK_F5&&(GetKeyState(VK_CONTROL)&0x8000)&&(GetKeyState(VK_SHIFT)&0x8000))){SendMessageW(parent,WM_KEYDOWN,wp,lp);return 0;}
   if((id==searchId&&(wp==VK_TAB||wp==VK_DOWN))||(id==previewEditId&&wp==VK_TAB&&!previewEditing)){SetFocus(parent);return 0;}
   if(id==searchId&&wp==VK_RETURN){KillTimer(parent,searchCommitTimer);submitChangedSearch(parent,true);return 0;}
 }
 if(id==searchId){
   if(msg==WM_NCDESTROY){RemoveWindowSubclass(hwnd,editKeys,id);return DefSubclassProc(hwnd,msg,wp,lp);}
   auto parent=searchOwner();
   // Enter during composition belongs to the IME. Always schedule a query
   // after the native handler; do not forward Enter to the history paste action.
   if(msg==WM_KEYDOWN&&wp==VK_RETURN){
     if(searchImeActive||composing(hwnd)){auto result=DefSubclassProc(hwnd,msg,wp,lp);queueSearchCommit(parent);return result;}
     KillTimer(parent,searchCommitTimer);submitChangedSearch(parent,true);return 0;
   }
   if(msg==WM_CHAR&&(wp==L'\r'||wp==L'\n')){queueSearchCommit(parent);return 0;}
   // TranslateMessage has already queued WM_CHAR for a normal Backspace.
   // Give that character the sole deletion path; do not also pass the
   // plain key-down through the EDIT's command processing. Leave IME
   // composition and modified shortcuts to the native control.
   if(!searchRich&&msg==WM_KEYDOWN&&wp==VK_BACK&&!searchImeActive&&!composing(hwnd)&&
      !(GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)&&
      !(GetKeyState(VK_SHIFT)&0x8000))return 0;
   if(msg==WM_SETFOCUS){searchExpanded=true;searchFraction=searchFrom=1.f;searchReveal.reset();placeSearch(parent,true);SetTimer(parent,searchWatchTimer,100,nullptr);}
   if(msg==WM_IME_STARTCOMPOSITION){searchImeActive=true;positionSearchIme(hwnd);}
   if(msg==WM_IME_COMPOSITION)positionSearchIme(hwnd);
   auto result=DefSubclassProc(hwnd,msg,wp,lp);
   if(msg==WM_KILLFOCUS){KillTimer(parent,searchWatchTimer);searchImeActive=false;searchDragging=false;searchOffset=0.f;searchExpanded=false;searchFrom=searchFraction;searchReveal.begin(GetTickCount64(),animationsAllowed(),120);if(searchReveal.active())startVisualTimer(parent);suppressSearchSurface(hwnd);ShowWindow(hwnd,SW_HIDE);if(searchHost)ShowWindow(searchHost,SW_HIDE);queueSearchCommit(parent);}
   if(msg==WM_IME_ENDCOMPOSITION){searchImeActive=false;queueSearchCommit(parent);}
   if(msg==WM_SETTEXT||msg==WM_CHAR||msg==WM_CUT||msg==WM_PASTE||msg==WM_CLEAR||msg==WM_UNDO||msg==WM_IME_COMPOSITION||msg==EM_REPLACESEL||(msg==WM_KEYUP&&(wp==VK_RETURN||wp==VK_BACK||wp==VK_DELETE)))queueSearchCommit(parent);
   if(msg==WM_SETFOCUS||msg==WM_IME_STARTCOMPOSITION||msg==WM_IME_COMPOSITION||msg==WM_INPUTLANGCHANGE||
      msg==WM_KEYUP||msg==WM_LBUTTONUP||msg==WM_WINDOWPOSCHANGED||
      (msg==WM_IME_NOTIFY&&(wp==IMN_OPENCANDIDATE||wp==IMN_CHANGECANDIDATE)))positionSearchIme(hwnd);
   switch(msg){case WM_SETFOCUS:case WM_KILLFOCUS:case WM_KEYDOWN:case WM_KEYUP:case WM_CHAR:case WM_SETTEXT:case EM_SETSEL:case WM_CUT:case WM_PASTE:case WM_CLEAR:case WM_UNDO:case WM_IME_STARTCOMPOSITION:case WM_IME_COMPOSITION:case WM_IME_ENDCOMPOSITION:InvalidateRect(parent,nullptr,FALSE);break;}
   return result;
 }
 if(id==previewEditId){
   if(msg==WM_NCDESTROY){RemoveWindowSubclass(hwnd,editKeys,id);return DefSubclassProc(hwnd,msg,wp,lp);}
   if(msg==WM_KEYDOWN&&(GetKeyState(VK_CONTROL)&0x8000)&&!composing(hwnd)){
    if(wp=='A'){SendMessageW(hwnd,EM_SETSEL,0,-1);return 0;}
    if(wp=='S'&&previewEditing){PostMessageW(GetParent(hwnd),previewCommand,2,0);return 0;}
   }
   if(msg==WM_KEYDOWN&&wp==VK_F2&&!composing(hwnd)){PostMessageW(GetParent(hwnd),previewCommand,1,0);return 0;}
   if(msg==WM_CONTEXTMENU){
    POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    if(p.x==-1&&p.y==-1){RECT r{};GetWindowRect(hwnd,&r);p={r.left+12,r.top+12};}
    if(previewHost)previewTextMenu(GetWindow(previewHost,GW_OWNER),p);
    return 0;
   }
   if(previewRich&&previewEditing&&msg==WM_PASTE){if(IsClipboardFormatAvailable(CF_UNICODETEXT))SendMessageW(hwnd,EM_PASTESPECIAL,CF_UNICODETEXT,0);return 0;}
   if(msg==WM_MOUSEWHEEL){
    UINT lines=3;SystemParametersInfoW(SPI_GETWHEELSCROLLLINES,0,&lines,0);
    const int steps=previewWheel.feed(-GET_WHEEL_DELTA_WPARAM(wp));
    if(steps&&lines==WHEEL_PAGESCROLL){for(int i=0;i<std::abs(steps);++i)SendMessageW(hwnd,EM_SCROLL,steps>0?SB_PAGEDOWN:SB_PAGEUP,0);}
    else if(steps&&lines)SendMessageW(hwnd,EM_LINESCROLL,0,steps*int((std::min)(lines,100u)));
    return 0;
   }
   auto result=DefSubclassProc(hwnd,msg,wp,lp);
   if(msg==WM_SETFOCUS||msg==WM_IME_STARTCOMPOSITION||msg==WM_IME_COMPOSITION||msg==WM_KEYUP||msg==WM_LBUTTONUP||msg==WM_INPUTLANGCHANGE||(msg==WM_IME_NOTIFY&&(wp==IMN_OPENCANDIDATE||wp==IMN_CHANGECANDIDATE)))positionSearchIme(hwnd);
   return result;
 }
 if(msg==WM_NCDESTROY)RemoveWindowSubclass(hwnd,editKeys,id);
 return DefSubclassProc(hwnd,msg,wp,lp);
}
struct RtfInput { std::string_view data; std::size_t offset=0; };
DWORD CALLBACK readRtf(DWORD_PTR cookie,LPBYTE buffer,LONG count,LONG* read){
 auto& input=*reinterpret_cast<RtfInput*>(cookie);
 if(count<0){*read=0;return 1;}
 auto n=(std::min)(static_cast<std::size_t>(count),input.data.size()-input.offset);
 for(std::size_t i=0;i<n;++i)buffer[i]=static_cast<BYTE>(input.data[input.offset+i]);
 input.offset+=n;*read=static_cast<LONG>(n);return 0;
}
bool showNativeRtf(HWND hwnd){
 if(highContrast||detail.markupTruncated||detail.htmlMarkup||!dk::safeTextRtf(detail.markup))return false;
 // Keep the system DLL resident for the lifetime of the process.
 static HMODULE module=LoadLibraryExW(L"Msftedit.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!module)return false;
 if(!createPreviewHost(hwnd))return false;
 auto edit=CreateWindowExW(0,L"RICHEDIT50W",L"",WS_CHILD|ES_MULTILINE|ES_AUTOVSCROLL|ES_NOOLEDRAGDROP|WS_TABSTOP,0,0,1,1,previewHost,reinterpret_cast<HMENU>(static_cast<INT_PTR>(previewEditId)),GetModuleHandleW(nullptr),nullptr);
 if(!edit)return false;
 SendMessageW(edit,EM_AUTOURLDETECT,FALSE,0);
 // The document's default background is the transparent host key.
 applyPreviewColors(hwnd);SendMessageW(edit,EM_SETBKGNDCOLOR,FALSE,previewKey);
 RtfInput input{detail.markup};EDITSTREAM stream{};
 stream.dwCookie=reinterpret_cast<DWORD_PTR>(&input);stream.pfnCallback=readRtf;
 SendMessageW(edit,EM_STREAMIN,SF_RTF,reinterpret_cast<LPARAM>(&stream));
 if(stream.dwError||input.offset!=input.data.size()||!GetWindowTextLengthW(edit)){DestroyWindow(edit);return false;}
 SendMessageW(edit,EM_SETREADONLY,TRUE,0);
 SendMessageW(edit,EM_SETSEL,0,0);
 if(!SetWindowSubclass(edit,editKeys,previewEditId,0)){DestroyWindow(edit);return false;}
 previewEdit=edit;previewRich=true;previewScroll=0;SetPropW(hwnd,L"Daste.PreviewEdit",edit);applyPreviewColors(hwnd);placePreview(hwnd);
 return true;
}
bool canReadStyled(){return detail.id&&!detail.truncated&&!detail.markupTruncated&&!detail.text.empty()&&detail.text.size()<=65536&&detail.files.names.empty()&&!detail.image.width&&detail.markup.empty()&&!highContrast;}
bool showStyledReading(HWND hwnd,int mode){
 if(!canReadStyled())return false;
 const auto view=dk::makeReadingView(std::wstring(detail.text.begin(),detail.text.end()),mode==11);
 if(view.text.empty())return false;
 static HMODULE module=LoadLibraryExW(L"Msftedit.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!module||!createPreviewHost(hwnd))return false;
 auto edit=CreateWindowExW(0,L"RICHEDIT50W",L"",WS_CHILD|ES_MULTILINE|ES_AUTOVSCROLL|ES_NOOLEDRAGDROP|WS_TABSTOP,0,0,1,1,previewHost,reinterpret_cast<HMENU>(static_cast<INT_PTR>(previewEditId)),GetModuleHandleW(nullptr),nullptr);
 if(!edit)return false;
 SendMessageW(edit,EM_AUTOURLDETECT,FALSE,0);
 SendMessageW(edit,EM_EXLIMITTEXT,0,1048576);
 if(!SetWindowTextW(edit,view.text.c_str())){DestroyWindow(edit);return false;}
 CHARFORMAT2W base{};base.cbSize=sizeof(base);base.dwMask=CFM_COLOR|CFM_FACE|CFM_SIZE|CFM_BOLD;
 base.crTextColor=winColor(palette.foreground);base.yHeight=220;
 wcscpy_s(base.szFaceName,L"Microsoft YaHei");
 SendMessageW(edit,EM_SETCHARFORMAT,SCF_ALL,reinterpret_cast<LPARAM>(&base));
 for(const auto& span:view.spans){
  CHARFORMAT2W fmt{};fmt.cbSize=sizeof(fmt);
  if(span.style==dk::ReadingStyle::heading){fmt.dwMask=CFM_BOLD|CFM_SIZE;fmt.dwEffects=CFE_BOLD;fmt.yHeight=span.level==1?340:span.level==2?280:240;}
  else if(span.style==dk::ReadingStyle::code){fmt.dwMask=CFM_FACE|CFM_SIZE;fmt.yHeight=210;wcscpy_s(fmt.szFaceName,L"Consolas");}
  else {fmt.dwMask=CFM_COLOR;fmt.crTextColor=winColor(span.style==dk::ReadingStyle::comment?(darkAppearance?0x86b58a:0x39744a):(darkAppearance?0xc5a6ff:0x7041a6));}
  SendMessageW(edit,EM_SETSEL,span.start,span.start+span.length);
  SendMessageW(edit,EM_SETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&fmt));
 }
 SendMessageW(edit,EM_SETREADONLY,TRUE,0);SendMessageW(edit,EM_SETSEL,0,0);
 if(!SetWindowSubclass(edit,editKeys,previewEditId,0)){DestroyWindow(edit);return false;}
 if(previewEdit)DestroyWindow(previewEdit);
 previewEdit=edit;previewRich=true;readingMode=mode;previewScroll=0;
 SetPropW(hwnd,L"Daste.PreviewEdit",edit);SetPropW(hwnd,L"Daste.ReadingMode",reinterpret_cast<HANDLE>(INT_PTR(mode)));
 applyPreviewColors(hwnd);placePreview(hwnd);SetFocus(edit);return true;
}
void showPreviewText(HWND hwnd){
 if(detail.image.width)return;
 if(detail.files.names.empty()&&showNativeRtf(hwnd))return;
 std::wstring content;
 if(!detail.files.names.empty()){
   content=tr(L"Stored file paths (not opened)");content+=L"\r\n\r\n";
   for(const auto& name:detail.files.names){content+=std::wstring(name.begin(),name.end());content+=L"\r\n";}
   if(detail.files.truncated)content+=tr(L"[File list limited to 128 entries]");
 }else if(!detail.text.empty())content.assign(detail.text.begin(),detail.text.end());
 else if(!detail.markup.empty()){
   auto readable=detail.htmlMarkup&&!detail.markupTruncated?dk::readableHtml(detail.markup):std::string{};
   if(!readable.empty()){content=tr(L"HTML text preview");content+=L"\r\n\r\n";content+=wide(readable);}
   else{content=tr(L"Stored markup - plain text only");content+=L"\r\n\r\n";content+=wide(detail.markup);}
 }
 else if(detail.summary=="[OLE metadata only]")content=language?L"此条目仅保存了 OLE 管理信息，没有可显示的内容。请在源应用中重新复制对象。":L"Only OLE metadata was saved. Copy the object again in the source application.";
 else content=wide(detail.summary);
 if(detail.truncated){content+=L"\r\n\r\n";content+=tr(L"[Preview limited to first 64 KiB]");}
 if(content.empty())content=tr(L"No stored text preview");
 content=dk::previewNewlines(content);
 if(!createPreviewHost(hwnd))return;
 previewEdit=CreateWindowExW(0,L"EDIT",content.c_str(),WS_CHILD|ES_MULTILINE|ES_AUTOVSCROLL|ES_READONLY|WS_TABSTOP,0,0,1,1,previewHost,reinterpret_cast<HMENU>(static_cast<INT_PTR>(previewEditId)),GetModuleHandleW(nullptr),nullptr);
 if(previewEdit){SendMessageW(previewEdit,EM_SETLIMITTEXT,1048576,0);if(!SetWindowSubclass(previewEdit,editKeys,previewEditId,0)){DestroyWindow(previewEdit);previewEdit=nullptr;return;}rebuildPreviewFont(GetDpiForWindow(hwnd));int tab=16;SendMessageW(previewEdit,EM_SETTABSTOPS,1,reinterpret_cast<LPARAM>(&tab));previewScroll=0;SetPropW(hwnd,L"Daste.PreviewEdit",previewEdit);applyPreviewColors(hwnd);placePreview(hwnd);}
}
bool canEditPreview(){return !archivePreview&&previewEdit&&detail.id&&!detail.truncated&&!detail.markupTruncated&&detail.files.names.empty()&&!detail.image.width&&(previewRich||!detail.text.empty()||(!detail.markup.empty()&&detail.htmlMarkup));}
bool previewEnabled(int action){
 if(previewSave.valid())return false;
 switch(action){case 0:return true;case 1:return !previewEditing&&canEditPreview();case 2:return previewEdit&&previewEditing;case 3:return previewEdit&&previewEditing&&previewCanOverwrite;case 4:return previewEdit!=nullptr;default:return false;}
}
const wchar_t* previewLabel(int action,bool compact=false){
 switch(action){
 case 0:return tr(L"Back to history");
 case 1:return language?L"\u7f16\u8f91":L"Edit";
 case 2:return language?L"\u53e6\u5b58\u4e3a\u65b0":compact?L"Save new":L"Save as new";
 case 3:return language?(compact?L"\u8986\u76d6":L"\u8986\u76d6\u539f\u6761\u76ee"):L"Overwrite";
 case 4:return language?(compact?L"\u590d\u5236":L"\u590d\u5236\u9009\u4e2d"):compact?L"Copy":L"Copy selection";
 default:return L"";
 }
}
struct PreviewRtfOutput {std::string data;};
DWORD CALLBACK writePreviewRtf(DWORD_PTR cookie,LPBYTE buffer,LONG count,LONG* written){
 auto& out=*reinterpret_cast<PreviewRtfOutput*>(cookie);
 *written=0;if(count<0||out.data.size()+size_t(count)>4194304)return 1;
 try{out.data.append(reinterpret_cast<const char*>(buffer),size_t(count));*written=count;return 0;}catch(...){return 1;}
}
bool transformPreviewSelection(HWND hwnd,int action){
 // Plain text only: RichEdit replacements could flatten mixed formatting.
 if(!previewing||!previewEditing||previewRich||!previewEdit||action<5||action>10||composing(previewEdit))return false;
 DWORD start=0,end=0;SendMessageW(previewEdit,EM_GETSEL,reinterpret_cast<WPARAM>(&start),reinterpret_cast<LPARAM>(&end));
 const int n=GetWindowTextLengthW(previewEdit);
 if(n<=0||n>1048576||start>=end||end>DWORD(n))return false;
 std::wstring value(std::size_t(n)+1,L'\0');const int copied=GetWindowTextW(previewEdit,value.data(),n+1);
 if(copied!=n)return false;
 auto part=std::wstring_view(value).substr(start,end-start);
 std::wstring transformed;
 if(action>=9){
  if(!dk::formatJsonText(part,action==9,transformed)||transformed.size()>1048576-(value.size()-part.size())){
   busy=true;prompt(hwnd,language?L"\u9009\u4e2d\u5185\u5bb9\u4e0d\u662f\u6709\u6548 JSON\uff0c\u6216\u8d85\u51fa\u5904\u7406\u9650\u5236\u3002\u539f\u6587\u672a\u6539\u53d8\u3002":L"Invalid JSON or formatting limit exceeded. The draft is unchanged.",L"Daste",MB_OK|MB_ICONWARNING);busy=false;
   if(previewEdit)SetFocus(previewEdit);return false;
  }
 }else transformed=dk::transformSelection(part,static_cast<dk::TextTransform>(action));
 if(transformed==part)return false;
 SetFocus(previewEdit);
 SendMessageW(previewEdit,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(transformed.c_str()));
 SendMessageW(previewEdit,EM_SETSEL,start,start+transformed.size());
 SendMessageW(previewEdit,EM_SETMODIFY,TRUE,0);
 InvalidateRect(hwnd,nullptr,FALSE);return true;
}
bool aiField(HWND hwnd,const wchar_t* title,const wchar_t* hint,std::wstring& value,unsigned limit,bool password=false){
 dk::NameDialog d{title,title,hint,tr(L"Apply"),tr(L"Cancel"),value,palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 d.maxLength=limit;d.password=password;d.allowEmpty=password;
 if(!d.run(hwnd))return false;
 value=std::move(d.value);return true;
}
void configureAi(HWND hwnd){
 if(aiJob)return;
 dk::AiConfig next=aiConfig;
 busy=true;
 if(next.endpoint.empty())next.endpoint=L"https://api.openai.com/v1/chat/completions";
 if(next.model.empty())next.model=L"gpt-4o-mini";
 bool ok=aiField(hwnd,L"AI endpoint",L"HTTPS URL ending in /chat/completions",next.endpoint,1024);
 dk::AiEndpoint ep;
 if(ok&&!dk::parseAiEndpoint(next.endpoint,ep)){prompt(hwnd,L"Invalid HTTPS Chat Completions endpoint.",L"Daste",MB_OK|MB_ICONWARNING);ok=false;}
 if(ok)ok=aiField(hwnd,L"AI model",L"Use the exact model ID from your provider.",next.model,128)&&dk::aiModelValid(next.model);
 if(ok)ok=aiField(hwnd,L"AI API key",L"Session only; empty if your endpoint requires no key.",next.key,512,true)&&dk::aiKeyValid(next.key);
 if(ok){aiConfig.clear();aiConfig=next;prompt(hwnd,language?L"AI \u5df2\u914d\u7f6e\uff0c\u4ec5\u672c\u6b21\u8fd0\u884c\u751f\u6548\u3002":L"AI configured for this session only.",L"Daste",MB_OK);}
 busy=false;if(previewEdit)SetFocus(previewEdit);
}
void startPreviewAi(HWND hwnd,int operation){
 if(!previewEdit||previewRich||readingMode||aiJob||!aiConfig.ready()||composing(previewEdit)||!sameDatabase())return;
 DWORD start=0,end=0;SendMessageW(previewEdit,EM_GETSEL,reinterpret_cast<WPARAM>(&start),reinterpret_cast<LPARAM>(&end));
 const int n=GetWindowTextLengthW(previewEdit);
 if(n<=0||n>1048576||start>=end||end>DWORD(n)||end-start>8192)return;
 std::wstring value(std::size_t(n)+1,L'\0');if(GetWindowTextW(previewEdit,value.data(),n+1)!=n)return;
 auto selected=value.substr(start,end-start);
 dk::AiEndpoint ep;if(!dk::parseAiEndpoint(aiConfig.endpoint,ep))return;
 std::wstring message=language?L"\u4ec5\u53d1\u9001\u9009\u4e2d\u6587\u5b57\u81f3\u4ee5\u4e0b\u670d\u52a1\uff1f\u670d\u52a1\u5546\u53ef\u80fd\u4fdd\u7559\u5185\u5bb9\u5e76\u6536\u8d39\u3002":L"Send only the selected text to this service? The provider may retain it and charge for the request.";
 message+=L"\r\n\r\n"+ep.host+L":"+std::to_wstring(ep.port)+L"\r\n"+aiConfig.model+L"\r\n"+std::to_wstring(selected.size())+L" UTF-16 units";
 busy=true;const bool approved=prompt(hwnd,message.c_str(),L"Daste AI",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES;busy=false;
 if(!approved)return;
 aiJob=dk::startAiText(aiConfig,std::move(selected),operation);
 if(aiJob){aiSource=detail.id;SetPropW(hwnd,L"Daste.AiPending",reinterpret_cast<HANDLE>(1));if(!SetTimer(hwnd,aiResultTimer,150,nullptr)){aiSource=0;aiJob.reset();RemovePropW(hwnd,L"Daste.AiPending");}}
 InvalidateRect(hwnd,nullptr,FALSE);
}
bool startPreviewWrite(HWND hwnd,std::int64_t source,const std::wstring& value,const std::string& rtf,bool overwrite,bool closeOnSuccess,bool aiResult);
void completePreviewAi(HWND hwnd){
 if(!aiJob){KillTimer(hwnd,aiResultTimer);return;}
 if(busy||modalDepth)return;
 dk::AiResult result;
 {std::lock_guard<std::mutex> lock(aiJob->mutex);if(!aiJob->done)return;result=std::move(aiJob->result);}
 aiJob.reset();KillTimer(hwnd,aiResultTimer);RemovePropW(hwnd,L"Daste.AiPending");
 auto source=aiSource;aiSource=0;
 if(!source||!previewing||detail.id!=source||!IsWindowVisible(hwnd)||!sameDatabase())return;
 busy=true;
 if(result.text.empty()){
  auto message=L"AI request failed or returned unsupported content. HTTP status: "+std::to_wstring(result.status);
  prompt(hwnd,message.c_str(),L"Daste AI",MB_OK|MB_ICONWARNING);
 }else{
  dk::NameDialog review{L"Daste AI",language?L"\u68c0\u67e5 AI \u7ed3\u679c":L"Review AI result",language?L"\u4ec5\u53e6\u5b58\u65b0\u6761\u76ee\uff0c\u4e0d\u8986\u76d6\u539f\u6587\u3002":L"Save as a new clip only; the original stays unchanged.",language?L"\u53e6\u5b58":L"Save new",tr(L"Cancel"),dk::previewNewlines(result.text),palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
  review.multiline=true;review.preserveWhitespace=true;review.maxLength=16384;
  if(review.run(hwnd)&&sameDatabase()){
   if(!startPreviewWrite(hwnd,source,review.value,{},false,false,true))
    prompt(hwnd,L"Could not start the background save. Your AI result is still available for review.",L"Daste",MB_OK|MB_ICONWARNING);
   else return;
  }
 }
 busy=false;if(previewEdit)SetFocus(previewEdit);InvalidateRect(hwnd,nullptr,FALSE);
}
void finishPreviewSave(HWND hwnd,std::int64_t saved,std::int64_t backupId,bool conflict,
                      bool closeOnSuccess=true,bool aiResult=false,bool wasEditing=true){
 if(!saved){
  if(previewEdit)SendMessageW(previewEdit,EM_SETREADONLY,wasEditing?FALSE:TRUE,0);
  if(conflict){previewCanOverwrite=false;SetPropW(hwnd,L"Daste.PreviewCanOverwrite",reinterpret_cast<HANDLE>(INT_PTR(0)));refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
  SetPropW(hwnd,L"Daste.PreviewSaveFailed",reinterpret_cast<HANDLE>(INT_PTR(conflict?2:1)));
  busy=true;
  prompt(hwnd,conflict?(language?L"\u539f\u6761\u76ee\u5df2\u53d8\u66f4\uff0c\u65e0\u6cd5\u8986\u76d6\u3002\u8349\u7a3f\u5df2\u4fdd\u7559\uff0c\u53ef\u53e6\u5b58\u4e3a\u65b0\u6761\u76ee\u3002":L"The original clip changed or is unavailable. Your draft is retained; save it as a new clip."):(language?L"\u4fdd\u5b58\u5931\u8d25\uff0c\u8349\u7a3f\u5df2\u4fdd\u7559\u3002":L"Save failed. Your draft is retained."),L"Daste",MB_OK|MB_ICONWARNING);
  busy=false;if(wasEditing&&previewEdit)SetFocus(previewEdit);return;
 }
 RemovePropW(hwnd,L"Daste.PreviewSaveFailed");
 SetPropW(hwnd,L"Daste.PreviewSavedId",reinterpret_cast<HANDLE>(INT_PTR(saved)));
 SetPropW(hwnd,L"Daste.PreviewBackupId",reinterpret_cast<HANDLE>(INT_PTR(backupId)));
 if(aiResult){
  historyDirty=true;SetPropW(hwnd,L"Daste.AiSavedId",reinterpret_cast<HANDLE>(INT_PTR(saved)));
  if(previewEdit)SendMessageW(previewEdit,EM_SETREADONLY,wasEditing?FALSE:TRUE,0);
  busy=true;prompt(hwnd,language?L"\u5df2\u53e6\u5b58\u65b0\u6761\u76ee\u3002":L"Saved as a new clip.",L"Daste AI",MB_OK);busy=false;
  if(wasEditing&&previewEdit)SetFocus(previewEdit);return;
 }
 if(closeOnSuccess){closePreview(hwnd);cursors.assign(1,0);requestPage(hwnd);}
}
void completePreviewSave(HWND hwnd){
 if(!previewSave.valid()||previewSave.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
 KillTimer(hwnd,previewSaveTimer);
 dk::PreviewOverwriteResult result;try{result=previewSave.get();}catch(...){}
 const auto source=previewSaveSource;previewSaveSource=0;
 const auto savedPath=std::move(previewSavePath);previewSavePath.clear();
 const bool wasEditing=previewSaveWasEditing,closeOnSuccess=previewSaveCloseOnSuccess,aiResult=previewSaveAiResult,isNew=previewSaveIsNew;
 previewSaveWasEditing=true;previewSaveCloseOnSuccess=true;previewSaveAiResult=false;previewSaveIsNew=false;
 RemovePropW(hwnd,L"Daste.PreviewSavePending");busy=false;
 if(result.saved&&isNew&&path==savedPath&&sameDatabase()){
  if(!nativeTrial)dk::panel::engineCompatibility().previewCreated(result.saved,result.crc);
 }
 if(!previewing||!previewEdit||(!wasEditing&&!aiResult)||detail.id!=source||path!=savedPath||!sameDatabase()){
  if(previewEdit)SendMessageW(previewEdit,EM_SETREADONLY,wasEditing?FALSE:TRUE,0);
  historyDirty=true;InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 finishPreviewSave(hwnd,result.saved,result.backup,result.conflict,closeOnSuccess,aiResult,wasEditing);
}
bool startPreviewWrite(HWND hwnd,std::int64_t source,const std::wstring& value,const std::string& rtf,
                      bool overwrite,bool closeOnSuccess,bool aiResult){
 if(databaseTaskGate.occupied()||!sameDatabase()||!previewEdit||source<=0||source!=detail.id||
    value.empty()||value.size()>1048576||rtf.size()>4194304)return false;
 try{
  // MFC format preparation and CRC stay on their owning UI thread. The
  // immutable request and independent SQLite transaction run in the worker.
  auto revision=overwrite?detail.revision:dk::PreviewSnapshot{};
  auto prepared=nativeTrial?nativeTrial->prepareEdit(source,std::u16string(value.begin(),value.end()),rtf,revision):dk::panel::prepareHistoryEdit(source,value,rtf,revision);
  if(!prepared)return false;
  auto request=std::move(*prepared);
  if(dk::panel::nativeProfile())request.updateDescription=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeUpdateDescription",1)!=0;
  previewSavePath=path;previewSaveSource=source;
  previewSaveWasEditing=previewEditing;previewSaveCloseOnSuccess=closeOnSuccess;previewSaveAiResult=aiResult;previewSaveIsNew=!overwrite;
  if(!SetTimer(hwnd,previewSaveTimer,50,nullptr)){previewSavePath.clear();previewSaveSource=0;previewSaveCloseOnSuccess=true;previewSaveAiResult=false;previewSaveWasEditing=true;previewSaveIsNew=false;return false;}
  if(!dk::launchBackgroundTask(previewSave,[request=std::move(request),overwrite,dbPath=path,trial=nativeTrial]{
      auto repository=trial?trial->repository():dk::panel::panelBackend().history(dbPath);return repository->saveEdit(request,overwrite);
  })){
   KillTimer(hwnd,previewSaveTimer);previewSavePath.clear();previewSaveSource=0;
   previewSaveCloseOnSuccess=true;previewSaveAiResult=false;previewSaveWasEditing=true;previewSaveIsNew=false;return false;
  }
  busy=true;SendMessageW(previewEdit,EM_SETREADONLY,TRUE,0);
  SetPropW(hwnd,L"Daste.PreviewSavePending",reinterpret_cast<HANDLE>(1));
  InvalidateRect(hwnd,nullptr,FALSE);return true;
 }catch(...){dk::panel::discardPanelException();}
 previewSavePath.clear();previewSaveSource=0;previewSaveCloseOnSuccess=true;previewSaveAiResult=false;previewSaveWasEditing=true;previewSaveIsNew=false;
 return false;
}
void previewAction(HWND hwnd,int action){
 if(!previewing||busy)return;
 if(archivePreview&&action!=0&&action!=4&&!(action>=11&&action<=13))return;
 if(action==20){configureAi(hwnd);return;}
 if(action>=21&&action<=24){startPreviewAi(hwnd,action);return;}
 if(action==25){aiConfig.clear();aiSource=0;return;}
 if(action>=11&&action<=13){
  if(previewEditing||!previewEdit)return;
  if(action==13){if(!readingMode)return;destroyPreviewSurface(hwnd);readingMode=0;previewRich=false;showPreviewText(hwnd);if(previewEdit)SetFocus(previewEdit);}
  else if(!showStyledReading(hwnd,action))return;
  refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 if(action>=5&&action<=10){transformPreviewSelection(hwnd,action);return;}
 if(!previewEnabled(action))return;
 if(action==0){
  if(previewEditing&&SendMessageW(previewEdit,EM_GETMODIFY,0,0)){
   busy=true;const bool discard=prompt(hwnd,language?L"\u653e\u5f03\u672a\u4fdd\u5b58\u7684\u4fee\u6539\uff1f":L"Discard unsaved changes?",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES;busy=false;
   if(!discard)return;
  }
  closePreview(hwnd);return;
 }
 if(action==1&&canEditPreview()&&!previewEditing){
  // Derived styled text is never an editable source or persisted as RTF.
  if(readingMode){destroyPreviewSurface(hwnd);readingMode=0;previewRich=false;showPreviewText(hwnd);if(!canEditPreview())return;}
  previewCanOverwrite=sameDatabase()&&detail.revision.overwriteAllowed(previewRich);
  previewEditing=true;SendMessageW(previewEdit,EM_SETREADONLY,FALSE,0);SendMessageW(previewEdit,EM_SETMODIFY,FALSE,0);
  if(previewRich)SendMessageW(previewEdit,EM_EXLIMITTEXT,0,1048576);
  SetPropW(hwnd,L"Daste.PreviewEditing",reinterpret_cast<HANDLE>(INT_PTR(1)));
  SetPropW(hwnd,L"Daste.PreviewCanOverwrite",reinterpret_cast<HANDLE>(INT_PTR(previewCanOverwrite?1:0)));
  previewHover=-1;refreshAccess(hwnd);
  RemovePropW(hwnd,L"Daste.PreviewSaveFailed");
  SetFocus(previewEdit);applyPreviewColors(hwnd);RedrawWindow(previewHost,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 if(action==4&&previewEdit){SetFocus(previewEdit);SendMessageW(previewEdit,WM_COPY,0,0);return;}
 if((action!=2&&action!=3)||!previewEditing||!sameDatabase()||(action==3&&!previewCanOverwrite))return;
 if(action==3){
  busy=true;const bool yes=prompt(hwnd,language?L"\u8986\u76d6\u539f\u6761\u76ee\uff1f\n\u539f\u5185\u5bb9\u5c06\u4fdd\u5b58\u4e3a\u6536\u85cf\u5907\u4efd\u3002":L"Overwrite the original clip?\nThe original content will be kept as a protected favorite backup.",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES;busy=false;if(!yes)return;
 }
 const int n=GetWindowTextLengthW(previewEdit);
 if(n<=0||n>1048576)return;
 std::wstring value(size_t(n)+1,L'\0');const int copied=GetWindowTextW(previewEdit,value.data(),n+1);value.resize(size_t(copied));
 PreviewRtfOutput out;
 if(previewRich){EDITSTREAM stream{};stream.dwCookie=reinterpret_cast<DWORD_PTR>(&out);stream.pfnCallback=writePreviewRtf;SendMessageW(previewEdit,EM_STREAMOUT,SF_RTF,reinterpret_cast<LPARAM>(&stream));if(stream.dwError||out.data.empty())return;}
 if(!startPreviewWrite(hwnd,detail.id,value,out.data,action==3,true,false))
  finishPreviewSave(hwnd,0,0,false,true,false,true);
 return;
}

void previewTextMenu(HWND owner,POINT point){
 if(!owner||!previewing||!previewEdit||busy)return;
 DWORD a=0,b=0;SendMessageW(previewEdit,EM_GETSEL,reinterpret_cast<WPARAM>(&a),reinterpret_cast<LPARAM>(&b));
 const bool selected=a<b;
 const bool transform=previewEditing&&!previewRich&&selected;
 HMENU menu=CreatePopupMenu();if(!menu)return;
 auto add=[&](int id,const wchar_t* zh,const wchar_t* en,bool enabled){AppendMenuW(menu,MF_STRING|(enabled?0:MF_GRAYED),id,language?zh:en);};
 add(1,L"\u590d\u5236\u9009\u4e2d",L"Copy selection",selected);
 add(2,L"\u5168\u9009",L"Select all",true);
 if(!previewEditing&&canReadStyled()){
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  add(11,L"Markdown \u9884\u89c8",L"Markdown reading view",readingMode!=11);
  add(12,L"\u4ee3\u7801\u9ad8\u4eae",L"Code highlighting",readingMode!=12);
  add(13,L"\u539f\u59cb\u6587\u672c",L"Original text",readingMode!=0);
 }
 if(previewEditing){
  add(3,L"\u64a4\u9500",L"Undo",SendMessageW(previewEdit,EM_CANUNDO,0,0)!=0);
  add(4,L"\u7c98\u8d34",L"Paste",IsClipboardFormatAvailable(CF_UNICODETEXT)!=FALSE);
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  add(5,L"\u53bb\u9664\u9996\u5c3e\u7a7a\u767d",L"Trim selected whitespace",transform);
  add(6,L"\u82f1\u6587\u8f6c\u5927\u5199",L"Uppercase selection",transform);
  add(7,L"\u82f1\u6587\u8f6c\u5c0f\u5199",L"Lowercase selection",transform);
  add(8,L"\u906e\u853d\u9009\u4e2d\u6570\u5b57",L"Mask selected digits",transform);
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  add(9,L"JSON \u683c\u5f0f\u5316",L"Format selected JSON",transform);
  add(10,L"JSON \u538b\u7f29",L"Minify selected JSON",transform);
 }
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 add(20,L"AI \u63a5\u53e3\u914d\u7f6e",L"Configure AI (session only)",!archivePreview&&!aiJob);
 const bool aiAvailable=!archivePreview&&selected&&!previewRich&&!readingMode&&aiConfig.ready()&&!aiJob&&b-a<=8192;
 add(21,L"AI \u603b\u7ed3\u9009\u4e2d\u5185\u5bb9",L"AI: summarize selection",aiAvailable);
 add(22,L"AI \u7ffb\u8bd1\u4e3a\u4e2d\u6587",L"AI: translate to Chinese",aiAvailable);
 add(23,L"AI \u7ffb\u8bd1\u4e3a\u82f1\u6587",L"AI: translate to English",aiAvailable);
 add(24,L"AI \u6da6\u8272\u9009\u4e2d\u5185\u5bb9",L"AI: polish selection",aiAvailable);
 add(25,L"\u6e05\u9664 AI \u914d\u7f6e",L"Clear AI configuration / discard result",!archivePreview&&(aiConfig.ready()||bool(aiJob)));
 busy=true;const auto choice=styledMenu(owner,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,point.x,point.y,0,owner,nullptr);busy=false;DestroyMenu(menu);
 if(!previewEdit||!previewing)return;
 SetFocus(previewEdit);
 switch(choice){
 case 1:if(selected)SendMessageW(previewEdit,WM_COPY,0,0);break;
 case 2:SendMessageW(previewEdit,EM_SETSEL,0,-1);break;
 case 3:if(previewEditing)SendMessageW(previewEdit,WM_UNDO,0,0);break;
 case 4:if(previewEditing)SendMessageW(previewEdit,WM_PASTE,0,0);break;
 default:if((choice>=5&&choice<=13)||(choice>=20&&choice<=25))previewAction(owner,int(choice));break;
 }
}
COLORREF winColor(std::uint32_t c){return RGB((c>>16)&255,(c>>8)&255,c&255);}
LARGE_INTEGER activationStart{};
bool activationPending=false,activationWarm=false;
void startActivationSample(bool warm){activationWarm=warm;activationPending=QueryPerformanceCounter(&activationStart)!=FALSE;}
void finishActivationSample(HWND hwnd){
 if(!activationPending)return;activationPending=false;LARGE_INTEGER now{},freq{};
 if(!QueryPerformanceCounter(&now)||!QueryPerformanceFrequency(&freq)||freq.QuadPart<=0)return;
 const auto us=static_cast<UINT_PTR>((std::max)(1LL,(now.QuadPart-activationStart.QuadPart)*1000000/freq.QuadPart));
 SetPropW(hwnd,activationWarm?L"Daste.WarmFirstPresentUs":L"Daste.ColdFirstPresentUs",reinterpret_cast<HANDLE>(us));
}
struct PanelPaintSample {
 HWND hwnd;LARGE_INTEGER begin{},frequency{};
 explicit PanelPaintSample(HWND h):hwnd(h){QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&begin);}
 ~PanelPaintSample(){
  LARGE_INTEGER end{};if(frequency.QuadPart<=0||!QueryPerformanceCounter(&end))return;
  const auto elapsed=(end.QuadPart-begin.QuadPart)*1000000/frequency.QuadPart;
  const auto micros=static_cast<UINT_PTR>((std::max)(1LL,elapsed));
  const auto count=reinterpret_cast<UINT_PTR>(GetPropW(hwnd,L"Daste.PaintCount"));
  const auto peak=reinterpret_cast<UINT_PTR>(GetPropW(hwnd,L"Daste.PaintPeakUs"));
  SetPropW(hwnd,L"Daste.PaintLastUs",reinterpret_cast<HANDLE>(micros));
  SetPropW(hwnd,L"Daste.PaintPeakUs",reinterpret_cast<HANDLE>((std::max)(peak,micros)));
  SetPropW(hwnd,L"Daste.PaintCount",reinterpret_cast<HANDLE>(count+1));
 }
};
HRESULT presentPanel(HWND hwnd){
 const auto hr=renderer.end();
 if(SUCCEEDED(hr)){
   resetFrameRecovery(hwnd);
   SetPropW(hwnd,L"Daste.FrameRecovery",reinterpret_cast<HANDLE>(UINT_PTR(1)));
   SetPropW(hwnd,L"Daste.RenderGeneration",reinterpret_cast<HANDLE>(renderer.targetGeneration()));
   SetPropW(hwnd,L"Daste.ResizeCalls",reinterpret_cast<HANDLE>(renderer.resizeCalls()+1));
   SetPropW(hwnd,L"Daste.ResizeSkipped",reinterpret_cast<HANDLE>(renderer.resizeSkipped()+1));
   SetPropW(hwnd,L"Daste.DpiCalls",reinterpret_cast<HANDLE>(renderer.dpiCalls()+1));
   SetPropW(hwnd,L"Daste.DpiSkipped",reinterpret_cast<HANDLE>(renderer.dpiSkipped()+1));
   if(IsWindowVisible(hwnd))finishActivationSample(hwnd);
   SetPropW(hwnd,L"Daste.HdrRequested",reinterpret_cast<HANDLE>(INT_PTR(renderer.hdrRequested()?2:1)));
   SetPropW(hwnd,L"Daste.HdrOutput",reinterpret_cast<HANDLE>(INT_PTR(renderer.hdrActive()?2:1)));
   SetPropW(hwnd,L"Daste.HdrWhiteLevel",reinterpret_cast<HANDLE>(UINT_PTR(renderer.hdrWhiteLevel()+1)));
   SetPropW(hwnd,L"Daste.BodyLayoutHits",reinterpret_cast<HANDLE>(renderer.bodyCacheHits()+1));
   SetPropW(hwnd,L"Daste.BodyLayoutMisses",reinterpret_cast<HANDLE>(renderer.bodyCacheMisses()+1));
   SetPropW(hwnd,L"Daste.BodyLayoutCount",reinterpret_cast<HANDLE>(UINT_PTR(renderer.bodyCacheSize()+1)));
   SetPropW(hwnd,L"Daste.BitmapCacheBytes",reinterpret_cast<HANDLE>(UINT_PTR(renderer.bitmapCacheBytes()+1)));
   SetPropW(hwnd,L"Daste.BitmapCacheCount",reinterpret_cast<HANDLE>(UINT_PTR(renderer.bitmapCacheCount()+1)));
   SetPropW(hwnd,L"Daste.GdiObjects",reinterpret_cast<HANDLE>(UINT_PTR(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)+1)));
   SetPropW(hwnd,L"Daste.UserObjects",reinterpret_cast<HANDLE>(UINT_PTR(GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS)+1)));
   SetPropW(hwnd,L"Daste.HeaderLayoutHits",reinterpret_cast<HANDLE>(renderer.headerCacheHits()+1));
   SetPropW(hwnd,L"Daste.HeaderLayoutMisses",reinterpret_cast<HANDLE>(renderer.headerCacheMisses()+1));
   SetPropW(hwnd,L"Daste.HeaderLayoutCount",reinterpret_cast<HANDLE>(UINT_PTR(renderer.headerCacheSize()+1)));
   int mode=renderer.acrylicActive()?materialMode:0;
   SetPropW(hwnd,L"Daste.LensActive",reinterpret_cast<HANDLE>(INT_PTR(renderer.refracting()?1:0)));
   SetPropW(hwnd,L"Daste.PresentedPreference",reinterpret_cast<HANDLE>(INT_PTR(materialPreference?materialMode+1:1)));
   SetPropW(hwnd,L"Daste.PresentedMaterial",reinterpret_cast<HANDLE>(INT_PTR(mode+1)));
   SetPropW(hwnd,L"Daste.PresentedOpacity",reinterpret_cast<HANDLE>(INT_PTR(renderer.acrylicActive()?acrylicTint+1:101)));
 }
 if(FAILED(hr)){RemovePropW(hwnd,L"Daste.HdrOutput");RemovePropW(hwnd,L"Daste.HdrWhiteLevel");scheduleFrameRecovery(hwnd);}
 scheduleMaterialRetry(hwnd);
 return hr;
}
void loadPersistentGlassParameters(){
 dk::PersistentGlassParameters p;
 p.blur=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteLiveBlur",26));
 p.tint=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteLiveTint",12));
 p.saturation=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteLiveSaturation",100));
 p.brightness=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteLiveBrightness",100));
 p.overlay=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAcrylicTint",12));
 p.color=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteBackgroundColor",-1));
 dk::LiquidGlass::setPersistentParameters(p);
}
void savePersistentGlassParameters(dk::PersistentGlassParameters p){
 dk::panel::PanelProfile::SetProfileLong(L"DasteLiveBlur",p.blur);
 dk::panel::PanelProfile::SetProfileLong(L"DasteLiveTint",p.tint);
 dk::panel::PanelProfile::SetProfileLong(L"DasteLiveSaturation",p.saturation);
 dk::panel::PanelProfile::SetProfileLong(L"DasteLiveBrightness",p.brightness);
 dk::panel::PanelProfile::SetProfileLong(L"DasteAcrylicTint",p.overlay);
}
void applyTheme(HWND hwnd){
 HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
 bool high=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON);highContrast=high;
 darkAppearance=themeMode==2||(themeMode==0&&dk::panel::services().darkSystem());palette=darkAppearance?uiStyle.dark:uiStyle.light;
 if(high){
   auto rgb=[](int i){auto c=GetSysColor(i);return std::uint32_t(GetRValue(c))*65536u+std::uint32_t(GetGValue(c))*256u+GetBValue(c);};
   palette={rgb(COLOR_WINDOW),rgb(COLOR_BTNFACE),rgb(COLOR_HIGHLIGHT),rgb(COLOR_WINDOWTEXT),rgb(COLOR_WINDOWTEXT),rgb(COLOR_WINDOWTEXT),rgb(COLOR_WINDOW),rgb(COLOR_WINDOWTEXT),rgb(COLOR_WINDOWTEXT),rgb(COLOR_HIGHLIGHT),rgb(COLOR_WINDOW)};
 }else palette.selection=accentColors[(std::max)(0,(std::min)(5,accentIndex))];
 SetPropW(hwnd,L"Daste.AccentIndex",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(accentIndex)));
 auto themeRevision=reinterpret_cast<INT_PTR>(GetPropW(hwnd,L"Daste.ThemeRevision"));
 SetPropW(hwnd,L"Daste.ThemeDark",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(darkAppearance?1:0)));
 SetPropW(hwnd,L"Daste.ThemeRevision",reinterpret_cast<HANDLE>(themeRevision+1));
 BOOL dwmDark=darkAppearance?TRUE:FALSE;DwmSetWindowAttribute(hwnd,20,&dwmDark,sizeof(dwmDark));
 auto live=dk::LiquidGlass::persistentParameters();live.overlay=acrylicTint;live.color=backgroundColor;
 dk::LiquidGlass::setPersistentParameters(live);
 renderer.tint(acrylicTint);
 renderer.acrylicParameters(backgroundColor<0?palette.bg:static_cast<UINT32>(backgroundColor),systemAcrylicTint,systemAcrylicLuminosity);
 renderer.material(materialPreference&&!high&&dk::AcrylicLayer::allowed(),darkAppearance,materialMode);
 if(readingMode&&previewEdit&&!previewEditing){
   const auto mode=readingMode;
   if(high||!showStyledReading(hwnd,mode)){destroyPreviewSurface(hwnd);readingMode=0;previewRich=false;showPreviewText(hwnd);}
 }else if(previewRich&&high&&previewEdit&&!previewEditing){destroyPreviewSurface(hwnd);previewRich=false;showPreviewText(hwnd);}
 if(previewHost)applyPreviewColors(hwnd);
 applySearchColors();
 if(searchBox&&(settingsOpen||boardsOpen||previewing))setSearchVisible(hwnd,false);if(previewEdit)InvalidateRect(previewEdit,nullptr,TRUE);InvalidateRect(hwnd,nullptr,FALSE);
 if(IsWindowVisible(hwnd))refreshVisibleMaterial(hwnd);
}
// Publish a complete validated snapshot only after text formats are ready.
void reloadUiStyle(HWND hwnd,bool initial=false){
 try{
   std::string text;int read=uiWatch.read(text);dk::UiStyle candidate;
   if(read!=1||!dk::parseUiStyle(text,candidate)){
     SetPropW(hwnd,L"Daste.UiConfigState",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(initial&&read==0?1:3)));return;
   }
   if(uiRevision&&text==uiLastText){SetPropW(hwnd,L"Daste.UiConfigState",reinterpret_cast<HANDLE>(2));return;}
   if(!renderer.typography(language==1,candidate)){SetPropW(hwnd,L"Daste.UiConfigState",reinterpret_cast<HANDLE>(3));return;}
   uiStyle=candidate;uiLastText.swap(text);if(++uiRevision==0)++uiRevision;
   layout.outerInset=static_cast<float>(uiStyle.cardInset);layout.cardGap=static_cast<float>(uiStyle.cardGap);
   layout.normalize(clientWidth(hwnd));resetMotion(hwnd);resetVisual(hwnd);resetHover(hwnd);
   rebuildEditFont(hwnd,GetDpiForWindow(hwnd));applyTheme(hwnd);placeSearch(hwnd);placePreview(hwnd);refreshAccess(hwnd);
   SetPropW(hwnd,L"Daste.UiConfigState",reinterpret_cast<HANDLE>(2));
   InvalidateRect(hwnd,nullptr,FALSE);
 }catch(...){SetPropW(hwnd,L"Daste.UiConfigState",reinterpret_cast<HANDLE>(3));}
}
void requestRemoteUi(HWND hwnd,bool manual=false){
 if(!manual&&!remoteAuto)return;
 if(manual){remoteManual=true;SetPropW(hwnd,L"Daste.RemoteManualRequested",reinterpret_cast<HANDLE>(INT_PTR(1)));}
 if(remoteUi.request(remoteHighwater,manual)||remoteUi.pending()){
   remoteStatus=dk::UiRemoteStatus::checking;SetTimer(hwnd,remoteResultTimer,250,nullptr);InvalidateRect(hwnd,nullptr,FALSE);
 }else if(manual){remoteManual=false;remoteStatus=dk::UiRemoteStatus::error;InvalidateRect(hwnd,nullptr,FALSE);}
}
void completeRemoteUi(HWND hwnd){
 if(busy||resizingHeight||drag.armed()||transition.active()||transition.closing()||(searchBox&&(searchImeActive||composing(searchBox)))||(previewEdit&&composing(previewEdit)))return;
 dk::UiRemoteResult result;if(!remoteUi.take(result)){if(!remoteUi.pending())KillTimer(hwnd,remoteResultTimer);return;}
 KillTimer(hwnd,remoteResultTimer);
 bool allowed=remoteAuto||remoteManual;remoteManual=false;
 if(allowed)nativeAvailable=result.nativeVersion;
 remoteStatus=allowed?result.status:dk::UiRemoteStatus::paused;
 if(allowed&&result.status==dk::UiRemoteStatus::ready&&dk::newerUi(result.manifest,remoteHighwater)){
   dk::UiStyle candidate;
   std::string previous=uiLastText;std::string current;
   if(dk::readUiFile(dk::uiDirectory()+L"Daste.ui.json",current))previous.swap(current);
   if(dk::parseUiStyle(result.bytes,candidate)&&dk::installUiBundle(dk::uiDirectory(),result,previous)){
     reloadUiStyle(hwnd);
     if(uiLastText==result.bytes){
       remoteHighwater=result.manifest.revision;dk::panel::PanelProfile::SetProfileLong(L"DasteUiRemoteRevision29",remoteHighwater);remoteStatus=dk::UiRemoteStatus::applied;
     }else{
       dk::rollbackUiBundle(dk::uiDirectory());reloadUiStyle(hwnd);remoteStatus=dk::UiRemoteStatus::error;
     }
   }else remoteStatus=dk::UiRemoteStatus::error;
 }else if(allowed&&result.status==dk::UiRemoteStatus::ready)remoteStatus=dk::UiRemoteStatus::current;
 InvalidateRect(hwnd,nullptr,FALSE);refreshAccess(hwnd);
}
std::wstring nativeStatusText(){
 if(nativeAvailable>dk::programVersion)return std::wstring(tr(L"Program update available"))+L" Alpha "+std::to_wstring(nativeAvailable);
 if(nativeAvailable<=0)return tr(L"Program version not verified");
 return tr(L"Program up to date");
}
const wchar_t* remoteStatusText(){
 switch(remoteStatus){case dk::UiRemoteStatus::checking:return tr(L"Checking updates");case dk::UiRemoteStatus::current:return tr(L"UI up to date");case dk::UiRemoteStatus::applied:return tr(L"UI updated");case dk::UiRemoteStatus::error:return tr(L"Update failed");case dk::UiRemoteStatus::rolledBack:return tr(L"Rolled back");case dk::UiRemoteStatus::paused:return tr(L"Paused");default:return tr(L"Check updates");}
}
const wchar_t* updateActionName(int i){
 const wchar_t* names[]={L"Back",L"Check updates",L"Download and install",L"Automatic UI updates",L"Restore previous UI",L"Open GitHub Releases"};return tr(names[i]);
}
struct UpdateGeometry {
 float left,right,top,cardTop,cardBottom,buttonTop,row;
 UpdateGeometry(float w,float h){
   left=(std::max)(16.f,(w-720.f)/2);right=w-left;
   top=dk::PanelGeometry(w,h).cardTop;
   cardTop=top+30;
   cardBottom=cardTop+(std::max)(45.f,(std::min)(68.f,h-top-96.f));
   buttonTop=cardBottom+8;
   row=(std::max)(20.f,(std::min)(32.f,(h-buttonTop-14.f)/2));
 }
 dk::PanelRect action(int i)const{
   if(i==0)return {right-76,top,right,top+25};
   const int columns=i<=2?2:3,index=i<=2?i-1:i-3;
   const float width=(right-left-8*(columns-1))/columns;
   const float x=left+index*(width+8),y=buttonTop+(i<=2?0:row+6);
   return {x,y,x+width,y+row};
 }
};
dk::PanelRect updateActionRect(float w,float h,int i){return UpdateGeometry(w,h).action(i);}
void updateCenter(HWND hwnd){updateView=true;updateSelection=nativeAvailable>dk::programVersion?2:1;refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
void updateAction(HWND hwnd,int i){
 if(i<0||i>5)return;
 if(nativeUpdate.running()&&i!=0&&i!=5)return;
 if(nativeUpdate.installing())return;
 if(i==0){updateView=false;refreshAccess(hwnd);}
 else if(i==1)requestRemoteUi(hwnd,true);
 else if(i==2&&nativeAvailable>dk::programVersion){
   if(dk::panel::nativeProfile()&&!dk::panel::services().allowsPersistentNativeSync()){prompt(hwnd,L"Review profiles cannot update the installed application.",L"Daste",MB_OK);return;}
   if(prompt(hwnd,tr(L"Download the new version and restart automatically after verification?"),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
   if(!SetTimer(hwnd,nativeUpdateTimer,33,nullptr))return;
   if(!nativeUpdate.start(nativeAvailable,host,language!=0)){KillTimer(hwnd,nativeUpdateTimer);prompt(hwnd,tr(L"Cannot start updater. Use the release page for manual installation."),L"Daste",MB_OK|MB_ICONWARNING);}
   else {updateDisplay=0;refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
 }
 else if(i==3){remoteAuto=!remoteAuto;dk::panel::PanelProfile::SetProfileLong(L"DasteUiAutoUpdate",remoteAuto?1:0);remoteManual=false;
   if(remoteAuto){SetTimer(hwnd,remoteCheckTimer,900000,nullptr);requestRemoteUi(hwnd);}else{KillTimer(hwnd,remoteCheckTimer);remoteStatus=dk::UiRemoteStatus::paused;}}
 else if(i==4){remoteAuto=remoteManual=false;dk::panel::PanelProfile::SetProfileLong(L"DasteUiAutoUpdate",0);KillTimer(hwnd,remoteCheckTimer);
   if(dk::rollbackUiBundle(dk::uiDirectory())){reloadUiStyle(hwnd);remoteStatus=dk::UiRemoteStatus::rolledBack;}else remoteStatus=dk::UiRemoteStatus::error;}
 else if(i==5)ShellExecuteW(hwnd,L"open",L"https://github.com/davidkane0526/Daste/releases",nullptr,nullptr,SW_SHOWNORMAL);
 InvalidateRect(hwnd,nullptr,FALSE);
}
void setFavorite(HWND hwnd,bool forceOn=false){
 if(busy||loading||previewing||layout.selected>=page.rows.size()||!sameDatabase())return;
 auto ids=selectedIds();if(ids.empty())return;
 bool allFavorite=true;for(std::size_t i=0;i<page.rows.size();++i)if(selection.contains(i)&&!page.rows[i].favorite)allFavorite=false;
 if(!startClipMutation(hwnd,dk::ClipMutationKind::favorite,std::move(ids),forceOn||!allFavorite)){
  status=tr(L"Favorites update failed");InvalidateRect(hwnd,nullptr,FALSE);
 }
}
bool nameBoard(HWND hwnd,bool rename,std::wstring& value){
 dk::NameDialog dialog{tr(rename?L"Rename pinboard":L"New pinboard"),tr(L"Pinboard name"),tr(L"Choose a name up to 128 characters."),tr(rename?L"Rename":L"Create"),tr(L"Cancel"),value,palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 if(!dialog.run(hwnd))return false;value=std::move(dialog.value);return true;
}
void createBoard(HWND hwnd){
 if(busy||loading||previewing||!sameDatabase())return;
 busy=true;std::wstring value;bool accepted=false;
 try{accepted=nameBoard(hwnd,false,value);}catch(...){dk::panel::discardPanelException();}
 busy=false;
 if(accepted&&!startClipMutation(hwnd,dk::ClipMutationKind::createBoard,{},false,0,false,std::u16string(value.begin(),value.end()))){
  status=tr(L"Create pinboard failed");InvalidateRect(hwnd,nullptr,FALSE);
 }
}
std::wstring menuTitle(const dk::Board& b){
 auto title=wide(b.title);if(title.empty())title=tr(L"Untitled board");
 for(std::size_t j=0;(j=title.find(L'&',j))!=std::wstring::npos;j+=2)title.insert(j,1,L'&');
 return title;
}
void moveBoard(HWND hwnd,POINT pt){
 if(busy||loading||previewing||layout.selected>=page.rows.size()||!sameDatabase())return;
 auto ids=selectedIds();if(ids.empty())return;auto boards=page.boards;
 HMENU menu=CreatePopupMenu();if(!menu)return;
 AppendMenuW(menu,MF_STRING,1200,tr(L"Ungrouped history"));
 for(std::size_t i=0;i<boards.size();++i)AppendMenuW(menu,MF_STRING,1201+i,menuTitle(boards[i]).c_str());
 busy=true;auto choice=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(choice!=1200&&(choice<1201||choice-1201>=boards.size()))return;
 if(!sameDatabase())return;
 auto dest=choice==1200?-1:boards[choice-1201].id;
 if(!startClipMutation(hwnd,dk::ClipMutationKind::moveBoard,std::move(ids),false,dest)){
  status=tr(L"Move failed");InvalidateRect(hwnd,nullptr,FALSE);
 }
}
void closeSettings(HWND hwnd){
 if(!settingsOpen)return;
 settingsOpen=false;settingsIndexOpen=false;updateView=false;RemovePropW(hwnd,L"Daste.SettingsIndex");resetHover(hwnd);refreshAccess(hwnd);setSearchVisible(hwnd,true);SetFocus(hwnd);if(historyDirty)scheduleHistoryRefresh(hwnd,90);InvalidateRect(hwnd,nullptr,FALSE);
}
const wchar_t* settingName(int i){
 static const wchar_t* names[][8]={
 {L"Theme",L"Language",L"Smooth animations",L"Backdrop material",L"Panel width",L"Thumbnail cache",L"Accent color",L"Background opacity"},
 {L"Panel height",L"Card width",L"Reset layout",L"Display scaling",L"Visible cards",L"Pinned card style"},
 {L"Limit history count",L"Maximum records",L"Expire old clips",L"Retention days",L"Protected favorites",L"Application capture rules",L"Capture settings",L"Statistics"},
 {L"Start with Windows",L"Global hotkeys",L"Clipboard capture",L"Database management",L"Reset appearance",L"Updates",L"Import Ditto favorites and pins",L"More settings"},
 {L"Supported clipboard formats",L"Allow duplicate clips",L"Allow consecutive duplicates",L"Maximum clip size (bytes)",L"Ignore rapid copies (ms)",L"Clipboard save delay (ms)",L"Advanced settings",L"Back to basic settings"},
 {L"Save multi-pastes",L"Reverse multi-paste order",L"Multi-paste separator",L"Clipboard restore delay (ms)",L"Confirm deletion",L"Update time on paste",L"Send paste key delay (ms)",L"Back to basic settings"},
 {L"Primary activation",L"Secondary activation",L"History position shortcuts",L"Text-only paste",L"Save clipboard shortcuts",L"Copy buffer shortcuts",L"Paste on position shortcut",L"Back to basic settings"},
 {L"Total copies",L"Total pastes",L"Session copies",L"Session pastes",L"Stored clips",L"Reset session counters",L"About Daste",L"Back to basic settings"},
 {L"Capture all formats",L"Honor clipboard ignore formats",L"Keep clipboard connected",L"Update description on edit",L"Update order on copy",L"Capture & copy delays (ms)",L"Add file drop on drag",L"Back to more settings"},
 {L"Included applications",L"Excluded applications",L"Regex exclusion rules",L"Ignore bitmap from apps",L"Reset application filters",L"Default copy keys",L"Default paste keys",L"Back to more settings"},
 {L"Text editor path",L"Image editor path",L"RTF editor path",L"Compare application",L"Copy sound file",L"UTF-8 comparison files",L"File debug logging",L"Back to more settings"},
 {L"Move pasted position clips",L"Use selected group for positions",L"First history position",L"Default cut keys",L"Double shortcut timeout (ms)",L"Window activation delay (ms)",L"Send paste on selection",L"Back to advanced settings"},
 {L"Hide on activation shortcut",L"Send paste on selection",L"Confirm deletion",L"Update order on paste",L"Clipboard capture",L"Always show tray icon",L"Startup tooltip",L"Back to advanced settings"},
 {L"Secure sync service",L"Local device name",L"Device preparation",L"Automatic sending",L"Apply received clips to clipboard",L"Local device ID",L"Sync details",L"Back to basic settings"},
 {L"Manage sync devices",L"Add device draft",L"Verify and trust device",L"Rename device draft",L"Revoke trusted device",L"Clear device drafts",L"Device transfer",L"Back to secure sync"},
 {L"Default sync port",L"Apply received clips to clipboard",L"Notify on received clip",L"Append sender device name",L"Log sync errors",L"Received sync clips",L"Sent sync clips",L"Back to secure sync"},
 {L"Active display",L"Advanced color support",L"Advanced color state",L"Display color space",L"Display bit depth",L"SDR reference white",L"Experimental HDR (Alpha / Live Glass)",L"Back to basic settings"}};
 if(dk::panel::nativeProfile()){
  if(settingsPage==enginePage&&i==2)return language?L"捕获期间持续监听剪贴板":L"Listen while capture is enabled";
  if(settingsPage==enginePage&&i==3)return language?L"覆盖编辑后更新条目描述":L"Update description on overwrite";
  if(settingsPage==enginePage&&i==5)return language?L"捕获与复制延迟（毫秒）":L"Capture & copy delays (ms)";
  if(settingsPage==enginePage&&i==6)return language?L"拖出单条内容时导出为文件":L"Export single card as file on drag out";
  if(settingsPage==capturePage&&i==4)return language?L"内容排除规则":L"Content exclusions";
  if(settingsPage==capturePage&&i==5)return language?L"按应用设置复制、剪切和粘贴":L"Copy, cut and paste by app";
  if(settingsPage==capturePage&&i==0)return language?L"剪贴板格式":L"Clipboard formats";
  if(settingsPage==capturePage&&i==6)return language?L"高级捕获设置":L"Advanced capture settings";
  if(settingsPage==systemPage&&i==6)return language?L"合并历史 / 恢复备份":L"Merge history / restore backup";
 }
 return tr(names[settingsPage][i]);
}
int startupState(){return static_cast<int>(dk::panel::backend().startup().state());}
void toggleStartup(HWND hwnd){
 wchar_t debug[4]{};if(GetEnvironmentVariableW(L"DASTE_DEBUG_SESSION",debug,4)==1&&debug[0]==L'1'){prompt(hwnd,tr(L"Startup changes are disabled in debug sessions."),L"Daste",MB_OK);return;}
 auto& startup=dk::panel::backend().startup();const auto state=startup.state();
 if(state==dk::StartupState::otherOrUnavailable&&prompt(hwnd,tr(L"Remove the existing Daste startup entry? Ditto is not affected."),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
 if(startup.setEnabled(state==dk::StartupState::disabled)==dk::StartupChange::failed)prompt(hwnd,tr(L"Could not change startup setting."),L"Daste",MB_OK|MB_ICONWARNING);
}
void resizePanelWidth(HWND hwnd){
 if(transition.active())settleTransition(hwnd);
 MONITORINFO mi{};mi.cbSize=sizeof(mi);if(!GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&mi))return;
 RECT rc{};GetWindowRect(hwnd,&rc);auto area=mi.rcWork;
 int w=static_cast<int>((area.right-area.left)*panelWidthPercent/100);
 w=(std::min)(static_cast<int>(area.right-area.left),(std::max)(w,MulDiv(320,GetDpiForWindow(hwnd),96)));
 int x=area.left+(area.right-area.left-w)/2;
 int h=panelPixels(area,mi.rcMonitor,GetDpiForWindow(hwnd));
 if(SetWindowPos(hwnd,nullptr,x,area.bottom-h,w,h,SWP_NOZORDER|SWP_NOACTIVATE))GetWindowRect(hwnd,&restingRect);
}
void endHeightResize(HWND hwnd){
 if(!resizingHeight)return;resizingHeight=false;
 GetWindowRect(hwnd,&restingRect);
 dk::panel::PanelProfile::SetProfileLong(L"DastePanelHeight",panelHeightDip);
 if(GetCapture()==hwnd)ReleaseCapture();
 InvalidateRect(hwnd,nullptr,FALSE);
}
void updateLanguage(HWND hwnd){
 renderer.typography(language==1,uiStyle);rebuildEditFont(hwnd,GetDpiForWindow(hwnd));
 SendMessageW(searchBox,EM_SETCUEBANNER,FALSE,reinterpret_cast<LPARAM>(L""));
 dk::panel::engineCompatibility().setLanguage(language==1);
 if(host&&IsWindow(host))PostMessageW(host,WM_APP+0x53,0,0);
 refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
}
bool confirmRetention(HWND hwnd){busy=true;bool ok=prompt(hwnd,tr(L"Changing automatic retention may permanently delete unprotected history. Continue?"),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES;busy=false;return ok;}
int nextChoice(int current,const int* values,int count){for(int i=0;i<count;++i)if(values[i]>current)return values[i];return values[0];}
// Only an explicit compatibility action may open the old settings sheet.
bool legacySettingsRequested=false;
void openCoreSettings(HWND hwnd){
 if(!host||!IsWindow(host))return;
 auto owner=host;DestroyWindow(hwnd);
 legacySettingsRequested=true;dk::panel::services().openLegacySettings(owner);legacySettingsRequested=false;
}
bool editRetentionNumber(HWND hwnd,bool days){
 const long current=days?dk::panel::legacyOptions().GetExpiredEntries():dk::panel::legacyOptions().GetMaxEntries();
 dk::NameDialog dialog{tr(days?L"Retention days":L"Maximum records"),tr(days?L"Retention days":L"Maximum records"),tr(L"Enter a positive integer (1-1000000)."),tr(L"Apply"),tr(L"Cancel"),std::to_wstring(current),palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 busy=true;const bool ok=dialog.run(hwnd);busy=false;if(!ok)return false;
 long n=0;for(auto c:dialog.value){if(c<L'0'||c>L'9'||n>100000){prompt(hwnd,tr(L"Enter a positive integer (1-1000000)."),L"Daste",MB_OK);return false;}n=n*10+(c-L'0');}
 if(n<1||n>1000000){prompt(hwnd,tr(L"Enter a positive integer (1-1000000)."),L"Daste",MB_OK);return false;}
 if(n==current)return true;
 if((days?dk::panel::legacyOptions().GetCheckForExpiredEntries():dk::panel::legacyOptions().GetCheckForMaxEntries())&&!confirmRetention(hwnd))return false;
 if(dk::panel::legacyOptions().GetDisableExpireClipsConfig()){prompt(hwnd,tr(L"Retention changes are disabled by configuration."),L"Daste",MB_OK);return false;}
 if(days)dk::panel::legacyOptions().SetExpiredEntries(n);else dk::panel::legacyOptions().SetMaxEntries(n);
 return true;
}
void editCaptureFilter(HWND hwnd,bool exclude){
 auto current=exclude?dk::panel::legacyOptions().GetCopyAppExclude():dk::panel::legacyOptions().GetCopyAppInclude();
 std::wstring value(current.c_str(),current.size());
 dk::NameDialog dialog{tr(exclude?L"Excluded applications":L"Included applications"),tr(exclude?L"Excluded applications":L"Included applications"),tr(L"Separate executable names with semicolons."),tr(L"Apply"),tr(L"Cancel"),value,palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 dialog.allowEmpty=true;dialog.maxLength=2048;
 busy=true;const bool ok=dialog.run(hwnd);busy=false;if(!ok)return;
 std::wstring updated(dialog.value.c_str());if(exclude)dk::panel::legacyOptions().SetCopyAppExclude(updated);else dk::panel::legacyOptions().SetCopyAppInclude(updated);
}
void captureRules(HWND hwnd){
 HMENU menu=CreatePopupMenu();if(!menu)return;
 AppendMenuW(menu,MF_STRING,5600,tr(L"Included applications"));
 AppendMenuW(menu,MF_STRING,5601,tr(L"Excluded applications"));
 AppendMenuW(menu,MF_STRING,5602,tr(L"Reset application filters"));
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING,5603,tr(L"Legacy advanced settings"));
 RECT r{};GetWindowRect(hwnd,&r);busy=true;auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+190,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(id==5600||id==5601)editCaptureFilter(hwnd,id==5601);
 else if(id==5602){dk::panel::legacyOptions().SetCopyAppInclude(L"*");dk::panel::legacyOptions().SetCopyAppExclude(L"");}
 else if(id==5603)openCoreSettings(hwnd);
}
void changePrimaryHotkey(HWND hwnd){
 if(busy)return;
 auto& registry=dk::panel::backend().shortcuts();
 const auto key=registry.binding({dk::ShortcutGroup::primary,0});
 const DWORD presets[]={MAKEWORD(VK_OEM_3,HOTKEYF_CONTROL),MAKEWORD('V',HOTKEYF_CONTROL|HOTKEYF_SHIFT),MAKEWORD('V',HOTKEYF_CONTROL|HOTKEYF_ALT),MAKEWORD('H',HOTKEYF_CONTROL|HOTKEYF_SHIFT),0,MAKEWORD(VK_OEM_3,HOTKEYF_ALT)};
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(int i=0;i<static_cast<int>(std::size(presets));++i){
   auto label=dk::panel::nativeText(registry.describe(presets[i]));
   const bool checked=key.code==presets[i]||(i==0&&key.code==dk::DasteHotkeyManager::physicalGrave);
   AppendMenuW(menu,MF_STRING|(checked?MF_CHECKED:0),3000+i,i==4?tr(L"Disabled"):label.c_str());
 }
 RECT rc{};GetWindowRect(hwnd,&rc);busy=true;
 auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,rc.left+24,rc.top+190,0,hwnd,nullptr);DestroyMenu(menu);
 busy=false;if(selected<3000||selected>3005)return;
 const DWORD proposed=presets[selected-3000];
 const auto result=registry.change({dk::ShortcutGroup::primary,0},proposed);
 if(result.status==dk::ShortcutEditStatus::conflict&&!result.nativeError){prompt(hwnd,tr(L"Shortcut already assigned. No change made."),L"Daste",MB_OK|MB_ICONWARNING);return;}
 if(result.status!=dk::ShortcutEditStatus::applied&&result.status!=dk::ShortcutEditStatus::unchanged){
   const auto failure=result.nativeError;
   std::wstring message=language?L"\u65e0\u6cd5\u6ce8\u518c\u70ed\u952e\uff0c\u4fdd\u7559\u539f\u8bbe\u7f6e\u3002 Windows \u9519\u8bef\u7801\uff1a":L"Shortcut unavailable; previous setting retained. Windows error: ";
   message+=std::to_wstring(failure);
   if(dk::DasteHotkeyManager::classifyFailure(failure)==dk::ShortcutFailure::conflict)message+=language?L"\n\u70ed\u952e\u5df2\u88ab\u5360\u7528\u3002":L"\nShortcut is already owned by another registration.";
   if(dk::DasteHotkeyManager::classifyFailure(failure)==dk::ShortcutFailure::denied)message+=language?L"\n\u7cfb\u7edf\u62d2\u7edd\u5feb\u6377\u952e\u6743\u9650\u3002":L"\nThe system denied shortcut permission.";
   const auto after=registry.binding({dk::ShortcutGroup::primary,0});if(after.code&&!after.report.bound())message+=language?L"\n\u539f\u70ed\u952e\u6682\u65f6\u65e0\u6cd5\u6062\u590d\uff0c\u5c06\u81ea\u52a8\u91cd\u8bd5\u3002":L"\nThe previous shortcut is temporarily unavailable; retry is scheduled.";
   busy=true;prompt(hwnd,message.c_str(),L"Daste",MB_OK|MB_ICONWARNING);busy=false;
 }
 InvalidateRect(hwnd,nullptr,FALSE);
}
void toggleCapture(HWND hwnd){
 if(busy)return;
 const bool enable=!dk::panel::backend().captureControl().requested();busy=true;
 auto message=enable?L"Resume saving new clipboard content on this device?":L"Pause clipboard capture? Existing history is retained.";
 if(prompt(hwnd,tr(message),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES)dk::panel::backend().captureControl().setRequested(enable);
 busy=false;
}
std::wstring pickDittoDatabase(HWND hwnd,bool active=false){
 wchar_t path[32768]{};
 OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=hwnd;
 dialog.lpstrFilter=language==1?L"\u526a\u8d34\u677f\u6570\u636e\u5e93 (*.db;*.sqlite;*.sqlite3)\0*.db;*.sqlite;*.sqlite3\0\u6240\u6709\u6587\u4ef6 (*.*)\0*.*\0":L"Clipboard databases (*.db;*.sqlite;*.sqlite3)\0*.db;*.sqlite;*.sqlite3\0All files (*.*)\0*.*\0";
 dialog.lpstrFile=path;dialog.nMaxFile=32768;dialog.lpstrTitle=active?tr(L"Select existing database"):(language==1?L"\u9009\u62e9 Ditto \u5386\u53f2\u6570\u636e\u5e93":L"Select Ditto history database");
 dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY;
 busy=true;auto accepted=GetOpenFileNameW(&dialog);busy=false;
 return accepted?std::wstring(path):std::wstring{};
}
using ProtectedImportResult=dk::DatabaseMergeResult;
dk::BackgroundTaskSlot<ProtectedImportResult> protectedImport{databaseTaskGate};
template<class Task> bool startProtectedImport(HWND hwnd,Task task){
 if(databaseTaskGate.occupied()||!SetTimer(hwnd,protectedImportTimer,100,nullptr))return false;
 if(!dk::launchBackgroundTask(protectedImport,std::move(task))){
   KillTimer(hwnd,protectedImportTimer);return false;
 }
 busy=true;InvalidateRect(hwnd,nullptr,FALSE);return true;
}
void protectedImportError(HWND hwnd){
 prompt(hwnd,tr(L"Could not import the Ditto database. The source was left untouched."),L"Daste",MB_OK|MB_ICONWARNING);
}
void importProtectedClips(HWND hwnd,bool browse=false){
 auto source=browse?pickDittoDatabase(hwnd):std::wstring{};
 if(browse&&source.empty())return;
 auto current=std::wstring(dk::panel::PanelProfile::GetDBPath().c_str());
 if(dk::sameDatabasePath(current,source)){protectedImportError(hwnd);return;}
 if(!startProtectedImport(hwnd,[source,current]() mutable {
    if(source.empty())source=dk::discoverDittoDb();
    ProtectedImportResult result{source,current,{}};
    if(!dk::sameDatabasePath(current,source)&&dk::compatibleDittoDb(source.c_str()))
      result.count=dk::dittoClipCount(source.c_str(),true);
    return result;
 }))protectedImportError(hwnd);
}
void completeProtectedImport(HWND hwnd){
 if(!protectedImport.valid()||protectedImport.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
 KillTimer(hwnd,protectedImportTimer);busy=false;InvalidateRect(hwnd,nullptr,FALSE);
 ProtectedImportResult result;
 try{result=protectedImport.get();}catch(...){protectedImportError(hwnd);return;}
 if(!result.current.empty()&&result.source.empty()){importProtectedClips(hwnd,true);return;}
 if(result.count<0||!dk::sameDatabasePath(result.current,dk::panel::PanelProfile::GetDBPath().c_str())){
   protectedImportError(hwnd);return;
 }
 if(result.destination.empty()){
   auto info=std::wstring(tr(L"Ditto favorites and pins found: "))+std::to_wstring(result.count)+L"\n"+result.source;
   info+=L"\n\n";info+=tr(L"Merge into a new database and reopen Daste with it? Your current database is kept as a backup.");
   info+=L"\n";info+=tr(L"Choose No to select another Ditto database.");
   busy=true;const auto answer=prompt(hwnd,info.c_str(),L"Daste",MB_YESNOCANCEL|MB_ICONQUESTION|MB_DEFBUTTON3);busy=false;
   if(answer==IDNO){importProtectedClips(hwnd,true);return;}
   if(answer!=IDYES||!result.count)return;
   if(!startProtectedImport(hwnd,[result]() {
     return dk::runDatabaseMerge(result.current,result.source,false);
   }))protectedImportError(hwnd);
   return;
 }
 if(!dk::panel::legacyOptions().SetDBPath(std::wstring(result.destination.c_str()))){prompt(hwnd,tr(L"Could not save database path."),L"Daste",MB_OK|MB_ICONWARNING);return;}
 dk::panel::PanelProfile::SetProfileString(L"DastePreviousDBPath",std::wstring(result.current.c_str()));
 std::wstring info;
 if(result.full){
   dk::panel::PanelProfile::SetProfileString(L"DasteImportedDittoSource",std::wstring(result.source.c_str()));
   dk::panel::legacyOptions().SetCheckForMaxEntries(FALSE);dk::panel::legacyOptions().SetCheckForExpiredEntries(FALSE);
   info=language==1?L"\u5408\u5e76\u540e\u5386\u53f2\u6761\u76ee\u603b\u6570\uff1a":L"Total clips after merge: ";
   info+=std::to_wstring(result.count)+L"\n\n";
 }
 info+=std::wstring(tr(L"Your previous Daste database remains at:"))+L"\n"+result.current+L"\n\n"+tr(L"Daste will reopen using the imported database.");
 busy=true;prompt(hwnd,info.c_str(),L"Daste",MB_OK|MB_ICONINFORMATION);busy=false;
 requestClose(hwnd);if(host&&IsWindow(host))dk::panel::services().reopenDatabase(host);
}
void switchActiveDatabase(HWND hwnd){
 auto old=dk::panel::PanelProfile::GetDBPath();
 auto selected=pickDittoDatabase(hwnd,true);if(selected.empty())return;
 if(dk::sameDatabasePath(std::wstring(old.c_str(),old.size()),selected))return;
 if(!dk::compatibleDittoDb(selected.c_str())){
   busy=true;prompt(hwnd,tr(L"Select a compatible clipboard database."),L"Daste",MB_OK|MB_ICONWARNING);busy=false;return;
 }
 auto question=std::wstring(tr(L"Switch to this existing database? Current history remains in the old file. Automatic cleanup will be disabled."))+L"\n\n"+selected;
 busy=true;auto answer=prompt(hwnd,question.c_str(),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION);busy=false;
 if(answer!=IDYES)return;
 dk::panel::PanelProfile::SetProfileString(L"DastePreviousDBPath",old);
 if(!dk::panel::legacyOptions().SetDBPath(std::wstring(selected.c_str()))){prompt(hwnd,tr(L"Could not save database path."),L"Daste",MB_OK|MB_ICONWARNING);return;}
 dk::panel::legacyOptions().SetCheckForMaxEntries(FALSE);dk::panel::legacyOptions().SetCheckForExpiredEntries(FALSE);
 requestClose(hwnd);if(host&&IsWindow(host))dk::panel::services().reopenDatabase(host);
}
void switchArchiveReader(HWND hwnd,bool enter,bool editable=false){
 if(busy||(enter&&loading)||previewing||databaseTaskGate.occupied()||nativeUpdate.running()||peerConnectionTask.valid()||syncSettingsTask.valid()||(enter==archivePreview&&!editable&&!nativeTrial))return;
 try{
  auto current=dk::panel::PanelProfile::GetDBPath();auto livePath=utf8(std::wstring_view(current.c_str(),current.size()));
  if(livePath!=path)throw std::runtime_error("history scope changed");
  std::shared_ptr<dk::app::INativeTrialSession> trial;
  if(editable){
   auto& legacyCapture=dk::panel::backend().captureControl();
   if(legacyCapture.requested()||legacyCapture.connected()){
    prompt(hwnd,tr(L"Pause legacy capture in System settings and wait until it disconnects before starting the native trial."),L"Daste",MB_OK|MB_ICONWARNING);return;
   }
   if(prompt(hwnd,tr(L"Start native trial? Changes are stored only in the native archive. Legacy capture stays paused; legacy sync will stop until you return. Unsupported formats may be rejected."),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
   std::wstring allowed;if(!syncInput(hwnd,L"Native capture allowed apps",L"Exact executable names separated by semicolons. Only these apps are captured locally in this trial.",L"notepad.exe;explorer.exe",allowed,128))return;
   const bool images=prompt(hwnd,tr(L"Allow local image capture in this trial?"),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES;
   trial=dk::app::openNativeTrialSession(std::wstring(current.c_str(),current.size()),allowed,images,true);if(!trial)throw std::runtime_error("native trial unavailable");
   if(legacyCapture.requested()||legacyCapture.connected())throw std::runtime_error("legacy capture active");
   stopLiveSync();
   if(!nativeTrialController.start(trial,legacyCapture.requested(),legacyCapture.connected()))throw std::runtime_error("native capture unavailable");
   if(!SetTimer(hwnd,nativeCaptureMonitor,250,nullptr)){nativeTrialController.stop();throw std::runtime_error("native capture monitor");}
  }
  auto reader=trial?trial->reader():enter?dk::app::openNativeArchiveReader(std::wstring(current.c_str(),current.size())):dk::panel::panelBackend().reader(path);
  if(!reader)throw std::runtime_error("archive unavailable");
  auto next=makePanelWorker(hwnd,std::move(reader));
  // Drain the old worker before exposing the new IDs. No stale results,
  // paste state, selection, or board IDs cross this boundary.
  worker.reset();worker=std::move(next);activeGeneration=0;
  const bool leaving=bool(nativeTrial);if(leaving){stopLiveSync();nativeTrialController.stop();KillTimer(hwnd,nativeCaptureMonitor);resetTrialSyncView(hwnd);}
  nativeTrial=std::move(trial);if(nativeTrial)resetTrialSyncView(hwnd);else if(leaving)restoreSyncService(host);
  archivePreview=enter&&!nativeTrial;if(archivePreview)SetPropW(hwnd,L"Daste.NativeArchivePreview",reinterpret_cast<HANDLE>(1));else RemovePropW(hwnd,L"Daste.NativeArchivePreview");
  if(nativeTrial)SetPropW(hwnd,L"Daste.NativeTrial",reinterpret_cast<HANDLE>(1));else RemovePropW(hwnd,L"Daste.NativeTrial");
  settingsOpen=settingsIndexOpen=updateView=false;RemovePropW(hwnd,L"Daste.SettingsIndex");boardsOpen=false;boardSelection=0;board=0;favorites=false;filter=0;pickedOrder={};query.clear();cursors.assign(1,0);operationNotice.clear();hovered=static_cast<std::size_t>(-1);cardActionHover=0;
  KillTimer(hwnd,searchCommitTimer);if(searchBox)SetWindowTextW(searchBox,L"");setSearchVisible(hwnd,true);requestPage(hwnd);SetFocus(hwnd);
 }catch(...){if(editable&&!nativeTrial){nativeTrialController.stop();KillTimer(hwnd,nativeCaptureMonitor);restoreSyncService(host);}busy=true;prompt(hwnd,tr(L"Cannot open history reader. The current view is unchanged."),L"Daste",MB_OK|MB_ICONWARNING);busy=false;}
}
void nativeArchiveAction(HWND hwnd,bool rollback){
 if(databaseTaskGate.occupied()||busy)return;
 auto source=std::wstring(dk::panel::PanelProfile::GetDBPath().c_str());if(source.empty())return;
 auto question=std::wstring(tr(rollback?L"Roll back the native trial state? Both databases are retained.":L"Prepare a separate native history archive? The active database and device pairing will not change."))+L"\n\n"+source+L".native-trial.db";
 busy=true;auto answer=prompt(hwnd,question.c_str(),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION);busy=false;
 if(answer!=IDYES||!SetTimer(hwnd,nativeTrialTimer,100,nullptr))return;
 if(!dk::launchBackgroundTask(nativeTrialTask,[source,rollback]{return rollback?dk::app::rollbackNativeTrialArchive(source):dk::app::prepareNativeTrialArchive(source);})){KillTimer(hwnd,nativeTrialTimer);return;}
 busy=true;InvalidateRect(hwnd,nullptr,FALSE);
}
void completeNativeArchive(HWND hwnd){
 if(!nativeTrialTask.valid()||nativeTrialTask.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
 KillTimer(hwnd,nativeTrialTimer);busy=false;dk::app::NativeArchiveResult result;try{result=nativeTrialTask.get();}catch(...){}
 using S=dk::app::NativeArchiveStatus;
 std::wstring info=tr(result.status==S::prepared?L"Native archive prepared. The active core is unchanged.":result.status==S::exists?L"Native archive already exists; not overwritten.":result.status==S::rolledBack?L"Native trial state rolled back. Both databases retained.":L"Native archive operation failed. No active database was switched.");
 if(result.status==S::prepared)info+=L"\n"+std::wstring(tr(L"Records"))+L": "+std::to_wstring(result.records)+L"\n"+tr(L"Formats")+L": "+std::to_wstring(result.formats)+L"\n"+tr(L"Unsupported formats")+L": "+std::to_wstring(result.unsupported);
 if(!result.destination.empty())info+=L"\n\n"+result.destination;
 if(IsWindowVisible(hwnd)){busy=true;prompt(hwnd,info.c_str(),L"Daste",MB_OK|MB_ICONINFORMATION);busy=false;}InvalidateRect(hwnd,nullptr,FALSE);
}
void databaseInfo(HWND hwnd){
 auto db=dk::panel::PanelProfile::GetDBPath();
 std::wstring current(db.c_str(),db.size());
 std::wstring info=tr(L"Current database:");info+=L"\r\n";info+=current;
 info+=L"\r\n\r\n";info+=tr(L"History is stored locally. Changing the active database uses the existing core database manager.");
 auto source=dk::discoverDittoDb();
 auto importedSource=dk::panel::PanelProfile::GetProfileString(L"DasteImportedDittoSource",L"");
 if(!importedSource.empty()&&!source.empty()&&dk::sameDatabasePath(source,std::wstring(importedSource.c_str(),importedSource.size())))source.clear();
 if(dk::sameDatabasePath(current,source))source.clear();
 if(source.empty()){
   auto question=info+L"\r\n\r\n"+(language==1?L"\u624b\u52a8\u9009\u62e9 Ditto \u6570\u636e\u5e93\u8fdb\u884c\u5408\u5e76\uff1f\u9009\u62e9“\u5426”\u53ef\u6253\u5f00\u6570\u636e\u5e93\u5207\u6362\u3002":L"Choose a Ditto database to merge manually? Choose No to switch to an existing database.");
   busy=true;auto answer=prompt(hwnd,question.c_str(),L"Daste",MB_YESNOCANCEL|MB_ICONQUESTION|MB_DEFBUTTON2);busy=false;
   if(answer==IDNO){switchActiveDatabase(hwnd);return;}
   if(answer!=IDYES)return;
   source=pickDittoDatabase(hwnd);if(source.empty())return;
   if(dk::sameDatabasePath(current,source)||!dk::compatibleDittoDb(source.c_str())){
     busy=true;prompt(hwnd,language==1?L"\u8bf7\u9009\u62e9\u4e0d\u540c\u4e8e\u5f53\u524d\u6570\u636e\u5e93\u7684\u517c\u5bb9 Ditto \u6570\u636e\u5e93\u3002":L"Select a compatible Ditto database other than the active database.",L"Daste",MB_OK|MB_ICONWARNING);busy=false;return;
   }
   if(!importedSource.empty()&&dk::sameDatabasePath(source,std::wstring(importedSource.c_str(),importedSource.size()))){
     busy=true;auto again=prompt(hwnd,language==1?L"\u8be5\u6570\u636e\u5e93\u66fe\u5bfc\u5165\u8fc7\u3002\u91cd\u590d\u5bfc\u5165\u53ef\u80fd\u4ea7\u751f\u91cd\u590d\u5206\u7ec4\u3002\u4ecd\u8981\u7ee7\u7eed\uff1f":L"This database was imported before. Reimporting may create duplicate groups. Continue?",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING);busy=false;if(again!=IDYES)return;
   }
 }
 if(!source.empty()&&!dk::sameDatabasePath(current,source)){
   info+=L"\r\n\r\n";info+=tr(L"Found existing Ditto database:");info+=L"\r\n";info+=source;
   info+=L"\r\n\r\n";info+=language==1?L"\u5c06 Ditto \u5386\u53f2\u5408\u5e76\u5230\u65b0\u7684 Daste \u6570\u636e\u5e93\uff1f\u4e24\u4e2a\u539f\u59cb\u6570\u636e\u5e93\u5747\u4fdd\u6301\u4e0d\u53d8\u3002\u4fdd\u7559\u5206\u7ec4\u3001\u6536\u85cf\u4e0e\u7f6e\u9876\uff1b\u5b8c\u5168\u76f8\u540c\u7684\u6839\u76ee\u5f55\u6761\u76ee\u4f1a\u53bb\u91cd\u3002\u4e0d\u540c\u6536\u85cf\u3001\u7f6e\u9876\u6216\u5feb\u6377\u952e\u7684\u6761\u76ee\u4f1a\u4fdd\u7559\u3002\u81ea\u52a8\u6e05\u7406\u5c06\u5173\u95ed\u3002":L"Merge Ditto history into a new Daste database? Both original databases remain unchanged. Groups, favorites and pins are retained; exact root duplicates are collapsed. Entries with different favorite, pin or shortcut metadata are retained. Automatic cleanup will be disabled.";
   busy=true;auto result=prompt(hwnd,info.c_str(),L"Daste",MB_YESNOCANCEL|MB_ICONQUESTION|MB_DEFBUTTON2);busy=false;
   if(result==IDYES){
     if(!startProtectedImport(hwnd,[current,source]() {
       return dk::runDatabaseMerge(current,source,true);
     }))protectedImportError(hwnd);
     return;
   }
   if(result==IDNO)switchActiveDatabase(hwnd);
   return;
 }
 auto previous=dk::panel::PanelProfile::GetProfileString(L"DastePreviousDBPath",L"");
 if(!previous.empty()&&!dk::sameDatabasePath(current,std::wstring(previous.c_str(),previous.size()))){
   info+=L"\r\n\r\n";info+=tr(L"Your previous Daste database remains at:");info+=L"\r\n";info+=previous.c_str();
 }
 busy=true;auto result=prompt(hwnd,info.c_str(),L"Daste",MB_OKCANCEL|MB_ICONINFORMATION|MB_DEFBUTTON2);busy=false;
 if(result==IDOK)switchActiveDatabase(hwnd);
}
const wchar_t* materialName(int mode){
 const wchar_t* names[]={L"Solid",L"Mica Glass",L"Mica Alt Glass",L"Desktop Acrylic",L"Aero Glass",L"Gaussian Blur",L"Liquid Glass",L"Alpha Transparency",L"Persistent live Acrylic"};
 return tr(names[(std::max)(0,(std::min)(8,mode))]);
}
void saveAcrylicParameters(){
 dk::panel::PanelProfile::SetProfileLong(L"DasteSystemAcrylicTint",systemAcrylicTint);
 dk::panel::PanelProfile::SetProfileLong(L"DasteSystemAcrylicLuminosity",systemAcrylicLuminosity);
 dk::panel::PanelProfile::SetProfileLong(L"DasteAcrylicTint",acrylicTint);
}
void previewAcrylicParameters(HWND hwnd,int tint,int luminosity,int overlay){
 systemAcrylicTint=tint;systemAcrylicLuminosity=luminosity;acrylicTint=overlay;
 auto live=dk::LiquidGlass::persistentParameters();live.overlay=overlay;dk::LiquidGlass::setPersistentParameters(live);
 renderer.tint(acrylicTint);
 renderer.acrylicParameters(backgroundColor<0?palette.bg:static_cast<UINT32>(backgroundColor),tint,luminosity);
 InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
}
void previewPersistentGlass(HWND hwnd,dk::PersistentGlassParameters p){
 p.normalize();dk::LiquidGlass::setPersistentParameters(p);acrylicTint=p.overlay;
 renderer.tint(acrylicTint);InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
}
void chooseAcrylicParameters(HWND hwnd){
 if(!materialPreference||(materialMode!=3&&materialMode!=8))return;
 if(materialMode==8){
  const auto old=dk::LiquidGlass::persistentParameters();
  dk::AcrylicTuningDialog dialog{};
  dialog.owner=hwnd;dialog.chinese=language==1;dialog.dark=darkAppearance;dialog.high=highContrast;dialog.materialMode=8;
  dialog.theme=palette;dialog.live=true;dialog.liveParameters=old;dialog.previewLive=previewPersistentGlass;
  busy=true;const bool ok=dialog.run();busy=false;
  if(ok)savePersistentGlassParameters(dk::LiquidGlass::persistentParameters());else previewPersistentGlass(hwnd,old);
  return;
 }
 // Retry the real controller before opening parameter controls.
 if(!renderer.nativeAcrylicActive()&&dk::AcrylicLayer::allowed()){
   renderer.resetMaterial();refreshVisibleMaterial(hwnd);
 }
 const int oldTint=systemAcrylicTint,oldLum=systemAcrylicLuminosity,oldOverlay=acrylicTint;
 dk::AcrylicTuningDialog dialog{};
 dialog.owner=hwnd;dialog.chinese=language==1;dialog.dark=darkAppearance;dialog.high=highContrast;dialog.materialMode=dk::popupMaterialMode(materialPreference,materialMode);
 dialog.theme=palette;dialog.tint=oldTint;dialog.luminosity=oldLum;dialog.overlay=oldOverlay;
 dialog.nativeActive=renderer.nativeAcrylicActive();dialog.preview=previewAcrylicParameters;
 busy=true;const bool ok=dialog.run();busy=false;
 if(ok)saveAcrylicParameters();else previewAcrylicParameters(hwnd,oldTint,oldLum,oldOverlay);
}
void chooseMaterial(HWND hwnd){
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(int i=0;i<=8;++i){auto label=std::wstring(materialName(i));if(i==4)label+=L" ("+std::wstring(tr(L"Experimental system blur"))+L")";if(i==5)label+=L" ("+std::wstring(tr(L"Unavailable"))+L")";AppendMenuW(menu,MF_STRING|((materialPreference?materialMode:0)==i?MF_CHECKED:0)|(i==5?MF_GRAYED:0),4200+i,label.c_str());}
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING|(materialPreference&&(materialMode==3||materialMode==8)?0:MF_GRAYED),4212,materialMode==8?(language==1?L"\u5e38\u9a7b\u6bdb\u73bb\u7483\u53c2\u6570...":L"Persistent glass parameters..."):tr(L"Acrylic parameters..."));
 AppendMenuW(menu,MF_STRING,4210,tr(L"Background color..."));
 AppendMenuW(menu,MF_STRING|(backgroundColor<0?MF_CHECKED:0),4211,tr(L"Use theme background color"));
 RECT r{};GetWindowRect(hwnd,&r);busy=true;auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+180,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(id==4212){chooseAcrylicParameters(hwnd);return;}
 if(id==4210||id==4211){
   if(id==4210){
     static COLORREF custom[16]{};
     CHOOSECOLORW picker{sizeof(picker)};
     picker.hwndOwner=hwnd;picker.lpCustColors=custom;picker.Flags=CC_FULLOPEN|CC_RGBINIT;
     picker.rgbResult=winColor(backgroundColor<0?palette.bg:backgroundColor);
     busy=true;const auto ok=ChooseColorW(&picker);busy=false;
     if(!ok)return;
     const auto c=picker.rgbResult;backgroundColor=(GetRValue(c)<<16)|(GetGValue(c)<<8)|GetBValue(c);
   }else backgroundColor=-1;
   dk::panel::PanelProfile::SetProfileLong(L"DasteBackgroundColor",backgroundColor);applyTheme(hwnd);return;
 }
 if(id<4200||id>4208||id==4205)return;
 materialPreference=id!=4200;materialMode=id==4200?3:static_cast<int>(id-4200);
 dk::panel::PanelProfile::SetProfileLong(L"DasteAcrylic",materialPreference?1:0);dk::panel::PanelProfile::SetProfileLong(L"DasteMaterialMode",materialMode);applyTheme(hwnd);
}
int chooseRange(HWND hwnd,const wchar_t* title,int value,int minimum,int maximum,const wchar_t* unit=L"%",void(*preview)(HWND,int)=nullptr){
 auto hint=std::to_wstring(minimum)+L" \u2013 "+std::to_wstring(maximum)+L" "+unit;
 dk::NameDialog dialog{title,title,hint.c_str(),tr(L"Apply"),tr(L"Cancel"),std::to_wstring(value),palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 dialog.numeric=true;dialog.minimum=minimum;dialog.maximum=maximum;dialog.number=value;dialog.unit=unit;dialog.preview=preview;
 busy=true;const bool ok=dialog.run(hwnd);busy=false;
 if(!ok&&preview)preview(hwnd,value);
 return ok?dialog.number:-1;
}
// Range previews change only the live view. Persist on Apply; Cancel
// restores the previous value through the same path.
void previewPanelWidth(HWND hwnd,int value){
 if(panelWidthPercent==value)return;
 panelWidthPercent=value;resizePanelWidth(hwnd);refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
}
void previewCardWidth(HWND hwnd,int value){
 if(cardWidthDip==value)return;
 cardWidthDip=value;layout.cardWidth=float(value);layout.normalize(clientWidth(hwnd));resetMotion(hwnd);refreshAccess(hwnd);
 InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
}
void previewUiScale(HWND hwnd,int value){
 if(uiScalePercent==value)return;
 uiScalePercent=value;renderer.dpi(static_cast<float>(uiDpi(hwnd)));rebuildEditFont(hwnd,GetDpiForWindow(hwnd));
 placeSearch(hwnd);placePreview(hwnd);layout.normalize(clientWidth(hwnd));resetMotion(hwnd);refreshAccess(hwnd);
 InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
}
void previewOpacity(HWND hwnd,int value){
 if(value==acrylicTint)return;
 auto live=dk::LiquidGlass::persistentParameters();live.overlay=value;dk::LiquidGlass::setPersistentParameters(live);
 acrylicTint=value;renderer.tint(value);InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
}
void chooseOpacity(HWND hwnd){
 const int old=acrylicTint;
 const int value=chooseRange(hwnd,tr(L"Background opacity"),old,0,100,L"%",previewOpacity);
 if(value<0){previewOpacity(hwnd,old);return;}
 previewOpacity(hwnd,value);dk::panel::PanelProfile::SetProfileLong(L"DasteAcrylicTint",value);
}
void chooseAccent(HWND hwnd){
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(int i=0;i<6;++i)AppendMenuW(menu,MF_STRING|(accentIndex==i?MF_CHECKED:0),5200+i,tr(accentNames[i]));
 RECT r{};GetWindowRect(hwnd,&r);busy=true;
 auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+190,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);
 if(id<5200||id>5205)return;
 accentIndex=static_cast<int>(id-5200);dk::panel::PanelProfile::SetProfileLong(L"DasteAccentColor",accentIndex);applyTheme(hwnd);
}
void animateSettings(HWND hwnd);
void loadSyncSettings(HWND hwnd,const std::string& renameTo={},dk::sync::win::WindowsSyncSettingsRequest request={});
void goSettingsPage(HWND hwnd,int pageIndex){
 if(pageIndex<0||pageIndex>=static_cast<int>(std::size(settingsTabs)))return;
 settingsIndexOpen=false;RemovePropW(hwnd,L"Daste.SettingsIndex");RemovePropW(hwnd,L"Daste.SettingsIndexPainted");settingsPage=pageIndex;settingsSelection=0;settingHover=settingTabHover=-1;
 if(pageIndex==syncPage)loadSyncSettings(hwnd);
 refreshAccess(hwnd);animateSettings(hwnd);
}
// A compact in-panel index avoids long-popup height and DPI limitations.
dk::PanelRect categoryRect(float w,float h,int i){
 const float left=16.f,top=w<930.f?104.f:77.f,gap=8.f;
 const float width=(std::max)(1.f,(w-2*left-3*gap)/4.f);
 const int rows=(static_cast<int>(std::size(settingsTabs))+3)/4;
 const float height=(std::max)(1.f,(h-top-20.f-(rows-1)*gap)/rows);
 const float x=left+(i%4)*(width+gap),y=top+(i/4)*(height+gap);
 return {x,y,x+width,y+height};
}
void selectSettingsCategory(HWND hwnd){
 if(busy||updateView)return;
 settingsIndexOpen=!settingsIndexOpen;settingsIndexSelection=settingsPage;settingHover=settingTabHover=-1;
 if(!settingsIndexOpen){RemovePropW(hwnd,L"Daste.SettingsIndex");RemovePropW(hwnd,L"Daste.SettingsIndexPainted");}
 else SetPropW(hwnd,L"Daste.SettingsIndex",reinterpret_cast<HANDLE>(INT_PTR(1)));
 refreshAccess(hwnd);animateSettings(hwnd);SetFocus(hwnd);
}
long editCoreNumber(HWND hwnd,const wchar_t* label,long current,long maximum){
 dk::NameDialog d{tr(label),tr(label),tr(L"Enter a nonnegative integer."),tr(L"Apply"),tr(L"Cancel"),std::to_wstring(current),palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 busy=true;bool ok=d.run(hwnd);busy=false;if(!ok)return -1;
 unsigned long long n=0;
 for(auto c:d.value){if(c<L'0'||c>L'9'||n>static_cast<unsigned long long>(maximum)){n=static_cast<unsigned long long>(maximum)+1;break;}n=n*10+(c-L'0');}
 if(n>static_cast<unsigned long long>(maximum)){prompt(hwnd,tr(L"Value is out of range."),L"Daste",MB_OK);return -1;}return static_cast<long>(n);
}
std::vector<std::wstring> captureFormats(){
 std::vector<std::wstring> result;
 for(const auto& value:dk::panel::engineCompatibility().captureFormats())result.push_back(dk::panel::nativeText(value));
 return result;
}
void editFormats(HWND hwnd){
 if(!sameDatabase())return;
 try{
  auto formats=captureFormats();
  const wchar_t* defaults[]={L"CF_TEXT",L"Rich Text Format",L"CF_UNICODETEXT",L"CF_HDROP",L"CF_DIB",L"HTML Format",L"PNG"};
  std::vector<std::wstring> choices;for(auto name:defaults)choices.emplace_back(name);
  for(auto& name:formats)if(std::find(choices.begin(),choices.end(),name)==choices.end())choices.push_back(name);
  HMENU menu=CreatePopupMenu();if(!menu)return;
  for(size_t i=0;i<choices.size();++i){auto& name=choices[i];AppendMenuW(menu,MF_STRING|(std::find(formats.begin(),formats.end(),name)!=formats.end()?MF_CHECKED:0),5700+i,name.c_str());}
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,5699,tr(L"Add custom clipboard format"));
  RECT r{};GetWindowRect(hwnd,&r);busy=true;auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+180,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
  if(id==5699){
   dk::NameDialog d{tr(L"Add custom clipboard format"),tr(L"Clipboard format name"),tr(L"Use the registered Windows clipboard format name."),tr(L"Apply"),tr(L"Cancel"),L"",palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
   d.outlined=true;d.maxLength=255;
   busy=true;auto ok=d.run(hwnd);busy=false;if(!ok)return;
   if(!RegisterClipboardFormatW(d.value.c_str()))return;
   if(std::find(formats.begin(),formats.end(),d.value)!=formats.end())return;
   formats.push_back(d.value);
  }else if(id>=5700&&id-5700<choices.size()){
   auto name=choices[id-5700];auto at=std::find(formats.begin(),formats.end(),name);
   if(at==formats.end())formats.push_back(name);else{if(formats.size()==1){prompt(hwnd,tr(L"Keep at least one clipboard format."),L"Daste",MB_OK);return;}formats.erase(at);}
  }else return;
  if(!sameDatabase())return;
  std::vector<std::u16string> names;for(const auto& name:formats)names.emplace_back(name.begin(),name.end());
  dk::panel::engineCompatibility().replaceCaptureFormats(names);
 }catch(...){busy=false;prompt(hwnd,tr(L"Could not update clipboard formats."),L"Daste",MB_OK|MB_ICONWARNING);}
}
std::wstring hotkeyDisplay(dk::ShortcutSlot slot){
 const auto key=dk::panel::backend().shortcuts().binding(slot);
 return key.code?dk::panel::nativeText(key.display):std::wstring(tr(L"Disabled"));
}
void editSecondaryKey(HWND hwnd,dk::ShortcutSlot slot){
 auto& registry=dk::panel::backend().shortcuts();const auto key=registry.binding(slot);
 if(!key.available)return;
 dk::HotkeyEditor editor;editor.theme=palette;editor.chinese=language==1;editor.dark=darkAppearance;editor.high=highContrast;editor.materialMode=dk::popupMaterialMode(materialPreference,materialMode);editor.key=key.code;
 busy=true;auto ok=editor.run(hwnd);busy=false;if(!ok)return;
 const auto result=registry.change(slot,editor.key);
 if(result.status==dk::ShortcutEditStatus::conflict)prompt(hwnd,tr(L"Shortcut already assigned. No change made."),L"Daste",MB_OK|MB_ICONWARNING);
 else if(result.status!=dk::ShortcutEditStatus::applied&&result.status!=dk::ShortcutEditStatus::unchanged)prompt(hwnd,tr(L"Shortcut unavailable; previous setting retained."),L"Daste",MB_OK|MB_ICONWARNING);
}
void editHistoryKey(HWND hwnd,std::int64_t id,dk::HistoryShortcutAction kind=dk::HistoryShortcutAction::pasteOrOpen){
 if(!nativeScope()||archivePreview||id<=0||busy||!sameDatabase())return;
 auto& registry=dk::panel::backend().shortcuts();auto current=registry.historyBinding(id,kind);if(!current.available)return;
 dk::HotkeyEditor editor;editor.theme=palette;editor.chinese=language==1;editor.dark=darkAppearance;editor.high=highContrast;editor.materialMode=dk::popupMaterialMode(materialPreference,materialMode);editor.key=current.code;
 busy=true;auto ok=editor.run(hwnd);busy=false;if(!ok)return;
 bool global=current.global;
 if(editor.key){
  busy=true;const auto scope=prompt(hwnd,language?L"快捷键生效范围？\n是：全局；否：仅历史面板；取消：不修改。":L"Shortcut scope?\nYes: global; No: history panel only; Cancel: keep unchanged.",L"Daste",MB_YESNOCANCEL|(global?MB_DEFBUTTON1:MB_DEFBUTTON2)|MB_ICONQUESTION);busy=false;
  if(scope!=IDYES&&scope!=IDNO)return;global=scope==IDYES;
 }
 const auto result=registry.changeHistory(id,kind,editor.key,global);
 if(result.status==dk::ShortcutEditStatus::conflict)prompt(hwnd,tr(L"Shortcut already assigned. No change made."),L"Daste",MB_OK|MB_ICONWARNING);
 else if(result.status!=dk::ShortcutEditStatus::applied&&result.status!=dk::ShortcutEditStatus::unchanged)prompt(hwnd,tr(L"Shortcut unavailable; previous setting retained."),L"Daste",MB_OK|MB_ICONWARNING);
}
constexpr const wchar_t* nativeBufferSoundKeys[]={L"DasteNativeBuffer1Sound",L"DasteNativeBuffer2Sound",L"DasteNativeBuffer3Sound",L"DasteNativeBuffer4Sound",L"DasteNativeBuffer5Sound"};
void selectShortcut(HWND hwnd,int group){
 if(group<0||group>3)return;
 const dk::ShortcutGroup groups[]={dk::ShortcutGroup::activation,dk::ShortcutGroup::position,dk::ShortcutGroup::save,dk::ShortcutGroup::buffer};
 const auto selectedGroup=groups[group];const int count=static_cast<int>(dk::shortcutSlotCount(selectedGroup));
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(int i=0;i<count;++i){
  std::wstring label;
  if(group==0)label=std::wstring(tr(L"Activation"))+L" "+std::to_wstring(i+2);
  else if(group==1)label=std::wstring(tr(L"History position"))+L" "+std::to_wstring(i+1);
  else if(group==2)label=tr(i==0?L"Save clipboard":L"Copy and save clipboard");
  else label=std::wstring(tr(L"Buffer"))+L" "+std::to_wstring(i/3+1)+L" / "+tr(i%3==0?L"Copy":i%3==1?L"Paste":L"Cut");
  const dk::ShortcutSlot slot{selectedGroup,static_cast<unsigned>(i)};
  label+=L"    "+hotkeyDisplay(slot);AppendMenuW(menu,MF_STRING|(dk::panel::backend().shortcuts().binding(slot).available?0:MF_GRAYED),5800+i,label.c_str());
 }
 const int plainCount=group==1?static_cast<int>(dk::shortcutSlotCount(dk::ShortcutGroup::positionPlain)):0;
 if(plainCount>0){
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  for(int i=0;i<plainCount;++i){
   const dk::ShortcutSlot slot{dk::ShortcutGroup::positionPlain,static_cast<unsigned>(i)};
   auto label=std::wstring(tr(L"Text-only position"))+L" "+std::to_wstring(i+1)+L"    "+hotkeyDisplay(slot);
   AppendMenuW(menu,MF_STRING|(dk::panel::backend().shortcuts().binding(slot).available?0:MF_GRAYED),5820+i,label.c_str());
  }
 }
 if(group==3){
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  for(int i=0;i<5;++i){
   const bool sound=dk::panel::nativeProfile()?dk::panel::PanelProfile::GetProfileLong(nativeBufferSoundKeys[i],0)!=0:dk::panel::legacyOptions().bufferSound(i);
   auto label=std::wstring(tr(L"Buffer copy sound"))+L" "+std::to_wstring(i+1);
   AppendMenuW(menu,MF_STRING|(sound?MF_CHECKED:0),5900+i,label.c_str());
  }
 }
 RECT r{};GetWindowRect(hwnd,&r);busy=true;auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(id>=5800&&id<5800+count)editSecondaryKey(hwnd,{selectedGroup,static_cast<unsigned>(id-5800)});
 else if(group==1&&id>=5820&&id<5820+plainCount)editSecondaryKey(hwnd,{dk::ShortcutGroup::positionPlain,static_cast<unsigned>(id-5820)});
 else if(group==3&&id>=5900&&id<5905){
  const int idx=id-5900;
  if(dk::panel::nativeProfile())dk::panel::PanelProfile::SetProfileLong(nativeBufferSoundKeys[idx],!dk::panel::PanelProfile::GetProfileLong(nativeBufferSoundKeys[idx],0));
  else dk::panel::legacyOptions().toggleBufferSound(idx);
 }
}
void editSeparator(HWND hwnd){
 auto s=dk::panel::legacyOptions().GetMultiPasteSeparator(false);
 dk::NameDialog d{tr(L"Multi-paste separator"),tr(L"Multi-paste separator"),tr(L"Use [LF] for a new line. Empty is allowed."),tr(L"Apply"),tr(L"Cancel"),std::wstring(s.c_str(),s.size()),palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 d.allowEmpty=true;busy=true;bool ok=d.run(hwnd);busy=false;if(ok)dk::panel::legacyOptions().SetMultiPasteSeparator(std::wstring(d.value.c_str()));
}
bool editOptionText(HWND hwnd,const wchar_t* title,const wchar_t* hint,const std::wstring& initial,std::wstring& result,bool password=false){
 dk::NameDialog d{tr(title),tr(title),tr(hint),tr(L"Apply"),tr(L"Cancel"),std::wstring(initial.c_str(),initial.size()),palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 d.allowEmpty=true;d.maxLength=2048;d.password=password;d.outlined=true;
 busy=true;bool ok=d.run(hwnd);busy=false;
 if(ok)result=std::wstring(d.value.c_str());return ok;
}
bool confirmOption(HWND hwnd,const wchar_t* question){
 busy=true;auto answer=prompt(hwnd,tr(question),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING);busy=false;
 return answer==IDYES;
}
void editApplicationRule(HWND hwnd,bool keys){
 auto* book=dk::panel::backend().applicationRules();
 if(!book)return;
 const auto which=keys?dk::rules::List::keys:dk::rules::List::exclusions;
 const auto& lines=book->lines(which);
 if(!lines){prompt(hwnd,language?L"无法读取规则，未更改设置。":L"Cannot read rules. Settings unchanged.",L"Daste",MB_OK|MB_ICONWARNING);return;}
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(std::size_t i=0;i<lines->size();++i){
  auto label=std::wstring(tr(L"Rule"))+L" "+std::to_wstring(i+1)+L" / "+tr((*lines)[i].empty()?L"Empty":L"Configured");
  AppendMenuW(menu,MF_STRING,6300+i,label.c_str());
 }
 auto pt=menuPoint(hwnd,keys?5:4);
 busy=true;auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(id<6300||id>=6300+dk::rules::slots)return;
 const auto slot=id-6300;
 std::wstring value;
 const auto* hint=keys
  ?(language?L"例如 terminal.exe=Ctrl+Shift+V，留空删除":L"Example: terminal.exe=Ctrl+Shift+V. Clear to remove.")
  :(language?L"例如 *=验证码\\d{6}，匹配时不保存。留空删除":L"Example: *=code\\d{6}. Matches are not saved. Clear to remove.");
 if(!editOptionText(hwnd,settingName(keys?5:4),hint,dk::panel::nativeText((*lines)[slot]),value))return;
 const auto updated=book->replace(which,slot,std::u16string(value.begin(),value.end()));
 if(updated==dk::rules::Update::invalid)
  prompt(hwnd,language?L"规则格式不支持，原规则已保留。":L"Unsupported rule. Previous rule retained.",L"Daste",MB_OK|MB_ICONWARNING);
 if(updated==dk::rules::Update::failed)
  prompt(hwnd,language?L"保存失败，原规则已保留。":L"Could not save. Previous rule retained.",L"Daste",MB_OK|MB_ICONWARNING);
}
void editRegexRule(HWND hwnd){
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(int i=0;i<15;++i){auto re=dk::panel::legacyOptions().GetRegexFilter(i);auto s=std::wstring(tr(L"Rule"))+L" "+std::to_wstring(i+1)+L" / "+tr(re.empty()?L"Empty":L"Configured");AppendMenuW(menu,MF_STRING,6300+i,s.c_str());}
 RECT r{};GetWindowRect(hwnd,&r);busy=true;auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(id<6300||id>=6315)return;
 int slot=id-6300;menu=CreatePopupMenu();if(!menu)return;
 AppendMenuW(menu,MF_STRING,6400,tr(L"Exclusion regular expression"));AppendMenuW(menu,MF_STRING,6401,tr(L"Matching process names"));AppendMenuW(menu,MF_STRING,6402,tr(L"Clear rule"));
 busy=true;id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 std::wstring value;
 if(id==6400){
  if(!editOptionText(hwnd,L"Exclusion regular expression",L"Full text match excludes the clip. Empty disables the rule.",dk::panel::legacyOptions().GetRegexFilter(slot),value))return;
  try{if(!value.empty()){std::wregex test(value.c_str());}}catch(const std::regex_error&){prompt(hwnd,tr(L"Invalid regular expression; no change made."),L"Daste",MB_OK|MB_ICONWARNING);return;}
  dk::panel::legacyOptions().SetRegexFilter(value,slot);
 }else if(id==6401){
  if(editOptionText(hwnd,L"Matching process names",L"Separate executable names with semicolons.",dk::panel::legacyOptions().GetRegexFilterByProcessName(slot),value))dk::panel::legacyOptions().SetRegexFilterByProcessName(value,slot);
 }else if(id==6402){dk::panel::legacyOptions().SetRegexFilter(L"",slot);dk::panel::legacyOptions().SetRegexFilterByProcessName(L"",slot);}
}
bool lastToggle(int i,bool& on);
bool extraToggle(int i,bool& on){
 if(settingsPage>=hotkeyDetailsPage)return lastToggle(i,on);
 if(settingsPage==enginePage){switch(i){
  case 0:on=dk::panel::legacyOptions().GetSupportAllTypes();return true;
  case 1:on=dk::panel::legacyOptions().GetEnforceClipboardIgnoreFormats();return true;
  case 2:on=dk::panel::legacyOptions().GetEnsureConnectToClipboard();return true;
  case 3:on=dk::panel::legacyOptions().GetUpdateDescWhenSavingClip();return true;
  case 4:on=dk::panel::legacyOptions().GetUpdateClipOrderOnCtrlC();return true;
  case 6:on=dk::panel::legacyOptions().GetAddCFHDROP_OnDrag();return true;
 }}
 if(settingsPage==toolsPage){if(i==5){on=dk::panel::legacyOptions().GetPreferUtf8ForCompare();return true;}if(i==6){on=dk::panel::legacyOptions().GetEnableDebugLogging();return true;}}
 return false;
}
std::wstring optionText(const std::wstring& s){return s.empty()?std::wstring(tr(L"Empty")):std::wstring(s.c_str(),s.size());}
std::wstring lastValue(int i);
std::wstring extraValue(int i){
 if(settingsPage>=hotkeyDetailsPage)return lastValue(i);
 bool on=false;if(extraToggle(i,on))return tr(on?L"On":L"Off");
 if(i==7)return tr(L"Open more settings");
 if(settingsPage==enginePage&&i==5)return std::to_wstring(dk::panel::legacyOptions().GetCopyAndSveDelay());
 if(settingsPage==filtersPage){switch(i){case 0:return optionText(dk::panel::legacyOptions().GetCopyAppInclude());case 1:return optionText(dk::panel::legacyOptions().GetCopyAppExclude());case 2:{int n=0;for(int j=0;j<15;++j)if(!dk::panel::legacyOptions().GetRegexFilter(j).empty())++n;return std::to_wstring(n)+L" / 15";}case 3:return optionText(dk::panel::legacyOptions().GetIgnoreAnnoyingCFDIB());case 4:return tr(L"Reset");case 5:return optionText(dk::panel::legacyOptions().GetDefaultCopyString());case 6:return optionText(dk::panel::legacyOptions().GetDefaultPasteString());}}
 if(settingsPage==toolsPage){switch(i){case 0:return optionText(dk::panel::legacyOptions().GetTextEditorPath());case 1:return optionText(dk::panel::legacyOptions().GetImageEditorPath());case 2:return optionText(dk::panel::legacyOptions().GetRTFEditorPath());case 3:return optionText(dk::panel::legacyOptions().GetDiffApp());case 4:return optionText(dk::panel::legacyOptions().GetPlaySoundOnCopy());}}
 return {};
}
bool lastToggle(int i,bool& on){
 if(settingsPage==hotkeyDetailsPage){switch(i){case 0:on=dk::panel::legacyOptions().GetMoveClipsOnGlobal10();return true;case 1:on=dk::panel::legacyOptions().GetUseUISelectedGroupForLastTenCopies();return true;case 6:on=dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection);return true;}}
 if(settingsPage==behaviorPage){switch(i){case 0:on=dk::panel::hideOnActivation();return true;case 1:on=dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection);return true;case 2:on=dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::confirmDelete);return true;case 3:on=dk::panel::legacyOptions().GetUpdateTimeOnPaste();return true;case 4:on=dk::panel::backend().captureControl().requested();return true;case 5:on=dk::panel::legacyOptions().GetShowIconInSysTray();return true;case 6:on=dk::panel::legacyOptions().GetShowStartupMessage();return true;}}
 return false;
}
std::wstring lastValue(int i){
 bool on=false;if(lastToggle(i,on))return tr(on?L"On":L"Off");
 if(i==7)return tr(L"Open advanced settings");
 if(settingsPage==hotkeyDetailsPage){switch(i){case 2:return std::to_wstring(dk::panel::legacyOptions().GetFirstTenHotKeysStart());case 3:return optionText(dk::panel::legacyOptions().GetDefaultCutString());case 4:return std::to_wstring(dk::panel::legacyOptions().GetDoubleKeyStrokeTimeout());case 5:return std::to_wstring(dk::panel::legacyOptions().SendKeysDelay());}}
 return {};
}
void lastSetting(HWND hwnd,int choice){
 if(choice==7){goSettingsPage(hwnd,enginePage);return;}
 std::wstring value;
 if(settingsPage==hotkeyDetailsPage){switch(choice){
  case 0:dk::panel::legacyOptions().SetMoveClipsOnGlobal10(!dk::panel::legacyOptions().GetMoveClipsOnGlobal10());break;
  case 1:dk::panel::legacyOptions().SetUseUISelectedGroupForLastTenCopies(!dk::panel::legacyOptions().GetUseUISelectedGroupForLastTenCopies());break;
  case 2:{auto v=editCoreNumber(hwnd,L"First history position",dk::panel::legacyOptions().GetFirstTenHotKeysStart(),1000000);if(v>=1)dk::panel::legacyOptions().SetFirstTenHotKeysStart(static_cast<int>(v));break;}
  case 3:if(editOptionText(hwnd,L"Default cut keys",L"Use the existing SendKeys syntax.",dk::panel::legacyOptions().GetDefaultCutString(),value))dk::panel::legacyOptions().SetDefaultCutString(value);break;
  case 4:{auto v=editCoreNumber(hwnd,L"Double shortcut timeout (ms)",dk::panel::legacyOptions().GetDoubleKeyStrokeTimeout(),600000);if(v>=0)dk::panel::legacyOptions().SetDoubleKeyStrokeTimeout(static_cast<int>(v));break;}
  case 5:{auto v=editCoreNumber(hwnd,L"Window activation delay (ms)",dk::panel::legacyOptions().SendKeysDelay(),600000);if(v>=0)dk::panel::legacyOptions().SetSendKeysDelay(v);break;}
  case 6:dk::panel::engineCompatibility().setPanelBehavior(dk::PanelBehavior::pasteAfterSelection,!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection));break;
 }return;}
 if(settingsPage==behaviorPage){switch(choice){
  case 0:dk::panel::setHideOnActivation(!dk::panel::hideOnActivation());break;
  case 1:dk::panel::engineCompatibility().setPanelBehavior(dk::PanelBehavior::pasteAfterSelection,!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection));break;
  case 2:dk::panel::engineCompatibility().setPanelBehavior(dk::PanelBehavior::confirmDelete,!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::confirmDelete));break;
  case 3:dk::panel::legacyOptions().SetUpdateTimeOnPaste(!dk::panel::legacyOptions().GetUpdateTimeOnPaste());break;
  case 4:toggleCapture(hwnd);break;
  case 5:if(confirmOption(hwnd,L"Change tray icon visibility? Restart Daste to apply."))dk::panel::legacyOptions().SetShowIconInSysTray(!dk::panel::legacyOptions().GetShowIconInSysTray());break;
  case 6:dk::panel::legacyOptions().SetShowStartupMessage(!dk::panel::legacyOptions().GetShowStartupMessage());break;
 }}
}
void extraSetting(HWND hwnd,int choice){
 if(settingsPage>=hotkeyDetailsPage){lastSetting(hwnd,choice);return;}
 if(choice==7){goSettingsPage(hwnd,capturePage);return;}
 std::wstring value;
 if(settingsPage==enginePage){
  switch(choice){
   case 0:dk::panel::legacyOptions().SetSupportAllTypes(!dk::panel::legacyOptions().GetSupportAllTypes());dk::panel::engineCompatibility().reloadCaptureFormats();break;
   case 1:if(dk::panel::legacyOptions().GetEnforceClipboardIgnoreFormats()&&!confirmOption(hwnd,L"Disable clipboard ignore formats? Sensitive apps may no longer be excluded."))return;dk::panel::legacyOptions().SetEnforceClipboardIgnoreFormats(!dk::panel::legacyOptions().GetEnforceClipboardIgnoreFormats());break;
   case 2:dk::panel::legacyOptions().SetEnsureConnectToClipboard(!dk::panel::legacyOptions().GetEnsureConnectToClipboard());break;
   case 3:dk::panel::legacyOptions().SetUpdateDescWhenSavingClip(!dk::panel::legacyOptions().GetUpdateDescWhenSavingClip());break;
   case 4:dk::panel::legacyOptions().SetUpdateClipOrderOnCtrlC(!dk::panel::legacyOptions().GetUpdateClipOrderOnCtrlC());break;
   case 5:{auto v=editCoreNumber(hwnd,L"Capture & copy delays (ms)",dk::panel::legacyOptions().GetCopyAndSveDelay(),600000);if(v>=0)dk::panel::legacyOptions().SetCopyAndSveDelay(static_cast<int>(v));break;}
   case 6:dk::panel::legacyOptions().SetAddCFHDROP_OnDrag(!dk::panel::legacyOptions().GetAddCFHDROP_OnDrag());break;
  }
 }else if(settingsPage==filtersPage){
  switch(choice){
   case 0:editCaptureFilter(hwnd,false);break;case 1:editCaptureFilter(hwnd,true);break;case 2:editRegexRule(hwnd);break;
   case 3:if(editOptionText(hwnd,L"Ignore bitmap from apps",L"Separate executable names with semicolons.",dk::panel::legacyOptions().GetIgnoreAnnoyingCFDIB(),value))dk::panel::legacyOptions().SetIgnoreAnnoyingCFDIB(value);break;
   case 4:if(confirmOption(hwnd,L"Reset application include and exclude lists?")){dk::panel::legacyOptions().SetCopyAppInclude(L"*");dk::panel::legacyOptions().SetCopyAppExclude(L"");}break;
   case 5:if(editOptionText(hwnd,L"Default copy keys",L"Use the existing SendKeys syntax.",dk::panel::legacyOptions().GetDefaultCopyString(),value))dk::panel::legacyOptions().SetDefaultCopyString(value);break;
   case 6:if(editOptionText(hwnd,L"Default paste keys",L"Use the existing SendKeys syntax.",dk::panel::legacyOptions().GetDefaultPasteString(),value))dk::panel::legacyOptions().SetDefaultPasteString(value);break;
  }
 }else if(settingsPage==toolsPage){
  switch(choice){
   case 0:if(editOptionText(hwnd,L"Text editor path",L"Empty uses the system default.",dk::panel::legacyOptions().GetTextEditorPath(),value))dk::panel::legacyOptions().SetTextEditorPath(value);break;
   case 1:if(editOptionText(hwnd,L"Image editor path",L"Empty uses the system default.",dk::panel::legacyOptions().GetImageEditorPath(),value))dk::panel::legacyOptions().SetImageEditorPath(value);break;
   case 2:if(editOptionText(hwnd,L"RTF editor path",L"Empty uses the system default.",dk::panel::legacyOptions().GetRTFEditorPath(),value))dk::panel::legacyOptions().SetRTFEditorPath(value);break;
   case 3:if(editOptionText(hwnd,L"Compare application",L"Enter an executable path.",dk::panel::legacyOptions().GetDiffApp(),value))dk::panel::legacyOptions().SetDiffApp(value);break;
   case 4:if(editOptionText(hwnd,L"Copy sound file",L"Enter a WAV file path or leave empty.",dk::panel::legacyOptions().GetPlaySoundOnCopy(),value))dk::panel::legacyOptions().SetPlaySoundOnCopy(value);break;
   case 5:dk::panel::legacyOptions().SetPreferUtf8ForCompare(!dk::panel::legacyOptions().GetPreferUtf8ForCompare());break;
   case 6:if(!dk::panel::legacyOptions().GetEnableDebugLogging()&&!confirmOption(hwnd,L"Enable debug logging? Logs may contain clipboard-related information."))return;dk::panel::legacyOptions().SetEnableDebugLogging(!dk::panel::legacyOptions().GetEnableDebugLogging());break;
  }
 }
}
#ifdef DASTE_NATIVE_BACKEND_ONLY
void refreshCaptureFeedback(){
 using namespace dk::win32::tools;
 feedback.configure(dk::panel::PanelProfile::GetProfileString(keys[4],L""),dk::panel::PanelProfile::GetProfileLong(keys[6],0)!=0);
}
void changeNativeTool(HWND hwnd,int choice){
 using Profile=dk::panel::PanelProfile;
 using namespace dk::win32::tools;
 if(choice<0||choice>6)return;
 if(choice>=5){
  bool on=Profile::GetProfileLong(keys[choice],choice==5)!=0;
  if(choice==6&&!on&&!confirmOption(hwnd,language?L"记录复制成功的时间到本机 capture.log？不记录剪贴板内容。":L"Log capture timestamps locally to capture.log? Clipboard content is excluded."))return;
  Profile::SetProfileLong(keys[choice],!on);
 }else{
  const auto sound=choice==4;
  std::wstring value;
  auto hint=sound?(language?L"输入本地 WAV 文件路径，留空关闭。":L"Local WAV path. Leave empty to disable."):(language?L"输入本地程序的 .exe 路径。右键打开副本，留空禁用。":L"Local .exe path for opening copies. Leave empty to disable.");
  if(!editOptionText(hwnd,settingName(choice),hint,Profile::GetProfileString(keys[choice],L""),value))return;
  if(value.size()>1&&value.front()==L'"'&&value.back()==L'"')value=value.substr(1,value.size()-2);
  if(!value.empty()&&!localFile(value,sound)){prompt(hwnd,language?L"请填写有效的本地文件路径。":L"Select an existing local file.",L"Daste",MB_OK);return;}
  if(!Profile::SetProfileString(keys[choice],value)){status=tr(L"Save failed");return;}
 }
 if(choice==4||choice==6)refreshCaptureFeedback();
}
#endif
std::wstring currentActionChordText(const wchar_t* profileKey,dk::rules::Action action){
 const auto raw=dk::panel::PanelProfile::GetProfileString(profileKey,L"");
 if(!raw.empty()){
  if(const auto parsed=dk::rules::parseActionChord(action,std::u16string_view(reinterpret_cast<const char16_t*>(raw.data()),raw.size())))
   return dk::panel::nativeText(dk::rules::describeActionChord(action,*parsed));
 }
 return dk::panel::nativeText(dk::rules::describeActionChord(action,dk::rules::Chord::standard));
}
void chooseDefaultActionChord(HWND hwnd,const wchar_t* title,const wchar_t* profileKey,dk::rules::Action action,const wchar_t* const* presets,std::size_t presetCount){
 const auto current=currentActionChordText(profileKey,action);
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(std::size_t i=0;i<presetCount;++i)
  AppendMenuW(menu,MF_STRING|(current==presets[i]?MF_CHECKED:0),6500+i,presets[i]);
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING,6540,language?L"自定义按键组合…":L"Custom key chord...");
 RECT r{};GetWindowRect(hwnd,&r);busy=true;
 const auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+140,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);
 if(selected>=6500&&selected<6500+presetCount){
  dk::panel::PanelProfile::SetProfileString(profileKey,presets[selected-6500]);
  return;
 }
 if(selected!=6540)return;
 std::wstring value;
 if(!editOptionText(hwnd,title,language?L"例如 Ctrl+Shift+V、Shift+Insert、Ctrl+Insert":L"Example: Ctrl+Shift+V, Shift+Insert, Ctrl+Insert",current,value))return;
 const auto parsed=dk::rules::parseActionChord(action,std::u16string_view(reinterpret_cast<const char16_t*>(value.data()),value.size()));
 if(!parsed){
  prompt(hwnd,language?L"不支持该按键组合，已保留原设置。":L"Unsupported key chord. Previous setting retained.",L"Daste",MB_OK|MB_ICONWARNING);
  return;
 }
 dk::panel::PanelProfile::SetProfileString(profileKey,dk::panel::nativeText(dk::rules::describeActionChord(action,*parsed)));
}
void editCaptureDelaysMenu(HWND hwnd){
 HMENU menu=CreatePopupMenu();if(!menu)return;
 const long rapid=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeIgnoreRapidCopiesMs",0);
 const long saveDelay=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeClipboardSaveDelayMs",0);
 const long bufDelay=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeCopySaveDelay",0);
 const auto item1=std::wstring(tr(L"Ignore rapid copies (ms)"))+L"    "+std::to_wstring(rapid);
 const auto item2=std::wstring(tr(L"Clipboard save delay (ms)"))+L"    "+std::to_wstring(saveDelay);
 const auto item3=std::wstring(language?L"缓冲区及分组复制延迟（毫秒）":L"Buffer / group copy delay (ms)")+L"    "+std::to_wstring(bufDelay);
 AppendMenuW(menu,MF_STRING,6550,item1.c_str());
 AppendMenuW(menu,MF_STRING,6551,item2.c_str());
 AppendMenuW(menu,MF_STRING,6552,item3.c_str());
 RECT r{};GetWindowRect(hwnd,&r);busy=true;
 const auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+140,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);
 if(selected==6550){auto v=editCoreNumber(hwnd,L"Ignore rapid copies (ms)",rapid,5000);if(v>=0)dk::panel::PanelProfile::SetProfileLong(L"DasteNativeIgnoreRapidCopiesMs",v);}
 else if(selected==6551){auto v=editCoreNumber(hwnd,L"Clipboard save delay (ms)",saveDelay,5000);if(v>=0)dk::panel::PanelProfile::SetProfileLong(L"DasteNativeClipboardSaveDelayMs",v);}
 else if(selected==6552){auto v=editCoreNumber(hwnd,language?L"缓冲区及分组复制延迟（毫秒）":L"Buffer / group copy delay (ms)",bufDelay,5000);if(v>=0)dk::panel::PanelProfile::SetProfileLong(L"DasteNativeCopySaveDelay",v);}
}
void advancedSetting(HWND hwnd,int choice){
#ifdef DASTE_NATIVE_BACKEND_ONLY
 if(settingsPage==toolsPage&&choice<7){changeNativeTool(hwnd,choice);return;}
#endif
 if(dk::panel::nativeProfile()){
  if(settingsPage==toolsPage&&choice==7){goSettingsPage(hwnd,capturePage);return;}
  if(settingsPage==capturePage&&(choice==4||choice==5)){editApplicationRule(hwnd,choice==5);return;}
  if(settingsPage==capturePage&&choice==0){editFormats(hwnd);return;}
  if(settingsPage==capturePage&&choice==6){goSettingsPage(hwnd,enginePage);return;}
  if(settingsPage==shortcutsPage&&choice==6){auto value=dk::panel::PanelProfile::GetProfileLong(L"DasteNativePasteOnPosition",1);dk::panel::PanelProfile::SetProfileLong(L"DasteNativePasteOnPosition",!value);return;}
  if(settingsPage==pastePage&&choice==2){
   std::wstring value;if(editOptionText(hwnd,L"Multi-paste separator",L"Use [LF] for a new line. Empty is allowed.",dk::panel::PanelProfile::GetProfileString(L"DasteNativeMultiPasteSeparator",L"[LF]"),value))dk::panel::PanelProfile::SetProfileString(L"DasteNativeMultiPasteSeparator",value);return;
  }
  if(settingsPage==pastePage&&choice==3){auto v=editCoreNumber(hwnd,L"Clipboard restore delay (ms)",dk::panel::PanelProfile::GetProfileLong(L"DasteNativeRestoreClipboardDelay",750),600000);if(v>=0)dk::panel::PanelProfile::SetProfileLong(L"DasteNativeRestoreClipboardDelay",v);return;}
  if(settingsPage==pastePage&&choice==4){dk::panel::engineCompatibility().setPanelBehavior(dk::PanelBehavior::confirmDelete,!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::confirmDelete));return;}
  if(settingsPage==pastePage&&choice==6){auto v=editCoreNumber(hwnd,L"Send paste key delay (ms)",dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSendPasteKeyDelay",0),5000);if(v>=0)dk::panel::PanelProfile::SetProfileLong(L"DasteNativeSendPasteKeyDelay",v);return;}
  if(settingsPage==statsPage&&choice==5){if(confirmOption(hwnd,L"Reset session counters? History will be kept.")){dk::panel::PanelProfile::SetProfileLong(L"DasteNativeSessionCopies",0);dk::panel::PanelProfile::SetProfileLong(L"DasteNativeSessionPastes",0);}return;}
  if(settingsPage==statsPage&&choice==6){auto value=L"Daste Alpha "+std::to_wstring(dk::programVersion)+L"\nIndependent Win32 / SQLite / OLE core\nhttps://github.com/davidkane0526/Daste";prompt(hwnd,value.c_str(),L"Daste",MB_OK);return;}
  if(settingsPage==filtersPage){
   if(choice==0||choice==1){dk::panel::services().localCaptureSettings(hwnd);return;}
   if(choice==2){editApplicationRule(hwnd,false);return;}
   if(choice==3){
    std::wstring value;
    if(editOptionText(hwnd,L"Ignore bitmap from apps",L"Separate executable names with semicolons.",dk::panel::PanelProfile::GetProfileString(L"DasteNativeIgnoreBitmapApps",L""),value))
     dk::panel::PanelProfile::SetProfileString(L"DasteNativeIgnoreBitmapApps",value);
    return;
   }
   if(choice==4){
    if(dk::panel::services().resetLocalCaptureFilters(hwnd))
     dk::panel::PanelProfile::SetProfileString(L"DasteNativeIgnoreBitmapApps",L"");
    return;
   }
   if(choice==5){static const wchar_t* const presets[]={L"Ctrl+C",L"Ctrl+Insert",L"Ctrl+Shift+C"};chooseDefaultActionChord(hwnd,L"Default copy keys",L"DasteNativeDefaultCopyKeys",dk::rules::Action::copy,presets,std::size(presets));return;}
   if(choice==6){static const wchar_t* const presets[]={L"Ctrl+V",L"Shift+Insert",L"Ctrl+Shift+V"};chooseDefaultActionChord(hwnd,L"Default paste keys",L"DasteNativeDefaultPasteKeys",dk::rules::Action::paste,presets,std::size(presets));return;}
   if(choice==7){goSettingsPage(hwnd,capturePage);return;}
  }
  if(settingsPage==hotkeyDetailsPage){
   if(choice==0){dk::panel::PanelProfile::SetProfileLong(L"DasteNativeMoveClipsOnPosition",!dk::panel::PanelProfile::GetProfileLong(L"DasteNativeMoveClipsOnPosition",0));return;}
   if(choice==1){dk::panel::PanelProfile::SetProfileLong(L"DasteNativePositionUseSelectedGroup",!dk::panel::PanelProfile::GetProfileLong(L"DasteNativePositionUseSelectedGroup",0));return;}
   if(choice==2){auto v=editCoreNumber(hwnd,L"First history position",dk::panel::PanelProfile::GetProfileLong(L"DasteNativeFirstPosition",1),1000000);if(v>0)dk::panel::PanelProfile::SetProfileLong(L"DasteNativeFirstPosition",v);return;}
   if(choice==3){static const wchar_t* const presets[]={L"Ctrl+X",L"Shift+Delete",L"Ctrl+Shift+X"};chooseDefaultActionChord(hwnd,L"Default cut keys",L"DasteNativeDefaultCutKeys",dk::rules::Action::cut,presets,std::size(presets));return;}
   if(choice==4){auto v=editCoreNumber(hwnd,L"Double shortcut timeout (ms)",dk::panel::PanelProfile::GetProfileLong(L"DasteNativeDoubleShortcutTimeout",350),5000);if(v>=0)dk::panel::PanelProfile::SetProfileLong(L"DasteNativeDoubleShortcutTimeout",v);return;}
   if(choice==5){auto v=editCoreNumber(hwnd,L"Window activation delay (ms)",dk::panel::PanelProfile::GetProfileLong(L"DasteNativeWindowActivationDelay",45),5000);if(v>=0)dk::panel::PanelProfile::SetProfileLong(L"DasteNativeWindowActivationDelay",v);return;}
   if(choice==6){dk::panel::engineCompatibility().setPanelBehavior(dk::PanelBehavior::pasteAfterSelection,!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection));return;}
   if(choice==7){goSettingsPage(hwnd,enginePage);return;}
  }
  if(settingsPage==behaviorPage){
   if(choice==0){dk::panel::setHideOnActivation(!dk::panel::hideOnActivation());return;}
   if(choice==1){dk::panel::engineCompatibility().setPanelBehavior(dk::PanelBehavior::pasteAfterSelection,!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection));return;}
   if(choice==2){dk::panel::engineCompatibility().setPanelBehavior(dk::PanelBehavior::confirmDelete,!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::confirmDelete));return;}
   if(choice==3){dk::panel::PanelProfile::SetProfileLong(L"DasteNativeUpdateOrderOnPaste",!dk::panel::PanelProfile::GetProfileLong(L"DasteNativeUpdateOrderOnPaste",0));return;}
   if(choice==4){toggleCapture(hwnd);return;}
   if(choice==5){
    const bool currentlyShown=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeShowTrayIcon",1)!=0;
    if(currentlyShown&&!confirmOption(hwnd,language?L"隐藏系统托盘图标？你仍可通过全局唤起快捷键打开 Daste。":L"Hide the system tray icon? You can still open Daste with your activation shortcut."))return;
    if(!dk::panel::services().setTrayIconVisible(!currentlyShown)){
     dk::panel::PanelProfile::SetProfileLong(L"DasteNativeShowTrayIcon",1);
     prompt(hwnd,language?L"需要先绑定一个可用的全局唤起快捷键，才能隐藏托盘图标。":L"Bind an active global activation shortcut before hiding the tray icon.",L"Daste",MB_OK|MB_ICONWARNING);
     return;
    }
    dk::panel::PanelProfile::SetProfileLong(L"DasteNativeShowTrayIcon",currentlyShown?0:1);
    return;
   }
   if(choice==6){dk::panel::PanelProfile::SetProfileLong(L"DasteNativeStartupTooltip",!dk::panel::PanelProfile::GetProfileLong(L"DasteNativeStartupTooltip",0));return;}
   if(choice==7){goSettingsPage(hwnd,enginePage);return;}
  }
  const wchar_t* key=nullptr;
  if(settingsPage==pastePage){if(choice==0)key=L"DasteNativeSaveMultiPaste";if(choice==1)key=L"DasteNativeReverseMultiPaste";if(choice==5)key=L"DasteNativeUpdateOrderOnPaste";}
  if(settingsPage==capturePage){
   if(choice==1)key=L"DasteNativeAllowDuplicates";
   if(choice==2)key=L"DasteNativeAllowConsecutiveDuplicates";
   if(choice==3){auto v=editCoreNumber(hwnd,L"Maximum clip size (bytes)",dk::panel::PanelProfile::GetProfileLong(L"DasteNativeMaxClipBytes",268435456),268435456);if(v>0)dk::panel::PanelProfile::SetProfileLong(L"DasteNativeMaxClipBytes",v);return;}
  }
  if(settingsPage==enginePage){
   if(choice==0)key=L"DasteNativeCaptureAllFormats";
   if(choice==3)key=L"DasteNativeUpdateDescription";
   if(choice==4)key=L"DasteNativeUpdateOrderOnCopy";
   if(choice==5){editCaptureDelaysMenu(hwnd);return;}
   if(choice==6){
    key=L"DasteNativeDragExport";
    if(!dk::panel::PanelProfile::GetProfileLong(key,0)&&!confirmOption(hwnd,language?L"拖出时会在 %LOCALAPPDATA%\\Daste\\Exports 保留文件副本。是否启用？":L"Keep exported copies in %LOCALAPPDATA%\\Daste\\Exports on drag out?"))return;
   }
   if(choice==7){goSettingsPage(hwnd,capturePage);return;}
  }
  if(key){const long fallback=settingsPage==enginePage&&(choice==0||choice==3)?1:0;dk::panel::PanelProfile::SetProfileLong(key,!dk::panel::PanelProfile::GetProfileLong(key,fallback));return;}
 }
 if(settingsPage>=enginePage){extraSetting(hwnd,choice);return;}
 if(choice==7){goSettingsPage(hwnd,systemPage);return;}
 if(settingsPage==capturePage){
  switch(choice){
   case 0:editFormats(hwnd);break;
   case 1:dk::panel::legacyOptions().SetAllowDuplicates(!dk::panel::legacyOptions().GetAllowDuplicates());break;
   case 2:dk::panel::legacyOptions().SetAllowBackToBackDuplicates(!dk::panel::legacyOptions().GetAllowBackToBackDuplicates());break;
   case 3:{auto v=editCoreNumber(hwnd,L"Maximum clip size (bytes)",dk::panel::legacyOptions().GetMaxClipSizeInBytes(),2147483647L);if(v>=0)dk::panel::legacyOptions().SetMaxClipSizeInBytes(v);break;}
   case 4:{auto v=editCoreNumber(hwnd,L"Ignore rapid copies (ms)",dk::panel::legacyOptions().GetSaveClipDelay(),600000);if(v>=0)dk::panel::legacyOptions().SetSaveClipDelay(v);break;}
   case 5:{auto v=editCoreNumber(hwnd,L"Clipboard save delay (ms)",dk::panel::legacyOptions().GetProcessDrawClipboardDelay(),600000);if(v>=0)dk::panel::legacyOptions().SetProcessDrawClipboardDelay(v);break;}
   case 6:goSettingsPage(hwnd,enginePage);break;
  }
 }else if(settingsPage==pastePage){
  switch(choice){
   case 0:dk::panel::legacyOptions().SetSaveMultiPaste(!dk::panel::legacyOptions().GetSaveMultiPaste());break;
   case 1:dk::panel::legacyOptions().SetMultiPasteReverse(!dk::panel::legacyOptions().GetMultiPasteReverse());break;
   case 2:editSeparator(hwnd);break;
   case 3:{auto v=editCoreNumber(hwnd,L"Clipboard restore delay (ms)",dk::panel::legacyOptions().GetDittoRestoreClipboardDelay(),600000);if(v>=0)dk::panel::legacyOptions().SetDittoRestoreClipboardDelay(v);break;}
   case 4:dk::panel::engineCompatibility().setPanelBehavior(dk::PanelBehavior::confirmDelete,!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::confirmDelete));break;
   case 5:dk::panel::legacyOptions().SetUpdateTimeOnPaste(!dk::panel::legacyOptions().GetUpdateTimeOnPaste());break;
   case 6:{auto v=editCoreNumber(hwnd,L"Send paste key delay (ms)",dk::panel::legacyOptions().RealSendKeysDelay(),600000);if(v>=0)dk::panel::legacyOptions().SetRealSendKeysDelay(v);break;}
  }
 }else if(settingsPage==shortcutsPage){
  switch(choice){case 0:changePrimaryHotkey(hwnd);break;case 1:selectShortcut(hwnd,0);break;case 2:selectShortcut(hwnd,1);break;case 3:editSecondaryKey(hwnd,{dk::ShortcutGroup::textOnly,0});break;case 4:selectShortcut(hwnd,2);break;case 5:selectShortcut(hwnd,3);break;case 6:dk::panel::legacyOptions().SetSendPasteOnFirstTenHotKeys(!dk::panel::legacyOptions().GetSendPasteOnFirstTenHotKeys());break;}
 }else if(settingsPage==statsPage){
  if(choice==5){busy=true;auto yes=prompt(hwnd,tr(L"Reset session counters? History will be kept."),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION);busy=false;if(yes==IDYES){dk::panel::legacyOptions().SetTripCopyCount(0);dk::panel::legacyOptions().SetTripPasteCount(0);dk::panel::legacyOptions().SetTripDate(0);}}
  if(choice==6){auto text=L"Daste Alpha "+std::to_wstring(dk::programVersion)+L"\n\nhttps://github.com/davidkane0526/Daste\n\n"+tr(L"Clipboard engine based on Ditto (GPL).");busy=true;prompt(hwnd,text.c_str(),L"Daste",MB_OK|MB_ICONINFORMATION);busy=false;}
 }
}
bool advancedToggle(int i,bool& on){
#ifdef DASTE_NATIVE_BACKEND_ONLY
 if(settingsPage==toolsPage){
  if(i!=5&&i!=6)return false;
  on=dk::panel::PanelProfile::GetProfileLong(dk::win32::tools::keys[i],i==5)!=0;return true;
 }
#endif
 if(dk::panel::nativeProfile()){
  const wchar_t* key=nullptr;long fallback=0;
  if(settingsPage==shortcutsPage&&i==6){on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativePasteOnPosition",1)!=0;return true;}
  if(settingsPage==pastePage&&i==4){on=dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::confirmDelete);return true;}
  if(settingsPage==pastePage){if(i==0)key=L"DasteNativeSaveMultiPaste";if(i==1)key=L"DasteNativeReverseMultiPaste";if(i==5)key=L"DasteNativeUpdateOrderOnPaste";}
  if(settingsPage==hotkeyDetailsPage){
   if(i==0)key=L"DasteNativeMoveClipsOnPosition";
   else if(i==1)key=L"DasteNativePositionUseSelectedGroup";
   else if(i==6){on=dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection);return true;}
   else return false;
  }
  if(settingsPage==behaviorPage){
   switch(i){
   case 0:on=dk::panel::hideOnActivation();return true;
   case 1:on=dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection);return true;
   case 2:on=dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::confirmDelete);return true;
   case 3:on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeUpdateOrderOnPaste",0)!=0;return true;
   case 4:on=dk::panel::backend().captureControl().requested();return true;
   case 5:on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeShowTrayIcon",1)!=0;return true;
   case 6:on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeStartupTooltip",0)!=0;return true;
   default:return false;
   }
  }
  if(settingsPage==capturePage){if(i==1)key=L"DasteNativeAllowDuplicates";if(i==2)key=L"DasteNativeAllowConsecutiveDuplicates";}
  if(settingsPage==enginePage){if(i==0){key=L"DasteNativeCaptureAllFormats";fallback=1;}if(i==1){on=true;return true;}if(i==3){key=L"DasteNativeUpdateDescription";fallback=1;}if(i==4)key=L"DasteNativeUpdateOrderOnCopy";if(i==6)key=L"DasteNativeDragExport";}
  if(key){on=dk::panel::PanelProfile::GetProfileLong(key,fallback)!=0;return true;}
  if(settingsPage==capturePage||settingsPage==filtersPage||settingsPage==enginePage||settingsPage==pastePage)return false;
 }
 if(settingsPage>=enginePage)return extraToggle(i,on);
 if(settingsPage==capturePage){if(i==1){on=dk::panel::legacyOptions().GetAllowDuplicates();return true;}if(i==2){on=dk::panel::legacyOptions().GetAllowBackToBackDuplicates();return true;}}
 if(settingsPage==pastePage){if(i==0){on=dk::panel::legacyOptions().GetSaveMultiPaste();return true;}if(i==1){on=dk::panel::legacyOptions().GetMultiPasteReverse();return true;}if(i==4){on=dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::confirmDelete);return true;}if(i==5){on=dk::panel::legacyOptions().GetUpdateTimeOnPaste();return true;}}
 if(settingsPage==shortcutsPage&&i==6){on=dk::panel::legacyOptions().GetSendPasteOnFirstTenHotKeys();return true;}return false;
}
std::wstring nativeExclusionRulesCount(){
 const auto* book=dk::panel::backend().applicationRules();
 if(!book)return L"";
 const auto& lines=book->lines(dk::rules::List::exclusions);
 if(!lines)return tr(L"Unavailable");
 return std::to_wstring(std::count_if(lines->begin(),lines->end(),[](const auto& line){return !line.empty();}))+L" / "+std::to_wstring(dk::rules::slots);
}
std::wstring advancedValue(int i){
#ifdef DASTE_NATIVE_BACKEND_ONLY
 if(settingsPage==toolsPage&&i<7){
  if(i>=5){bool on=false;advancedToggle(i,on);return tr(on?L"On":L"Off");}
  const auto value=dk::panel::PanelProfile::GetProfileString(dk::win32::tools::keys[i],L"");
  return value.empty()?(language?L"未设置":L"Not set"):value.substr(value.find_last_of(L"/\\")+1);
 }
#endif
 if(dk::panel::nativeProfile()){
  if(settingsPage==toolsPage&&i==7)return tr(L"Open more settings");
  if(settingsPage==pastePage&&i==2)return optionText(dk::panel::PanelProfile::GetProfileString(L"DasteNativeMultiPasteSeparator",L"[LF]"));
  if(settingsPage==pastePage&&i==3)return std::to_wstring(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeRestoreClipboardDelay",750));
  if(settingsPage==pastePage&&i==6)return std::to_wstring(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSendPasteKeyDelay",0));
  if(settingsPage==statsPage&&i<4){const wchar_t* keys[]={L"DasteNativeTotalCopies",L"DasteNativeTotalPastes",L"DasteNativeSessionCopies",L"DasteNativeSessionPastes"};return std::to_wstring(dk::panel::PanelProfile::GetProfileLong(keys[i],0));}
  if(settingsPage==capturePage&&i==0)return dk::panel::PanelProfile::GetProfileLong(L"DasteNativeCaptureAllFormats",1)?(language?L"所有格式":L"All formats"):std::to_wstring(captureFormats().size());
  if(settingsPage==capturePage&&i==3)return std::to_wstring(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeMaxClipBytes",268435456));
  if(settingsPage==capturePage&&(i==4||i==5)){
   if(i==4)return nativeExclusionRulesCount();
   const auto* book=dk::panel::backend().applicationRules();
   if(!book)return L"";
   const auto& lines=book->lines(dk::rules::List::keys);
   if(!lines)return tr(L"Unavailable");
   return std::to_wstring(std::count_if(lines->begin(),lines->end(),[](const auto& line){return !line.empty();}))+L" / "+std::to_wstring(dk::rules::slots);
  }
  if(settingsPage==capturePage&&i==6)return language?L"配置":L"Configure";
  if(settingsPage==enginePage&&i==5){
   return std::to_wstring(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeIgnoreRapidCopiesMs",0))+L" / "+
          std::to_wstring(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeClipboardSaveDelayMs",0))+L" / "+
          std::to_wstring(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeCopySaveDelay",0));
  }
  if(settingsPage==enginePage&&(i==1||i==2))return language?L"始终开启":L"Always on";
  if(settingsPage==enginePage&&i==7)return tr(L"Open more settings");
  if(settingsPage==enginePage){bool on=false;if(advancedToggle(i,on))return tr(on?L"On":L"Off");}
  if(settingsPage==filtersPage){
   switch(i){
   case 0:case 1:return dk::panel::services().localCaptureSummary();
   case 2:return nativeExclusionRulesCount();
   case 3:return optionText(dk::panel::PanelProfile::GetProfileString(L"DasteNativeIgnoreBitmapApps",L""));
   case 4:return tr(L"Reset");
   case 5:return currentActionChordText(L"DasteNativeDefaultCopyKeys",dk::rules::Action::copy);
   case 6:return currentActionChordText(L"DasteNativeDefaultPasteKeys",dk::rules::Action::paste);
   case 7:return tr(L"Open more settings");
   }
  }
  if(settingsPage==hotkeyDetailsPage){
   bool on=false;if(advancedToggle(i,on))return tr(on?L"On":L"Off");
   switch(i){
   case 2:return std::to_wstring(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeFirstPosition",1));
   case 3:return currentActionChordText(L"DasteNativeDefaultCutKeys",dk::rules::Action::cut);
   case 4:return std::to_wstring(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeDoubleShortcutTimeout",350));
   case 5:return std::to_wstring(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeWindowActivationDelay",45));
   case 7:return tr(L"Open advanced settings");
   }
  }
  if(settingsPage==behaviorPage){
   bool on=false;if(advancedToggle(i,on))return tr(on?L"On":L"Off");
   if(i==7)return tr(L"Open advanced settings");
  }
  if(settingsPage==systemPage&&i==3)return language?L"备份及清理":L"Backup and cleanup";
 }
 if(settingsPage>=enginePage)return extraValue(i);
 bool on=false;if(advancedToggle(i,on))return tr(on?L"On":L"Off");
 if(i==7)return tr(L"Open basic settings");
 if(settingsPage==capturePage){switch(i){case 0:return tr(L"Choose formats");case 3:return std::to_wstring(dk::panel::legacyOptions().GetMaxClipSizeInBytes());case 4:return std::to_wstring(dk::panel::legacyOptions().GetSaveClipDelay());case 5:return std::to_wstring(dk::panel::legacyOptions().GetProcessDrawClipboardDelay());case 6:return tr(L"Engine / network / filters / tools");}}
 if(settingsPage==pastePage){switch(i){case 2:{auto s=dk::panel::legacyOptions().GetMultiPasteSeparator(false);return s.empty()?tr(L"Empty"):s.c_str();}case 3:return std::to_wstring(dk::panel::legacyOptions().GetDittoRestoreClipboardDelay());case 6:return std::to_wstring(dk::panel::legacyOptions().RealSendKeysDelay());}}
 if(settingsPage==shortcutsPage){if(i==0)return hotkeyDisplay({dk::ShortcutGroup::primary,0});if(i==3)return hotkeyDisplay({dk::ShortcutGroup::textOnly,0});return tr(L"Configure");}
 if(settingsPage==statsPage){switch(i){case 0:return std::to_wstring(dk::panel::legacyOptions().GetTotalCopyCount());case 1:return std::to_wstring(dk::panel::legacyOptions().GetTotalPasteCount());case 2:return std::to_wstring(dk::panel::legacyOptions().GetTripCopyCount());case 3:return std::to_wstring(dk::panel::legacyOptions().GetTripPasteCount());case 4:try{return std::to_wstring(dk::panel::engineCompatibility().clipCount());}catch(...){return tr(L"Unavailable");}case 5:return tr(L"Reset");case 6:return L"Alpha "+std::to_wstring(dk::programVersion);}}
 return {};
}
// Native setup and encrypted sync options.
bool syncReadOnly(int i){
 if(settingsPage==displayPage)return i<6;
 if(settingsPage==syncPage)return dk::panel::nativeProfile()?(i==5):(i==3||i==4||i==5);
 if(settingsPage==syncDevicesPage)return false;
 if(settingsPage==syncDetailsPage)return i==5||i==6;
 return false;
}
bool syncToggle(int i,bool& on){
 if(!dk::panel::nativeProfile())return false;
 if(settingsPage==syncPage&&i==4){on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncReceiveToClipboard",0)!=0;return true;}
 if(settingsPage==syncDetailsPage){
  switch(i){
  case 1:on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncReceiveToClipboard",0)!=0;return true;
  case 2:on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncNotifyOnReceive",0)!=0;return true;
  case 3:on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncAppendSender",1)!=0;return true;
  case 4:on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncErrorLog",0)!=0;return true;
  default:return false;
  }
 }
 return false;
}
std::uint16_t defaultSyncPort(){
 const auto raw=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeDefaultSyncPort",42620);
 return static_cast<std::uint16_t>(raw<1?42620:raw>65534?65534:raw);
}
std::wstring defaultSyncPortText(){return std::to_wstring(defaultSyncPort());}
std::wstring livePhaseText(dk::sync::SyncServicePhase phase){
 using S=dk::sync::SyncServicePhase;
 switch(phase){
 case S::starting:return tr(L"Preparing connection...");
 case S::listening:return tr(L"Listening");
 case S::connecting:return tr(L"Connecting...");
 case S::authenticating:return tr(L"Authenticating device...");
 case S::online:return tr(L"Online");
 case S::backoff:return tr(L"Reconnecting...");
 case S::stopping:return tr(L"Stopping background connection...");
 case S::stopped:return tr(L"Background connection stopped");
 case S::denied:return tr(L"Connection denied");
 case S::failed:return tr(L"Connection failed");
 default:return tr(L"Off");
 }
}
std::wstring liveSyncStatus(){
 if(!liveSync.active())return livePhaseText(liveSync.phase());
 std::uint64_t pending=0;for(const auto& w:liveSync.workers())pending+=w->pending();
 return std::wstring(tr(L"Online"))+L" "+std::to_wstring(liveSync.online())+L"/"+std::to_wstring(liveSync.workers().size())+
        L" · "+tr(L"Pending")+L" "+std::to_wstring(pending);
}
std::wstring liveIssueText(dk::sync::SyncIssue issue){
 using I=dk::sync::SyncIssue;
 switch(issue){
 case I::sourceChanged:return tr(L"Source record changed or unavailable");
 case I::queueRejected:return tr(L"Queue rejected or full");
 case I::unsupportedFormat:return tr(L"Unsupported automatic format");
 case I::quarantined:return tr(L"Waiting for history commit");
 case I::storageError:return tr(L"Local storage error");
 case I::transport:return tr(L"Connection interrupted");
 default:return tr(L"None");
 }
}
std::wstring liveSyncDetails(){
 std::wstring result;
 for(const auto& w:liveSync.workers()){
  const auto& r=w->request();
  result+=wide(r.peer.id)+L" / "+r.address+L":"+std::to_wstring(r.port)+L"\n"+livePhaseText(w->phase())+
   L" · "+tr(L"Pending")+L" "+std::to_wstring(w->pending())+L" · "+tr(L"Sent")+L" "+std::to_wstring(w->sent())+
   L" · "+tr(L"Received")+L" "+std::to_wstring(w->received())+L"\n"+tr(L"Skipped")+L" "+std::to_wstring(w->skipped())+
   L" · "+liveIssueText(w->issue())+L"\n\n";
 }
 return result;
}
std::vector<dk::sync::SyncServiceRequest> loadStartupSync(){
 if(!persistSyncProfile())return {};
 const auto value=dk::panel::PanelProfile::GetProfileString(nativeScope()?L"DasteNativeSyncStartupV2":L"DasteSyncStartupV1",L"");
 return dk::sync::decodeStartupSync(std::wstring_view(value.c_str(),value.size()),false,nativeScope()?dk::sync::HistoryBackendKind::native:dk::sync::HistoryBackendKind::ditto);
}
void saveStartupSync(const std::vector<dk::sync::SyncServiceRequest>& entries){
 if(!persistSyncProfile())return;
 const auto value=dk::sync::encodeStartupSync(entries);
 if(!entries.empty()&&value.empty())return;
 dk::panel::PanelProfile::SetProfileString(nativeScope()?L"DasteNativeSyncStartupV2":L"DasteSyncStartupV1",std::wstring(value.c_str()));
}
void clearStartupSync(){saveStartupSync({});}
std::vector<dk::sync::SyncServiceRequest> rememberedSync(){
 if(!persistSyncProfile())return {};
 const auto value=dk::panel::PanelProfile::GetProfileString(nativeScope()?L"DasteNativeSyncRememberedV2":L"DasteSyncRememberedV1",L"");
 return dk::sync::decodeStartupSync(std::wstring_view(value.c_str(),value.size()),true,nativeScope()?dk::sync::HistoryBackendKind::native:dk::sync::HistoryBackendKind::ditto);
}
void saveRememberedSync(const std::vector<dk::sync::SyncServiceRequest>& entries){
 if(!persistSyncProfile())return;
 const auto value=dk::sync::encodeStartupSync(entries);
 if(!entries.empty()&&value.empty())return;
 dk::panel::PanelProfile::SetProfileString(nativeScope()?L"DasteNativeSyncRememberedV2":L"DasteSyncRememberedV1",std::wstring(value.c_str()));
}
void forgetStartupPeer(const dk::core::DeviceIdentity& peer){
 auto entries=loadStartupSync();
 entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& r){return r.peer==peer;}),entries.end());
 saveStartupSync(entries);
}
std::wstring captureIssueText(){
 using I=dk::sync::CaptureIssue;
 switch(dk::sync::autoCaptureMailbox.diagnostic().issue){
 case I::privacyMarker:return tr(L"Clipboard privacy marker");
 case I::unknownFormat:return tr(L"Unknown native clipboard format");
 case I::unknownOwner:return tr(L"Unknown clipboard owner");
 case I::appExcluded:return tr(L"Application or format not allowed");
 case I::formatOrSize:return tr(L"Clipboard format or size rejected");
 case I::staleObservation:return tr(L"Clipboard observation expired");
 case I::mailboxFull:return tr(L"Capture mailbox full");
 case I::queued:return tr(L"Capture accepted");
 case I::storageRejected:return tr(L"Capture storage rejected");
 default:return tr(L"None");
 }
}
std::wstring captureDetails(){
 const auto d=dk::sync::autoCaptureMailbox.diagnostic();
 return std::wstring(tr(L"Capture diagnostics"))+L"\n"+tr(L"Accepted")+L" "+std::to_wstring(d.accepted)+
   L" · "+tr(L"Rejected")+L" "+std::to_wstring(d.rejected)+L"\n"+captureIssueText();
}
std::unordered_map<const void*,std::uint64_t> observedSyncSent;
std::unordered_map<const void*,int> observedSyncIssues;
void observeSyncPostActions(){
 if(!dk::panel::nativeProfile())return;
 const bool logErrors=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncErrorLog",0)!=0;
 long sentTotal=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeTotalSyncSent",0);
 bool sentChanged=false;
 for(const auto& w:liveSync.workers()){
  const void* key=w.get();
  const auto nowSent=w->sent();
  auto& prev=observedSyncSent[key];
  if(nowSent>prev){sentTotal+=static_cast<long>(nowSent-prev);prev=nowSent;sentChanged=true;}
  const int issueCode=static_cast<int>(w->issue())*16+static_cast<int>(w->phase());
  auto& prevIssue=observedSyncIssues[key];
  if(issueCode!=prevIssue){
   prevIssue=issueCode;
   if(logErrors){
    if(w->phase()==dk::sync::SyncServicePhase::denied)dk::win32::tools::logSyncEvent(true,"live_sync_denied");
    else if(w->phase()==dk::sync::SyncServicePhase::failed)dk::win32::tools::logSyncEvent(true,"live_sync_failed");
    else if(w->issue()==dk::sync::SyncIssue::transport)dk::win32::tools::logSyncEvent(true,"live_sync_transport_interrupted");
    else if(w->issue()==dk::sync::SyncIssue::storageError)dk::win32::tools::logSyncEvent(true,"live_sync_storage_error");
    else if(w->issue()==dk::sync::SyncIssue::queueRejected)dk::win32::tools::logSyncEvent(true,"live_sync_queue_rejected");
   }
  }
 }
 if(sentChanged)dk::panel::PanelProfile::SetProfileLong(L"DasteNativeTotalSyncSent",sentTotal);
 const auto lastReceived=static_cast<std::int64_t>(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeLastReceivedClipId",0));
 const auto handled=static_cast<std::int64_t>(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeLastHandledSyncClipId",0));
 if(lastReceived>0&&lastReceived!=handled){
  dk::panel::PanelProfile::SetProfileLong(L"DasteNativeLastHandledSyncClipId",static_cast<long>(lastReceived));
  if(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncReceiveToClipboard",0)!=0){
   try{
    if(auto loader=dk::panel::backend().clipboardLoader(u""))
     loader->load({{lastReceived},dk::PasteMode::Original});
   }catch(...){}
  }
  if(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncNotifyOnReceive",0)!=0){
   dk::panel::services().notifySyncClipReceived(lastReceived);
  }
 }
}
void stopLiveSync(){
 if(inviteControl)inviteControl->cancel();
 if(inviteHost)KillTimer(inviteHost,inviteTimer);
 inviteTask.drain();inviteControl.reset();inviteHost=nullptr;pendingInvite={};inviteDisplayPending=false;
 if(liveSyncTimer&&liveSyncHost)KillTimer(liveSyncHost,liveSyncTimer);
 liveSyncTimer=0;liveSyncHost=nullptr;liveSync.shutdown();
 observedSyncSent.clear();observedSyncIssues.clear();
}
void CALLBACK liveSyncTick(HWND owner,UINT,UINT_PTR id,DWORD){
 if(owner!=liveSyncHost||id!=liveSyncTimer||!liveSync.active())return;
 std::wstring db=syncHistoryPath();
 for(const auto& w:liveSync.workers())if((nativeScope()&&(!sameDatabase()||!nativeCaptureActive()))||!dk::sameDatabasePath(std::wstring(db.c_str(),db.size()),w->request().historyDatabasePath))w->cancel();
 observeSyncPostActions();
 if(liveSync.poll()){KillTimer(owner,id);liveSyncTimer=0;liveSyncHost=nullptr;observedSyncSent.clear();observedSyncIssues.clear();}
 if(panel&&IsWindow(panel)&&IsWindowVisible(panel))InvalidateRect(panel,nullptr,FALSE);
}
bool startLiveRequest(HWND owner,const dk::sync::SyncServiceRequest& request){
 if(!owner||!IsWindow(owner)||(nativeScope()&&(request.historyBackend!=dk::sync::HistoryBackendKind::native||!nativeCaptureActive())))return false;
 const bool fresh=!liveSync.active();
 if(!fresh&&owner!=liveSyncHost)return false;
 constexpr UINT_PTR timerId=0xDA57;
 if(fresh){
  if(!SetTimer(owner,timerId,250,liveSyncTick))return false;
  liveSyncHost=owner;liveSyncTimer=timerId;
 }
 if(!liveSync.start(request,dk::sync::runSyncService)){
  if(fresh){KillTimer(owner,timerId);liveSyncTimer=0;liveSyncHost=nullptr;}
  return false;
 }
 return true;
}
void restoreSyncService(HWND owner){
 if(!persistSyncProfile())return;
 try{
  const auto db=syncHistoryPath();const std::wstring path(db.c_str(),db.size());
  for(const auto& request:loadStartupSync())if(request.historyDatabasePath==path)startLiveRequest(owner,request);
 }catch(...){/* Fail closed; application still starts. */}
}
std::wstring peerConnectionStatus(){
 using Phase=dk::sync::PeerConnectionPhase;
 using Mode=dk::sync::PeerConnectionMode;
 const bool rich=peerConnectionMode==Mode::sendPayload||peerConnectionMode==Mode::receivePayload;
 const auto phase=peerConnectionControl?peerConnectionControl->phase.load():peerConnectionLast;
 if(peerConnectionControl&&peerConnectionControl->stop.load())return tr(L"Cancelling connection...");
 switch(phase){
  case Phase::starting:return tr(L"Preparing connection...");
  case Phase::listening:return std::wstring(tr(L"Listening"))+L" : "+std::to_wstring(peerConnectionControl?peerConnectionControl->boundPort.load():peerConnectionPort);
  case Phase::connecting:return tr(L"Connecting...");
  case Phase::authenticating:return tr(L"Authenticating device...");
  case Phase::authenticated:return tr(L"Verified / disconnected");
  case Phase::transferring:return tr(rich?L"Transferring clip...":L"Transferring text...");
  case Phase::applied:return tr(rich?(peerConnectionMode==Mode::receivePayload?L"Clip saved to history":L"Clip delivered"):(peerConnectionMode==Mode::receiveText?L"Text saved to history":L"Text delivered"));
  case Phase::quarantined:return tr(rich?L"Clip pending history commit":L"Text pending history commit");
  case Phase::noPendingText:return tr(L"Retry later");
  case Phase::denied:return tr(L"Connection denied");
  case Phase::cancelled:return tr(L"Connection cancelled");
  case Phase::failed:return tr(L"Connection failed");
  default:return tr(L"Open transfer options");
 }
}
std::wstring syncSettingValue(int i){
 if(settingsPage==displayPage){
  const auto& d=displayInfo.capability;
  switch(i){
   case 0:return displayInfo.name[0]?std::wstring(displayInfo.name):tr(L"Unknown");
   case 1:return tr(!d.advancedKnown?L"Unknown":d.advancedSupported?L"Supported":L"Not supported");
   case 2:return tr(!d.advancedKnown?L"Unknown":d.advancedEnabled?L"On":L"Off");
   case 3:return d.color==dk::display::OutputColor::HDR10?L"HDR10 / PQ":d.color==dk::display::OutputColor::SDR?L"SDR / Rec.709":tr(d.color==dk::display::OutputColor::Other?L"Other color space":L"Unknown");
   case 4:return d.bitsPerColor?std::to_wstring(d.bitsPerColor)+L" bit":tr(L"Unknown");
   case 5:return d.whiteKnown?std::to_wstring(static_cast<unsigned long long>(d.whiteNits()+.5f))+L" nit":tr(L"Unknown");
   case 6:return tr(renderer.hdrActive()?L"FP16 scRGB active":renderer.hdrRequested()?L"Requested / SDR fallback":L"Off / SDR BGRA8");
   case 7:return tr(L"Open");
  }
 }
 if(settingsPage==syncPage){
  switch(i){
   case 0:return syncSettingsLoading?tr(L"Preparing local identity..."):syncSettingsReady?tr(L"Certificate ready / View fingerprint"):tr(L"Local storage unavailable");
   case 1:return syncLocalName.empty()?tr(L"Not configured"):syncLocalName;
   case 2:return std::to_wstring(syncSetup.drafts().size())+L" / "+std::to_wstring(dk::core::SyncSetup::limit);
   case 3:return dk::panel::nativeProfile()?(liveSync.active()?liveSyncStatus():std::wstring(tr(L"Off"))):std::wstring(tr(syncEnabled?L"Enabled / service unavailable":L"Off"));
   case 4:return dk::panel::nativeProfile()?std::wstring(tr(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncReceiveToClipboard",0)?L"On":L"Off")):std::wstring(tr(syncReceiveToClipboard?L"Enabled / service unavailable":L"Off"));
   case 5:return syncDeviceId.empty()?tr(L"Not initialized"):wide(syncDeviceId);
   case 6:case 7:return tr(L"Open");
  }
 }else if(settingsPage==syncDevicesPage){
  switch(i){
   case 0:return std::to_wstring(syncTrustedPeers.size())+L" · "+liveSyncStatus();
   case 1:return tr(L"Add");
   case 2:case 3:return syncSetup.drafts().empty()?tr(L"No device drafts"):tr(L"Choose device");
   case 4:return syncTrustedPeers.empty()?tr(L"No trusted devices"):tr(L"Choose device");
   case 5:return tr(L"Current session only");
   case 6:return liveSync.active()||liveSync.phase()!=dk::sync::SyncServicePhase::idle?liveSyncStatus():peerConnectionStatus();
   case 7:return tr(L"Open");
  }
 }else if(settingsPage==syncDetailsPage){
  switch(i){
   case 0:return defaultSyncPortText();
   case 1:case 2:case 3:case 4:{bool on=false;syncToggle(i,on);return tr(on?L"On":L"Off");}
   case 5:return std::to_wstring(dk::panel::engineCompatibility().nativeSyncReceivedCount());
   case 6:return std::to_wstring(dk::panel::engineCompatibility().nativeSyncSentCount());
   case 7:return tr(L"Open");
  }
 }
 return {};
}
bool syncInput(HWND hwnd,const wchar_t* title,const wchar_t* hint,const std::wstring& initial,std::wstring& out,int maxLength=128){
 dk::NameDialog d{tr(title),tr(title),tr(hint),tr(L"Apply"),tr(L"Cancel"),initial,palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 d.maxLength=maxLength;
 busy=true;const bool ok=d.run(hwnd);busy=false;
 if(ok)out=std::move(d.value);return ok;
}
int chooseSyncDraft(HWND hwnd){
 const auto& list=syncSetup.drafts();if(list.empty())return -1;
 HMENU menu=CreatePopupMenu();if(!menu)return -1;
 for(std::size_t i=0;i<list.size();++i){
  auto label=wide(list[i].name);for(auto& ch:label)if(ch==L'&')ch=L'+';
  label+=L" / "+wide(list[i].device.id);
  AppendMenuW(menu,MF_STRING,6800+i,label.c_str());
 }
 RECT r{};GetWindowRect(hwnd,&r);busy=true;
 auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);return id>=6800&&id-6800<list.size()?static_cast<int>(id-6800):-1;
}
void completeSyncSettings(HWND hwnd){
 if(!syncSettingsTask.valid()||syncSettingsTask.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
 KillTimer(hwnd,syncSettingsTimer);syncSettingsLoading=false;
 try{
  auto result=syncSettingsTask.get();
  std::wstring active=syncHistoryPath();
  std::wstring activePath(active.c_str(),active.size());
  if(!result.ready||!dk::sameDatabasePath(result.historyDatabasePath,activePath)){
   syncSettingsReady=false;syncDeviceId.clear();syncCertificatePin.clear();syncTrustedPeers.clear();syncEnabled=false;syncReceiveToClipboard=false;
   RemovePropW(hwnd,L"Daste.SyncIdentityReady");RemovePropW(hwnd,L"Daste.SyncDeviceIdLength");RemovePropW(hwnd,L"Daste.SyncCertificatePinLength");RemovePropW(hwnd,L"Daste.SyncDisplayNameLength");
   RemovePropW(hwnd,L"Daste.SyncEnabledState");RemovePropW(hwnd,L"Daste.ReceiveClipboardState");
  }else{
   syncSettingsReady=true;syncDeviceId=std::move(result.deviceId);syncCertificatePin=std::move(result.certificatePin);syncTrustedPeers=std::move(result.trustedPeers);syncLocalName=wide(result.displayName);
   syncEnabled=result.preferences.enabled;syncReceiveToClipboard=result.preferences.receiveToClipboard;
   if(!nativeScope())dk::panel::PanelProfile::SetProfileString(L"DasteSyncDisplayName",std::wstring(syncLocalName.c_str()));
   SetPropW(hwnd,L"Daste.SyncIdentityReady",reinterpret_cast<HANDLE>(INT_PTR(1)));
   SetPropW(hwnd,L"Daste.SyncDeviceIdLength",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(syncDeviceId.size())));
   SetPropW(hwnd,L"Daste.SyncCertificatePinLength",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(syncCertificatePin.size())));
   SetPropW(hwnd,L"Daste.SyncDisplayNameLength",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(syncLocalName.size())));
   SetPropW(hwnd,L"Daste.SyncEnabledState",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(syncEnabled?2:1)));
   SetPropW(hwnd,L"Daste.ReceiveClipboardState",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(syncReceiveToClipboard?2:1)));
   if(result.trustChangeRequested&&result.trustChangeSucceeded){
    bool stillTrusted=false;for(const auto& entry:syncTrustedPeers)if(entry.device==peerConnectionPeer)stillTrusted=true;
    if(!stillTrusted){if(peerConnectionControl)peerConnectionControl->cancel();peerConnectionLast=dk::sync::PeerConnectionPhase::idle;}
    for(const auto& w:liveSync.workers())
     if(std::none_of(syncTrustedPeers.begin(),syncTrustedPeers.end(),[&](const auto& p){return p.device==w->request().peer;}))w->cancel();
    auto startup=loadStartupSync();
    startup.erase(std::remove_if(startup.begin(),startup.end(),[&](const auto& r){return std::none_of(syncTrustedPeers.begin(),syncTrustedPeers.end(),[&](const auto& p){return p.device==r.peer;});}),startup.end());
    saveStartupSync(startup);
   }
   if(result.trustChangeRequested)prompt(hwnd,tr(result.trustChangeSucceeded?L"Device trust updated. Transport remains disconnected.":L"Device trust change rejected."),L"Daste",MB_OK);
  }
 }catch(...){
  syncSettingsReady=false;syncDeviceId.clear();syncCertificatePin.clear();syncTrustedPeers.clear();syncEnabled=false;syncReceiveToClipboard=false;
  RemovePropW(hwnd,L"Daste.SyncIdentityReady");RemovePropW(hwnd,L"Daste.SyncDeviceIdLength");RemovePropW(hwnd,L"Daste.SyncCertificatePinLength");RemovePropW(hwnd,L"Daste.SyncDisplayNameLength");
  RemovePropW(hwnd,L"Daste.SyncEnabledState");RemovePropW(hwnd,L"Daste.ReceiveClipboardState");
 }
 InvalidateRect(hwnd,nullptr,FALSE);
}
void loadSyncSettings(HWND hwnd,const std::string& renameTo,dk::sync::win::WindowsSyncSettingsRequest request){
 if(syncSettingsTask.valid()){
  if(syncSettingsTask.wait_for(std::chrono::milliseconds(0))==std::future_status::ready)completeSyncSettings(hwnd);
  else{
   if(!renameTo.empty()||request.candidate||request.revokePeer)prompt(hwnd,tr(L"Sync storage is busy. Try again shortly."),L"Daste",MB_OK);
   else SetTimer(hwnd,syncSettingsTimer,100,nullptr);
   return;
  }
 }
 std::wstring current=syncHistoryPath();
 request.historyDatabasePath.assign(current.c_str(),current.size());
 if(nativeScope()){if(!sameDatabase())return;request.sidecarDatabasePath=nativeSidecar();}
 request.defaultDisplayName=syncLocalName.empty()?"Windows PC":utf8(syncLocalName);
 request.renameDisplayName=renameTo;
 syncSettingsLoading=true;syncSettingsReady=false;
 RemovePropW(hwnd,L"Daste.SyncIdentityReady");
 if(!syncSettingsTask.start([request,trial=nativeScope()]() {if(trial&&!dk::app::prepareNativeTrialSync(request.historyDatabasePath,request.sidecarDatabasePath))return dk::sync::win::WindowsSyncSettingsResult{};return dk::sync::win::runWindowsSyncSettingsJob(request);})){
  syncSettingsLoading=false;syncSettingsReady=false;
  prompt(hwnd,tr(L"Could not start local sync storage."),L"Daste",MB_OK|MB_ICONWARNING);
  return;
 }
 SetTimer(hwnd,syncSettingsTimer,100,nullptr);
 InvalidateRect(hwnd,nullptr,FALSE);
}
void pollPeerConnection(HWND hwnd){
 if(!peerConnectionTask.valid())return;
 std::wstring active=syncHistoryPath();
 std::wstring current(active.c_str(),active.size());
 if(((nativeScope()&&!sameDatabase())||!dk::sameDatabasePath(current,peerConnectionHistoryPath))&&peerConnectionControl)peerConnectionControl->cancel();
 if(peerConnectionTask.wait_for(std::chrono::milliseconds(0))==std::future_status::ready){
  KillTimer(hwnd,peerConnectionTimer);
  try{auto result=peerConnectionTask.get();peerConnectionLast=result.phase;if(result.boundPort)peerConnectionPort=result.boundPort;}
  catch(...){peerConnectionLast=dk::sync::PeerConnectionPhase::failed;}
  if(!dk::sameDatabasePath(current,peerConnectionHistoryPath))peerConnectionLast=dk::sync::PeerConnectionPhase::cancelled;
  peerConnectionControl.reset();
  if(dk::panel::nativeProfile()){
   if(peerConnectionLast==dk::sync::PeerConnectionPhase::applied&&(peerConnectionMode==dk::sync::PeerConnectionMode::sendText||peerConnectionMode==dk::sync::PeerConnectionMode::sendPayload))
    dk::panel::PanelProfile::SetProfileLong(L"DasteNativeTotalSyncSent",dk::panel::PanelProfile::GetProfileLong(L"DasteNativeTotalSyncSent",0)+1);
   if(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncErrorLog",0)!=0){
    if(peerConnectionLast==dk::sync::PeerConnectionPhase::denied)dk::win32::tools::logSyncEvent(true,"manual_transfer_denied");
    else if(peerConnectionLast==dk::sync::PeerConnectionPhase::failed)dk::win32::tools::logSyncEvent(true,"manual_transfer_failed");
   }
   observeSyncPostActions();
  }
  if((peerConnectionMode==dk::sync::PeerConnectionMode::receiveText||peerConnectionMode==dk::sync::PeerConnectionMode::receivePayload)&&dk::sameDatabasePath(current,peerConnectionHistoryPath)){
   // Even a lost ACK or late cancellation can follow a successful commit.
   historyDirty=true;scheduleHistoryRefresh(hwnd,90);
  }
  if(peerConnectionMode!=dk::sync::PeerConnectionMode::probe){
   status=peerConnectionStatus();
   if(historyDirty)operationNotice=status;
  }
 }else if(peerConnectionMode!=dk::sync::PeerConnectionMode::probe){
  status=peerConnectionStatus();
 }
 if(IsWindowVisible(hwnd))InvalidateRect(hwnd,nullptr,FALSE);
}
void startPeerConnection(HWND hwnd,dk::sync::PeerConnectionMode mode=dk::sync::PeerConnectionMode::probe,
                         std::int64_t clipId=0,std::int64_t crc=0,const std::wstring& summary={},bool persistent=false,bool autoQueue=false,bool autoTransfer=false,bool autoImages=false){
 if(archivePreview||(nativeScope()&&(!sameDatabase()||!nativeCaptureActive())))return;
 using namespace dk::sync;
 const bool sending=mode==PeerConnectionMode::sendText||mode==PeerConnectionMode::sendPayload;
 const bool receiving=mode==PeerConnectionMode::receiveText||mode==PeerConnectionMode::receivePayload;
 const bool rich=mode==PeerConnectionMode::sendPayload||mode==PeerConnectionMode::receivePayload;
 if(liveSync.active()&&!persistent){
  prompt(hwnd,tr(L"Stop the background connection before manual transfer."),L"Daste",MB_OK);return;
 }
 if(peerConnectionTask.valid()){
  if(sending){
   prompt(hwnd,tr(L"Another device operation is running."),L"Daste",MB_OK);return;
  }
  if(peerConnectionControl)peerConnectionControl->cancel();
  InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 if(!syncSettingsReady||syncSettingsLoading||syncTrustedPeers.empty()){
  if(!syncSettingsLoading)loadSyncSettings(hwnd);
  prompt(hwnd,tr(L"Open Secure sync settings and trust a device on both computers before transfer. If loading, retry when ready."),L"Daste",MB_OK);return;
 }
 std::wstring initialDb=syncHistoryPath();
 const std::wstring initialHistory(initialDb.c_str(),initialDb.size());
 if(sending&&(!sameDatabase()||clipId<=0))return;
 const auto peers=syncTrustedPeers;
 const dk::core::DeviceIdentity local{syncDeviceId,syncCertificatePin};
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(std::size_t i=0;i<peers.size();++i){
  auto label=wide(peers[i].name);for(auto& ch:label)if(ch==L'&')ch=L'+';
  label+=L" / "+wide(peers[i].device.id);
  AppendMenuW(menu,MF_STRING,6950+i,label.c_str());
 }
 RECT rect{};GetWindowRect(hwnd,&rect);busy=true;
 auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,rect.left+24,rect.top+120,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);
 if(selected<6950||selected-6950>=peers.size())return;
 const auto peer=peers[selected-6950].device;
 const auto peerName=wide(peers[selected-6950].name);
 bool listen=receiving;
 if(mode==PeerConnectionMode::probe){
  const auto role=prompt(hwnd,tr(L"Yes: listen on this computer. No: connect to the other computer. Cancel: do nothing."),tr(persistent?L"Start background connection":L"Connection test"),MB_YESNOCANCEL|MB_DEFBUTTON3|MB_ICONQUESTION);
  if(role!=IDYES&&role!=IDNO)return;
  listen=role==IDYES;
 }
 std::wstring address,portText;
 // Remember endpoint only, scoped to exact local/peer identities, role and
 // history path. No persisted service permission or automatic startup.
 std::wstring defaultAddress=peerConnectionAddress;
 std::wstring defaultPort=peerConnectionPort?std::to_wstring(peerConnectionPort):defaultSyncPortText();
 const auto endpointKey=wide(local.id+"/"+local.pin+"/"+peer.id+"/"+peer.pin)+(listen?L"/listen/":L"/connect/")+initialHistory;
 if(persistent){
  const auto saved=dk::panel::PanelProfile::GetProfileString(L"DasteLiveEndpointKey",L"");
  if(std::wstring(saved.c_str(),saved.size())==endpointKey){
   const auto a=dk::panel::PanelProfile::GetProfileString(L"DasteLiveEndpointAddress",L"");
   const auto p=dk::panel::PanelProfile::GetProfileString(L"DasteLiveEndpointPort",defaultSyncPortText().c_str());
   defaultAddress=a.c_str();defaultPort=p.c_str();
  }
 }
 const auto remembered=rememberedSync();
 const auto* savedPeer=rememberedPeer(remembered,local,peer,initialHistory);
 if(savedPeer&&savedPeer->role==(listen?PeerConnectionRole::listen:PeerConnectionRole::connect)){
  defaultAddress=savedPeer->address;defaultPort=std::to_wstring(savedPeer->port);
 }
 if(listen&&defaultAddress.empty())defaultAddress=suggestedSyncAddress();
 if(!syncInput(hwnd,listen?L"Local IPv4 address":L"Remote IP address",
     listen?L"Use this computer\'s Tailscale or LAN IPv4 address. Do not use 0.0.0.0.":L"Enter the listening computer\'s IP address.",
     defaultAddress,address))return;
 if(!syncInput(hwnd,L"Connection port",L"Enter the same port on both computers.",defaultPort,portText))return;
 unsigned int port=0;
 if(portText.empty()||portText.size()>5){prompt(hwnd,tr(L"Invalid connection endpoint."),L"Daste",MB_OK);return;}
 for(wchar_t ch:portText){
  if(ch<L'0'||ch>L'9'){prompt(hwnd,tr(L"Invalid connection endpoint."),L"Daste",MB_OK);return;}
  port=port*10+static_cast<unsigned int>(ch-L'0');
 }
 if(!port||port>65535||address.empty()||address.size()>64||(persistent&&!privateIpv4(address))){prompt(hwnd,tr(L"Invalid connection endpoint."),L"Daste",MB_OK);return;}
 AutoCapturePolicy capturePolicy;
 if(autoQueue){
  std::wstring allow,exclude;
  const auto savedAllow=dk::panel::PanelProfile::GetProfileString(L"DasteAutoAllowedApps",L"notepad.exe");
  const auto savedExclude=dk::panel::PanelProfile::GetProfileString(L"DasteAutoExcludedApps",L"");
  if(!syncInput(hwnd,L"Automatic sync allowed apps",L"Exact executable names separated by semicolons, e.g. notepad.exe;wordpad.exe",savedPeer?savedPeer->capturePolicy.allowed:std::wstring(savedAllow.c_str()),allow))return;
  if(!syncInput(hwnd,L"Automatic sync excluded apps",L"Excluded executable names separated by semicolons. Exclusions override allowed apps.",savedPeer?savedPeer->capturePolicy.excluded:std::wstring(savedExclude.c_str()),exclude))return;
  capturePolicy={allow,exclude,autoImages};
  if(!autoPolicyValid(capturePolicy)){prompt(hwnd,tr(L"Invalid application list."),L"Daste",MB_OK);return;}
 }
 const auto* title=autoImages?L"Start automatic text and image sync":autoTransfer?L"Start automatic text sync":autoQueue?L"Queue new Notepad text":persistent?L"Start background connection":rich?(sending?L"Send image or rich text":L"Receive one rich clip"):(sending?L"Send text to device":receiving?L"Receive one text clip":L"Connection test");
 // The visible summary may be truncated; explicitly say this is the full
 // selected text record, not merely the summary shown in the confirmation.
 std::wstring message=std::wstring(tr(title))+L": "+peerName+L"\n"+address+L":"+std::to_wstring(port)+L"\n";
 if(sending){
  auto excerpt=summary.substr(0,160);if(summary.size()>160)excerpt+=L"...";
  message+=excerpt+L"\n"+tr(rich?L"Send all supported formats of this clip? Choose Receive one rich clip on the other device. Unsupported formats are rejected; no automatic conversion.":L"Send the entire selected plain-text clip to this trusted device? Do not send passwords or sensitive text.");
 }else if(receiving){
  message+=tr(rich?L"Allow one image or rich-text clip from this trusted device? It will be saved to history only, without changing your system clipboard.":L"Allow one text clip from this trusted device to be saved in your history? Your system clipboard will not change.");
 }else message+=tr(autoImages?L"Automatically send supported text and images from allowed apps and receive them into history? Both devices must select this mode. Previously queued automatic clips may be sent.":autoTransfer?L"Automatically send plain text from allowed apps and pending automatic text for this device, and receive text into history? Do not copy secrets.":autoQueue?L"Queue new text from allowed apps for this device? No automatic transfer in this mode.":persistent?L"Keep an encrypted connection to this device until stopped or Daste exits? Only connection status is exchanged. Clipboard synchronization is not enabled.":L"One-time encrypted connection test. No clipboard data will be sent. Click the connection row again to cancel.");
 if(autoQueue)message+=L"\n"+std::wstring(tr(L"Automatic sync allowed apps"))+L": "+capturePolicy.allowed+L"\n"+tr(L"Automatic sync excluded apps")+L": "+capturePolicy.excluded;
 if(prompt(hwnd,message.c_str(),tr(title),MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
 if(!IsWindow(hwnd)||!syncSettingsReady||syncSettingsLoading||peerConnectionTask.valid()||(!persistent&&liveSync.active()))return;
 if(local.id!=syncDeviceId||local.pin!=syncCertificatePin||
    std::none_of(syncTrustedPeers.begin(),syncTrustedPeers.end(),[&](const auto& p){return p.device==peer;}))return;
 std::wstring active=syncHistoryPath();
 PeerConnectionRequest request;
 request.historyDatabasePath.assign(active.c_str(),active.size());
 if(!dk::sameDatabasePath(initialHistory,request.historyDatabasePath))return;
 if(sending&&(!sameDatabase()||selection.size()!=1||layout.selected>=page.rows.size()||
    page.rows[layout.selected].id!=clipId||page.rows[layout.selected].crc!=crc))return;
 request.mode=mode;request.selectedClipId=clipId;request.expectedCrc=crc;
 request.address=address;request.port=static_cast<std::uint16_t>(port);
 request.role=listen?PeerConnectionRole::listen:PeerConnectionRole::connect;
 request.local=local;request.peer=peer;request.explicitlyConfirmed=true;
 if(nativeScope()){request.historyBackend=HistoryBackendKind::native;request.sidecarDatabasePath=nativeSidecar();}
 if(persistent){
  if(!host||!IsWindow(host))return;
  SyncServiceRequest live{request.historyDatabasePath,request.sidecarDatabasePath,request.address,request.port,request.role,request.local,request.peer,true,autoQueue,autoTransfer,capturePolicy};live.historyBackend=request.historyBackend;
  if(!startLiveRequest(host,live)){
   prompt(hwnd,tr(L"Could not start background connection. Check duplicate peer or listener port."),L"Daste",MB_OK);return;
  }
  if(autoTransfer&&persistSyncProfile()){
   auto remembered=rememberedSync();
   remembered.erase(std::remove_if(remembered.begin(),remembered.end(),[&](const auto& r){return r.peer==live.peer||r.local!=live.local||r.historyDatabasePath!=live.historyDatabasePath;}),remembered.end());
   if(startupValid(live)&&remembered.size()<8)remembered.push_back(live);
   saveRememberedSync(remembered);
   const bool resume=persistSyncProfile()&&prompt(hwnd,tr(L"Allow this exact device and application policy to resume automatic sync whenever Daste starts? Previously queued automatic clips may be sent."),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES;
   auto saved=loadStartupSync();
   saved.erase(std::remove_if(saved.begin(),saved.end(),[&](const auto& r){return r.peer==live.peer||r.local!=live.local||r.historyDatabasePath!=live.historyDatabasePath;}),saved.end());
   if(resume&&startupValid(live)&&saved.size()<8)saved.push_back(live);
   saveStartupSync(saved);
  }
  if(autoQueue&&!nativeScope()){
   dk::panel::PanelProfile::SetProfileString(L"DasteAutoAllowedApps",std::wstring(capturePolicy.allowed.c_str()));
   dk::panel::PanelProfile::SetProfileString(L"DasteAutoExcludedApps",std::wstring(capturePolicy.excluded.c_str()));
  }
  if(!nativeScope()){dk::panel::PanelProfile::SetProfileString(L"DasteLiveEndpointAddress",std::wstring(address.c_str()));
  dk::panel::PanelProfile::SetProfileString(L"DasteLiveEndpointPort",std::wstring(portText.c_str()));
  dk::panel::PanelProfile::SetProfileString(L"DasteLiveEndpointKey",std::wstring(endpointKey.c_str()));}
  InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 auto control=std::make_shared<PeerConnectionControl>();
 if(!SetTimer(hwnd,peerConnectionTimer,100,nullptr)){
  prompt(hwnd,tr(L"Could not start connection test."),L"Daste",MB_OK|MB_ICONWARNING);return;
 }
 if(!peerConnectionTask.start([request,control]{return runPeerConnection(request,control);})){
  KillTimer(hwnd,peerConnectionTimer);
  prompt(hwnd,tr(L"Could not start connection test."),L"Daste",MB_OK|MB_ICONWARNING);return;
 }
 peerConnectionControl=std::move(control);
 peerConnectionLast=PeerConnectionPhase::starting;peerConnectionMode=mode;
 if(mode!=PeerConnectionMode::probe)status=peerConnectionStatus();
 peerConnectionHistoryPath=request.historyDatabasePath;
 peerConnectionPeer=peer;peerConnectionAddress=address;peerConnectionPort=request.port;
 InvalidateRect(hwnd,nullptr,FALSE);
}
void manageSyncDevices(HWND hwnd){
 using namespace dk::sync;
 const auto peers=syncTrustedPeers;
 if(peers.empty()){prompt(hwnd,tr(L"No trusted devices"),L"Daste",MB_OK);return;}
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(std::size_t i=0;i<peers.size();++i){
  auto label=wide(peers[i].name);for(auto& c:label)if(c==L'&')c=L'+';
  auto w=std::find_if(liveSync.workers().begin(),liveSync.workers().end(),[&](const auto& w){return w->request().peer==peers[i].device;});
  label+=L" · "+(w==liveSync.workers().end()?std::wstring(tr(L"Off")):livePhaseText((*w)->phase()));
  AppendMenuW(menu,MF_STRING,7100+i,label.c_str());
 }
 RECT r{};GetWindowRect(hwnd,&r);busy=true;
 auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);
 if(selected<7100||selected-7100>=peers.size())return;
 const auto peer=peers[selected-7100].device;
 if(std::none_of(syncTrustedPeers.begin(),syncTrustedPeers.end(),[&](const auto& p){return p.device==peer;}))return;
 auto info=wide(peers[selected-7100].name)+L"\n"+wide(peer.id)+L"\n"+wide(peer.pin)+L"\n";
 for(const auto& w:liveSync.workers())if(w->request().peer==peer){
  info+=livePhaseText(w->phase())+L" · "+w->request().address+L":"+std::to_wstring(w->request().port)+L"\n"+tr(L"Pending")+L" "+std::to_wstring(w->pending())+L" · "+liveIssueText(w->issue())+L"\n";
 }
 info+=captureDetails();prompt(hwnd,info.c_str(),tr(L"Manage sync devices"),MB_OK);
 HMENU actions=CreatePopupMenu();if(!actions)return;
 AppendMenuW(actions,MF_STRING,7110,tr(L"Stop this device"));
 AppendMenuW(actions,MF_STRING,7111,tr(L"Clear this device automatic queue"));
 AppendMenuW(actions,MF_STRING,7112,tr(L"Disable sync on startup for this device"));
 busy=true;auto action=styledMenu(hwnd,actions,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);busy=false;DestroyMenu(actions);
 if(action==7110&&confirmOption(hwnd,L"Stop this device and disable its startup sync?")){forgetStartupPeer(peer);liveSync.cancelPeer(peer);autoCaptureMailbox.invalidatePending();}
 else if(action==7111&&confirmOption(hwnd,L"Clear this device's pending automatic deliveries? Manual queue and history remain.")){autoCaptureMailbox.invalidatePending();if(!liveSync.purgePeer(peer))prompt(hwnd,tr(L"Start this device service to clear its queue."),L"Daste",MB_OK);}
 else if(action==7112)forgetStartupPeer(peer);
 InvalidateRect(hwnd,nullptr,FALSE);
}
// The same background connection and saved policy are used after enrollment.
void CALLBACK inviteTick(HWND owner,UINT,UINT_PTR id,DWORD){
 using namespace dk::sync;
 if(owner!=inviteHost||id!=inviteTimer||!inviteTask.valid())return;
 const auto db=syncHistoryPath();const std::wstring current(db.c_str(),db.size());
 if(((nativeScope()&&!sameDatabase())||!dk::sameDatabasePath(current,pendingInvite.historyDatabasePath))&&inviteControl)inviteControl->cancel();
 if(inviteTask.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready){
  if(inviteControl&&inviteControl->phase.load()==InvitePhase::listening&&inviteControl->boundPort.load()==invitePort(pendingInvite.invitation)){
   inviteStatus=tr(L"Invitation waiting for the other device.");
   if(inviteDisplayPending&&panel&&IsWindow(panel)&&IsWindowVisible(panel)&&!busy&&!modalDepth){
    inviteDisplayPending=false;const auto code=encodeInvite(pendingInvite.invitation,inviteNow());std::wstring ignored;
    if(!code.empty())syncInput(panel,L"Secret invitation (7 days)",L"Send privately to your other computer. Keep Daste running. The code is one-use; cancel to revoke it.",code,ignored,512);
   }
  }
  return;
 }
 KillTimer(owner,inviteTimer);inviteHost=nullptr;inviteDisplayPending=false;
 InviteResult result;try{result=inviteTask.get();}catch(...){}
 inviteControl.reset();
 const auto request=pendingInvite;pendingInvite={};
 if(result.phase==InvitePhase::paired&&(!nativeScope()||sameDatabase())&&dk::sameDatabasePath(current,request.historyDatabasePath)){
  SyncServiceRequest live{request.historyDatabasePath,request.sidecarDatabasePath,request.invitation.address,request.invitation.port,
   request.listen?PeerConnectionRole::listen:PeerConnectionRole::connect,request.local,result.peer,true,true,true,invitePolicy};if(nativeScope())live.historyBackend=HistoryBackendKind::native;
  if(startLiveRequest(owner,live)){
   if(persistSyncProfile()){dk::panel::PanelProfile::SetProfileString(L"DasteAutoAllowedApps",std::wstring(invitePolicy.allowed.c_str()));
   dk::panel::PanelProfile::SetProfileString(L"DasteAutoExcludedApps",std::wstring(invitePolicy.excluded.c_str()));
   auto entries=rememberedSync();entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& r){return r.peer==live.peer||r.local!=live.local||r.historyDatabasePath!=live.historyDatabasePath;}),entries.end());
   if(startupValid(live)&&entries.size()<8)entries.push_back(live);saveRememberedSync(entries);
   auto saved=loadStartupSync();saved.erase(std::remove_if(saved.begin(),saved.end(),[&](const auto& r){return r.peer==live.peer||r.local!=live.local||r.historyDatabasePath!=live.historyDatabasePath;}),saved.end());
   if(inviteResume&&startupValid(live)&&saved.size()<8)saved.push_back(live);saveStartupSync(saved);}
   inviteStatus=tr(L"Paired. Automatic encrypted sync starting.");
  }else inviteStatus=tr(L"Paired, but sync could not start. Open device management.");
  if(panel&&IsWindow(panel)&&!syncSettingsLoading)loadSyncSettings(panel);
 }else inviteStatus=tr(result.phase==InvitePhase::expired?L"Invitation expired.":result.phase==InvitePhase::cancelled?L"Invitation cancelled.":L"Pairing failed. Check Tailscale, firewall and invitation.");
 if(panel&&IsWindow(panel)&&IsWindowVisible(panel)){status=inviteStatus;InvalidateRect(panel,nullptr,FALSE);}
}
void startInvitation(HWND hwnd,bool listen){
 if(nativeScope()&&(!sameDatabase()||!nativeCaptureActive()))return;
 using namespace dk::sync;
 if(inviteTask.valid()){prompt(hwnd,tr(L"An invitation is already active. Cancel it first."),L"Daste",MB_OK);return;}
 if(!host||!IsWindow(host)||!syncSettingsReady||syncSettingsLoading||!dk::core::validIdentity({syncDeviceId,syncCertificatePin})){
  if(!syncSettingsLoading)loadSyncSettings(hwnd);
  prompt(hwnd,tr(L"Device identity is not ready. Retry after loading."),L"Daste",MB_OK);return;
 }
 const auto db=syncHistoryPath();
 InviteRequest r;r.historyDatabasePath.assign(db.c_str(),db.size());r.local={syncDeviceId,syncCertificatePin};r.listen=listen;r.confirmed=true;if(nativeScope())r.sidecarDatabasePath=nativeSidecar();
 std::wstring code;
 if(listen){
  std::wstring address,portText;
  if(!syncInput(hwnd,L"Local IPv4 address",L"Use this computer's Tailscale or LAN IPv4 address. Do not use 0.0.0.0.",suggestedSyncAddress(),address,15)||
     !syncInput(hwnd,L"Connection port",L"Enter an unused sync port; the invitation uses the next port.",defaultSyncPortText(),portText,5))return;
  unsigned port=0;for(auto c:portText){if(c<L'0'||c>L'9')return;port=port*10+static_cast<unsigned>(c-L'0');}
  if(!privateIpv4(address)||!port||port>65534){prompt(hwnd,tr(L"Invalid connection endpoint."),L"Daste",MB_OK);return;}
  auto secret=randomInviteSecret();if(!secret){prompt(hwnd,tr(L"Could not generate secure invitation."),L"Daste",MB_OK);return;}
  const bool images=prompt(hwnd,tr(L"Also allow supported image synchronization?"),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES;
  r.invitation={r.local,address,static_cast<std::uint16_t>(port),inviteNow()+inviteLifetime,*secret,images};
  code=encodeInvite(r.invitation,inviteNow());if(code.empty())return;
 }else{
  if(!syncInput(hwnd,L"Join invitation",L"Paste the secret invitation from your other computer.",L"",code,512))return;
  auto decoded=decodeInvite(code,inviteNow());if(!decoded){prompt(hwnd,tr(L"Invalid or expired invitation."),L"Daste",MB_OK);return;}
  r.invitation=std::move(*decoded);
  if(r.invitation.inviter.id==r.local.id||r.invitation.inviter.pin==r.local.pin){prompt(hwnd,tr(L"Cannot pair this device with itself."),L"Daste",MB_OK);return;}
 }
 const auto savedAllow=dk::panel::PanelProfile::GetProfileString(L"DasteAutoAllowedApps",L"notepad.exe");
 const auto savedExclude=dk::panel::PanelProfile::GetProfileString(L"DasteAutoExcludedApps",L"");
 AutoCapturePolicy policy;
 if(!syncInput(hwnd,L"Automatic sync allowed apps",L"Exact executable names separated by semicolons, e.g. notepad.exe;wordpad.exe",savedAllow.c_str(),policy.allowed)||
    !syncInput(hwnd,L"Automatic sync excluded apps",L"Excluded executable names separated by semicolons. Exclusions override allowed apps.",savedExclude.c_str(),policy.excluded))return;
 policy.images=r.invitation.images;
 if(!autoPolicyValid(policy)){prompt(hwnd,tr(L"Invalid application list."),L"Daste",MB_OK);return;}
 std::wstring consent=tr(L"Authorize one trusted device and automatic bidirectional sync to history?")+
  std::wstring(L"\n")+r.invitation.address+L":"+std::to_wstring(r.invitation.port)+L"\n"+tr(L"Automatic sync allowed apps")+L": "+policy.allowed+L"\n"+tr(L"Automatic sync excluded apps")+L": "+policy.excluded+L"\n"+tr(policy.images?L"Text and images":L"Text only");
 if(prompt(hwnd,consent.c_str(),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
 const bool resume=persistSyncProfile()&&prompt(hwnd,tr(L"Allow this exact device and application policy to resume automatic sync whenever Daste starts? Previously queued automatic clips may be sent."),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES;
 const auto active=syncHistoryPath();
 if(!IsWindow(host)||!dk::sameDatabasePath(r.historyDatabasePath,std::wstring(active.c_str(),active.size()))||
    r.local!=dk::core::DeviceIdentity{syncDeviceId,syncCertificatePin})return;
 auto control=std::make_shared<InviteControl>();
 if(!SetTimer(host,inviteTimer,250,inviteTick)){prompt(hwnd,tr(L"Could not start pairing."),L"Daste",MB_OK);return;}
 inviteHost=host;pendingInvite=r;invitePolicy=policy;inviteResume=resume;inviteControl=control;
 if(!inviteTask.start([r,control]{return runPairingInvite(r,control);})){
  KillTimer(host,inviteTimer);inviteHost=nullptr;inviteControl.reset();pendingInvite={};prompt(hwnd,tr(L"Could not start pairing."),L"Daste",MB_OK);return;
 }
 inviteDisplayPending=listen;inviteStatus=tr(listen?L"Starting invitation listener.":L"Connecting to invitation.");
 InvalidateRect(hwnd,nullptr,FALSE);
}
void invitationStatus(HWND hwnd){
 if(inviteTask.valid()&&pendingInvite.listen&&inviteControl&&inviteControl->phase.load()==dk::sync::InvitePhase::listening&&inviteControl->boundPort.load()==dk::sync::invitePort(pendingInvite.invitation)){
  inviteDisplayPending=false;
  const auto code=dk::sync::encodeInvite(pendingInvite.invitation,dk::sync::inviteNow());
  if(!code.empty()){std::wstring ignored;syncInput(hwnd,L"Secret invitation (7 days)",L"Send privately to your other computer. Keep Daste running. The code is one-use; cancel to revoke it.",code,ignored,512);return;}
 }
 prompt(hwnd,inviteStatus.empty()?tr(L"No active invitation."):inviteStatus.c_str(),L"Daste",MB_OK);
}

void chooseDeviceTransfer(HWND hwnd){
 using namespace dk::sync;
 if(peerConnectionTask.valid()){
  if(peerConnectionControl)peerConnectionControl->cancel();
  InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 HMENU menu=CreatePopupMenu();if(!menu)return;
 const bool active=liveSync.active();
 AppendMenuW(menu,MF_STRING|(inviteTask.valid()?MF_GRAYED:0),6983,tr(L"Create invitation"));
 AppendMenuW(menu,MF_STRING|(inviteTask.valid()?MF_GRAYED:0),6984,tr(L"Join invitation"));
 AppendMenuW(menu,MF_STRING,6985,tr(L"Invitation status"));
 AppendMenuW(menu,MF_STRING|(inviteTask.valid()?0:MF_GRAYED),6986,tr(L"Cancel invitation"));
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING|(active?MF_GRAYED:0),6970,tr(L"Connection test"));
 AppendMenuW(menu,MF_STRING|(active?MF_GRAYED:0),6971,tr(L"Receive one text clip"));
 AppendMenuW(menu,MF_STRING|(active?MF_GRAYED:0),6972,tr(L"Receive one rich clip"));
 AppendMenuW(menu,MF_STRING,6973,tr(L"Start background connection"));
 AppendMenuW(menu,MF_STRING,6974,tr(L"Queue new Notepad text"));
 AppendMenuW(menu,MF_STRING,6975,tr(L"Start automatic text sync"));
 AppendMenuW(menu,MF_STRING,6976,tr(L"Start automatic text and image sync"));
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING|(active?0:MF_GRAYED),6977,tr(L"Sync status and queue"));
 AppendMenuW(menu,MF_STRING|(active?0:MF_GRAYED),6978,tr(L"Clear pending automatic queues"));
 AppendMenuW(menu,MF_STRING|(active?0:MF_GRAYED),6979,tr(L"Stop all background connections"));
 if(persistSyncProfile())AppendMenuW(menu,MF_STRING,6980,tr(L"Disable sync on startup"));
 AppendMenuW(menu,MF_STRING,6981,tr(L"Manage sync devices"));
 AppendMenuW(menu,MF_STRING,6982,tr(L"Capture diagnostics"));
 RECT r{};GetWindowRect(hwnd,&r);busy=true;
 const auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);
 if(selected==6983)startInvitation(hwnd,true);
 else if(selected==6984)startInvitation(hwnd,false);
 else if(selected==6985)invitationStatus(hwnd);
 else if(selected==6986&&inviteControl&&confirmOption(hwnd,L"Cancel this invitation?"))inviteControl->cancel();
 else if(selected==6970)startPeerConnection(hwnd);
 else if(selected==6971)startPeerConnection(hwnd,PeerConnectionMode::receiveText);
 else if(selected==6972)startPeerConnection(hwnd,PeerConnectionMode::receivePayload);
 else if(selected==6973)startPeerConnection(hwnd,PeerConnectionMode::probe,0,0,{},true);
 else if(selected==6974)startPeerConnection(hwnd,PeerConnectionMode::probe,0,0,{},true,true);
 else if(selected==6975)startPeerConnection(hwnd,PeerConnectionMode::probe,0,0,{},true,true,true);
 else if(selected==6976)startPeerConnection(hwnd,PeerConnectionMode::probe,0,0,{},true,true,true,true);
 else if(selected==6977&&liveSync.active())prompt(hwnd,(liveSyncDetails()+captureDetails()).c_str(),tr(L"Sync status and queue"),MB_OK);
 else if(selected==6978&&liveSync.active()){
  if(prompt(hwnd,tr(L"Clear pending automatic deliveries for active peers? Local history and manual queues are unchanged. New copies may still be queued."),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES){autoCaptureMailbox.invalidatePending();liveSync.purge();}
 }else if(selected==6979&&liveSync.active()){
  if(prompt(hwnd,tr(!persistSyncProfile()?L"Stop native trial connections?":L"Stop all background connections and disable sync on startup?"),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES){clearStartupSync();liveSync.cancel();}
 }else if(selected==6980){clearStartupSync();prompt(hwnd,tr(L"Sync on startup disabled."),L"Daste",MB_OK);}
 else if(selected==6981)manageSyncDevices(hwnd);
 else if(selected==6982)prompt(hwnd,captureDetails().c_str(),tr(L"Capture diagnostics"),MB_OK);
 InvalidateRect(hwnd,nullptr,FALSE);
}
void syncSetupSetting(HWND hwnd,int choice){
 if(syncReadOnly(choice))return;
 if(settingsPage==syncPage){
  if(choice==0){
   if(!syncSettingsReady||syncSettingsLoading||!dk::core::validPin(syncCertificatePin)){prompt(hwnd,tr(L"Local certificate unavailable."),L"Daste",MB_OK);return;}
   std::wstring info=std::wstring(tr(L"Local device ID"))+L": "+wide(syncDeviceId)+L"\n"+tr(L"Certificate fingerprint")+L":\n";
   for(std::size_t n=0;n<syncCertificatePin.size();n+=16)info+=wide(syncCertificatePin.substr(n,16))+L"\n";
   info+=tr(L"Verify the full fingerprint on both devices.");prompt(hwnd,info.c_str(),L"Daste",MB_OK);
   std::wstring ignored;syncInput(hwnd,L"Public pairing code",L"Copy this code to the other device. It is not a secret and does not grant trust.",dk::sync::pairingCode({syncDeviceId,syncCertificatePin}),ignored,210);return;
  }
  if(choice==1){
   std::wstring name;
   if(syncInput(hwnd,L"Local device name",L"Choose a device label, not a credential.",syncLocalName,name)){
    const auto encoded=utf8(name);
    if(!dk::core::validDeviceName(encoded)){prompt(hwnd,tr(L"Invalid device information."),L"Daste",MB_OK);return;}
    if(syncSettingsLoading){prompt(hwnd,tr(L"Sync storage is busy. Try again shortly."),L"Daste",MB_OK);return;}
    if(name!=syncLocalName)loadSyncSettings(hwnd,encoded);
   }
  }else if(choice==2)goSettingsPage(hwnd,syncDevicesPage);
  else if(choice==3&&dk::panel::nativeProfile())chooseDeviceTransfer(hwnd);
  else if(choice==4&&dk::panel::nativeProfile()){
   const bool on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncReceiveToClipboard",0)!=0;
   if(!on&&!confirmOption(hwnd,language?L"将接收到的可信设备同步条目自动写入本机系统剪贴板？":L"Automatically place incoming synchronized clips onto this computer's system clipboard?"))return;
   dk::panel::PanelProfile::SetProfileLong(L"DasteNativeSyncReceiveToClipboard",!on);
  }
  else if(choice==6)goSettingsPage(hwnd,syncDetailsPage);
  else if(choice==7)goSettingsPage(hwnd,systemPage);
  return;
 }
 if(settingsPage==syncDetailsPage){
  if(choice==0){auto v=editCoreNumber(hwnd,L"Default sync port",defaultSyncPort(),65534);if(v>=1)dk::panel::PanelProfile::SetProfileLong(L"DasteNativeDefaultSyncPort",v);return;}
  if(choice==1){
   const bool on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncReceiveToClipboard",0)!=0;
   if(!on&&!confirmOption(hwnd,language?L"将接收到的可信设备同步条目自动写入本机系统剪贴板？":L"Automatically place incoming synchronized clips onto this computer's system clipboard?"))return;
   dk::panel::PanelProfile::SetProfileLong(L"DasteNativeSyncReceiveToClipboard",!on);return;
  }
  if(choice==2){dk::panel::PanelProfile::SetProfileLong(L"DasteNativeSyncNotifyOnReceive",!dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncNotifyOnReceive",0));return;}
  if(choice==3){dk::panel::PanelProfile::SetProfileLong(L"DasteNativeSyncAppendSender",!dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncAppendSender",1));return;}
  if(choice==4){
   const bool on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncErrorLog",0)!=0;
   if(!on&&!confirmOption(hwnd,language?L"将同步错误码和时间戳记录到本机 sync.log？不包含任何剪贴板内容或密钥。":L"Log sync error codes and timestamps locally to sync.log? Clipboard content and keys are excluded."))return;
   dk::panel::PanelProfile::SetProfileLong(L"DasteNativeSyncErrorLog",!on);return;
  }
  if(choice==7){goSettingsPage(hwnd,syncPage);return;}
  return;
 }
 if(choice==7){goSettingsPage(hwnd,syncPage);return;}
 if(choice==6){chooseDeviceTransfer(hwnd);return;}
 if(choice==0){manageSyncDevices(hwnd);return;}
 if(choice==1){
  if(syncSetup.drafts().size()>=dk::core::SyncSetup::limit){prompt(hwnd,tr(L"Device draft limit reached."),L"Daste",MB_OK);return;}
  std::wstring name,code;
  if(!syncInput(hwnd,L"Remote device name",L"Choose a device label, not a credential.",L"",name)||
     !syncInput(hwnd,L"Public pairing code",L"Paste the public pairing code from the other device.",L"",code,210))return;
  const auto identity=dk::sync::parsePairingCode(code);
  if(!identity||!syncSetup.add({*identity,utf8(name)})){
   prompt(hwnd,tr(L"Invalid or duplicate device information."),L"Daste",MB_OK|MB_ICONWARNING);return;
  }
  prompt(hwnd,tr(L"Device draft saved for this session. Pairing and transfer are not active."),L"Daste",MB_OK);return;
 }
 if(choice==5){if(!syncSetup.drafts().empty()&&confirmOption(hwnd,L"Clear all device drafts for this session?"))syncSetup.clear();return;}
 if(choice==4){
  if(!syncSettingsReady||syncSettingsLoading||syncTrustedPeers.empty())return;
  const auto peers=syncTrustedPeers;
  HMENU menu=CreatePopupMenu();if(!menu)return;
  for(std::size_t i=0;i<peers.size();++i){
   auto label=wide(peers[i].name);for(auto& ch:label)if(ch==L'&')ch=L'+';
   label+=L" / "+wide(peers[i].device.id);AppendMenuW(menu,MF_STRING,6900+i,label.c_str());
  }
  RECT r{};GetWindowRect(hwnd,&r);busy=true;
  auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);
  busy=false;DestroyMenu(menu);
  if(selected<6900||selected-6900>=peers.size())return;
  const auto peer=peers[selected-6900].device;
  if(!confirmOption(hwnd,L"Revoke this trusted device and discard its pending transfers?"))return;
  forgetStartupPeer(peer);liveSync.cancelPeer(peer);dk::sync::autoCaptureMailbox.invalidatePending();
  dk::sync::win::WindowsSyncSettingsRequest request;
  request.revokePeer=peer;request.expectedLocal={syncDeviceId,syncCertificatePin};request.explicitlyConfirmed=true;
  loadSyncSettings(hwnd,{},std::move(request));return;
 }
 if(choice<2||choice>3)return;
 int index=chooseSyncDraft(hwnd);if(index<0)return;
 const auto draft=syncSetup.drafts()[static_cast<std::size_t>(index)];
 if(choice==2){
  std::wstring info=std::wstring(tr(L"Remote device name"))+L": "+wide(draft.name)+L"\n"+tr(L"Remote device ID")+L": "+wide(draft.device.id)+L"\n"+tr(L"Certificate fingerprint")+L":\n";
  for(std::size_t n=0;n<draft.device.pin.size();n+=16){info+=wide(draft.device.pin.substr(n,16));info+=L"\n";}
  if(!syncSettingsReady||syncSettingsLoading||!dk::core::validPin(syncCertificatePin)){prompt(hwnd,tr(L"Local certificate unavailable."),L"Daste",MB_OK);return;}
  const auto started=dk::core::PairingSession::Clock::now();
  info+=tr(L"Verify the ID and full fingerprint directly on the other device. Trust does not start transfer.");
  if(prompt(hwnd,info.c_str(),tr(L"Verify and trust device"),MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
  std::wstring verifiedId,verifiedPin;
  if(!syncInput(hwnd,L"Remote device ID",L"Enter the ID from the other device.",L"",verifiedId)||
     !syncInput(hwnd,L"Certificate fingerprint",L"Enter the full 64-character SHA-256 fingerprint.",L"",verifiedPin))return;
  auto p=utf8(verifiedPin);for(char& ch:p)if(ch>='A'&&ch<='F')ch=char(ch-'A'+'a');
  dk::sync::win::WindowsSyncSettingsRequest request;
  request.candidate=draft;request.independentlyVerified={utf8(verifiedId),std::move(p)};
  request.expectedLocal={syncDeviceId,syncCertificatePin};request.pairingStarted=started;request.explicitlyConfirmed=true;
  loadSyncSettings(hwnd,{},std::move(request));return;
 }
 if(choice==3){std::wstring name;if(syncInput(hwnd,L"Rename device draft",L"Choose a device label, not a credential.",wide(draft.name),name)&&!syncSetup.rename(static_cast<std::size_t>(index),utf8(name)))prompt(hwnd,tr(L"Invalid device information."),L"Daste",MB_OK);}

}

void changeSetting(HWND hwnd,int choice){
 if(archivePreview)return;
 if(choice<0||choice>=settingCount()||busy||nativeSettingReadOnly(choice))return;
 if(settingsPage==displayPage){if(choice==6){renderer.requestHdr(!renderer.hdrRequested());refreshDisplayInfo(hwnd,true);refreshVisibleMaterial(hwnd);}else if(choice==7)goSettingsPage(hwnd,systemPage);}
 else if(settingsPage>=syncPage){syncSetupSetting(hwnd,choice);}
 else if(settingsPage>=capturePage){advancedSetting(hwnd,choice);}
 else if(settingsPage==appearancePage){
   switch(choice){
   case 0:themeMode=(themeMode+1)%3;dk::panel::PanelProfile::SetProfileLong(L"DasteAppearance",themeMode);applyTheme(hwnd);break;
   case 1:language=1-language;dk::panel::PanelProfile::SetProfileLong(L"DasteLanguage",language);updateLanguage(hwnd);break;
   case 2:animationPreference=!animationPreference;dk::panel::PanelProfile::SetProfileLong(L"DasteAnimations",animationPreference?1:0);if(!animationPreference){resetNavigation(hwnd);resetMotion(hwnd);resetVisual(hwnd);resetHover(hwnd);if(transition.active())settleTransition(hwnd);}break;
   case 3:chooseMaterial(hwnd);break;
   case 4:{const int value=chooseRange(hwnd,tr(L"Panel width"),panelWidthPercent,72,100,L"%",previewPanelWidth);if(value>=0)dk::panel::PanelProfile::SetProfileLong(L"DastePanelWidth",value);break;}
   case 5:{const int values[]={2,4,8,16};cacheMiB=nextChoice(cacheMiB,values,4);dk::panel::PanelProfile::SetProfileLong(L"DasteCacheMiB",cacheMiB);renderer.cacheBudget(cacheMiB);break;}
   case 6:chooseAccent(hwnd);break;
   case 7:chooseOpacity(hwnd);break;
   }
 }else if(settingsPage==historyPage){
   if(dk::panel::nativeProfile()&&choice<4){
    const wchar_t* keys[]={L"DasteNativeLimitEnabled",L"DasteNativeMaxEntries",L"DasteNativeExpireEnabled",L"DasteNativeRetentionDays"};
    if(choice==0||choice==2){auto on=dk::panel::PanelProfile::GetProfileLong(keys[choice],0);if(on||confirmRetention(hwnd))dk::panel::PanelProfile::SetProfileLong(keys[choice],!on);}
    else {auto v=editCoreNumber(hwnd,settingName(choice),dk::panel::PanelProfile::GetProfileLong(keys[choice],choice==1?1000:30),choice==1?1000000:36500);if(v>0&&(!dk::panel::PanelProfile::GetProfileLong(keys[choice-1],0)||confirmRetention(hwnd)))dk::panel::PanelProfile::SetProfileLong(keys[choice],v);}
    InvalidateRect(hwnd,nullptr,FALSE);return;
   }
   if(choice==0){auto enabled=dk::panel::legacyOptions().GetCheckForMaxEntries();if(enabled||confirmRetention(hwnd))dk::panel::legacyOptions().SetCheckForMaxEntries(!enabled);}
   else if(choice==1)editRetentionNumber(hwnd,false);
   else if(choice==2){auto enabled=dk::panel::legacyOptions().GetCheckForExpiredEntries();if(enabled||confirmRetention(hwnd))dk::panel::legacyOptions().SetCheckForExpiredEntries(!enabled);}
   else if(choice==3)editRetentionNumber(hwnd,true);
   else if(choice==5){if(dk::panel::nativeProfile())dk::panel::services().localCaptureSettings(hwnd);else captureRules(hwnd);if(!IsWindow(hwnd))return;}
   else if(choice==6)goSettingsPage(hwnd,capturePage);
   else if(choice==7)goSettingsPage(hwnd,statsPage);
 }else if(settingsPage==systemPage){
   if(choice==0)toggleStartup(hwnd);
   else if(choice==1){changePrimaryHotkey(hwnd);if(!IsWindow(hwnd))return;}
   else if(choice==2)toggleCapture(hwnd);
   else if(choice==3&&dk::panel::nativeProfile()){dk::panel::services().manageLocalHistory(hwnd);}
   else if(choice==3){HMENU menu=CreatePopupMenu();if(menu){AppendMenuW(menu,MF_STRING,1,tr(L"View / switch / import database"));AppendMenuW(menu,MF_STRING,2,tr(L"Prepare native history archive..."));AppendMenuW(menu,MF_STRING,3,tr(L"Roll back native trial state..."));AppendMenuW(menu,MF_STRING,4,tr(L"Browse native archive (read only)..."));AppendMenuW(menu,MF_STRING,5,tr(L"Start native core trial..."));auto pt=menuPoint(hwnd,4);busy=true;auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);if(selected==1)databaseInfo(hwnd);else if(selected==2||selected==3)nativeArchiveAction(hwnd,selected==3);else if(selected==4)switchArchiveReader(hwnd,true);else if(selected==5)switchArchiveReader(hwnd,true,true);}if(!IsWindow(hwnd))return;}
   else if(choice==5)updateCenter(hwnd);
   else if(choice==6){if(dk::panel::nativeProfile())dk::panel::services().openLocalImport(hwnd);else importProtectedClips(hwnd);}
   else if(choice==7)goSettingsPage(hwnd,dk::panel::nativeProfile()?shortcutsPage:capturePage);
   else if(choice==4){backgroundColor=-1;dk::panel::PanelProfile::SetProfileLong(L"DasteBackgroundColor",-1);themeMode=0;accentIndex=0;dk::panel::PanelProfile::SetProfileLong(L"DasteAccentColor",0);animationPreference=materialPreference=true;materialMode=defaultMaterial;dk::panel::PanelProfile::SetProfileLong(L"DasteMaterialMode",defaultMaterial);panelWidthPercent=100;cacheMiB=4;acrylicTint=12;systemAcrylicTint=12;systemAcrylicLuminosity=65;dk::LiquidGlass::setPersistentParameters({});savePersistentGlassParameters(dk::LiquidGlass::persistentParameters());saveAcrylicParameters();dk::panel::PanelProfile::SetProfileLong(L"DasteAppearance",0);dk::panel::PanelProfile::SetProfileLong(L"DasteAnimations",1);dk::panel::PanelProfile::SetProfileLong(L"DasteAcrylic",1);dk::panel::PanelProfile::SetProfileLong(L"DastePanelWidth",100);dk::panel::PanelProfile::SetProfileLong(L"DasteCacheMiB",4);renderer.cacheBudget(4);applyTheme(hwnd);resizePanelWidth(hwnd);}
 }else{
   if(choice==0){const int values[]={0,360,386,440,500};panelHeightDip=nextChoice(panelHeightDip,values,5);dk::panel::PanelProfile::SetProfileLong(L"DastePanelHeight",panelHeightDip);resizePanelWidth(hwnd);}
   else if(choice==1){const int value=chooseRange(hwnd,tr(L"Card width"),cardWidthDip,184,268,L"DIP",previewCardWidth);if(value>=0)dk::panel::PanelProfile::SetProfileLong(L"DasteCardWidth",value);}
   else if(choice==3){const int value=chooseRange(hwnd,tr(L"Display scaling"),uiScalePercent,80,125,L"%",previewUiScale);if(value>=0)dk::panel::PanelProfile::SetProfileLong(L"DasteUiScale",value);}
   else if(choice==5){
     layout.stackPins=!layout.stackPins;
     dk::panel::PanelProfile::SetProfileLong(L"DastePinnedStack",layout.stackPins?1:0);
     hovered=std::size_t(-1);cardActionHover=0;resetPinStack(hwnd);layout.normalize(clientWidth(hwnd));resetMotion(hwnd);
   }
   else if(choice==2){panelWidthPercent=100;panelHeightDip=0;cardWidthDip=220;uiScalePercent=100;layout.stackPins=true;dk::panel::PanelProfile::SetProfileLong(L"DastePinnedStack",1);resetPinStack(hwnd);dk::panel::PanelProfile::SetProfileLong(L"DasteUiScale",100);dk::panel::PanelProfile::SetProfileLong(L"DastePanelWidth",100);dk::panel::PanelProfile::SetProfileLong(L"DastePanelHeight",0);dk::panel::PanelProfile::SetProfileLong(L"DasteCardWidth",220);layout.cardWidth=220;renderer.dpi(static_cast<float>(uiDpi(hwnd)));rebuildEditFont(hwnd,GetDpiForWindow(hwnd));resizePanelWidth(hwnd);}
 }
 if(IsWindow(hwnd)){refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
}
void animateSettings(HWND hwnd){refreshDisplayInfo(hwnd,true);settingsReveal.begin(GetTickCount64(),animationsAllowed(),140);if(settingsReveal.active())startVisualTimer(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
void selectSettings(HWND hwnd){
 if(transition.closing()||busy)return;
 if(archivePreview){switchArchiveReader(hwnd,false);return;}
 if(nativeTrial){
  HMENU menu=CreatePopupMenu();if(!menu)return;AppendMenuW(menu,MF_STRING,1,tr(L"Return to live history"));AppendMenuW(menu,MF_STRING,2,tr(L"Native trial secure sync..."));AppendMenuW(menu,MF_STRING,3,tr(L"Native trial capture status"));
  auto pt=menuPoint(hwnd,4);busy=true;auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
  if(selected==1){if(peerConnectionTask.valid()||syncSettingsTask.valid()){prompt(hwnd,tr(L"Wait for the current device operation or cancel it first."),L"Daste",MB_OK);return;}if(prompt(hwnd,tr(L"Return to live history? Native changes are retained. Resume legacy capture manually in System settings."),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES)switchArchiveReader(hwnd,false);}
  else if(selected==2){if(!syncSettingsReady){loadSyncSettings(hwnd);prompt(hwnd,tr(L"Initializing separate native sync identity. Open this menu again when ready."),L"Daste",MB_OK);}else chooseDeviceTransfer(hwnd);}
  else if(selected==3)prompt(hwnd,tr(nativeTrial->capturing()?L"Native capture is active":L"Native capture is stopped"),L"Daste",MB_OK);
  return;
 }
 auto savedName=dk::panel::PanelProfile::GetProfileString(L"DasteSyncDisplayName",L"");syncLocalName=savedName.c_str();
 if(!dk::core::validDeviceName(utf8(syncLocalName)))syncLocalName.clear();
 resetMotion(hwnd);resetHover(hwnd);settingsOpen=true;settingsIndexOpen=false;RemovePropW(hwnd,L"Daste.SettingsIndex");updateView=false;settingsPage=appearancePage;settingsSelection=0;refreshAccess(hwnd);animateSettings(hwnd);
 setSearchVisible(hwnd,false);SetFocus(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
}
dk::SettingsGeometry settingsGeometry(float w){return dk::SettingsGeometry(w,static_cast<float>(uiStyle.settingsWidth),static_cast<float>(uiStyle.settingsHeight),static_cast<float>(uiStyle.settingsGap),panel?clientHeight(panel):386.f,(settingCount()+1)/2);}
float settingInset(float w){return settingsGeometry(w).edge;}
dk::PanelRect settingRect(float w,int i){return settingsGeometry(w).tile(i);}
dk::PanelRect settingTab(float w,int i){return settingsGeometry(w).tab(i);}
std::wstring settingValue(int i){
 if(dk::panel::nativeProfile()&&settingsPage==historyPage&&i<4){const wchar_t* keys[]={L"DasteNativeLimitEnabled",L"DasteNativeMaxEntries",L"DasteNativeExpireEnabled",L"DasteNativeRetentionDays"};const auto v=dk::panel::PanelProfile::GetProfileLong(keys[i],i==1?1000:i==3?30:0);return i==0||i==2?std::wstring(tr(v?L"On":L"Off")):std::to_wstring(v);}
 if(dk::panel::nativeProfile()&&settingsPage==historyPage&&i==5)return dk::panel::services().localCaptureSummary();
 if(dk::panel::nativeProfile()&&settingsPage==historyPage&&i==4)return language?L"收藏及置顶保留":L"Favorites and pins retained";
 if(dk::panel::nativeProfile()&&settingsPage==systemPage&&i==6)return language?L"合并历史 / 恢复备份":L"Merge history / restore backup";
 if(dk::panel::nativeProfile()&&settingsPage==systemPage&&i==3)return dk::panel::PanelProfile::GetDBPath();
 auto on=[](bool b){return tr(b?L"On":L"Off");};
 if(settingsPage>=syncPage)return syncSettingValue(i);
 if(settingsPage>=capturePage)return advancedValue(i);
 if(settingsPage==appearancePage){
   switch(i){
    case 0:return tr(themeMode==0?L"Follow system":themeMode==1?L"Light":L"Dark");
    case 1:return language?L"\u7b80\u4f53\u4e2d\u6587":L"English";
    case 2:return on(animationPreference);
    case 3:return std::wstring(materialName(materialPreference?materialMode:0))+((materialPreference&&!renderer.acrylicActive())?std::wstring(L" / ")+tr(L"Solid fallback"):L"");
    case 4:return std::to_wstring(panelWidthPercent)+L"%";
    case 5:return std::to_wstring(cacheMiB)+L" MiB";
    case 6:return tr(accentNames[(std::max)(0,(std::min)(5,accentIndex))]);
    case 7:return std::to_wstring(acrylicTint)+L"%";
   }
 }else if(settingsPage==historyPage){
   switch(i){case 0:return on(dk::panel::legacyOptions().GetCheckForMaxEntries()!=0);case 1:return std::to_wstring(dk::panel::legacyOptions().GetMaxEntries());case 2:return on(dk::panel::legacyOptions().GetCheckForExpiredEntries()!=0);case 3:return std::to_wstring(dk::panel::legacyOptions().GetExpiredEntries());case 4:return tr(L"Excluded from automatic cleanup");case 5:return tr(L"Include / exclude applications");case 6:return tr(L"Open");case 7:return tr(L"Open");}
 }else if(settingsPage==systemPage){
   switch(i){case 0:{auto state=startupState();return state==2?tr(L"Other entry / unavailable"):on(state==1);}case 1:{const auto key=dk::panel::backend().shortcuts().binding({dk::ShortcutGroup::primary,0});if(!key.code)return tr(L"Not configured");std::wstring display=dk::panel::nativeText(key.display);display+=L" | ";if(key.report.bound()&&!(key.report.state==dk::ShortcutState::registered))display+=tr(L"Physical key priority");else if((key.report.state==dk::ShortcutState::registered))display+=language?L"\u5df2\u6ce8\u518c (Daste)":L"Registered (Daste)";else{display+=tr(L"Not registered");display+=L" ("+std::to_wstring(key.report.nativeError)+L")";}return display;}
   case 2:return dk::panel::backend().captureControl().requested()?tr(dk::panel::backend().captureControl().connected()?L"Capturing":L"Requested / connecting"):tr(L"Paused");
   case 3:return protectedImport.valid()? (language==1?L"\u6b63\u5728\u5904\u7406\u6570\u636e\u5e93...":L"Working on database..."):tr(L"View / switch / import database");
   case 7:return tr(L"Capture / paste / shortcuts / statistics");case 4:return tr(L"Restore visual defaults only");case 6:return tr(protectedImport.valid()?L"Reading Ditto database...":L"Preview and import");case 5:{auto rev=std::to_wstring(remoteHighwater);rev.insert(0,4-rev.size(),L'0');return nativeAvailable>dk::programVersion?nativeStatusText():std::to_wstring(dk::programVersion)+L" | "+remoteStatusText()+L" | a"+rev;}}
 }else{
   switch(i){case 0:return panelHeightDip?std::to_wstring(panelHeightDip)+L" DIP":std::wstring(tr(L"Auto: one third of screen"));case 1:return std::to_wstring(cardWidthDip)+L" DIP";case 2:return tr(L"Restore default dimensions");case 3:return std::to_wstring(uiScalePercent)+L"%";case 4:return std::to_wstring(panel?layout.visible(clientWidth(panel)):0);case 5:return tr(layout.stackPins?L"Depth stack":L"Classic tiles");}
 }
 return {};
}
std::wstring searchText(){
 wchar_t value[1025]{};if(searchBox)GetWindowTextW(searchBox,value,1025);return value;
}
dk::PanelRect visibleSearch(dk::PanelRect r){return dk::searchBounds(r,searchFraction);}
// Shared toolbar icon/text layout. All top-level actions use medium_
// rather than the smaller metadata label font.
void drawToolbarText(const dk::PanelRect& r,int icon,std::wstring_view text,std::uint32_t glyphColor){
 const auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
 constexpr float iconSize=16.f,gap=8.f;
 if(r.right-r.left<78.f){renderer.mediumCentered(text,rect,palette.foreground);return;}
 const float tw=(std::min)(renderer.mediumWidth(text),r.right-r.left-36.f);
 const float start=(r.left+r.right-iconSize-gap-tw)/2.f;
 renderer.glyph(icon,start,(r.top+r.bottom-iconSize)/2.f,iconSize,glyphColor);
 renderer.middle(text,D2D1::RectF(start+iconSize+gap,r.top,r.right-5.f,r.bottom),palette.foreground);
}
void drawSearch(const dk::PanelRect& full){
 const bool focused=GetFocus()==searchBox;
 if(focused){searchExpanded=true;searchFraction=1.f;}
 else{auto progress=searchReveal.value(GetTickCount64());searchFraction=searchFrom*(1.f-progress);}
 auto r=visibleSearch(full);if(panel)SetPropW(panel,L"Daste.SearchWidth",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(r.right-r.left)));
 if(!searchBox)return;
 auto shell=D2D1::RectF(r.left,r.top,r.right,r.bottom);
 const float radius=static_cast<float>(uiStyle.searchRadius);
 if(focused){
   // If color-key layering is unavailable, use one matching shell surface,
   // not a differently colored rectangular insert.
   if(!searchColorKey)renderer.rounded(shell,radius,searchSurfaceColor());
   renderer.outline(shell,radius,palette.selection,1.25f);
 }
 if(panel)SetPropW(panel,L"Daste.SearchFocused",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(focused?1:0)));
 if(!focused){
   // Collapsed: only icon and label, no fill, shadow or native child pixels.
   auto compact=dk::searchBounds(full,0.f);
   drawToolbarText(compact,5,tr(L"Search"),palette.foreground);
   return;
 }
 renderer.glyph(5,r.left+8,(r.top+r.bottom-16.f)/2.f,16,darkAppearance&&!highContrast?0xffffff:palette.muted);
 if(GetWindowTextLengthW(searchBox)>0)renderer.glyph(6,r.right-23,r.top+10,15,palette.muted);
 else if(!searchImeActive&&!composing(searchBox)&&searchColorKey)renderer.middle(tr(L"Search clipboard history"),D2D1::RectF(r.left+29,r.top,r.right-28,r.bottom),palette.muted);
}
void drawNavigation(float w,float h){const dk::PanelGeometry g(w,h);
     if(panel)SetPropW(panel,L"Daste.ToolbarFontDip",reinterpret_cast<HANDLE>(INT_PTR(renderer.mediumFontSize())));
     if(!brandIcon.width){auto icon=dk::panel::services().ownedBrandIcon();if(!icon)icon=dk::executableIcon(GetCurrentProcessId());auto pixels=dk::renderOwnedIcon(icon);if(!pixels.empty())brandIcon=dk::sharedOwnerIcon(pixels.data(),pixels.size());}
     if(!renderer.thumbnail(brandIcon,D2D1::RectF(16,15,42,41),-1,9))renderer.glyph(13,20,19,18,palette.foreground);
     renderer.middle(L"Daste",D2D1::RectF(49,12,106,46),palette.foreground);
     if(!boardsOpen&&!settingsOpen&&!previewing)drawSearch(g.search);
     const int primary=settingsOpen?4:(boardsOpen||board)?1:favorites?2:0;
     const float position=navigationPosition(panel,primary);
     const auto first=g.tabs.front(),last=g.tabs.back();
     const float t=position/4.f;
     const auto highlight=D2D1::RectF(first.left+(last.left-first.left)*t,first.top,
                                      first.right+(last.right-first.right)*t,first.bottom);
     if(!highContrast){
       renderer.rounded(highlight,float(uiStyle.tabRadius),darkAppearance?palette.active:palette.card,.76f);
       if(!darkAppearance)renderer.insetOutline(highlight,float(uiStyle.tabRadius),palette.line,.75f);
     }
     auto tab=[&](std::size_t index,std::wstring_view text,bool active){
       auto r=g.tabs[index];bool drop=(index==1&&dropTarget==dk::CardDrop::boards)||(index==2&&dropTarget==dk::CardDrop::favorites);
       auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
       if((highContrast||int(index)!=primary)&&(active||drop||toolbarHover==int(index))){
          const auto fill=(active&&!highContrast)?(darkAppearance?palette.active:palette.card):dk::blendRgb(palette.bg,palette.toolbar,highContrast?1.f:hoverStrength);
          renderer.rounded(rect,static_cast<float>(uiStyle.tabRadius),fill,highContrast?1.f:.76f);
          if(active&&!darkAppearance&&!highContrast)renderer.insetOutline(rect,static_cast<float>(uiStyle.tabRadius),palette.line,.75f);
        }
       if(drop||(active&&highContrast))renderer.outline(rect,static_cast<float>(uiStyle.tabRadius),palette.selection,1.5f);
       drawToolbarText(r,static_cast<int>(index),text,active?palette.selection:palette.muted);
     };
     tab(0,tr(L"History"),!boardsOpen&&!settingsOpen&&board==0&&!favorites);
     std::wstring boardLabel=g.compact&&w<500?tr(L"Boards"):tr(L"Pinboards");
     if(board)for(const auto& b:page.boards)if(b.id==board){boardLabel=wide(b.title);break;}
     tab(1,boardLabel,boardsOpen||(!settingsOpen&&board!=0));
     tab(2,g.compact&&w<500?tr(L"Stars"):tr(L"Favorites"),!boardsOpen&&!settingsOpen&&favorites);
     tab(3,g.compact&&w<500?std::wstring(tr(kinds[filter])):std::wstring(tr(L"Filter: "))+tr(kinds[filter]),!boardsOpen&&!settingsOpen&&filter!=0);
     tab(4,nativeTrial?tr(L"Native trial"):archivePreview?tr(L"Return to live history"):tr(settingsIndexOpen&&settingsOpen?L"Settings":settingsOpen&&!updateView?L"Categories":L"Settings"),settingsOpen);
     
}
void drawUpdate(float w,float h){
 const UpdateGeometry g(w,h);
 const auto left=g.left,right=g.right;
 renderer.labelMiddle(tr(L"Software update"),D2D1::RectF(left+2,g.top,right-88,g.top+25),palette.foreground);
 auto card=D2D1::RectF(left,g.cardTop,right,g.cardBottom);
 renderer.rounded(card,10,palette.card);
 if(highContrast)renderer.insetOutline(card,10,palette.line,1);
 renderer.label(L"Alpha "+std::to_wstring(dk::programVersion),D2D1::RectF(left+14,g.cardTop+5,right-14,g.cardTop+27),palette.ink,true);
 auto detail=nativeStatusText();
 const int phase=nativeUpdate.phase();
 if(phase){
   const wchar_t* states[]={L"",L"Checking package checksum",L"Downloading update",L"Verifying update",L"Restarting Daste",L"Update failed. See DasteUpdate.last-error.txt in the program folder if available.",L"Update installed"};
   detail=tr(states[phase]);
   if(phase==2&&nativeUpdate.total())detail+=L"  "+std::to_wstring(nativeUpdate.percent())+L"%";
   if(phase==5&&!nativeUpdate.error().empty())detail=nativeUpdate.error();
 }else if(remoteStatus==dk::UiRemoteStatus::checking)detail=tr(L"Checking updates");
 renderer.label(detail,D2D1::RectF(left+14,g.cardTop+26,right-14,g.cardBottom-4),palette.cardMuted);
 if(nativeUpdate.running()){
   const float x=left+14,y=g.cardBottom-5,width=right-left-28;
   renderer.rounded(D2D1::RectF(x,y,x+width,y+2),1,palette.toolbar);
   const float fraction=phase==2&&nativeUpdate.total()?updateDisplay:phase>=3?1.f:0.f;
   if(fraction>0)renderer.rounded(D2D1::RectF(x,y,x+width*fraction,y+2),1,palette.selection);
   else{
     const float travel=animationsAllowed()?float(GetTickCount64()%1200)/1200.f:0.f;
     const float start=x+width*.75f*travel;
     renderer.rounded(D2D1::RectF(start,y,start+width*.25f,y+2),1,palette.selection);
   }
 }
 const int primary=nativeAvailable>dk::programVersion?2:1;
 for(int i=0;i<6;++i){
   const auto r=g.action(i);const auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
   const bool enabled=(!nativeUpdate.running()||(!nativeUpdate.installing()&&(i==0||i==5)))&&(i!=2||nativeAvailable>dk::programVersion);
   const bool emphasized=enabled&&i==primary;
   if(i)renderer.rounded(rect,7,emphasized?palette.selection:palette.card,enabled?1.f:.65f);
   if(enabled&&i==updateSelection)renderer.insetOutline(rect,7,emphasized?palette.ink:palette.selection,1.f);
   auto title=std::wstring(updateActionName(i));
   if(i==3)title+=L"  /  "+std::wstring(tr(remoteAuto?L"On":L"Off"));
   renderer.centered(title,rect,emphasized&&!highContrast?0x151619:enabled?palette.foreground:palette.muted);
 }
}
void drawSettings(float w,float h){
 if(panel)SetPropW(panel,L"Daste.SettingsPage",reinterpret_cast<HANDLE>(INT_PTR(settingsPage+1)));
 drawNavigation(w,h);if(updateView){drawUpdate(w,h);return;}
 if(settingsIndexOpen){
   for(int i=0;i<static_cast<int>(std::size(settingsTabs));++i){
     auto r=categoryRect(w,h,i);auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
     const bool selected=i==settingsIndexSelection,hot=i==settingHover,active=i==settingsPage;
     renderer.rounded(rect,10,selected||hot?palette.active:palette.card);
     if(selected||active)renderer.insetOutline(rect,10,palette.selection,selected?1.5f:1.f);
     renderer.centered(tr(settingsTabs[i]),rect,active?palette.selection:palette.ink);
   }
   if(panel)SetPropW(panel,L"Daste.SettingsIndexPainted",reinterpret_cast<HANDLE>(INT_PTR(1)));
   return;
 }
 if(panel){RemovePropW(panel,L"Daste.SettingsIndex");RemovePropW(panel,L"Daste.SettingsIndexPainted");}
 auto sg=settingsGeometry(w);
 const int icons[]={4,1,0,4};
 auto reveal=settingsReveal.value(GetTickCount64());auto muted=highContrast?palette.foreground:palette.muted;
 for(int i=0;i<settingTabCount();++i){auto r=settingTab(w,i);auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
   bool active=i==settingsPage%4,hot=i==settingTabHover;
   if(active||hot){renderer.rounded(rect,8,active?(darkAppearance?palette.active:palette.card):dk::blendRgb(palette.bg,palette.toolbar,.35f+.35f*hoverStrength));if(active&&!darkAppearance&&!highContrast)renderer.insetOutline(rect,8,palette.line,.75f);}
   if(active){renderer.rounded(D2D1::RectF(r.left+3,r.top+9,r.left+6,r.bottom-9),1.5f,palette.selection);}
   if(sg.sidebar){renderer.glyph(icons[i],r.left+15,(r.top+r.bottom-16)/2,16,active?palette.selection:muted);renderer.middle(tr(settingsTabs[settingBank()+i]),D2D1::RectF(r.left+42,r.top,r.right-8,r.bottom),palette.foreground);}
   else renderer.centered(tr(settingsTabs[settingBank()+i]),rect,palette.foreground);
 }
 for(int col=0;col<2;++col){auto r=sg.group(col);auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);renderer.rounded(rect,12,highContrast?palette.card:dk::blendRgb(palette.bg,palette.card,.75f+.25f*reveal));if(highContrast)renderer.insetOutline(rect,12,palette.line,1);}
 auto drawSettingLabel=[&](std::wstring_view text,const dk::PanelRect& row,float left,float right,UINT32 color){
   if(row.right-row.left>=340)renderer.middle(text,D2D1::RectF(left,row.top,right,row.bottom),color);
   else renderer.medium(text,D2D1::RectF(left,row.top+5,right,row.top+25),color);
 };
 for(int i=0;i<settingCount();++i){auto r=settingRect(w,i);auto rect=D2D1::RectF(r.left+5,r.top+3,r.right-5,r.bottom-3);
   const bool readOnly=nativeSettingReadOnly(i)||syncReadOnly(i)||(settingsPage==historyPage&&i==4)||(settingsPage==layoutPage&&i==4)||(settingsPage==statsPage&&i<5);
   const bool hot=i==settingHover&&!readOnly,selected=settingsSelection==i;
   if(hot||selected)renderer.rounded(rect,8,dk::blendRgb(palette.card,palette.active,hot?.35f+.35f*hoverStrength:.32f));
   if(selected&&highContrast)renderer.insetOutline(rect,8,palette.ink,1.f);
   bool toggle=(settingsPage==appearancePage&&i==2)||(settingsPage==historyPage&&(i==0||i==2))||(settingsPage==systemPage&&(i==0||i==2));
   bool on=false;
   if(toggle&&nativeSettingSupported(i)){
    if(settingsPage==appearancePage)on=animationPreference;
    else if(settingsPage==historyPage)on=dk::panel::nativeProfile()?dk::panel::PanelProfile::GetProfileLong(i==0?L"DasteNativeLimitEnabled":L"DasteNativeExpireEnabled",0)!=0:(i==0?dk::panel::legacyOptions().GetCheckForMaxEntries():dk::panel::legacyOptions().GetCheckForExpiredEntries());
    else on=i==0?startupState()==1:dk::panel::backend().captureControl().requested();
   }
   if(settingsPage==layoutPage&&i==5){toggle=true;on=layout.stackPins;}
   if(readOnly)toggle=false;else if(settingsPage>=syncPage)toggle=syncToggle(i,on);else if(settingsPage>=capturePage)toggle=advancedToggle(i,on);
   float middle=r.left+(r.right-r.left)*.52f;
   if(r.right-r.left>=340){drawSettingLabel(settingName(i),r,r.left+16,middle,palette.ink);renderer.labelRight(settingValue(i),D2D1::RectF(middle+4,r.top,r.right-(toggle?60:30),r.bottom),palette.cardMuted);}
   else{drawSettingLabel(settingName(i),r,r.left+14,r.right-42,palette.ink);renderer.labelMiddle(settingValue(i),D2D1::RectF(r.left+14,r.top+25,r.right-42,r.bottom-4),palette.cardMuted);}
   if(toggle){float x=r.right-46,y=(r.top+r.bottom-18)/2;renderer.rounded(D2D1::RectF(x,y,x+30,y+18),9,on?palette.selection:palette.toolbar);float knob=x+(on?15.f:2.f);renderer.rounded(D2D1::RectF(knob,y+2,knob+14,y+16),7,on&&!highContrast?0xffffff:palette.ink);}
   else if(!readOnly){float x=r.right-18,y=(r.top+r.bottom)/2;renderer.line(x-3,y-4,x+1,y,muted,1.3f);renderer.line(x+1,y,x-3,y+4,muted,1.3f);}
 }
 if(sg.sidebar){
   const dk::SettingsGeometry systemGrid(w,float(uiStyle.settingsWidth),float(uiStyle.settingsHeight),float(uiStyle.settingsGap),h,4);
   const auto row=systemGrid.tile(6);
   const bool centered=row.right-row.left>=340;
   const auto bounds=D2D1::RectF(row.left+14,row.top+(centered?0.f:5.f),row.right-42,centered?row.bottom:row.top+25);
   const float textTop=renderer.mediumInkTop(tr(L"Import Ditto favorites and pins"),bounds,centered);
   const float dividerY=(std::min)(h-38.f,(std::max)(textTop,sg.tab(3).bottom+5.f));
   const float left=sg.edge+4,right=sg.edge+156,top=dividerY+7.f,bottom=top+22.f;
   const auto version=L"ALPHA "+std::to_wstring(dk::programVersion);
   const float badgeWidth=std::ceil(renderer.captionWidth(version))+16.f;
   const auto badge=D2D1::RectF(left,top,left+badgeWidth,bottom);
   const UINT32 divider=highContrast?palette.line:dk::blendRgb(palette.bg,palette.line,.42f);
   const UINT32 bg=highContrast?palette.card:darkAppearance?0x2b3037:palette.toolbar;
   const UINT32 ink=highContrast?palette.foreground:darkAppearance?0x929ba8:palette.muted;
   const UINT32 brand=highContrast?palette.foreground:dk::blendRgb(palette.bg,ink,.75f);
   renderer.line(left,dividerY,right,dividerY,divider,96.f/uiDpi(panel));
   renderer.rounded(badge,5,bg);
   if(highContrast)renderer.insetOutline(badge,5,palette.line,1);
   renderer.caption(version,D2D1::RectF(left+8,top,badge.right-8,bottom),ink);
   renderer.caption(L"DASTE",D2D1::RectF(badge.right+8,top,right,bottom),brand,true);
 }
}
void applyVisualSearch(HWND hwnd,int command){
 if(archivePreview||nativeTrial)return;
 if(!searchBox||busy||settingsOpen||boardsOpen||previewing||transition.closing()||composing(searchBox))return;
 std::string app;
 if(command==3){
  if(loading||layout.selected>=page.rows.size())return;
  app=utf8(page.rows[layout.selected].ownerExe.c_str());
 }
 std::string next;
 const auto input=utf8(searchText().c_str());
 const bool valid=dk::panel::backend().capabilities().searchModes
  ?dk::nativeVisualSearch(input,command,app,next):dk::visualSearchQuery(input,command,app,next);
 if(!valid||wide(next).size()>1024){
  busy=true;prompt(hwnd,language?L"\u8bf7\u5148\u4fee\u6b63\u5f53\u524d\u641c\u7d22\u6761\u4ef6\u3002":L"Correct or shorten the current search before adding filters.",L"Daste",MB_OK|MB_ICONWARNING);busy=false;return;
 }
 auto text=wide(next);
 SetWindowTextW(searchBox,text.c_str());submitChangedSearch(hwnd,true);activateSearch(hwnd);
 SendMessageW(searchBox,EM_SETSEL,text.size(),text.size());
}
void selectFilter(HWND hwnd){
 if(busy)return;
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(int k=0;k<7;++k)AppendMenuW(menu,MF_STRING|(k==filter?MF_CHECKED:0),1000+k,tr(kinds[k]));
 const bool modes=!archivePreview&&!nativeTrial&&dk::panel::backend().capabilities().searchModes;
 const auto input=utf8(searchText().c_str());
 const dk::SearchSyntax parsed(input);
 if(modes){
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  AppendMenuW(menu,MF_STRING|(parsed.body?MF_CHECKED:0),1021,language?L"\u641c\u7d22\u6b63\u6587":L"Search full text");
  AppendMenuW(menu,MF_STRING|(parsed.glob?MF_CHECKED:0),1022,language?L"\u901a\u914d\u7b26\u5339\u914d":L"Wildcard match");
  AppendMenuW(menu,MF_STRING|(parsed.regex?MF_CHECKED:0),1023,language?L"\u6b63\u5219\u8868\u8fbe\u5f0f":L"Regular expression");
  AppendMenuW(menu,MF_STRING,1024,language?L"\u666e\u901a\u641c\u7d22":L"Default search");
 }
 if(!archivePreview&&!nativeTrial){
 const auto advanced=dk::parseAdvancedSearch(modes?parsed.term:std::string_view(input));
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING|(advanced.favorite?MF_CHECKED:0),1011,language?L"\u4ec5\u6536\u85cf":L"Only favorites");
 AppendMenuW(menu,MF_STRING|(advanced.pinned?MF_CHECKED:0),1012,language?L"\u4ec5\u7f6e\u9876":L"Only pinned");
 const bool source=!loading&&layout.selected<page.rows.size()&&!page.rows[layout.selected].ownerExe.empty();
 std::wstring label=language?L"\u5f53\u524d\u6761\u76ee\u6765\u6e90":L"Selected clip's application";
 if(source){label+=L": ";label+=page.rows[layout.selected].ownerExe;for(auto& c:label)if(c==L'&'||c==L'\t'||c==L'\r'||c==L'\n')c=L' ';}
 AppendMenuW(menu,MF_STRING|(source?0:MF_GRAYED),1013,label.c_str());
 AppendMenuW(menu,MF_STRING|(!advanced.app.empty()?0:MF_GRAYED),1014,language?L"\u79fb\u9664\u6765\u6e90\u7b5b\u9009":L"Remove application filter");
 AppendMenuW(menu,MF_STRING|(advanced.active?0:MF_GRAYED),1015,language?L"\u6e05\u9664\u9ad8\u7ea7\u7b5b\u9009":L"Clear advanced filters");
 }
 POINT pt=menuPoint(hwnd,3);
 busy=true;auto choice=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(choice>=1000&&choice<1007){filter=static_cast<int>(choice-1000);cursors.assign(1,0);requestPage(hwnd);}
 else if(choice>=1011&&choice<=1015)applyVisualSearch(hwnd,int(choice-1010));
 else if(modes&&choice>=1021&&choice<=1024&&searchBox){
  const auto next=parsed.toggle(static_cast<dk::SearchToggle>(choice-1021));
  auto value=wide(next);if(value.size()>1024){status=tr(L"Invalid search");return;}
  SetWindowTextW(searchBox,value.c_str());submitChangedSearch(hwnd,true);activateSearch(hwnd);
  SendMessageW(searchBox,EM_SETSEL,value.size(),value.size());
 }
}
void manageBoard(HWND hwnd,bool remove,std::int64_t id){
 if(!id||busy||loading||!sameDatabase())return;
 busy=true;
 if(remove){
   if(prompt(hwnd,tr(L"Delete this pinboard only if it is empty? No clips will be deleted."),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES){
     const bool protectedBoard=!nativeTrial&&dk::panel::engineCompatibility().protectedBoard(id);
     if(protectedBoard)operationNotice=tr(L"Pinboard is in use and cannot be removed");
     else if(startClipMutation(hwnd,dk::ClipMutationKind::removeBoard,{id}))return;
     else operationNotice=tr(L"Pinboard is not empty, in use, or unavailable");
   }
 }else{
   try{std::wstring value;for(const auto& item:page.boards)if(item.id==id){value=wide(item.title);break;}
     if(nameBoard(hwnd,true,value)&&sameDatabase()){
       busy=false;
       if(startClipMutation(hwnd,dk::ClipMutationKind::renameBoard,{id},false,0,false,std::u16string(value.begin(),value.end())))return;
       operationNotice=tr(L"Rename failed");
     }
   }catch(...){dk::panel::discardPanelException();}
 }
 busy=false;cursors.assign(1,0);requestPage(hwnd);
}
std::wstring boardTitle(std::size_t i){
 if(i==0)return tr(L"All history");
 if(i>page.boards.size())return L"";
 auto s=wide(page.boards[i-1].title);return s.empty()?tr(L"Untitled pinboard"):s;
}
void selectBoard(HWND hwnd){
 if(loading||busy||transition.closing())return;
 resetMotion(hwnd);boardsOpen=true;boardSelection=0;
 for(std::size_t i=0;i<page.boards.size();++i)if(page.boards[i].id==board){boardSelection=i+1;break;}
 refreshAccess(hwnd);setSearchVisible(hwnd,false);SetFocus(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
}
void openSelectedBoard(HWND hwnd){
 if(!boardsOpen||boardSelection>page.boards.size())return;
 board=boardSelection?page.boards[boardSelection-1].id:0;favorites=false;filter=0;cursors.assign(1,0);requestPage(hwnd);
}
void boardCommand(HWND hwnd,int command){
 if(!boardsOpen||busy||loading||(archivePreview&&command!=0&&command!=2))return;
 switch(command){
 case 0:closeBoards(hwnd);return;
 case 1:createBoard(hwnd);return;
 case 2:openSelectedBoard(hwnd);return;
 case 3:case 4:if(boardSelection&&boardSelection<=page.boards.size())manageBoard(hwnd,command==4,page.boards[boardSelection-1].id);return;
 }
}
void moveBoardSelection(HWND hwnd,int delta){
 dk::BoardGrid g(clientWidth(hwnd),clientHeight(hwnd));boardSelection=g.step(boardSelection,delta,page.boards.size()+1);refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
}
void drawBoards(float w,float h){
 drawNavigation(w,h);dk::BoardGrid g(w,h);
 const wchar_t* labels[]={tr(L"< Back"),tr(L"+ New"),tr(L"Open"),tr(L"Rename"),tr(L"Delete")};
 for(std::size_t i=0;i<5;++i){
   auto r=g.toolbar(i);bool disabled=(i>=3&&boardSelection==0)||(archivePreview&&i!=0&&i!=2);
   auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
   if(i==1&&!highContrast)renderer.rounded(rect,static_cast<float>(uiStyle.tabRadius),palette.toolbar);
   renderer.mediumCentered(labels[i],rect,disabled?palette.muted:palette.foreground);
 }
 
 const auto first=g.first(boardSelection),total=page.boards.size()+1;
 for(std::size_t slot=0;slot<g.capacity()&&first+slot<total;++slot){
   auto i=first+slot;auto r=g.tile(slot);auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
   if(!highContrast)renderer.shadow(rect,12,darkAppearance);
   renderer.rounded(rect,12,palette.card);
   renderer.insetOutline(rect,12,palette.line,.75f);renderer.glyph(i?1:0,r.left+12,r.top+8,20,palette.selection);
   renderer.labelMiddle(i?tr(L"PINBOARD"):tr(L"HISTORY"),D2D1::RectF(r.left+40,r.top+8,r.right-12,r.top+28),palette.cardMuted);
   renderer.mediumCentered(boardTitle(i),D2D1::RectF(r.left+12,r.top+30,r.right-12,r.bottom-22),palette.ink);
   renderer.centered(i&&page.boards[i-1].id==board?tr(L"Current board"):tr(L"Double-click to open"),D2D1::RectF(r.left+12,r.bottom-25,r.right-12,r.bottom-5),palette.cardMuted);
   if(i==boardSelection)renderer.insetOutline(rect,12,palette.selection,uiStyle.selectionStroke/10.f);
 }
 auto label=std::wstring(tr(L"Pinboards"))+L"  \u00b7  "+std::to_wstring(page.boards.size())+tr(L" groups | ")+std::to_wstring(first/g.capacity()+1)+L"/"+std::to_wstring((total+g.capacity()-1)/g.capacity());
 renderer.labelMiddle(label,D2D1::RectF(16,h-40,w-128,h-16),palette.muted);
 for(int i=0;i<2;++i){
   auto r=i?g.next():g.prev();renderer.rounded(D2D1::RectF(r.left,r.top,r.right,r.bottom),6,palette.toolbar);
   renderer.chevron((r.left+r.right)/2,(r.top+r.bottom)/2,i!=0,palette.foreground);
 }
 
}
std::size_t cardAt(HWND hwnd,float x,float y){
 const auto g=geometry(hwnd);
 if(boardsOpen||previewing||settingsOpen||transition.closing()||loading||x>=clientWidth(hwnd)-layout.outerInset)return static_cast<std::size_t>(-1);
 auto w=clientWidth(hwnd);syncPinStack(hwnd);
 if(x<layout.ordinaryLeft(w))return pinStack.hit(x,y,layout.outerInset,g.cardTop,layout.cardWidth,g.cardBottom-g.cardTop,float(uiStyle.cardRadius));
 if(y<g.cardTop||y>g.cardBottom)return std::size_t(-1);
 auto i=motion.hit(x,page.rows.size(),layout.ordinaryLeft(w),layout.stride(),layout.cardWidth);return i>=page.pinned?i:std::size_t(-1);
}
// Shared geometry for paint and hit testing; fixed cards use the fixed layer.
int quickCardAction(HWND hwnd,std::size_t index,float x,float y){
 if(archivePreview)return 0;
 if(index>=page.rows.size()||loading||busy)return 0;
 auto w=clientWidth(hwnd);auto g=geometry(hwnd);
 syncPinStack(hwnd);
 float right=0.f;
 if(index<page.pinned){
   const auto pose=pinStack.pose(index,layout.outerInset,g.cardTop,layout.cardWidth,g.cardBottom-g.cardTop);
   // No action may fire on an obscured or still-moving back card.
   if(layout.stackPins&&(index!=pinStack.front()||pose.scale<.999f||pinStack.active()))return 0;
   if(pinStack.hit(x,y,layout.outerInset,g.cardTop,layout.cardWidth,g.cardBottom-g.cardTop,float(uiStyle.cardRadius))!=index)return 0;
   x=pose.localX(x);y=pose.localY(pose.x+x*pose.scale,y)+g.cardTop;right=layout.cardWidth;
 }else right=motion.x(index,layout.ordinaryLeft(w),layout.stride())+layout.cardWidth;
 if(y<g.cardTop+2||y>=g.cardTop+34)return 0;
 if(x>=right-34&&x<right-4)return 2;
 if(x>=right-64&&x<right-34)return 1;
 return 0;
}
void quickCardToggle(HWND hwnd,std::size_t index,int button){
 if(busy||loading||index>=page.rows.size()||!sameDatabase())return;
 auto id=page.rows[index].id;auto now=GetTickCount64();
 if(lastQuickId==id&&lastQuickButton==button&&now-lastQuickTick<GetDoubleClickTime())return;
 lastQuickId=id;lastQuickButton=button;lastQuickTick=now;cancelDrag(hwnd);
 bool started=false;
 if(button==1)started=startClipMutation(hwnd,dk::ClipMutationKind::favorite,{id},!page.rows[index].favorite,0,true);
 else if(button==2)started=startClipMutation(hwnd,dk::ClipMutationKind::pin,{id},index>=page.pinned,board,true);
 if(!started){status=tr(button==2?L"Pin change failed":L"Favorites update failed");InvalidateRect(hwnd,nullptr,FALSE);}
}
bool pickCard(HWND hwnd,float x,float y,bool context=false){
 auto i=cardAt(hwnd,x,y);if(i>=page.rows.size())return false;
 if(context){if(!selection.contains(i))selection.click(i);}
 else selection.click(i,(GetKeyState(VK_CONTROL)&0x8000)!=0,(GetKeyState(VK_SHIFT)&0x8000)!=0);
 // Ctrl-click may deselect the focused card; preserve a valid action target.
 layout.selected=i;
 if(!selection.contains(i))for(std::size_t j=0;j<page.rows.size();++j)if(selection.contains(j)){layout.selected=j;break;}
 SetFocus(hwnd);layout.normalize(clientWidth(hwnd));animateMotion(hwnd);return true;
}
bool orderScope(){
 return !archivePreview&&!boardsOpen&&!loading&&!busy&&!previewing&&!settingsOpen&&!favorites&&!filter&&query.empty()&&selection.size()==1&&layout.selected<page.rows.size();
}
bool canReorder(std::size_t i){
 if(!orderScope()||i>=page.rows.size()||i==layout.selected)return false;
 const auto& src=page.rows[layout.selected];const auto& dest=page.rows[i];
 return (src.stickyOrder!=-2147483647.)==(dest.stickyOrder!=-2147483647.)&&(!layout.stackPins||src.stickyOrder==-2147483647.);
}
void insertCard(HWND hwnd,const PendingOrder& source,std::size_t i,bool before){
 if(!orderScope()||!source.id||source.scope!=board||i>=page.rows.size()||!sameDatabase())return;
 const auto& dest=page.rows[i];const bool pinned=dest.stickyOrder!=-2147483647.;if(dest.id==source.id||pinned!=source.pinned)return;
 if(startClipMutation(hwnd,pinned?dk::ClipMutationKind::insertPinnedOrder:dk::ClipMutationKind::insertOrder,{source.id,dest.id},before,board,false,{},source.rank,pinned?dest.stickyOrder:dest.sortOrder))return;
 pickedOrder={};operationNotice=tr(L"Order changed, tied or too dense; no change");
 cursors.assign(1,0);requestPage(hwnd);
}
void rememberOrder(HWND hwnd){
 if(!orderScope())return;const auto& src=page.rows[layout.selected];const bool pinned=src.stickyOrder!=-2147483647.;
 pickedOrder={src.id,board,pinned?src.stickyOrder:src.sortOrder,pinned};InvalidateRect(hwnd,nullptr,FALSE);
}
// Explicit order UI also works when 3D stack exposes only narrow edges.
void pinnedOrderMenu(HWND hwnd,POINT pt,std::size_t source=static_cast<std::size_t>(-1)){
 if(!orderScope()||page.pinned<2)return;
 auto titleFor=[&](std::size_t i){auto label=page.rows[i].summary.substr(0,64);for(auto& c:label)if(c==L'\r'||c==L'\n'||c==L'\t'||c==L'&')c=L' ';if(label.empty())label=tr(kinds[page.rows[i].kind]);return std::to_wstring(i+1)+L". "+label;};
 if(source>=page.pinned){
  HMENU menu=CreatePopupMenu();if(!menu)return;
  AppendMenuW(menu,MF_STRING|MF_GRAYED,0,tr(L"Choose pinned card to move"));
  for(std::size_t i=0;i<page.pinned;++i){auto label=titleFor(i);AppendMenuW(menu,MF_STRING,4500+i,label.c_str());}
  busy=true;auto choice=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
  if(choice<4500||choice>=4500+page.pinned)return;source=choice-4500;
 }
 if(source>=page.pinned||!sameDatabase())return;
 const auto& src=page.rows[source];PendingOrder moving{src.id,board,src.stickyOrder,true};
 HMENU menu=CreatePopupMenu();if(!menu)return;
 AppendMenuW(menu,MF_STRING|MF_GRAYED,0,tr(L"Choose new pinned position"));
 for(std::size_t i=0;i<page.pinned;++i){
  if(i==source)continue;auto label=titleFor(i);auto before=std::wstring(tr(L"Insert before"))+L" "+label,after=std::wstring(tr(L"Insert after"))+L" "+label;
  AppendMenuW(menu,MF_STRING,5000+2*i,before.c_str());AppendMenuW(menu,MF_STRING,5001+2*i,after.c_str());
 }
 busy=true;auto choice=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(choice>=5000&&choice<5000+2*page.pinned)insertCard(hwnd,moving,(choice-5000)/2,(choice-5000)%2==0);
}
void cardMenu(HWND hwnd,POINT pt){
 if(busy||previewing||loading||layout.selected>=page.rows.size())return;
 if(!currentSearchForAction(hwnd))return;
 auto id=page.rows[layout.selected].id;auto multiple=selection.size()>1;HMENU menu=CreatePopupMenu();if(!menu)return;
 if(archivePreview){AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),4,tr(L"Preview"));AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),9,tr(L"Properties..."));busy=true;auto choice=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);if(choice==4)requestPreview(hwnd);else if(choice==9)showProperties(hwnd);return;}
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),1,tr(L"Paste"));
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),2,tr(L"Paste as plain text"));
 HMENU transformMenu=nullptr;
 if(!multiple&&dk::panel::nativeProfile()&&page.rows[layout.selected].kind!=2&&page.rows[layout.selected].kind!=4){
  transformMenu=CreatePopupMenu();
  if(transformMenu){
   AppendMenuW(transformMenu,MF_STRING,7401,tr(L"UPPERCASE"));
   AppendMenuW(transformMenu,MF_STRING,7402,tr(L"lowercase"));
   AppendMenuW(transformMenu,MF_STRING,7403,tr(L"Title Case"));
   AppendMenuW(transformMenu,MF_STRING,7404,tr(L"Trim whitespace"));
   AppendMenuW(transformMenu,MF_STRING,7405,tr(L"Collapse to single line"));
   AppendMenuW(transformMenu,MF_STRING,7406,tr(L"Slugify (kebab-case)"));
   AppendMenuW(transformMenu,MF_STRING,7407,tr(L"Windows path -> POSIX slashes"));
   AppendMenuW(transformMenu,MF_STRING,7408,tr(L"Append current timestamp"));
   AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(transformMenu),tr(L"Paste transformed"));
  }
 }
 if(multiple&&!nativeTrial&&dk::panel::backend().capabilities().imageComposition){
  AppendMenuW(menu,MF_STRING,21,language?L"横向拼接图片并粘贴":L"Paste images side by side");
  AppendMenuW(menu,MF_STRING,22,language?L"纵向拼接图片并粘贴":L"Paste images vertically");
 }
 AppendMenuW(menu,MF_STRING,3,multiple?tr(L"Copy selected clips"):tr(L"Copy to clipboard"));
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),4,tr(L"Preview"));
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),8,tr(L"Edit (F2)..."));
#ifdef DASTE_NATIVE_BACKEND_ONLY
 const wchar_t* zhTools[]={L"打开文本副本…",L"打开图片副本…",L"打开富文本副本…",L"比较两条文本…"};
 const wchar_t* enTools[]={L"Open text copy...",L"Open image copy...",L"Open RTF copy...",L"Compare two texts..."};
 for(int i=0;i<4;++i)if(selection.size()==(i==3?2:1)&&!dk::panel::PanelProfile::GetProfileString(dk::win32::tools::keys[i],L"").empty())
  AppendMenuW(menu,MF_STRING,7300+i,language?zhTools[i]:enTools[i]);
#endif
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),9,tr(L"Properties..."));
 if(nativeScope())AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),20,language?L"设置条目快捷键…":L"Set clip shortcut...");
 if(dk::panel::nativeProfile()){
  AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),23,tr(L"Export clip file..."));
  AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),24,tr(L"Remove a stored format..."));
  AppendMenuW(menu,MF_STRING,25,tr(L"New clip..."));
 }
 const auto kind=page.rows[layout.selected].kind;
 const bool textCandidate=kind==1||kind==3||kind==6;
 AppendMenuW(menu,MF_STRING|((multiple||!textCandidate||peerConnectionTask.valid()||liveSync.active())?MF_GRAYED:0),10,tr(L"Send text to device"));
 const bool richCandidate=kind!=4;
 AppendMenuW(menu,MF_STRING|((multiple||!richCandidate||peerConnectionTask.valid()||liveSync.active())?MF_GRAYED:0),16,tr(L"Send image or rich text"));
 AppendMenuW(menu,MF_STRING,6,multiple?tr(L"Toggle favorites for selection"):(page.rows[layout.selected].favorite?tr(L"Remove favorite (allow auto-delete)"):tr(L"Favorite (protect from auto-delete)")));
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),15,tr(page.rows[layout.selected].stickyOrder==-2147483647.?L"Pin card":L"Unpin card"));
 AppendMenuW(menu,MF_STRING,7,tr(L"Move to pinboard..."));AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),5,tr(L"Delete..."));
 if(orderScope()){
   AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
   const auto& row=page.rows[layout.selected];
   const bool pinned=row.stickyOrder!=-2147483647.;
   AppendMenuW(menu,MF_STRING,11,tr(pinned?L"Pick up pinned card for reordering":L"Pick up card for reordering across pages"));
   if(pinned){
    AppendMenuW(menu,MF_STRING|(layout.selected==0?MF_GRAYED:0),17,tr(L"Move pinned card earlier"));
    AppendMenuW(menu,MF_STRING|(layout.selected+1>=page.pinned?MF_GRAYED:0),18,tr(L"Move pinned card later"));
    AppendMenuW(menu,MF_STRING|(page.pinned<2?MF_GRAYED:0),19,tr(L"Reorder pinned cards..."));
   }
   if(pickedOrder.id){bool allowed=pickedOrder.scope==board&&pickedOrder.id!=row.id&&pickedOrder.pinned==pinned;
     AppendMenuW(menu,MF_STRING|(allowed?0:MF_GRAYED),12,tr(L"Insert picked card before this"));
     AppendMenuW(menu,MF_STRING|(allowed?0:MF_GRAYED),13,tr(L"Insert picked card after this"));
     AppendMenuW(menu,MF_STRING,14,tr(L"Cancel picked card"));}
 }
 busy=true;auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(selected==25){createNewClipDialog(hwnd);return;}
 if(layout.selected>=page.rows.size()||page.rows[layout.selected].id!=id)return;
 if(selected>=7401&&selected<=7408){pasteTransformedClip(hwnd,id,static_cast<int>(selected));return;}
 if(selected==23){exportClipFileDialog(hwnd,id);return;}
 if(selected==24){removeStoredFormatMenu(hwnd,id,pt);return;}
#ifdef DASTE_NATIVE_BACKEND_ONLY
 if(selected>=7300&&selected<=7303&&sameDatabase()){
  const int i=selected-7300;
  auto exe=dk::panel::PanelProfile::GetProfileString(dk::win32::tools::keys[i],L"");
  auto ids=selectedIds();
  auto question=(language?L"保存副本到 %LOCALAPPDATA%\\Daste\\Exports 并使用以下程序打开？修改不会写回历史。\n":L"Keep copies in %LOCALAPPDATA%\\Daste\\Exports and open with the following program? Edits do not change history.\n")+exe;
  if(!confirmOption(hwnd,question.c_str())||!sameDatabase()||ids!=selectedIds())return;
  bool useUtf8=i!=3||dk::panel::PanelProfile::GetProfileLong(dk::win32::tools::keys[5],1)!=0;
  if(!SetTimer(hwnd,toolTimer,80,nullptr))return;
  if(!toolJob.start([db=path,ids,exe,i,useUtf8]{return dk::win32::tools::launch(db,ids,static_cast<dk::win32::tools::Action>(i),exe,useUtf8);})){
   KillTimer(hwnd,toolTimer);return;
  }
  busy=true;return;
 }
#endif
 if(selected==21||selected==22){startImagePaste(hwnd,selected==21);return;}
 switch(selected){case 20:if(!multiple)editHistoryKey(hwnd,id);break;case 1:action(hwnd,0);break;case 2:action(hwnd,0,true);break;case 3:action(hwnd,1);break;case 4:requestPreview(hwnd);break;case 5:action(hwnd,2);break;case 6:setFavorite(hwnd);break;case 7:moveBoard(hwnd,pt);break;case 8:editClip(hwnd);break;case 9:showProperties(hwnd);break;case 10:if(!multiple&&textCandidate&&sameDatabase()&&selection.size()==1&&selection.contains(layout.selected)){const auto row=page.rows[layout.selected];startPeerConnection(hwnd,dk::sync::PeerConnectionMode::sendText,row.id,row.crc,row.summary);}break;case 16:if(!multiple&&richCandidate&&sameDatabase()&&selection.size()==1&&selection.contains(layout.selected)){const auto row=page.rows[layout.selected];startPeerConnection(hwnd,dk::sync::PeerConnectionMode::sendPayload,row.id,row.crc,row.summary);}break;case 11:rememberOrder(hwnd);break;case 12:case 13:{auto source=pickedOrder;insertCard(hwnd,source,layout.selected,selected==12);break;}case 14:pickedOrder={};InvalidateRect(hwnd,nullptr,FALSE);break;case 17:case 18:{auto i=layout.selected;if(i<page.pinned&&((selected==17&&i>0)||(selected==18&&i+1<page.pinned))){auto& row=page.rows[i];insertCard(hwnd,{row.id,board,row.stickyOrder,true},selected==17?i-1:i+1,selected==17);}break;}case 19:pinnedOrderMenu(hwnd,pt,layout.selected);break;case 15:if(!multiple&&sameDatabase()){if(!startClipMutation(hwnd,dk::ClipMutationKind::pin,{id},page.rows[layout.selected].stickyOrder==-2147483647.,board)){status=tr(L"Pin change failed");InvalidateRect(hwnd,nullptr,FALSE);}}break;}
}
dk::PanelRect pinOverflowRect(const dk::PanelGeometry& g){
 auto right=g.footerStatus.right;return {(std::max)(g.footerStatus.left,right-100),g.footerStatus.top,right,g.footerStatus.bottom};
}
void showHiddenPins(HWND hwnd){
 if(loading||busy||page.pinned<=layout.fixedVisible(clientWidth(hwnd)))return;
 auto fixed=layout.fixedVisible(clientWidth(hwnd));HMENU menu=CreatePopupMenu();if(!menu)return;
 if(orderScope()&&page.pinned>1){AppendMenuW(menu,MF_STRING,4299,tr(L"Reorder pinned cards..."));AppendMenuW(menu,MF_SEPARATOR,0,nullptr);}
 for(std::size_t i=fixed;i<page.pinned;++i){auto label=page.rows[i].summary.substr(0,64);for(auto& c:label)if(c==L'\r'||c==L'\n'||c==L'\t'||c==L'&')c=L' ';if(label.empty())label=tr(kinds[page.rows[i].kind]);AppendMenuW(menu,MF_STRING,4300+i,label.c_str());}
 if(page.pinsMore)AppendMenuW(menu,MF_STRING|MF_GRAYED,0,tr(L"Refine search for more pinned clips"));
 auto r=pinOverflowRect(geometry(hwnd));auto dpi=uiDpi(hwnd);POINT pt{MulDiv(static_cast<int>(r.left),dpi,96),MulDiv(static_cast<int>(r.top),dpi,96)};ClientToScreen(hwnd,&pt);
 busy=true;auto choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_BOTTOMALIGN|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(choice==4299){pinnedOrderMenu(hwnd,pt);return;}
 if(choice>=4300+fixed&&choice<4300+page.pinned){layout.selected=choice-4300;selection.click(layout.selected);action(hwnd,0);}
}
dk::AccessibleSnapshot accessSnapshot(HWND hwnd){
 dk::AccessibleSnapshot result;result.window=hwnd;result.message=accessibleAction;result.token=accessSerial;
 auto dpi=uiDpi(hwnd);float scale=(dpi?dpi:96)/96.f;
 auto pixels=[&](dk::PanelRect r){return RECT{LONG(r.left*scale),LONG(r.top*scale),LONG(r.right*scale),LONG(r.bottom*scale)};};
 auto add=[&](LONG action,LONG role,LONG state,dk::PanelRect r,std::wstring name){result.items.push_back({action,role,state,pixels(r),std::move(name)});};
 const auto w=clientWidth(hwnd);const auto g=geometry(hwnd);
 if(boardsOpen){
   dk::BoardGrid grid(w,clientHeight(hwnd));const wchar_t* names[]={L"Back to history",L"New pinboard",L"Open selected pinboard",L"Rename selected pinboard",L"Delete selected empty pinboard"};
   for(int i=0;i<5;++i)add(-201-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|(((i>=3&&!boardSelection)||(archivePreview&&i!=0&&i!=2))?STATE_SYSTEM_UNAVAILABLE:0),grid.toolbar(i),names[i]);
   auto first=grid.first(boardSelection);for(std::size_t slot=0;slot<grid.capacity()&&first+slot<=page.boards.size();++slot){auto i=first+slot;add(-1000-static_cast<LONG>(i),ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|(i==boardSelection?STATE_SYSTEM_SELECTED:0),grid.tile(slot),boardTitle(i));if(i==boardSelection)result.focused=static_cast<LONG>(result.items.size());}
   add(-206,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,grid.prev(),L"Previous board page");add(-207,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,grid.next(),L"Next board page");
 }else if(settingsOpen){
   if(updateView){for(int i=0;i<6;++i)add(-401-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|((nativeUpdate.installing()||(nativeUpdate.running()&&i!=0&&i!=5)||(i==2&&nativeAvailable<=dk::programVersion))?STATE_SYSTEM_UNAVAILABLE:0),updateActionRect(w,clientHeight(hwnd),i),updateActionName(i));result.focused=updateSelection+1;return result;}
   if(settingsIndexOpen){
     for(int i=0;i<static_cast<int>(std::size(settingsTabs));++i)add(-700-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|(i==settingsIndexSelection?STATE_SYSTEM_SELECTED:0),categoryRect(w,clientHeight(hwnd),i),tr(settingsTabs[i]));
     add(-305,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,g.tabs[4],tr(L"Settings"));
     result.focused=settingsIndexSelection+1;return result;
   }
   for(int i=0;i<settingTabCount();++i)add(-301-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,settingTab(w,i),tr(settingsTabs[settingBank()+i]));
   for(int i=0;i<settingCount();++i)add(-101-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|((nativeSettingReadOnly(i)||syncReadOnly(i))?STATE_SYSTEM_READONLY:0),settingRect(w,i),std::wstring(settingName(i))+L": "+settingValue(i));
   add(-305,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,g.tabs[4],tr(L"All settings categories"));
   result.focused=settingsSelection+settingTabCount()+1;
 }else if(!previewing){
   const wchar_t* names[]={tr(L"History"),tr(L"Pinboards"),tr(L"Favorites"),tr(L"Filter"),tr(nativeTrial?L"Native trial":archivePreview?L"Return to live history":L"Settings")};
   for(int i=0;i<5;++i)add(-1-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,g.tabs[i],tr(names[i]));
   if(page.pinned>layout.fixedVisible(w))add(-6,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,pinOverflowRect(g),tr(L"Pinned"));
   if(!loading)for(std::size_t i=0;i<page.rows.size();++i){
     syncPinStack(hwnd);
     const auto& row=page.rows[i];const auto exposed=pinStack.exposed(i,layout.outerInset,g.cardTop,layout.cardWidth,g.cardBottom-g.cardTop);
     auto x=i<page.pinned?exposed.left:motion.x(i,layout.ordinaryLeft(w),layout.stride());
     const float exposedWidth=i<page.pinned?exposed.right-exposed.left:layout.cardWidth;
     LONG state=STATE_SYSTEM_SELECTABLE|STATE_SYSTEM_FOCUSABLE;if(selection.contains(i))state|=STATE_SYSTEM_SELECTED;
     if((i<page.pinned&&i>=layout.fixedVisible(w))||(i>=page.pinned&&x+layout.cardWidth<=layout.ordinaryLeft(w))||x>=w-layout.outerInset)state|=STATE_SYSTEM_OFFSCREEN;
     std::wstring name=std::wstring(row.partial?(language?L"部分格式未保存 / ":L"Some formats not saved / "):L"")+(i<page.pinned?std::wstring(tr(L"Pinned"))+L" / ":L"")+std::wstring(tr(kinds[row.kind]))+L": "+row.summary.substr(0,100);
     add(static_cast<LONG>(row.id),ROLE_SYSTEM_LISTITEM,state,{(std::max)(x,i<page.pinned?layout.outerInset:layout.ordinaryLeft(w)),i<page.pinned?exposed.top:g.cardTop,(std::min)(x+exposedWidth,w-layout.outerInset),i<page.pinned?exposed.bottom:g.cardBottom},std::move(name));
     if(i==layout.selected)result.focused=static_cast<LONG>(result.items.size());
   }
 }else {
   const dk::PreviewToolbar toolbar(w,previewEditing,previewEdit!=nullptr);
   for(int i=0;i<5;++i)if(toolbar.visible(i))add(-110-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|(previewEnabled(i)?0:STATE_SYSTEM_UNAVAILABLE),toolbar.actions[i],previewLabel(i));
 }
 return result;
}
LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
 switch(msg) {
 case WM_MEASUREITEM:if(activeMenu&&activeMenu->measure(hwnd,reinterpret_cast<MEASUREITEMSTRUCT*>(lp)))return TRUE;break;
 case WM_DRAWITEM:if(activeMenu&&activeMenu->draw(reinterpret_cast<DRAWITEMSTRUCT*>(lp))){SetPropW(hwnd,L"Daste.MenuPainted",reinterpret_cast<HANDLE>(1));return TRUE;}break;
 case WM_GETOBJECT:
   if(static_cast<LONG>(lp)==OBJID_CLIENT){try{return dk::accessibleResult(wp,accessSnapshot(hwnd));}catch(...){return 0;}}break;
 case accessibleAction: {
   if(wp!=accessSerial||busy||transition.closing()||drag.armed())return 0;
   LONG id=static_cast<LONG>(lp);
   if(boardsOpen){if(id<=-201&&id>=-205)boardCommand(hwnd,-201-id);else if(id==-206||id==-207){dk::BoardGrid grid(clientWidth(hwnd),clientHeight(hwnd));moveBoardSelection(hwnd,(id==-206?-1:1)*static_cast<int>(grid.capacity()));}else if(id<=-1000&&id>=-1100){auto i=static_cast<std::size_t>(-1000-id);if(i<=page.boards.size()){boardSelection=i;openSelectedBoard(hwnd);}}return 0;}
   if(settingsOpen){if(nativeUpdate.installing())return 0;if(updateView){if(id<=-401&&id>=-406)updateAction(hwnd,-401-id);return 0;}if(settingsIndexOpen){if(id==-305)selectSettingsCategory(hwnd);else if(id<=-700&&id>-700-static_cast<int>(std::size(settingsTabs)))goSettingsPage(hwnd,-700-id);return 0;}if(id==-305)selectSettingsCategory(hwnd);else if(id<=-101&&id>-101-settingCount())changeSetting(hwnd,-101-id);else if(id<=-301&&id>-301-settingTabCount()){settingsPage=settingBank()-301-id;settingsSelection=0;refreshAccess(hwnd);animateSettings(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}return 0;}
   if(previewing){if(id<=-110&&id>=-114)previewAction(hwnd,-110-id);return 0;}
   if(id<0){switch(id){case -1:board=0;favorites=false;filter=0;cursors.assign(1,0);requestPage(hwnd);break;case -2:selectBoard(hwnd);break;case -3:favorites=!favorites;board=0;cursors.assign(1,0);requestPage(hwnd);break;case -4:selectFilter(hwnd);break;case -5:selectSettings(hwnd);break;case -6:showHiddenPins(hwnd);break;}return 0;}
   if(!loading&&id>0){for(std::size_t i=0;i<page.rows.size();++i)if(page.rows[i].id==id){layout.selected=i;selection.click(i);layout.normalize(clientWidth(hwnd));SetFocus(hwnd);animateMotion(hwnd);NotifyWinEvent(EVENT_OBJECT_SELECTION,hwnd,OBJID_CLIENT,static_cast<LONG>(i+6));break;}}return 0;
 }
 case WM_SHOWWINDOW:
   if(!wp){resetFrameRecovery(hwnd);renderer.visible(false);if(searchHost)ShowWindow(searchHost,SW_HIDE);if(previewHost)ShowWindow(previewHost,SW_HIDE);stopForegroundWatch(hwnd);
     KillTimer(hwnd,searchCommitTimer);KillTimer(hwnd,searchWatchTimer);KillTimer(hwnd,historyRefreshTimer);searchImeActive=false;searchDragging=false;
     scheduleIdleCache(hwnd);
   }
   else {cancelIdleCache(hwnd);renderer.invalidateHdrDisplay();renderer.visible(true);if(previewEdit)placePreview(hwnd);}
   break;
 case WM_ACTIVATE:
 case WM_ACTIVATEAPP:{
   const auto result=DefWindowProcW(hwnd,msg,wp,lp);
   // Focus changes do not recreate or reconfigure the live material.
   if(IsWindowVisible(hwnd)&&renderer.refracting()){renderer.syncBackdrop();InvalidateRect(hwnd,nullptr,FALSE);}
   if((msg==WM_ACTIVATE?LOWORD(wp)==WA_INACTIVE:!wp)&&IsWindowVisible(hwnd))SetTimer(hwnd,focusDismissTimer,80,nullptr);
   return result;
 }
 case WM_CREATE:
   if(!renderer.initialize()) return -1;
   refreshAccess(hwnd);
   try {
     static HMODULE searchModule=LoadLibraryExW(L"Msftedit.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
     searchRich=false;searchImeActive=false;searchImeUpdating=false;
     if(!createSearchHost(hwnd))return -1;
     if(searchModule){
       searchBox=CreateWindowExW(0,MSFTEDIT_CLASS,L"",WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL,
         0,0,1,1,searchHost,reinterpret_cast<HMENU>(static_cast<INT_PTR>(searchId)),GetModuleHandleW(nullptr),nullptr);
       searchRich=searchBox!=nullptr;
     }
     if(!searchBox)searchBox=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL,
        0,0,1,1,searchHost,reinterpret_cast<HMENU>(static_cast<INT_PTR>(searchId)),GetModuleHandleW(nullptr),nullptr);
     if(!searchBox)return -1;
     SetPropW(hwnd,L"Daste.SearchEdit",searchBox);
     if(searchRich){
       SendMessageW(searchBox,EM_SETTEXTMODE,TM_PLAINTEXT|TM_MULTILEVELUNDO|TM_MULTICODEPAGE,0);
       SendMessageW(searchBox,EM_SETEDITSTYLE,SES_USECTF|SES_EXTENDBACKCOLOR,SES_USECTF|SES_EXTENDBACKCOLOR);
       SendMessageW(searchBox,EM_SETEVENTMASK,0,ENM_CHANGE|searchImeEventMask);
       SendMessageW(searchBox,EM_EXLIMITTEXT,0,1024);
     }
     if(!suppressSearchSurface(searchBox))return -1;
     searchOffset=0.f;searchDragging=false;
     if(!SetWindowSubclass(searchBox,editKeys,searchId,0))return -1;
     SendMessageW(searchBox,EM_SETLIMITTEXT,1024,0);
     SendMessageW(searchBox,EM_SETCUEBANNER,FALSE,reinterpret_cast<LPARAM>(L""));
     rebuildEditFont(hwnd,GetDpiForWindow(hwnd));
     backgroundColor=dk::panel::PanelProfile::GetProfileLong(L"DasteBackgroundColor",-1);loadPersistentGlassParameters();
     systemAcrylicTint=(std::max)(0,(std::min)(100,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteSystemAcrylicTint",12))));
     systemAcrylicLuminosity=(std::max)(0,(std::min)(100,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteSystemAcrylicLuminosity",65))));
     layout.stackPins=dk::panel::PanelProfile::GetProfileLong(L"DastePinnedStack",1)!=0;
     themeMode=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAppearance",0));if(themeMode<0||themeMode>2)themeMode=0;animationPreference=dk::panel::PanelProfile::GetProfileLong(L"DasteAnimations",1)!=0;materialPreference=dk::panel::PanelProfile::GetProfileLong(L"DasteAcrylic",1)!=0;materialMode=(std::max)(1,(std::min)(8,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteMaterialMode",defaultMaterial))));acrylicTint=dk::tintPercent(static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAcrylicTint",12)));accentIndex=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAccentColor",0));if(accentIndex<0||accentIndex>5)accentIndex=0;language=dk::panel::PanelProfile::GetProfileLong(L"DasteLanguage",1)==1?1:0;panelWidthPercent=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DastePanelWidth",100));if(panelWidthPercent<72||panelWidthPercent>100)panelWidthPercent=100;panelHeightDip=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DastePanelHeight",0));if(panelHeightDip!=0&&(panelHeightDip<240||panelHeightDip>1200))panelHeightDip=0;uiScalePercent=(std::max)(80,(std::min)(125,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteUiScale",100))));cardWidthDip=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteCardWidth",220));if(cardWidthDip<184||cardWidthDip>268)cardWidthDip=220;layout.cardWidth=static_cast<float>(cardWidthDip);cacheMiB=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteCacheMiB",4));if(cacheMiB!=2&&cacheMiB!=4&&cacheMiB!=8&&cacheMiB!=16)cacheMiB=4;renderer.cacheBudget(cacheMiB);uiStyle=dk::UiStyle{};uiRevision=0;uiLastText.clear();updateLanguage(hwnd);applyTheme(hwnd);
     uiWatch.start(hwnd,uiReload);reloadUiStyle(hwnd,true);
     remoteAuto=dk::panel::PanelProfile::GetProfileLong(L"DasteUiAutoUpdate",1)!=0;remoteManual=false;remoteHighwater=(std::max)(0,(std::min)(9999,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteUiRemoteRevision31",0))));remoteStatus=remoteAuto?dk::UiRemoteStatus::idle:dk::UiRemoteStatus::paused;
     if(remoteAuto){SetTimer(hwnd,remoteCheckTimer,900000,nullptr);requestRemoteUi(hwnd);}if(remoteUi.pending())SetTimer(hwnd,remoteResultTimer,250,nullptr);
     worker=makePanelWorker(hwnd,dk::panel::panelBackend().reader(path));
     SetPropW(hwnd,L"Daste.BoundRoot",reinterpret_cast<HANDLE>(pasteTarget.hwnd));SetPropW(hwnd,L"Daste.BoundFocus",reinterpret_cast<HANDLE>(pasteTarget.focus));
     commitEvents=0;dk::bindHistoryPanel(hwnd);historyDirty=liveRefresh=false;refreshSelection=0;pastePending=false;
     placeSearch(hwnd);submit(hwnd);
   } catch(...) { return -1; }
   return 0;
 case WM_CTLCOLORSTATIC: case WM_CTLCOLOREDIT:
   if(reinterpret_cast<HWND>(lp)==searchBox){
     auto dc=reinterpret_cast<HDC>(wp);auto bg=searchKeyColor==CLR_INVALID?winColor(searchSurfaceColor()):searchKeyColor;
     if(!searchBrush||searchBrushColor!=bg){if(searchBrush)DeleteObject(searchBrush);searchBrush=CreateSolidBrush(bg);searchBrushColor=bg;}
     SetBkMode(dc,OPAQUE);SetBkColor(dc,bg);SetTextColor(dc,winColor(darkAppearance&&!highContrast?0xffffff:palette.foreground));
     return reinterpret_cast<LRESULT>(searchBrush?searchBrush:GetSysColorBrush(COLOR_WINDOW));
   }
   if(reinterpret_cast<HWND>(lp)==previewEdit){auto dc=reinterpret_cast<HDC>(wp);const auto bg=previewKey==CLR_INVALID?winColor(palette.bg):previewKey;if(!previewBrush||previewBrushColor!=bg){if(previewBrush)DeleteObject(previewBrush);previewBrush=CreateSolidBrush(bg);previewBrushColor=bg;}SetBkMode(dc,OPAQUE);SetBkColor(dc,bg);SetTextColor(dc,winColor(palette.foreground));return reinterpret_cast<LRESULT>(previewBrush?previewBrush:GetSysColorBrush(COLOR_WINDOW));}break;
 case previewCommand:previewAction(hwnd,int(wp));return 0;
 case visualSearchCommand:applyVisualSearch(hwnd,int(wp));return 0;
 case WM_COMMAND:
   if(LOWORD(wp)==searchId && HIWORD(wp)==EN_CHANGE) { InvalidateRect(hwnd,nullptr,FALSE); queueSearchCommit(hwnd); return 0; }
   break;
 case WM_NOTIFY:{
   auto* note=reinterpret_cast<NMHDR*>(lp);
   if(note&&note->hwndFrom==searchBox){if(note->code==searchImeStart){searchImeActive=true;return 0;}if(note->code==searchImeEnd){struct EndComposition { NMHDR header; DWORD code; };const auto code=reinterpret_cast<const EndComposition*>(note)->code;if(code&0x0001)searchImeActive=false;queueSearchCommit(hwnd);return 0;}}
   break;
 }
 case dk::historyCommittedMessage:
   if(!dk::consumeHistoryCommit(hwnd,wp)||archivePreview)return 0;
   if(++commitEvents==0)++commitEvents;SetPropW(hwnd,L"Daste.HistoryCommit",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(commitEvents)));historyDirty=true;scheduleHistoryRefresh(hwnd,90);return 0;
 case queryDone:
   if(worker) {
     auto done=worker->take();
     if(done && done->generation==activeGeneration) {
       if(done->value){
         const auto us=static_cast<UINT_PTR>(done->value->queryUs);
         SetPropW(hwnd,previewing?L"Daste.DetailQueryUs":L"Daste.PageQueryUs",reinterpret_cast<HANDLE>(us));
         SetPropW(hwnd,L"Daste.CpuThumbnailHits",reinterpret_cast<HANDLE>(UINT_PTR(done->value->thumbnailHits+1)));
         SetPropW(hwnd,L"Daste.CpuThumbnailMisses",reinterpret_cast<HANDLE>(UINT_PTR(done->value->thumbnailMisses+1)));
         SetPropW(hwnd,L"Daste.CpuThumbnailCacheBytes",reinterpret_cast<HANDLE>(UINT_PTR(done->value->thumbnailCacheBytes+1)));
       }
       if(previewing){detailLoading=false;if(done->value){detail=std::move(done->value->detail);showPreviewText(hwnd);}else detail={};refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
       const bool wasLive=liveRefresh;const auto keep=refreshSelection;liveRefresh=false;refreshSelection=0;
       loading=false;if(wasLive&&!done->value){historyDirty=true;scheduleHistoryRefresh(hwnd,500);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
       const bool paginating=!previousPageCursors.empty();
       if(paginating&&!done->value){
         cursors.swap(previousPageCursors);previousPageCursors.clear();
         status=tr(L"Cannot read database");InvalidateRect(hwnd,nullptr,FALSE);return 0;
       }
       const bool returningToPreviousPage=paginating&&cursors.size()<previousPageCursors.size();
       previousPageCursors.clear();
       if(paginating){hovered=static_cast<std::size_t>(-1);cardActionHover=0;}
       historyReady=bool(done->value);refreshAccess(hwnd);
       if(done->value) {
         const float viewport=clientWidth(hwnd);
         const auto previousSlot=paginating&&layout.selected>=layout.pinned
             ?layout.slotOf(layout.selected,viewport):std::size_t(-1);
         renderer.clearBitmaps();page=std::move(*done->value);
         SetPropW(hwnd,L"Daste.PageGeneration",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(done->generation)));
         layout.count=page.rows.size();layout.pinned=page.pinned;layout.first=layout.pinned;
         if(returningToPreviousPage&&layout.count>layout.pinned){
           const auto visible=(std::max<std::size_t>)(1,layout.ordinaryVisible(viewport));
           const auto tailSize=(std::min)(visible,layout.count-layout.pinned);
           layout.first=layout.count-tailSize;
         }
         layout.selected=layout.count>layout.pinned?layout.first:0;
         if(previousSlot!=std::size_t(-1)&&layout.count>layout.pinned){
           // Keep the outline in the same visible column on the incoming page.
           const auto fixed=layout.fixedVisible(viewport);
           const auto slot=(std::max)(fixed,(std::min)(previousSlot,layout.visible(viewport)?layout.visible(viewport)-1:0));
           layout.selected=(std::min)(layout.count-1,layout.slotIndex(slot,viewport));
         }
         if(keep)for(std::size_t i=0;i<page.rows.size();++i)if(page.rows[i].id==keep){layout.selected=i;break;}
         selection.reset(page.rows.size());if(!page.rows.empty())selection.click(layout.selected);
         status=std::wstring(language?L"\u7b2c ":L"Page ")+std::to_wstring(cursors.size())+(language?L" \u9875":L"")+L"  \u00b7  "+std::to_wstring(page.rows.size()-page.pinned)+(language?L" \u6761\u8bb0\u5f55":L" records");
         if(page.pinned)status+=L"  \u00b7  "+std::to_wstring(page.pinned)+(page.pinsMore?L"+":L"")+L" "+tr(L"Pinned");
         if(board){for(const auto& item:page.boards)if(item.id==board){status=wide(item.title)+L" | "+status;break;}}
         if(page.rows.empty()) status+=tr(L" | No results");
         if(page.more && cursors.size()>=10000) status+=tr(L" | Page limit; refine search");
         if(!operationNotice.empty()){status=operationNotice;operationNotice.clear();}
       } else { page={}; selection.reset(0);layout.count=layout.pinned=0; status=dk::panel::backend().capabilities().searchModes&&(query.starts_with(":")||query.starts_with("? "))?tr(L"Invalid search"):tr(L"Cannot read database");operationNotice.clear(); }
       layout.normalize(clientWidth(hwnd));resetMotion(hwnd);resetVisual(hwnd);visualSelection=layout.selected;
       if(IsWindowVisible(hwnd)&&!IsIconic(hwnd)&&!transition.closing()&&keep&&keep==lastQuickId&&GetTickCount64()-lastQuickTick<650){actionPulse.begin(GetTickCount64(),animationsAllowed(),260);if(actionPulse.active())startVisualTimer(hwnd);}
       if(IsWindowVisible(hwnd)&&!IsIconic(hwnd)&&!transition.closing()&&!paginating&&historyReady&&!page.rows.empty()){pageReveal.begin(GetTickCount64(),animationsAllowed(),uiStyle.revealMs);if(pageReveal.active())startVisualTimer(hwnd);}
       InvalidateRect(hwnd,nullptr,FALSE);
     }
   }
   return 0;
 case WM_DISPLAYCHANGE: resetFrameRecovery(hwnd);renderer.invalidateHdrDisplay();refreshDisplayInfo(hwnd,true);refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);break;
 case WM_DWMCOMPOSITIONCHANGED: case WM_SETTINGCHANGE: case WM_THEMECHANGED: renderer.invalidateHdrDisplay();refreshDisplayInfo(hwnd,true);renderer.resetMaterial();applyTheme(hwnd);if(!animationsAllowed()){resetMotion(hwnd);resetVisual(hwnd);resetHover(hwnd);if(transition.closing()){parkPanel(hwnd);return 0;}if(transition.active())settleTransition(hwnd);}return 0;
 case WM_ERASEBKGND:
   if(GetPropW(hwnd,L"Daste.LensAlphaEnabled")){
     RECT erase{};GetClientRect(hwnd,&erase);
     if(erase.right>0&&erase.bottom>0)PatBlt(reinterpret_cast<HDC>(wp),0,0,erase.right,erase.bottom,BLACKNESS);
   }
   return 1;
 case WM_MOVE:
   refreshDisplayInfo(hwnd,false);if(renderer.hdrRequested())InvalidateRect(hwnd,nullptr,FALSE);
   if(searchHost&&searchBox&&!transition.closing())placeSearch(hwnd);if(previewEdit)placePreview(hwnd);break;
 case WM_SIZE:
   placeSearch(hwnd); placePreview(hwnd); renderer.resize(LOWORD(lp),HIWORD(lp)); layout.normalize(clientWidth(hwnd));resetMotion(hwnd);refreshAccess(hwnd); InvalidateRect(hwnd,nullptr,FALSE); return 0;
 case uiReload: uiWatch.acknowledge();SetTimer(hwnd,uiReloadTimer,180,nullptr);return 0;
 case WM_TIMER:
#ifdef DASTE_NATIVE_BACKEND_ONLY
   if(wp==dragFileTimer){
    if(dragFileJob.valid()&&dragFileJob.wait_for(std::chrono::milliseconds(0))==std::future_status::ready){
     KillTimer(hwnd,dragFileTimer);
     auto file=dragFileJob.get();
     const bool held=drag.active()&&GetCapture()==hwnd&&(GetAsyncKeyState(VK_LBUTTON)&0x8000);
     cancelDrag(hwnd);
     if(file.empty())status=language?L"此条目没有可导出的文本或图片":L"No exportable text or image";
     else if(held&&sameDatabase()&&!transition.closing())dk::win32::tools::dragCardFile(hwnd,file);
     busy=false;InvalidateRect(hwnd,nullptr,FALSE);
    }
    return 0;
   }
   if(wp==toolTimer){
    if(toolJob.valid()&&toolJob.wait_for(std::chrono::milliseconds(0))==std::future_status::ready){
     KillTimer(hwnd,toolTimer);busy=false;
     if(!toolJob.get())prompt(hwnd,language?L"条目缺少所需格式，或无法打开外部工具。":L"Missing format or external application unavailable.",L"Daste",MB_OK);
    }
    return 0;
   }
#endif
   if(wp==aiResultTimer){completePreviewAi(hwnd);return 0;}
   if(wp==previewSaveTimer){completePreviewSave(hwnd);return 0;}
   if(wp==imagePasteTimer){completeImagePaste(hwnd);return 0;}
   if(wp==clipMutationTimer){completeClipMutation(hwnd);return 0;}
   if(wp==syncSettingsTimer){completeSyncSettings(hwnd);return 0;}
   if(wp==peerConnectionTimer){pollPeerConnection(hwnd);return 0;}
   if(wp==idleCacheTimer){trimIdleCache(hwnd);return 0;}
   if(wp==searchWatchTimer){
     if(!IsWindowVisible(hwnd)||!searchBox||GetFocus()!=searchBox){KillTimer(hwnd,searchWatchTimer);return 0;}
     // TSF may update the native text without delivering EN_CHANGE.
     // Read only; unchanged text never submits another generation.
     submitChangedSearch(hwnd);return 0;
   }
   if(wp==searchCommitTimer){
     KillTimer(hwnd,searchCommitTimer);
     // The editor can expose committed or intermediate text while TSF
     // retains a composition session. Searching it is safe and responsive.
     submitChangedSearch(hwnd);
     return 0;
   }
   if(wp==navigationTimer){navigationTravel.value(GetTickCount64());if(!navigationTravel.active())KillTimer(hwnd,navigationTimer);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
   if(wp==nativeUpdateTimer){nativeUpdate.poll();float goal=nativeUpdate.phase()>=3&&nativeUpdate.phase()!=5?1.f:nativeUpdate.percent()/100.f;updateDisplay=animationsAllowed()?updateDisplay+(goal-updateDisplay)*.3f:goal;if(!nativeUpdate.running()){KillTimer(hwnd,nativeUpdateTimer);refreshAccess(hwnd);if(nativeUpdate.phase()==5&&IsWindowVisible(hwnd)&&updateView&&!nativeUpdate.error().empty()){busy=true;prompt(hwnd,nativeUpdate.error().c_str(),L"Daste",MB_OK|MB_ICONWARNING);busy=false;}}if(IsWindowVisible(hwnd)&&updateView)InvalidateRect(hwnd,nullptr,FALSE);return 0;}
   if(wp==protectedImportTimer){completeProtectedImport(hwnd);return 0;}
   if(wp==nativeTrialTimer){completeNativeArchive(hwnd);return 0;}
   if(wp==nativeCaptureMonitor){if(nativeTrial){auto& legacy=dk::panel::backend().captureControl();if(legacy.requested()||legacy.connected()||!nativeTrial->capturing()){nativeTrialController.stop();stopLiveSync();KillTimer(hwnd,nativeCaptureMonitor);status=tr(L"Native capture stopped; return to live history before retrying");InvalidateRect(hwnd,nullptr,FALSE);}}return 0;}
   if(wp==focusDismissTimer){checkFocusDismiss(hwnd);return 0;}
   if(wp==historyRefreshTimer){KillTimer(hwnd,historyRefreshTimer);refreshCommittedHistory(hwnd);return 0;}
   if(wp==pasteFocusTimer){finishFocusPaste(hwnd);return 0;}
   if(wp==remoteCheckTimer){requestRemoteUi(hwnd);return 0;}
   if(wp==remoteResultTimer){completeRemoteUi(hwnd);return 0;}
   if(wp==uiReloadTimer){KillTimer(hwnd,uiReloadTimer);if(transition.closing())return 0;if(busy||resizingHeight||drag.armed()||transition.active()||(searchBox&&(searchImeActive||composing(searchBox)))){SetTimer(hwnd,uiReloadTimer,250,nullptr);return 0;}reloadUiStyle(hwnd);return 0;}
   if(wp==visualTimer){auto now=GetTickCount64();pageReveal.value(now);selectionReveal.value(now);actionPulse.value(now);settingsReveal.value(now);searchReveal.value(now);if(!pageReveal.active()&&!selectionReveal.active()&&!settingsReveal.active()&&!actionPulse.active()&&!searchReveal.active())KillTimer(hwnd,visualTimer);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
   if(wp==pinStackTimer){
     pinStack.advance(GetTickCount64(),pinMotionAllowed());if(!pinStack.active())KillTimer(hwnd,pinStackTimer);
     InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);return 0;
   }
   if(wp==hoverTimer){hoverStrength=animationsAllowed()?dk::hoverEase(GetTickCount64()-hoverStarted,uiStyle.hoverMs):1.f;if(hoverStrength>=1.f)KillTimer(hwnd,hoverTimer);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
   if(wp==animationTimer){motion.update(GetTickCount64());if(!motion.active())KillTimer(hwnd,animationTimer);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
   if(wp==frameRecoveryTimer){
       KillTimer(hwnd,frameRecoveryTimer);
       if(frameRecovery.consume()&&IsWindowVisible(hwnd)&&!IsIconic(hwnd))InvalidateRect(hwnd,nullptr,FALSE);
       return 0;
    }
    if(wp==materialRetryTimer){
      cancelMaterialRetry(hwnd);
      if(!IsWindowVisible(hwnd)||!renderer.materialRetryPending()||materialRetryAttempts>=4)return 0;
      ++materialRetryAttempts;renderer.retryMaterialIfNeeded();renderer.ensure(hwnd);InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
      scheduleMaterialRetry(hwnd);return 0;
    }
    if(wp==transitionTimer){auto offset=transition.offset(GetTickCount64());if(!transition.active()){if(transition.closing()){parkPanel(hwnd);return 0;}settleTransition(hwnd);return 0;}if(!SetWindowPos(hwnd,nullptr,restingRect.left,restingRect.top+offset,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE)){if(transition.closing())parkPanel(hwnd);else settleTransition(hwnd);}return 0;}break;
 case WM_DPICHANGED: {
   if(transition.closing()){parkPanel(hwnd);return 0;}stopTransition(hwnd);cancelDrag(hwnd);
   UINT dpi=HIWORD(wp);if(!dpi)dpi=96;
   rebuildEditFont(hwnd,dpi);renderer.invalidateHdrDisplay();renderer.discard();
   auto* r=reinterpret_cast<RECT*>(lp);RECT desired=*r;
   MONITORINFO mi{};mi.cbSize=sizeof(mi);
   if(GetMonitorInfoW(MonitorFromRect(r,MONITOR_DEFAULTTONEAREST),&mi)){
     auto area=mi.rcWork;int width=(std::min)(int(area.right-area.left),(std::max)(int((area.right-area.left)*panelWidthPercent/100),MulDiv(320,dpi,96)));
     int height=panelPixels(area,mi.rcMonitor,dpi);
     LONG x=area.left+(area.right-area.left-width)/2;desired={x,area.bottom-height,x+width,area.bottom};
   }
   SetWindowPos(hwnd,nullptr,desired.left,desired.top,desired.right-desired.left,desired.bottom-desired.top,SWP_NOZORDER|SWP_NOACTIVATE);
   GetWindowRect(hwnd,&restingRect);placeSearch(hwnd);placePreview(hwnd);layout.normalize(clientWidth(hwnd));resetMotion(hwnd);refreshAccess(hwnd);
   InvalidateRect(hwnd,nullptr,FALSE);return 0;
 }
 case WM_CHAR:
   if(previewing){if(previewEditing&&previewEdit&&(wp>=32||wp==L'\r'||wp==L'\t')&&wp!=127&&!(GetKeyState(VK_CONTROL)&0x8000))SendMessageW(previewEdit,WM_CHAR,wp,lp);return 0;}
   if(!boardsOpen&&!previewing&&!settingsOpen&&!transition.closing()&&!drag.armed()&&searchBox&&wp>32&&wp!=127&&!(GetKeyState(VK_CONTROL)&0x8000)) {if(GetFocus()!=searchBox){activateSearch(hwnd);SendMessageW(searchBox,EM_SETSEL,-1,-1);}SendMessageW(searchBox,WM_CHAR,wp,lp);return 0;}break;
 case WM_SYSKEYDOWN:
   if(handleHistoryKey(hwnd,wp,lp))return 0;break;
 case WM_KEYDOWN:
   if(busy||nativeUpdate.installing())return 0;
   if(handleHistoryKey(hwnd,wp,lp))return 0;
   if(wp=='F'&&(GetKeyState(VK_CONTROL)&0x8000)&&!settingsOpen&&!boardsOpen&&!previewing){activateSearch(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
   if(wp=='N'&&(GetKeyState(VK_CONTROL)&0x8000)&&!settingsOpen&&!boardsOpen&&!previewing&&dk::panel::nativeProfile()){createNewClipDialog(hwnd);return 0;}
   if(wp=='O'&&(GetKeyState(VK_CONTROL)&0x8000)&&!settingsOpen&&!boardsOpen&&!previewing&&dk::panel::nativeProfile()){importClipFileDialog(hwnd);return 0;}
   if(wp==VK_F5&&(GetKeyState(VK_CONTROL)&0x8000)&&(GetKeyState(VK_SHIFT)&0x8000)){PostMessageW(hwnd,uiReload,0,0);return 0;}
   if(drag.armed()){if(wp==VK_ESCAPE){cancelDrag(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}return 0;}
   if(transition.closing())return 0;
   if(boardsOpen){dk::BoardGrid grid(clientWidth(hwnd),clientHeight(hwnd));switch(wp){case VK_ESCAPE:closeBoards(hwnd);return 0;case VK_LEFT:moveBoardSelection(hwnd,-1);break;case VK_RIGHT:moveBoardSelection(hwnd,1);break;case VK_UP:moveBoardSelection(hwnd,-static_cast<int>(grid.columns));break;case VK_DOWN:moveBoardSelection(hwnd,static_cast<int>(grid.columns));break;case VK_PRIOR:moveBoardSelection(hwnd,-static_cast<int>(grid.capacity()));break;case VK_NEXT:moveBoardSelection(hwnd,static_cast<int>(grid.capacity()));break;case VK_HOME:moveBoardSelection(hwnd,-101);break;case VK_END:moveBoardSelection(hwnd,101);break;case VK_RETURN:case VK_SPACE:openSelectedBoard(hwnd);break;case VK_F2:boardCommand(hwnd,3);break;case VK_F3:if(boardSelection&&boardSelection<=page.boards.size())editHistoryKey(hwnd,page.boards[boardSelection-1].id,(GetKeyState(VK_SHIFT)&0x8000)?dk::HistoryShortcutAction::copyToGroup:dk::HistoryShortcutAction::pasteOrOpen);break;case VK_DELETE:boardCommand(hwnd,4);break;default:break;}return 0;}
   if(settingsOpen&&updateView){switch(wp){case VK_ESCAPE:updateAction(hwnd,0);break;case VK_TAB:case VK_RIGHT:case VK_DOWN:updateSelection=(updateSelection+1)%6;break;case VK_LEFT:case VK_UP:updateSelection=(updateSelection+5)%6;break;case VK_RETURN:case VK_SPACE:updateAction(hwnd,updateSelection);break;}InvalidateRect(hwnd,nullptr,FALSE);return 0;}
   if(settingsOpen&&settingsIndexOpen){
     int count=static_cast<int>(std::size(settingsTabs));
     switch(wp){
       case VK_ESCAPE:case VK_F6:selectSettingsCategory(hwnd);return 0;
       case VK_LEFT:settingsIndexSelection=(settingsIndexSelection+count-1)%count;break;
       case VK_RIGHT:settingsIndexSelection=(settingsIndexSelection+1)%count;break;
       case VK_UP:settingsIndexSelection=(settingsIndexSelection+count-4)%count;break;
       case VK_DOWN:settingsIndexSelection=(settingsIndexSelection+4)%count;break;
       case VK_HOME:settingsIndexSelection=0;break;
       case VK_END:settingsIndexSelection=count-1;break;
       case VK_TAB:settingsIndexSelection=(settingsIndexSelection+count+((GetKeyState(VK_SHIFT)&0x8000)?-1:1))%count;break;
       case VK_RETURN:case VK_SPACE:goSettingsPage(hwnd,settingsIndexSelection);return 0;
       default:return 0;
     }
     refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;
   }
   if(settingsOpen){switch(wp){
    case VK_ESCAPE:closeSettings(hwnd);return 0;
    case VK_F6:SetPropW(hwnd,L"Daste.SettingsF6Dispatched",reinterpret_cast<HANDLE>(INT_PTR(1)));selectSettingsCategory(hwnd);return 0;
    case VK_TAB:{int count=settingTabCount();settingsPage=settingBank()+(settingsPage-settingBank()+((GetKeyState(VK_SHIFT)&0x8000)?count-1:1))%count;settingsSelection=0;animateSettings(hwnd);break;}
    case VK_UP:{int col=settingsSelection%2,row=settingsSelection/2;int candidate=(settingsGeometry(clientWidth(hwnd)).rows-1)*2+col;if(row>0)settingsSelection-=2;else settingsSelection=candidate<settingCount()?candidate:settingCount()-1;break;}
    case VK_DOWN:if(settingsSelection+2<settingCount())settingsSelection+=2;else settingsSelection%=2;break;
    case VK_LEFT:settingsSelection=(settingsSelection+settingCount()-1)%settingCount();break;
    case VK_RIGHT:settingsSelection=(settingsSelection+1)%settingCount();break;
    case VK_RETURN:case VK_SPACE:changeSetting(hwnd,settingsSelection);return 0;
    default:return 0;
   }refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
   if(previewing){
     if(wp==VK_ESCAPE||(wp==VK_SPACE&&!previewEditing)){previewAction(hwnd,0);return 0;}
     if(wp==VK_F2){previewAction(hwnd,1);return 0;}
     if(wp=='S'&&(GetKeyState(VK_CONTROL)&0x8000)){previewAction(hwnd,2);return 0;}
     if(previewEdit){SetFocus(previewEdit);SendMessageW(previewEdit,WM_KEYDOWN,wp,lp);}
     return 0;
   }
   if(!previewing&&!loading&&(GetKeyState(VK_CONTROL)&0x8000)&&wp>='1'&&wp<='9'){
     // Numbers identify the fully visible cards at the settled viewport.
     if(motion.active())return 0;
     auto slot=static_cast<std::size_t>(wp-'1');auto i=layout.slotIndex(slot,clientWidth(hwnd));
     if(i<page.rows.size()&&slot<layout.visible(clientWidth(hwnd))&&layout.slotOf(i,clientWidth(hwnd))==slot){
       layout.selected=i;selection.click(i);action(hwnd,0);
     }
     return 0;
   }
   switch(wp) {
   case 'A': if(!previewing&&!loading&&(GetKeyState(VK_CONTROL)&0x8000)){selection.all(page.rows.size()>page.pinned?page.pinned:0);if(!selection.contains(layout.selected)){layout.selected=page.rows.size()>page.pinned?page.pinned:0;layout.normalize(clientWidth(hwnd));animateMotion(hwnd);}InvalidateRect(hwnd,nullptr,FALSE);return 0;}break;
   case VK_ESCAPE: if(!busy){if(previewing)closePreview(hwnd);else if(pickedOrder.id){pickedOrder={};InvalidateRect(hwnd,nullptr,FALSE);}else requestClose(hwnd);} return 0;
   case VK_SPACE: requestPreview(hwnd); return 0;
   case VK_TAB: if(GetKeyState(VK_CONTROL)&0x8000){if(!previewing){filter=(filter+1)%7;cursors.assign(1,0);requestPage(hwnd);}}else if(!previewing)activateSearch(hwnd);return 0;
   case VK_F12: return 0; // Never silently switch the running Daste into legacy mode.
   case VK_RETURN: action(hwnd,0,(GetKeyState(VK_SHIFT)&0x8000)!=0); return 0;
   case VK_F2: editClip(hwnd);return 0;
   case VK_DELETE: action(hwnd,2); return 0;
   case 'C': if(GetKeyState(VK_CONTROL)&0x8000) { action(hwnd,1); return 0; } break;
   case 'F': if(GetKeyState(VK_CONTROL)&0x8000) { if(!previewing)activateSearch(hwnd); return 0; } break;
   case 'D': if(GetKeyState(VK_CONTROL)&0x8000){setFavorite(hwnd);return 0;}break;
   case VK_PRIOR: navigatePage(hwnd,false); return 0;
   case VK_NEXT: navigatePage(hwnd,true); return 0;
   case VK_LEFT: layout.move(-1,clientWidth(hwnd)); break;
   case VK_RIGHT: layout.move(1,clientWidth(hwnd)); break;
   case VK_HOME: layout.selected=layout.newest(); layout.normalize(clientWidth(hwnd)); break;
   case VK_END: layout.selected=page.rows.empty()?0:page.rows.size()-1; layout.normalize(clientWidth(hwnd)); break;
   default: return DefWindowProc(hwnd,msg,wp,lp);
   }
   if(!previewing&&!loading&&page.rows.size())selection.click(layout.selected,false,(GetKeyState(VK_SHIFT)&0x8000)!=0);
   animateMotion(hwnd);return 0;
 case WM_MOUSEHWHEEL:
 case WM_MOUSEWHEEL:
   if(previewing){if(previewEdit)SendMessageW(previewEdit,msg,wp,lp);return 0;}
   if(drag.armed()||previewing||settingsOpen||transition.closing()||loading)return 0;
   {int delta=GET_WHEEL_DELTA_WPARAM(wp);
    int steps=msg==WM_MOUSEHWHEEL?wheelHorizontal.feed(delta):wheelVertical.feed(-delta);
    if(!steps)return 0;
    if(boardsOpen){dk::BoardGrid grid(clientWidth(hwnd),clientHeight(hwnd));moveBoardSelection(hwnd,steps*static_cast<int>(grid.capacity()));return 0;}
    if(page.rows.size()<=page.pinned)return 0;
    int direction=steps>0?1:-1;
    for(int n=0;n<std::abs(steps);++n){
      if(direction>0&&layout.selected+1==page.rows.size()&&page.more){navigatePage(hwnd,true);return 0;}
      if(direction<0&&layout.selected==page.pinned&&cursors.size()>1){navigatePage(hwnd,false);return 0;}
      layout.moveOrdinary(direction,clientWidth(hwnd));
    }
    selection.click(layout.selected);}
   animateMotion(hwnd);return 0;
 case WM_SETCURSOR:
   if(LOWORD(lp)==HTCLIENT&&!busy&&!transition.closing()){
     POINT cursor{};GetCursorPos(&cursor);ScreenToClient(hwnd,&cursor);
     if(resizingHeight||cursor.y<MulDiv(9,uiDpi(hwnd),96)){SetCursor(LoadCursorW(nullptr,IDC_SIZENS));return TRUE;}
     if(previewing&&previewEdit){POINT p=cursor;ClientToScreen(hwnd,&p);ScreenToClient(previewEdit,&p);RECT r{};GetClientRect(previewEdit,&r);if(PtInRect(&r,p)){SetCursor(LoadCursorW(nullptr,IDC_IBEAM));return TRUE;}}
     auto scale=96.f/uiDpi(hwnd);auto r=visibleSearch(geometry(hwnd).search);if(!settingsOpen&&!boardsOpen&&!previewing&&r.contains(cursor.x*scale,cursor.y*scale)&&cursor.x*scale<r.right-27){SetCursor(LoadCursorW(nullptr,searchExpanded?IDC_IBEAM:IDC_ARROW));return TRUE;}
   }break;
 case WM_MOUSEMOVE: {
   if(materialMode==6&&materialPreference&&animationsAllowed()&&renderer.acrylicActive()){
     float px=GET_X_LPARAM(lp)*96.f/uiDpi(hwnd);
     float next=(std::clamp)(px/(std::max)(1.f,clientWidth(hwnd)),0.f,1.f);
     if(std::abs(next-glassLightX)>.025f){glassLightX=next;InvalidateRect(hwnd,nullptr,FALSE);}
   }
   // Native EDIT owns text selection and dragging.
   if(resizingHeight){
     if(!(wp&MK_LBUTTON)){endHeightResize(hwnd);return 0;}
     POINT now{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&now);auto dpi=GetDpiForWindow(hwnd);if(!dpi)dpi=96;
     MONITORINFO mi{};mi.cbSize=sizeof(mi);if(!GetMonitorInfoW(MonitorFromRect(&resizeRect,MONITOR_DEFAULTTONEAREST),&mi))return 0;
     int available=resizeRect.bottom-mi.rcWork.top;
     int minimum=(std::min)(available,MulDiv(240,dpi,96)),maximum=(std::min)(available,MulDiv(1200,dpi,96));
     if(maximum<minimum)return 0;
     int height=(std::max)(minimum,(std::min)(maximum,static_cast<int>(resizeRect.bottom-resizeRect.top+resizeStart.y-now.y)));
     if(SetWindowPos(hwnd,nullptr,resizeRect.left,resizeRect.bottom-height,resizeRect.right-resizeRect.left,height,SWP_NOZORDER|SWP_NOACTIVATE)){
       panelHeightDip=(std::max)(240,(std::min)(1200,MulDiv(height,96,dpi)));
     }return 0;
   }
   if(boardsOpen)return 0;
   auto scale=96.f/uiDpi(hwnd);float x=GET_X_LPARAM(lp)*scale,y=GET_Y_LPARAM(lp)*scale;
   if(previewing){
     const int next=dk::PreviewToolbar(clientWidth(hwnd),previewEditing,previewEdit!=nullptr).at(x,y);
     if(next!=previewHover){previewHover=next;InvalidateRect(hwnd,nullptr,FALSE);}
     TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);return 0;
   }
   if(settingsOpen&&updateView){return 0;}
   if(settingsOpen&&settingsIndexOpen){
     int tile=-1;for(int i=0;i<static_cast<int>(std::size(settingsTabs));++i)if(categoryRect(clientWidth(hwnd),clientHeight(hwnd),i).contains(x,y)){tile=i;break;}
     if(tile!=settingHover){settingHover=tile;InvalidateRect(hwnd,nullptr,FALSE);}
     TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);return 0;
   }
   if(settingsOpen){int tile=-1,tab=-1;auto w=clientWidth(hwnd);for(int i=0;i<settingCount();++i)if(settingRect(w,i).contains(x,y))tile=i;for(int i=0;i<settingTabCount();++i)if(settingTab(w,i).contains(x,y))tab=i;if(tile!=settingHover||tab!=settingTabHover){settingHover=tile;settingTabHover=tab;beginHover(hwnd);}TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);return 0;}
   if(drag.armed()){
     if(!(wp&MK_LBUTTON)){cancelDrag(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
     drag.move(x,y);auto next=drag.target(geometry(hwnd),x,y);
#ifdef DASTE_NATIVE_BACKEND_ONLY
     if(dragFileJob.valid())return 0;
     if(drag.active()&&!busy&&selection.size()==1&&layout.selected<page.rows.size()&&selection.contains(layout.selected)){
      RECT bounds{};GetClientRect(hwnd,&bounds);
      if(!PtInRect(&bounds,POINT{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)})&&dk::panel::PanelProfile::GetProfileLong(L"DasteNativeDragExport",0)&&sameDatabase()){
       const auto& row=page.rows[layout.selected];
       if(SetTimer(hwnd,dragFileTimer,20,nullptr)){
        if(dragFileJob.start([db=path,id=row.id,kind=row.kind]{return dk::win32::tools::prepareCardFile(db,id,kind);})){busy=true;return 0;}
        KillTimer(hwnd,dragFileTimer);
       }
      }
     }
#endif
     auto i=cardAt(hwnd,x,y);reorderTarget=drag.active()&&next==dk::CardDrop::none&&canReorder(i)?i:static_cast<std::size_t>(-1);
     if(reorderTarget<page.rows.size())reorderBefore=x<(i<page.pinned?layout.fixedX(i):motion.x(i,layout.ordinaryLeft(clientWidth(hwnd)),layout.stride()))+layout.cardWidth/2;
     if(next!=dropTarget||drag.active()){dropTarget=next;InvalidateRect(hwnd,nullptr,FALSE);}
     if(drag.active())return 0;
   }
   auto next=cardAt(hwnd,x,y);auto tab=geometry(hwnd).tabAt(x,y);
   auto button=quickCardAction(hwnd,next,x,y);if(next!=hovered||tab!=toolbarHover||button!=cardActionHover){hovered=next;toolbarHover=tab;cardActionHover=button;updatePinFront(hwnd);beginHover(hwnd);}
   TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,hwnd,0};TrackMouseEvent(&t);return 0;
 }
 case WM_CANCELMODE: if(activeMenu){activeMenu->cancel();return DefWindowProcW(hwnd,msg,wp,lp);}[[fallthrough]];
 case WM_CAPTURECHANGED: searchDragging=false;if(resizingHeight){endHeightResize(hwnd);return 0;}drag.cancel();dropTarget=dk::CardDrop::none;reorderTarget=static_cast<std::size_t>(-1);InvalidateRect(hwnd,nullptr,FALSE);return 0;
 case WM_LBUTTONUP: {
   if(searchDragging){searchDragging=false;if(GetCapture()==hwnd)ReleaseCapture();return 0;}
   if(resizingHeight){endHeightResize(hwnd);return 0;}
   if(!drag.armed())return 0;
   auto scale=96.f/uiDpi(hwnd);float x=GET_X_LPARAM(lp)*scale,y=GET_Y_LPARAM(lp)*scale;
   auto insertion=drag.active()?cardAt(hwnd,x,y):static_cast<std::size_t>(-1);
   const bool before=insertion<page.rows.size()&&x<(insertion<page.pinned?layout.fixedX(insertion):motion.x(insertion,layout.ordinaryLeft(clientWidth(hwnd)),layout.stride()))+layout.cardWidth/2;
   const bool wasDrag=drag.active();auto destination=drag.release(geometry(hwnd),x,y);dropTarget=dk::CardDrop::none;reorderTarget=static_cast<std::size_t>(-1);if(GetCapture()==hwnd)ReleaseCapture();
   if(destination==dk::CardDrop::favorites)setFavorite(hwnd,true);
   else if(destination==dk::CardDrop::boards)moveBoard(hwnd,menuPoint(hwnd,1));
   else if(wasDrag&&canReorder(insertion)){auto& src=page.rows[layout.selected];const bool pinned=src.stickyOrder!=-2147483647.;insertCard(hwnd,PendingOrder{src.id,board,pinned?src.stickyOrder:src.sortOrder,pinned},insertion,before);}
   else if(!wasDrag&&selection.size()>1&&layout.selected<page.rows.size())selection.click(layout.selected);
   InvalidateRect(hwnd,nullptr,FALSE);return 0;
 }
 case WM_MOUSELEAVE: if(previewing){previewHover=-1;InvalidateRect(hwnd,nullptr,FALSE);return 0;}resetHover(hwnd);cardActionHover=0;toolbarHover=-1;hovered=static_cast<std::size_t>(-1);updatePinFront(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;
 case WM_CONTEXTMENU: {
   if(transition.closing())return 0;
   if(previewing){
     if(previewEdit){POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};RECT r{};GetWindowRect(previewEdit,&r);
       if(p.x==-1&&p.y==-1)p={r.left+12,r.top+12};
       if(PtInRect(&r,p))previewTextMenu(hwnd,p);}
     return 0;
   }
   if(boardsOpen||settingsOpen)return 0;
   if(reinterpret_cast<HWND>(wp)!=hwnd)return DefWindowProc(hwnd,msg,wp,lp);
   POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
   if(pt.x==-1&&pt.y==-1){pt={MulDiv(20,GetDpiForWindow(hwnd),96),MulDiv(100,GetDpiForWindow(hwnd),96)};ClientToScreen(hwnd,&pt);}
   else{POINT local=pt;ScreenToClient(hwnd,&local);auto scale=96.f/uiDpi(hwnd);if(!pickCard(hwnd,local.x*scale,local.y*scale,true))return 0;}
   cardMenu(hwnd,pt);return 0;
 }
 case WM_LBUTTONDBLCLK:
 case WM_LBUTTONDOWN: {
   float scale=96.f/uiDpi(hwnd),x=GET_X_LPARAM(lp)*scale,y=GET_Y_LPARAM(lp)*scale;
   if(transition.closing()||nativeUpdate.installing())return 0;
   if(msg==WM_LBUTTONDOWN&&y<9&&!busy){
     if(transition.active())settleTransition(hwnd);cancelDrag(hwnd);resizeStart={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&resizeStart);GetWindowRect(hwnd,&resizeRect);
     resizingHeight=true;SetCapture(hwnd);if(GetCapture()!=hwnd)resizingHeight=false;return 0;
   }
   if((boardsOpen||settingsOpen)&&msg==WM_LBUTTONDOWN){int tab=geometry(hwnd).tabAt(x,y);if(tab>=0){if(settingsOpen&&!updateView&&tab==4){selectSettingsCategory(hwnd);return 0;}if(boardsOpen)closeBoards(hwnd);if(settingsOpen)closeSettings(hwnd);switch(tab){case 0:board=0;favorites=false;filter=0;cursors.assign(1,0);requestPage(hwnd);break;case 1:selectBoard(hwnd);break;case 2:favorites=true;board=0;cursors.assign(1,0);requestPage(hwnd);break;case 3:selectFilter(hwnd);break;case 4:selectSettings(hwnd);break;}return 0;}}
   if(boardsOpen){dk::BoardGrid grid(clientWidth(hwnd),clientHeight(hwnd));if(msg==WM_LBUTTONDOWN){for(int i=0;i<5;++i)if(grid.toolbar(i).contains(x,y)){boardCommand(hwnd,i);return 0;}if(grid.prev().contains(x,y)){moveBoardSelection(hwnd,-static_cast<int>(grid.capacity()));return 0;}if(grid.next().contains(x,y)){moveBoardSelection(hwnd,static_cast<int>(grid.capacity()));return 0;}}auto first=grid.first(boardSelection);for(std::size_t slot=0;slot<grid.capacity()&&first+slot<=page.boards.size();++slot)if(grid.tile(slot).contains(x,y)){boardSelection=first+slot;if(msg==WM_LBUTTONDBLCLK)openSelectedBoard(hwnd);else{refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}break;}return 0;}
   if(settingsOpen&&updateView){if(msg==WM_LBUTTONDOWN)for(int i=0;i<6;++i)if(updateActionRect(clientWidth(hwnd),clientHeight(hwnd),i).contains(x,y)){updateSelection=i;updateAction(hwnd,i);break;}return 0;}
   if(settingsOpen&&settingsIndexOpen){
     if(msg==WM_LBUTTONDOWN)for(int i=0;i<static_cast<int>(std::size(settingsTabs));++i)if(categoryRect(clientWidth(hwnd),clientHeight(hwnd),i).contains(x,y)){goSettingsPage(hwnd,i);break;}
     return 0;
   }
   if(settingsOpen){if(msg==WM_LBUTTONDOWN){for(int i=0;i<settingTabCount();++i)if(settingTab(clientWidth(hwnd),i).contains(x,y)){settingsPage=settingBank()+i;settingsSelection=0;refreshAccess(hwnd);animateSettings(hwnd);return 0;}for(int i=0;i<settingCount();++i)if(settingRect(clientWidth(hwnd),i).contains(x,y)){settingsSelection=i;changeSetting(hwnd,i);break;}}return 0;}
   if(previewing){
     const auto toolbar=dk::PreviewToolbar(clientWidth(hwnd),previewEditing,previewEdit!=nullptr);
     const int command=toolbar.at(x,y);
     if(command>=0){if(msg==WM_LBUTTONDOWN)previewAction(hwnd,command);return 0;}
     if(previewEdit){
       // Color-key blanks hit the main panel. Forward the original down
       // to the real editor; its native mouse capture owns the drag/up.
       POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&p);ScreenToClient(previewEdit,&p);
       RECT r{};GetClientRect(previewEdit,&r);
       if(PtInRect(&r,p)){SetFocus(previewEdit);SendMessageW(previewEdit,msg,wp,MAKELPARAM(p.x,p.y));}
     }return 0;
   }
   auto searchRect=visibleSearch(geometry(hwnd).search);
   if(searchRect.contains(x,y)){
     if(!searchExpanded){activateSearch(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
     if(x>searchRect.right-27&&GetWindowTextLengthW(searchBox)>0){SetWindowTextW(searchBox,L"");activateSearch(hwnd);return 0;}
     activateSearch(hwnd);
     // Color-key pixels intentionally hit-test through to the panel.
     // Route a click in the actual text rectangle to the native editor.
     POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&pt);ScreenToClient(searchBox,&pt);RECT editRect{};GetClientRect(searchBox,&editRect);
     if(PtInRect(&editRect,pt)){auto pos=MAKELPARAM(pt.x,pt.y);SendMessageW(searchBox,WM_LBUTTONDOWN,MK_LBUTTON,pos);SendMessageW(searchBox,WM_LBUTTONUP,0,pos);}
     return 0;
   }
    if(msg==WM_LBUTTONDOWN&&searchBox&&GetFocus()==searchBox)SetFocus(hwnd);
   switch(geometry(hwnd).tabAt(x,y)){
    case 0:board=0;favorites=false;filter=0;cursors.assign(1,0);requestPage(hwnd);return 0;
    case 1:selectBoard(hwnd);return 0;
    case 2:favorites=!favorites;board=0;cursors.assign(1,0);requestPage(hwnd);return 0;
    case 3:selectFilter(hwnd);return 0;
    case 4:selectSettings(hwnd);return 0;
    default:break;
   }
   {auto g=geometry(hwnd);if(page.pinned>layout.fixedVisible(clientWidth(hwnd))&&pinOverflowRect(g).contains(x,y)){showHiddenPins(hwnd);return 0;}if(g.prev.contains(x,y)){navigatePage(hwnd,false);return 0;}if(g.next.contains(x,y)){navigatePage(hwnd,true);return 0;}if(y>=g.footerTop)return 0;}
   auto index=cardAt(hwnd,x,y);
   bool modifier=(GetKeyState(VK_CONTROL)&0x8000)||(GetKeyState(VK_SHIFT)&0x8000);
   if(msg==WM_LBUTTONDOWN)pinnedPressId=index<page.pinned&&index<page.rows.size()?page.rows[index].id:0;
   if(index<page.rows.size()){
     if(msg==WM_LBUTTONDBLCLK&&((pinnedPressId&&page.rows[index].id!=pinnedPressId)||(index<page.pinned&&pinStack.active()))){pinnedPressId=0;return 0;}
     if(auto button=quickCardAction(hwnd,index,x,y)){if(index==hovered||selection.contains(index)||(button==1&&page.rows[index].favorite)||(button==2&&index<page.pinned)){if(msg==WM_LBUTTONDOWN)quickCardToggle(hwnd,index,button);return 0;}}
     if(msg==WM_LBUTTONDBLCLK&&!modifier){cancelDrag(hwnd);selection.click(index);layout.selected=index;action(hwnd,0);return 0;}
     // Preserve an existing multi-selection when starting a plain drag from one of its members.
     if(!modifier&&selection.size()>1&&selection.contains(index)){layout.selected=index;SetFocus(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
     else if(!pickCard(hwnd,x,y))return 0;
     if(!archivePreview&&msg==WM_LBUTTONDOWN&&!modifier&&(index>=page.pinned||(!layout.stackPins&&orderScope()))){resetMotion(hwnd);drag.arm(x,y);SetCapture(hwnd);if(GetCapture()!=hwnd)cancelDrag(hwnd);}
   }
   return 0;
 }
 case WM_PAINT: {
   PAINTSTRUCT ps{}; BeginPaint(hwnd,&ps);
   if(!IsWindowVisible(hwnd)||IsIconic(hwnd)){EndPaint(hwnd,&ps);return 0;}
   PanelPaintSample sample(hwnd);
   if(renderer.targetTransitionActive()){EndPaint(hwnd,&ps);scheduleFrameRecovery(hwnd);return 0;}
    if(renderer.ensure(hwnd)) {
     renderer.dpi(static_cast<float>(uiDpi(hwnd)));SetPropW(hwnd,L"Daste.UiScale",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(uiScalePercent)));renderer.begin(highContrast||backgroundColor<0?palette.bg:backgroundColor);
     const float w=clientWidth(hwnd),h=clientHeight(hwnd);
     renderer.materialRim(w,h,darkAppearance,animationsAllowed()?glassLightX:.45f);
     renderer.rounded(D2D1::RectF(w/2-18,4,w/2+18,7),1.5f,palette.muted);
     const dk::PanelGeometry g(w,h);const float cardTop=g.cardTop,cardBottom=g.cardBottom,footerTop=g.footerTop;
     layout.normalize(w);
     if(boardsOpen){drawBoards(w,h);auto hr=presentPanel(hwnd);EndPaint(hwnd,&ps);return 0;}
     if(settingsOpen){drawSettings(w,h);auto hr=presentPanel(hwnd);EndPaint(hwnd,&ps);return 0;}
     if(previewing){
       const dk::PreviewToolbar toolbar(w,previewEditing,previewEdit!=nullptr);
       auto bounds=[](dk::PanelRect r){return D2D1::RectF(r.left,r.top,r.right,r.bottom);};
       renderer.middle(std::wstring(tr(L"Preview"))+L"  /  "+tr(kinds[(std::max)(1,(std::min)(previewKind,6))]),bounds(toolbar.title),palette.foreground);
       
       if(detailLoading)renderer.text(tr(L"Loading preview..."),D2D1::RectF(24,90,w-24,160),palette.muted);
       else if(!detail.id)renderer.text(tr(L"Clip unavailable or preview could not be read."),D2D1::RectF(24,90,w-24,160),palette.muted);
       else if(detail.image.width){renderer.thumbnail(detail.image,D2D1::RectF(30,72,w-30,h-99),-detail.id);renderer.label(std::to_wstring(detail.image.originalWidth)+L" \u00d7 "+std::to_wstring(detail.image.originalHeight)+L" px",D2D1::RectF(32,h-96,w-32,h-71),palette.cardMuted);}
       else if(previewEdit){/* Native selectable editor paints its own text and selection. */}
       for(int action=0;action<5;++action){
        if(!toolbar.visible(action))continue;
        const auto r=bounds(toolbar.actions[action]);const bool enabled=previewEnabled(action),hot=enabled&&previewHover==action;
        const auto color=action==2&&enabled?dk::blendRgb(palette.toolbar,palette.selection,.18f):palette.toolbar;
        renderer.rounded(r,8,hot?dk::blendRgb(color,palette.selection,.23f):color);
        const auto ink=enabled?palette.foreground:palette.muted;
        if(action==0){
          renderer.line(r.left+20,21,r.left+13,28,ink,1.6f);renderer.line(r.left+13,28,r.left+20,35,ink,1.6f);
          if(!toolbar.compact)renderer.middle(previewLabel(action),D2D1::RectF(r.left+30,r.top,r.right-5,r.bottom),ink);
        }else renderer.centered(previewLabel(action,toolbar.compact),r,ink);
       }
       renderer.label(archivePreview?tr(L"Native archive - read only"):previewSave.valid()?(language?L"\u6b63\u5728\u4fdd\u5b58...":L"Saving..."):previewEditing?(language?L"\u7f16\u8f91\u6a21\u5f0f  |  Ctrl+S \u53e6\u5b58  |  Esc \u8fd4\u56de":L"Editing | Ctrl+S saves a new clip | Esc returns"):(language?L"\u53ef\u9009\u4e2d\u6587\u5b57  |  Ctrl+C \u590d\u5236  |  F2 \u7f16\u8f91":L"Select text | Ctrl+C copies | F2 edits"),D2D1::RectF(20,h-41,w-20,h-10),palette.muted);
       const auto hr=presentPanel(hwnd);
       EndPaint(hwnd,&ps);return 0;
     }
     drawNavigation(w,h);
     const auto visualNow=GetTickCount64();const float reveal=pageReveal.value(visualNow),focusReveal=selectionReveal.value(visualNow);
     const auto fixed=layout.fixedVisible(w);pinStack.sync(fixed,layout.stackPins,layout.cardGap);const float normalLeft=layout.ordinaryLeft(w);
     const bool hoverMotion=animationsAllowed();
     auto drawCard=[&](std::size_t i,float x,bool recessed=false){
       const auto& row=page.rows[i];const bool pinned=i<page.pinned;float right=x+layout.cardWidth;
       const float lift=(!pinned&&i==hovered?hoverStrength*2.f:0.f)*(hoverMotion?1.f:0.f);
       const float offset=pinned?0.f:(1.f-reveal)*5.f-lift;
       const float cardTop=g.cardTop+offset,cardBottom=g.cardBottom+offset;
       int k=row.kind>=1&&row.kind<=6?row.kind:1;
       auto rect=D2D1::RectF(x,cardTop,right,cardBottom);
       if(!highContrast&&uiStyle.cardShadow)renderer.shadow(rect,static_cast<float>(uiStyle.cardRadius),darkAppearance);
        if(!highContrast&&i==hovered)renderer.hoverGlow(rect,float(uiStyle.cardRadius),palette.selection,hoverStrength,darkAppearance);
       renderer.rounded(rect,static_cast<float>(uiStyle.cardRadius),highContrast?palette.card:dk::blendRgb(palette.toolbar,palette.card,pinned?1.f:.84f+.16f*reveal));
       auto accent=highContrast?palette.ink:accents[k];
       if(!highContrast){auto header=D2D1::RectF(x,cardTop,right,cardTop+55);renderer.topRounded(header,float(uiStyle.cardRadius),dk::blendRgb(palette.card,accent,darkAppearance?.10f:.045f));}
       auto iconBg=highContrast?palette.card:darkAppearance?0x394354:0xeef2f9;
       const auto iconRect=D2D1::RectF(x+12,cardTop+12,x+44,cardTop+44);
       if(!row.appIcon||!renderer.thumbnail(*row.appIcon,iconRect,static_cast<std::int64_t>(reinterpret_cast<std::intptr_t>(row.appIcon.get())),1)){renderer.rounded(iconRect,8,iconBg);renderer.glyph(6+k,x+18,cardTop+18,20,accent);}
       const bool showActions=i==hovered||selection.contains(i);
       const float titleRight=right-(showActions||row.favorite?67.f:pinned?37.f:10.f);
       renderer.cardHeaderText(row.ownerExe.empty()?std::wstring(tr(kinds[k])):dk::displayOwner(row.ownerExe),D2D1::RectF(x+53,iconRect.top,titleRight,iconRect.bottom),palette.ink,false);
       const auto timestamp=tr(row.time.c_str());
       const auto metadata=row.partial?std::wstring(language?L"部分格式未保存":L"Incomplete formats")+L" · "+timestamp:row.ownerExe.empty()?std::wstring(timestamp):std::wstring(tr(kinds[k]))+L" \u00b7 "+timestamp;
       renderer.cardHeaderText(metadata,D2D1::RectF(x+53,iconRect.top,right-10,iconRect.bottom),palette.cardMuted,true);
       if(showActions||row.favorite||pinned){
         auto drawQuick=[&](int button,bool on,int glyph,float left,UINT32 active){
           if(!showActions&&!on)return;
           const bool hot=i==hovered&&cardActionHover==button;
           float progress=(row.id==lastQuickId&&button==lastQuickButton)?actionPulse.value(visualNow):1.f;
           float pulse=4.f*progress*(1.f-progress);
           float size=(glyph==2?17.5f:17.f)+(hot?.7f*hoverStrength:0.f)+1.6f*pulse;
           // Inactive icons remain grey at rest; hover previews the action color.
           const UINT32 neutral=darkAppearance?0xa3a3a3:0x858585;
           const UINT32 base=on?active:neutral;
            const UINT32 color=highContrast?palette.ink:hot?dk::blendRgb(base,on?palette.foreground:active,on?.24f*hoverStrength:.85f*hoverStrength):base;
            if(hot&&!highContrast)renderer.rounded(D2D1::RectF(left+2,cardTop+5,left+28,cardTop+31),6,active,.075f*hoverStrength);
           renderer.actionGlyph(glyph,left+(30.f-size)*.5f,cardTop+18.f-size*.5f,size,color,on,highContrast);
         };
         drawQuick(1,row.favorite,2,right-64,highContrast?palette.ink:darkAppearance?0xffb020:0xffa000);
         drawQuick(2,pinned,14,right-34,highContrast?palette.ink:darkAppearance?0xff5389:0xf23470);
       }
       if(highContrast)renderer.insetOutline(rect,static_cast<float>(uiStyle.cardRadius),palette.line,uiStyle.cardStroke/10.f);
       
       if(recessed&&!highContrast){/* Rear cards keep header and number, without distracting clipped body text. */}
       else if(k==2){
         auto area=D2D1::RectF(x+6,cardTop+59,right-6,cardBottom-31);
         auto fit=dk::aspectFit({area.left+2,area.top+2,area.right-2,area.bottom-2},row.preview.width,row.preview.height);
         if(row.preview.width&&row.preview.height){float maxW=row.preview.originalWidth*1.5f,maxH=row.preview.originalHeight*1.5f;float fw=fit.right-fit.left,fh=fit.bottom-fit.top;if(maxW>0&&maxH>0&&(fw>maxW||fh>maxH)){float ratio=(std::min)(maxW/fw,maxH/fh);float cx=(fit.left+fit.right)/2,cy=(fit.top+fit.bottom)/2;fit={cx-fw*ratio/2,cy-fh*ratio/2,cx+fw*ratio/2,cy+fh*ratio/2};}}
         if(row.preview.width&&fit.right>fit.left){
           auto frame=D2D1::RectF(fit.left-2,fit.top-2,fit.right+2,fit.bottom+2);
           renderer.rounded(frame,3,palette.card);renderer.thumbnail(row.preview,D2D1::RectF(fit.left,fit.top,fit.right,fit.bottom),row.id);
         }else{
           renderer.rounded(area,9,palette.toolbar);
           renderer.centered(tr(L"Preview unavailable"),area,palette.cardMuted);
         }
         renderer.label(row.preview.width?std::to_wstring(row.preview.originalWidth)+L" \u00d7 "+std::to_wstring(row.preview.originalHeight)+L" px":std::wstring(tr(L"Dimensions unknown")),D2D1::RectF(x+12,cardBottom-29,right-36,cardBottom-7),palette.cardMuted);
       }else{
         auto body=D2D1::RectF(x+14,cardTop+69,right-14,cardBottom-40);
          if(k==6){renderer.rounded(D2D1::RectF(x+9,cardTop+65,right-9,cardBottom-36),8,highContrast?palette.card:darkAppearance?0x252a33:0xf0f3f7);if(highContrast||darkAppearance)renderer.cardBodyText(row.summary,body,palette.ink);else renderer.code(row.summary,body,0x263248);}
          else if(k==3){
            renderer.cardBodyText(row.summary,D2D1::RectF(body.left,body.top,body.right,body.bottom-20),palette.ink);
            renderer.label(tr(L"Local link preview"),D2D1::RectF(body.left,body.bottom-20,body.right,body.bottom),palette.cardMuted);
          }
          else if(k==4){renderer.rounded(D2D1::RectF(x+14,cardTop+69,x+48,cardTop+110),7,palette.toolbar);renderer.glyph(10,x+19,cardTop+78,24,palette.cardMuted);renderer.cardBodyText(row.summary,D2D1::RectF(x+56,cardTop+69,right-14,cardBottom-54),palette.ink);}
          else renderer.cardBodyText(row.summary.empty()?tr(L"(No text summary)"):row.summary,body,palette.ink);
         renderer.label(std::to_wstring(row.summaryChars)+tr(L" characters")+L"  \u00b7  "+dk::sizeLabel(row.bytes),D2D1::RectF(x+14,cardBottom-29,right-36,cardBottom-7),palette.cardMuted);
       }
       if(selection.contains(i)){
         const float progress=highContrast||i!=visualSelection?1.f:focusReveal;
         renderer.insetOutline(rect,static_cast<float>(uiStyle.cardRadius),i==layout.selected?dk::blendRgb(palette.line,palette.selection,.72f+.28f*progress):palette.selection,i==layout.selected?uiStyle.selectionStroke/10.f*(.72f+.28f*progress):uiStyle.selectionStroke/10.f*.72f);
       }
       else if(i==reorderTarget){float edge=reorderBefore?x-5:right+3;renderer.rounded(D2D1::RectF(edge,cardTop,edge+4,cardBottom),2,palette.selection);}
       else if(i==hovered)renderer.insetOutline(rect,static_cast<float>(uiStyle.cardRadius),dk::blendRgb(palette.line,palette.muted,highContrast?1.f:hoverStrength*.65f),1.f);
       const auto slot=layout.slotOf(i,w);
       if((pinned||!motion.active())&&slot<9){
         renderer.rounded(D2D1::RectF(right-31,cardBottom-28,right-9,cardBottom-7),6,palette.toolbar);
         renderer.centered(std::to_wstring(slot+1),D2D1::RectF(right-31,cardBottom-28,right-9,cardBottom-7),palette.muted);
       }
     };
     // Draw ordinary history only inside its own scrolling viewport. Fixed cards
     // are drawn separately and never receive the scroll offset.
     renderer.pushClip(D2D1::RectF(normalLeft-(fixed?0.f:5.f),cardTop-5,w-layout.outerInset+5,cardBottom+7));
     for(auto i=(std::max)(page.pinned,motion.firstDraw());i<page.rows.size()&&motion.x(i,normalLeft,layout.stride())<w;i++)drawCard(i,motion.x(i,normalLeft,layout.stride()));
     renderer.popClip();
     if(fixed){
       renderer.pushClip(D2D1::RectF(layout.outerInset-5,cardTop-5,(std::min)(normalLeft-2,w-layout.outerInset+5),cardBottom+7));
       if(!layout.stackPins){for(std::size_t i=0;i<fixed&&i<page.rows.size();++i)drawCard(i,layout.fixedX(i));}
       else {
       const auto order=pinStack.order();
       for(std::size_t layer=0;layer<fixed;++layer){
         const auto i=order[layer];if(i>=page.rows.size())continue;
         const auto pose=pinStack.pose(i,layout.outerInset,cardTop,layout.cardWidth,cardBottom-cardTop);
         renderer.projectCard(pose.scale,pose.skew,pose.x,pose.y-pose.scale*cardTop,[&]{
           const float depth=pinStack.depth(i);
           if(fixed>1&&!highContrast&&uiStyle.cardShadow){
             const auto r=D2D1::RectF(0,cardTop,layout.cardWidth,cardBottom);
             // Soft contact shadow, increasing continuously as a card approaches the front.
             for(int j=5;j>=1;--j){
               const float spread=j*(.45f+.35f*depth);
               renderer.rounded(D2D1::RectF(r.left-spread,r.top+spread*.18f,r.right+spread,r.bottom+spread),float(uiStyle.cardRadius)+spread,0x000000,(darkAppearance?.022f:.013f)*(.65f+.55f*depth));
             }
           }
           drawCard(i,0.f,depth<.45f);
           if(depth<.999f&&!highContrast)renderer.rounded(D2D1::RectF(0,cardTop,layout.cardWidth,cardBottom),float(uiStyle.cardRadius),palette.bg,(1.f-depth)*.10f);
           if(fixed>1&&!highContrast){
             const auto r=D2D1::RectF(.5f,cardTop+.5f,layout.cardWidth-.5f,cardBottom-.5f);
             renderer.insetOutline(r,float(uiStyle.cardRadius),dk::blendRgb(palette.line,palette.card,.42f+.25f*depth),.7f);
           }
         });
       }
       }
       renderer.popClip();
     }
     if(page.rows.empty()){
       float cy=(cardTop+cardBottom)/2;
       renderer.rounded(D2D1::RectF(w/2-23,cy-51,w/2+23,cy-5),14,palette.toolbar);
       renderer.glyph(query.empty()?13:5,w/2-13,cy-41,26,palette.muted);
       renderer.centered(loading?tr(L"Loading clipboard history..."):!historyReady?tr(L"Cannot read database"):query.empty()?tr(L"No clipboard items"):tr(L"No results"),D2D1::RectF(20,cy+4,w-20,cy+31),palette.foreground,true);
       if(!loading&&historyReady)renderer.centered(query.empty()?tr(L"Copy something to start your history."):tr(L"Try a different search or filter."),D2D1::RectF(20,cy+34,w-20,cy+58),palette.muted);
     }
     // Single footer row: useful page/result status, target status and page controls.
     const auto footerText=nativeTrial?std::wstring(tr(nativeTrial->capturing()?L"Native trial - capturing":L"Native trial - capture stopped"))+L" | "+status:archivePreview?std::wstring(tr(L"Native archive - read only"))+L" | "+status:drag.active()?tr(L"Drop before / after a card, Favorites or Pinboards | Esc cancels"):(pickedOrder.id?tr(L"Card picked up: change page and right-click destination | Esc cancels"):(selection.size()>1?std::to_wstring(selection.size())+tr(L" selected | ")+status:status));
     const bool hasHidden=page.pinned>fixed;auto overflow=pinOverflowRect(g);
     renderer.labelMiddle(footerText,D2D1::RectF(g.footerStatus.left,g.footerStatus.top,hasHidden?(std::max)(g.footerStatus.left,overflow.left-8):g.footerStatus.right,g.footerStatus.bottom),darkAppearance&&!highContrast?0xffffff:palette.muted);
     if(hasHidden){auto r=D2D1::RectF(overflow.left,overflow.top,overflow.right,overflow.bottom);renderer.rounded(r,7,palette.toolbar);renderer.glyph(14,r.left+8,(r.top+r.bottom-16)/2,16,palette.muted);renderer.labelMiddle(L"+"+std::to_wstring(page.pinned-fixed)+(page.pinsMore?L"+":L""),D2D1::RectF(r.left+29,r.top,r.right-5,r.bottom),palette.foreground);}
     
     if(g.showTarget)renderer.labelRight(tr(archivePreview?L"Read only":pasteTargetPort.validTarget()?L"Paste target bound":L"Copy only"),D2D1::RectF(g.footerTarget.left,g.footerTarget.top,g.footerTarget.right,g.footerTarget.bottom),darkAppearance&&!highContrast?0xffffff:palette.muted);
     for(int i=0;i<2;++i){auto r=i?g.next:g.prev;auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);bool enabled=i?page.more:cursors.size()>1;
       if(enabled)renderer.rounded(rect,7,palette.toolbar);
       renderer.chevron((r.left+r.right)/2,(r.top+r.bottom)/2,i!=0,enabled?palette.foreground:palette.muted);}
     const auto hr=presentPanel(hwnd);
     if(SUCCEEDED(hr)&&!loading&&historyReady){SetPropW(hwnd,L"Daste.RenderRows",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(page.rows.size()+1)));SetPropW(hwnd,L"Daste.MaterialPath",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(renderer.acrylicActive()?2:1)));SetPropW(hwnd,L"Daste.CardWidth",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(layout.cardWidth)));SetPropW(hwnd,L"Daste.UiRevision",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(uiRevision+1)));SetPropW(hwnd,L"Daste.CardGap",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(layout.cardGap)));SetPropW(hwnd,L"Daste.CardRadius",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(uiStyle.cardRadius)));SetPropW(hwnd,L"Daste.VisibleCards",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(layout.visible(w))));}
     if(SUCCEEDED(hr)&&!loading&&historyReady){SetPropW(hwnd,L"Daste.SelectedCard",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(page.rows.empty()?0:layout.selected+1)));SetPropW(hwnd,L"Daste.ScrollSettled",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(motion.active()?0:1)));SetPropW(hwnd,L"Daste.PinnedCount",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(page.pinned+1)));SetPropW(hwnd,L"Daste.FirstPinnedId",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(page.pinned?page.rows[0].id:0)));SetPropW(hwnd,L"Daste.PinnedVisible",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(fixed+1)));SetPropW(hwnd,L"Daste.OrdinaryFirst",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(layout.first+1)));SetPropW(hwnd,L"Daste.FirstPinnedX",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(fixed?pinStack.pose(0,layout.outerInset,cardTop,layout.cardWidth,cardBottom-cardTop).x+1:0)));
       const auto second=pinStack.pose(1,layout.outerInset,cardTop,layout.cardWidth,cardBottom-cardTop);
       const auto exposedSecond=pinStack.exposed(1,layout.outerInset,cardTop,layout.cardWidth,cardBottom-cardTop);
       SetPropW(hwnd,L"Daste.PinnedFront",reinterpret_cast<HANDLE>(INT_PTR(fixed?pinStack.front()+1:0)));
       SetPropW(hwnd,L"Daste.PinnedMotion",reinterpret_cast<HANDLE>(INT_PTR(pinStack.active()?2:1)));
       SetPropW(hwnd,L"Daste.PinnedSpan",reinterpret_cast<HANDLE>(INT_PTR(layout.fixedSpan(w)+1)));
       SetPropW(hwnd,L"Daste.PinnedStyle",reinterpret_cast<HANDLE>(INT_PTR(layout.stackPins?2:1)));
       SetPropW(hwnd,L"Daste.PinnedSecondX",reinterpret_cast<HANDLE>(INT_PTR(fixed>1?second.x+1:0)));
       SetPropW(hwnd,L"Daste.PinnedSecondWidth",reinterpret_cast<HANDLE>(INT_PTR(fixed>1?second.width*second.scale+1:0)));
       SetPropW(hwnd,L"Daste.PinnedSecondExposedX",reinterpret_cast<HANDLE>(INT_PTR(fixed>1?exposedSecond.left+1:0)));
       SetPropW(hwnd,L"Daste.PinnedSecondExposedWidth",reinterpret_cast<HANDLE>(INT_PTR(fixed>1?exposedSecond.right-exposedSecond.left+1:0)));}
     if(FAILED(hr)){RemovePropW(hwnd,L"Daste.RenderRows");RemovePropW(hwnd,L"Daste.MaterialPath");RemovePropW(hwnd,L"Daste.ScrollSettled");RemovePropW(hwnd,L"Daste.SelectedCard");RemovePropW(hwnd,L"Daste.UiRevision");RemovePropW(hwnd,L"Daste.CardGap");RemovePropW(hwnd,L"Daste.CardRadius");}
     
   } else {
     RemovePropW(hwnd,L"Daste.RenderRows");
     RemovePropW(hwnd,L"Daste.HdrOutput");RemovePropW(hwnd,L"Daste.HdrWhiteLevel");scheduleFrameRecovery(hwnd);
     FillRect(ps.hdc,&ps.rcPaint,GetSysColorBrush(COLOR_WINDOW));
     const wchar_t msgText[]=L"Direct2D unavailable";
     TextOutW(ps.hdc,16,16,msgText,static_cast<int>(std::size(msgText)-1));
   }
   EndPaint(hwnd,&ps); return 0;
 }
 case WM_CLOSE: if(!busy&&!databaseTaskGate.occupied()) requestClose(hwnd); return 0;
 case WM_DESTROY: // No new writes can be launched during this synchronous owner-thread teardown.
   KillTimer(hwnd,nativeTrialTimer);KillTimer(hwnd,clipMutationTimer);KillTimer(hwnd,previewSaveTimer);KillTimer(hwnd,protectedImportTimer);KillTimer(hwnd,syncSettingsTimer);
   KillTimer(hwnd,peerConnectionTimer);if(peerConnectionControl)peerConnectionControl->cancel();peerConnectionTask.drain();peerConnectionControl.reset();peerConnectionLast=dk::sync::PeerConnectionPhase::idle;peerConnectionMode=dk::sync::PeerConnectionMode::probe;peerConnectionPeer={};peerConnectionHistoryPath.clear();
   KillTimer(hwnd,imagePasteTimer);imagePasteTask.drain();imageRequest={};
#ifdef DASTE_NATIVE_BACKEND_ONLY
   KillTimer(hwnd,dragFileTimer);dragFileJob.drain();
   KillTimer(hwnd,toolTimer);toolJob.drain();
#endif
   nativeTrialTask.drain();clipMutation.drain();previewSave.drain();protectedImport.drain();syncSettingsTask.drain();syncSettingsLoading=false;
   KillTimer(hwnd,nativeCaptureMonitor);if(nativeTrial){stopLiveSync();worker.reset();nativeTrialController.stop();nativeTrial.reset();resetTrialSyncView(hwnd);RemovePropW(hwnd,L"Daste.NativeTrial");}
   pendingMutation={};mutationQuick=false;RemovePropW(hwnd,L"Daste.ClipMutationPending");RemovePropW(hwnd,L"Daste.ResizeCalls");RemovePropW(hwnd,L"Daste.ResizeSkipped");RemovePropW(hwnd,L"Daste.DpiCalls");RemovePropW(hwnd,L"Daste.DpiSkipped");RemovePropW(hwnd,L"Daste.HistoryRefreshArms");cancelIdleCache(hwnd);RemovePropW(hwnd,L"Daste.IdleCacheTrims");RemovePropW(hwnd,L"Daste.SearchSubmissions");resetFrameRecovery(hwnd);RemovePropW(hwnd,L"Daste.FrameRecovery");RemovePropW(hwnd,L"Daste.RenderGeneration");renderer.requestHdr(false);RemovePropW(hwnd,L"Daste.HdrRequested");RemovePropW(hwnd,L"Daste.HdrOutput");RemovePropW(hwnd,L"Daste.HdrWhiteLevel");displayInfo={};RemovePropW(hwnd,L"Daste.DisplayProbe");RemovePropW(hwnd,L"Daste.SyncIdentityReady");RemovePropW(hwnd,L"Daste.SyncDeviceIdLength");RemovePropW(hwnd,L"Daste.SyncCertificatePinLength");RemovePropW(hwnd,L"Daste.SyncDisplayNameLength");RemovePropW(hwnd,L"Daste.SyncEnabledState");RemovePropW(hwnd,L"Daste.ReceiveClipboardState");aiSource=0;aiJob.reset();KillTimer(hwnd,aiResultTimer);KillTimer(hwnd,previewSaveTimer);previewSavePath.clear();previewSaveSource=0;previewSaveCloseOnSuccess=true;previewSaveAiResult=false;previewSaveWasEditing=true;previewSaveIsNew=false;RemovePropW(hwnd,L"Daste.PreviewSavePending");RemovePropW(hwnd,L"Daste.AiPending");if(searchHost){searchSurface.destroy();searchBox=nullptr;}RemovePropW(hwnd,L"Daste.SearchHost");RemovePropW(hwnd,L"Daste.SearchEdit");RemovePropW(hwnd,L"Daste.SearchFontPx");RemovePropW(hwnd,L"Daste.SearchFontWeight");RemovePropW(hwnd,L"Daste.ToolbarFontDip");KillTimer(hwnd,searchCommitTimer);KillTimer(hwnd,searchWatchTimer);searchImeActive=false;searchImeUpdating=false;searchRich=false;KillTimer(hwnd,protectedImportTimer);busy=false;resetNavigation(hwnd); cancelMaterialRetry(hwnd);RemovePropW(hwnd,L"Daste.UiScale");RemovePropW(hwnd,L"Daste.SearchWidth");RemovePropW(hwnd,L"Daste.SearchFocused");RemovePropW(hwnd,L"Daste.SearchTransparency");RemovePropW(hwnd,L"Daste.SearchKey");RemovePropW(hwnd,L"Daste.ActivationForeground");RemovePropW(hwnd,L"Daste.ActivationSearchFocus");RemovePropW(hwnd,L"Daste.HotkeyRegistered");RemovePropW(hwnd,L"Daste.HotkeyError");RemovePropW(hwnd,L"Daste.WindowReused");RemovePropW(hwnd,L"Daste.AccentIndex");searchExpanded=false;searchFraction=searchFrom=0;searchReveal.reset();KillTimer(hwnd,nativeUpdateTimer);nativeUpdate.detach();updateView=false;RemovePropW(hwnd,L"Daste.QuickFavoriteId");cardActionHover=0;lastQuickId=0;lastQuickTick=0;RemovePropW(hwnd,L"Daste.BoundRoot");RemovePropW(hwnd,L"Daste.BoundFocus");RemovePropW(hwnd,L"Daste.PinnedCount");RemovePropW(hwnd,L"Daste.FirstPinnedId");RemovePropW(hwnd,L"Daste.PinnedVisible");RemovePropW(hwnd,L"Daste.OrdinaryFirst");RemovePropW(hwnd,L"Daste.FirstPinnedX");stopForegroundWatch(hwnd);RemovePropW(hwnd,L"Daste.HistoryCommit");dk::unbindHistoryPanel(hwnd);KillTimer(hwnd,historyRefreshTimer);KillTimer(hwnd,pasteFocusTimer);historyDirty=liveRefresh=pastePending=false;KillTimer(hwnd,remoteCheckTimer);KillTimer(hwnd,remoteResultTimer);remoteManual=false;uiWatch.stop();KillTimer(hwnd,uiReloadTimer);RemovePropW(hwnd,L"Daste.UiConfigState");RemovePropW(hwnd,L"Daste.UiRevision");RemovePropW(hwnd,L"Daste.CardGap");RemovePropW(hwnd,L"Daste.CardRadius");uiStyle=dk::UiStyle{};uiRevision=0;uiLastText.clear();resizingHeight=false;RemovePropW(hwnd,L"Daste.MenuPainted");RemovePropW(hwnd,L"Daste.ScrollSettled");RemovePropW(hwnd,L"Daste.SelectedCard");resetVisual(hwnd);wheelVertical.reset();wheelHorizontal.reset();resetHover(hwnd);boardsOpen=false;pickedOrder={};RemovePropW(hwnd,L"Daste.AccessToken");cancelDrag(hwnd);RemovePropW(hwnd,L"Daste.MaterialPath");RemovePropW(hwnd,L"Daste.CardWidth");RemovePropW(hwnd,L"Daste.VisibleCards");RemovePropW(hwnd,L"Daste.RenderRows");stopTransition(hwnd);resetMotion(hwnd);settingsOpen=false;worker.reset();archivePreview=false;RemovePropW(hwnd,L"Daste.NativeArchivePreview"); previewing=detailLoading=false;readingMode=0;previewRich=previewEditing=previewCanOverwrite=false;detail={};if(previewBrush){DeleteObject(previewBrush);previewBrush=nullptr;previewBrushColor=CLR_INVALID;}destroyPreviewSurface(hwnd);if(previewFont){DeleteObject(previewFont);previewFont=nullptr;}renderer.discard(); if(searchFont){DeleteObject(searchFont);searchFont=nullptr;} brandIcon={};if(searchBrush){DeleteObject(searchBrush);searchBrush=nullptr;}searchBrushColor=CLR_INVALID; panel=nullptr; searchBox=nullptr; page={};selection.reset(0);operationNotice.clear(); layout={}; return 0;
 default: break;
 }
 return DefWindowProc(hwnd,msg,wp,lp);
}

bool show(HWND owner,bool toggle=true) {
 // Legacy core UI is only an explicit diagnostic launch mode.
 wchar_t value[8]{};
 if(GetEnvironmentVariableW(L"DASTE_NATIVE_PANEL",value,8)==1 && value[0]==L'0') return false;
 if(panel&&IsWindow(panel)){
   if(busy||databaseTaskGate.occupied()||nativeUpdate.installing())return true;
   if(previewEditing){activatePanelWindow(panel);if(previewEdit)SetFocus(previewEdit);watchVisiblePanel();return true;}
   if(IsWindowVisible(panel)){
     if(toggle&&dk::panel::hideOnActivation())requestClose(panel);
     else{if(transition.closing())settleTransition(panel);ShowWindow(panel,SW_SHOW);refreshVisibleMaterial(panel);activatePanelWindow(panel);focusSearchInput(panel);watchVisiblePanel();}
     return true;
   }
 }
 host=owner;if(owner)SetPropW(owner,L"Daste.UiStage",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(1)));
 try {
   auto root=GetForegroundWindow();
   DWORD pid=0;
   const auto thread=GetWindowThreadProcessId(root,&pid);
   GUITHREADINFO info{sizeof(info)};
   HWND child=thread&&GetGUIThreadInfo(thread,&info)?info.hwndFocus:nullptr;
   dk::panel::resolvePasteTarget(root,child,pid);
   ++targetGeneration;pasteTarget.bind(root,child?child:root,dk::panel::backend().applicationRules(),&dk::panel::backend().settings());
   auto dbPath=dk::panel::PanelProfile::GetDBPath();
   auto newPath=utf8(std::wstring_view(dbPath.c_str(),dbPath.size()));
   if(newPath.empty()) { MessageBoxW(owner,L"Daste history database is unavailable.",L"Daste preview",MB_OK|MB_ICONWARNING); return true; }
   if(panel&&IsWindow(panel)&&newPath==path&&worker&&!archivePreview){
     startActivationSample(true);
     bool clean=historyReady&&!loading&&!historyDirty&&!previewing&&!detailLoading&&!filter&&!board&&!favorites&&query.empty()&&cursors.size()==1;
     closePreview(panel);boardsOpen=settingsOpen=updateView=settingsIndexOpen=false;RemovePropW(panel,L"Daste.SettingsIndex");boardSelection=0;pickedOrder={};filter=0;board=0;favorites=false;hovered=static_cast<std::size_t>(-1);toolbarHover=-1;
     stopTransition(panel);searchExpanded=false;searchFraction=searchFrom=0;searchReveal.reset();
     // The parked editor's pending search timer was cancelled. Clear its
     // text and explicitly submit the default page when prior data is dirty.
     cancelIdleCache(panel);KillTimer(panel,searchCommitTimer);KillTimer(panel,searchWatchTimer);
     if(searchBox&&GetWindowTextLengthW(searchBox))SetWindowTextW(searchBox,L"");
     if(!clean){query.clear();cursors.assign(1,0);requestPage(panel);}
     if(clean){layout.selected=layout.newest();layout.first=layout.pinned;selection.reset(page.rows.size());if(!page.rows.empty())selection.click(layout.selected);layout.normalize(clientWidth(panel));resetMotion(panel);}
     MONITORINFO mi{};mi.cbSize=sizeof(mi);
     if(GetMonitorInfoW(MonitorFromWindow(pasteTarget.hwnd,MONITOR_DEFAULTTONEAREST),&mi)){
       auto area=mi.rcWork;auto dpi=GetDpiForWindow(panel);int width=(std::min)(int(area.right-area.left),(std::max)(int((area.right-area.left)*panelWidthPercent/100),MulDiv(320,dpi,96)));
       int height=panelPixels(area,mi.rcMonitor,dpi),x=area.left+(area.right-area.left-width)/2;
       restingRect={x,area.bottom-height,x+width,area.bottom};
       transition.begin(MulDiv(uiStyle.travel,dpi,96),GetTickCount64(),false,animationsAllowed(),uiStyle.openMs,uiStyle.closeMs);
       SetWindowPos(panel,HWND_TOPMOST,x,restingRect.top+transition.offset(GetTickCount64()),width,height,SWP_NOACTIVATE);
       if(transition.active()&&!SetTimer(panel,transitionTimer,16,nullptr))settleTransition(panel);
     }
     SetPropW(panel,L"Daste.BoundRoot",reinterpret_cast<HANDLE>(pasteTarget.hwnd));SetPropW(panel,L"Daste.BoundFocus",reinterpret_cast<HANDLE>(pasteTarget.focus));
     setSearchVisible(panel,true);ShowWindow(panel,SW_SHOW);refreshVisibleMaterial(panel);activatePanelWindow(panel);focusSearchInput(panel);watchVisiblePanel();SetPropW(panel,L"Daste.WindowReused",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(1)));refreshAccess(panel);InvalidateRect(panel,nullptr,FALSE);return true;
   }
   if(panel&&IsWindow(panel))DestroyWindow(panel);
   startActivationSample(false);
   path=std::move(newPath);
   boardsOpen=false;boardSelection=0;pickedOrder={};settingsOpen=false;settingsIndexOpen=false;transition.cancel();filter=0; board=0;favorites=false;hovered=static_cast<std::size_t>(-1);previewing=detailLoading=false;detail={}; cursors.assign(1,0); query.clear(); page={};selection.reset(0);operationNotice.clear(); layout={};motion.reset(0); activeGeneration=0; loading=false;historyReady=false;toolbarHover=-1;
   HINSTANCE instance=GetModuleHandleW(nullptr);
   WNDCLASSW cls{}; cls.hInstance=instance; cls.lpfnWndProc=proc; cls.lpszClassName=L"DasteEmbeddedHistory";
   cls.hCursor=LoadCursor(nullptr,IDC_ARROW);cls.hIcon=dk::panel::services().windowIcon(); cls.hbrBackground=static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)); cls.style=CS_DBLCLKS;
   if(!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){MessageBoxW(owner,L"Daste window registration failed.",L"Daste",MB_OK|MB_ICONWARNING);return true;}
   if(owner)SetPropW(owner,L"Daste.UiStage",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(2)));
   MONITORINFO mi{}; mi.cbSize=sizeof(mi);
   auto monitor=MonitorFromWindow(pasteTarget.hwnd,MONITOR_DEFAULTTONEAREST);if(!monitor)monitor=MonitorFromPoint(POINT{0,0},MONITOR_DEFAULTTOPRIMARY);
   if(!monitor||!GetMonitorInfoW(monitor,&mi)){MessageBoxW(owner,L"Daste display initialization failed.",L"Daste",MB_OK|MB_ICONWARNING);return true;}
   auto rc=mi.rcWork;
   panel=CreateWindowExW(WS_EX_TOOLWINDOW,cls.lpszClassName,L"Daste history",WS_POPUP|WS_CLIPCHILDREN,
     rc.left,rc.top,1,1,nullptr,nullptr,instance,nullptr);
   if(!panel) { worker.reset(); MessageBoxW(owner,L"Daste card panel could not be created.",L"Daste",MB_OK|MB_ICONWARNING); return true; }
   if(owner)SetPropW(owner,L"Daste.UiStage",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(3)));
   int w=(std::min)(static_cast<int>(rc.right-rc.left),(std::max)(static_cast<int>((rc.right-rc.left)*panelWidthPercent/100),MulDiv(320,GetDpiForWindow(panel),96))), h=panelPixels(rc,mi.rcMonitor,GetDpiForWindow(panel));
   DWORD corner=2;DwmSetWindowAttribute(panel,33,&corner,sizeof(corner)); // Windows 11 round-corner hint; best effort.
   restingRect={rc.left+(rc.right-rc.left-w)/2,rc.bottom-h,rc.left+(rc.right-rc.left-w)/2+w,rc.bottom};
   transition.begin(MulDiv(uiStyle.travel,GetDpiForWindow(panel),96),GetTickCount64(),false,animationsAllowed(),uiStyle.openMs,uiStyle.closeMs);
   if(!SetWindowPos(panel,HWND_TOPMOST,restingRect.left,restingRect.top+transition.offset(GetTickCount64()),w,h,SWP_NOACTIVATE)){
       DestroyWindow(panel);MessageBoxW(owner,L"Daste could not position its native panel.",L"Daste",MB_OK|MB_ICONWARNING);return true;
   }
   // Prepare the live companion at its real dimensions while still hidden.
   // Start the slide clock after GPU setup so cold creation cannot consume it.
   if(materialPreference&&(materialMode==6||materialMode==8))renderer.ensure(panel);
   transition.begin(MulDiv(uiStyle.travel,GetDpiForWindow(panel),96),GetTickCount64(),false,animationsAllowed(),uiStyle.openMs,uiStyle.closeMs);
   SetWindowPos(panel,nullptr,restingRect.left,restingRect.top+transition.offset(GetTickCount64()),0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
   ShowWindow(panel,SW_SHOW);refreshVisibleMaterial(panel);activatePanelWindow(panel);focusSearchInput(panel);watchVisiblePanel();SetPropW(panel,L"Daste.WindowReused",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(0)));UpdateWindow(panel);
   if(transition.active()&&!SetTimer(panel,transitionTimer,16,nullptr))settleTransition(panel);
   if(owner)SetPropW(owner,L"Daste.UiStage",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(IsWindowVisible(panel)?4:5)));
   return true;
 } catch(...) { if(panel) DestroyWindow(panel); MessageBoxW(owner,L"Daste panel failed to initialize.",L"Daste",MB_OK|MB_ICONWARNING); return true; }
}
bool showGlobalHotkeys(HWND owner){
 wchar_t mode[4]{};if(GetEnvironmentVariableW(L"DASTE_NATIVE_PANEL",mode,4)==1&&mode[0]==L'0')return false;
 if(busy)return true;
 dk::GlobalHotkeyDialog d;
 d.chinese=dk::panel::PanelProfile::GetProfileLong(L"DasteLanguage",1)==1;
 const int appearance=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAppearance",0));
 d.dark=appearance==2||(appearance==0&&dk::panel::services().darkSystem());
 HIGHCONTRASTW hc{sizeof(hc)};d.high=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON);
 d.theme=d.dark?uiStyle.dark:uiStyle.light;
 const int accent=(std::clamp)(static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAccentColor",0)),0,5);
 d.theme.selection=accentColors[accent];
 d.materialMode=dk::popupMaterialMode(dk::panel::PanelProfile::GetProfileLong(L"DasteAcrylic",1)!=0,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteMaterialMode",defaultMaterial)));
 if(!panel)loadPersistentGlassParameters();
 // Always show Daste's primary activation, even when disabled or
 // when the legacy hotkey list has not yet populated its primary object.
 const wchar_t* disabled=d.chinese?L"\u5df2\u7981\u7528":L"Disabled";
 for(const auto& item:dk::panel::backend().shortcuts().diagnostics(d.chinese)){
  const bool physical=item.report.state==dk::ShortcutState::physicalFallback;
  auto name=dk::panel::nativeText(item.name);auto chord=dk::panel::nativeText(item.chord);
  d.rows.push_back({name.c_str(),item.disabled?disabled:chord.c_str(),item.disabled?disabled:physical?(d.chinese?L"\u7269\u7406\u952e":L"Physical"):item.report.bound()?(d.chinese?L"\u662f":L"Yes"):(d.chinese?L"\u5931\u8d25":L"Error"),item.report.bound(),item.disabled});
 }
 busy=true;const bool shown=d.run(owner);busy=false;return shown;
}
bool showSettings(HWND owner){
 if(legacySettingsRequested)return false;
 if(!show(owner,false))return false;
 if(archivePreview&&panel&&IsWindow(panel)){switchArchiveReader(panel,false);return true;}
 if(panel&&IsWindow(panel)&&!busy){if(previewEditing){previewAction(panel,0);if(previewEditing)return true;}closePreview(panel);if(boardsOpen)closeBoards(panel);selectSettings(panel);}
 return true;
}
void shutdownSyncService(){stopLiveSync();}
void close() { if(panel && IsWindow(panel)) DestroyWindow(panel);if(host&&IsWindow(host))RemovePropW(host,L"Daste.UiStage");host=nullptr; }
// Host lifetime is separate from visibility: hiding/closing the panel must
// never stop a paired background service. Keep the native shutdown order.
inline dk::HostLifecycle appLifecycle;
void startApplicationHost(HWND owner){appLifecycle.start([&]{restoreSyncService(owner);});}
void stopApplicationHost(){appLifecycle.stop([]{dk::panel::services().stopHotkeys();shutdownSyncService();close();});}
}

