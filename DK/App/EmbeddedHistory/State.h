// Part of EmbeddedHistory.h: panel state, settings pages, view rows and query requests.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
#include "../../Services/MemoryCounters.h"
namespace dk_native {
dk::D2DRenderer renderer;
dk::UiStyle uiStyle;
dk::UiConfigWatch uiWatch;
dk::UiRemoteWorker remoteUi;
dk::NativeUpdateSession nativeUpdate;
bool updateView=false,updateKeyboard=false;int updateSelection=0;float updateDisplay=0.f;
dk::UiRemoteStatus remoteStatus=dk::UiRemoteStatus::idle;
bool remoteAuto=true,remoteManual=false;int remoteHighwater=0,nativeAvailable=-1;
// Program channel only; UI bundles are shared by both channels.
dk::UpdateChannel updateChannel=dk::UpdateChannel::stable;bool nativeBeta=false;
constexpr int updateActionCount=7;
HWINEVENTHOOK foregroundHook=nullptr;
unsigned modalDepth=0;
unsigned uiRevision=0;std::string uiLastText;
dk::CardLayout layout;
dk::PinnedStack pinStack;
// Card under the last button-down: 0 none, -1 a quick button on a card. The
// second click of a double-click opens this card even if the cards moved.
std::int64_t cardPressId=0;
// A double-click that landed while the page was reloading, opened afterwards.
std::int64_t openAfterLoad=0;std::uint64_t openAfterLoadUntil=0;
constexpr std::uint64_t openAfterLoadMs=1500;
dk::ScrollMotion motion;
dk::WheelSteps wheelVertical,wheelHorizontal;
dk::VisualProgress pageReveal,selectionReveal;
std::size_t visualSelection=static_cast<std::size_t>(-1);
dk::PageSelection selection;
dk::CardDrag drag;
// The tile under the pointer, and the clips it stands for.
dk::CardDragImage dragImage;std::vector<std::int64_t> dragIds;
// Inside DoDragDrop: its message loop still delivers timers and hotkeys here.
bool oleDragging=false;
dk::CardDrop dropTarget=dk::CardDrop::none;
std::size_t reorderTarget=static_cast<std::size_t>(-1);
bool reorderBefore=true;
struct PendingOrder {std::int64_t id=0,scope=0;double rank=0;bool pinned=false;};
PendingOrder pickedOrder;
std::wstring operationNotice;
constexpr UINT_PTR animationTimer=501,transitionTimer=502,hoverTimer=503,visualTimer=504,uiReloadTimer=505,remoteCheckTimer=506,remoteResultTimer=507,historyRefreshTimer=508,pasteFocusTimer=509,focusDismissTimer=510,nativeUpdateTimer=511,materialRetryTimer=512,navigationTimer=513,pinStackTimer=517;
 constexpr UINT_PTR frameRecoveryTimer=519,idleCacheTimer=520;
 // Two hidden stages share one timer. After 10 s: disposable render caches
 // and a parked preview image. After 60 s: decoded card previews, which the
 // next show() decodes again with its page query, and the drawing device with
 // its frames, which it makes again behind the first-frame cloak.
 constexpr UINT idleCacheDelayMs=10000,idlePreviewDelayMs=60000;
 ULONGLONG idleCacheSince=0;
 bool idlePreviewStage=false,idlePreviewsTrimmed=false;
 void cancelIdleCache(HWND hwnd){KillTimer(hwnd,idleCacheTimer);idleCacheSince=0;idlePreviewStage=false;}
 void scheduleIdleCache(HWND hwnd){cancelIdleCache(hwnd);idleCacheSince=GetTickCount64();if(!SetTimer(hwnd,idleCacheTimer,idleCacheDelayMs,nullptr))idleCacheSince=0;}
 void releaseParkedPreview();
 void publishMemoryCounters();
 void trimIdlePagePreviews();
 // Hand pages freed by a trim back to Windows. Windows 8.1+; no-op elsewhere.
 void optimizeHeapResources(){
#ifdef HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION
   HEAP_OPTIMIZE_RESOURCES_INFORMATION info{HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION,0};
   (void)HeapSetInformation(nullptr,HeapOptimizeResources,&info,sizeof(info));
#endif
 }
 // DASTE_IDLE_RELEASE=off keeps the device, for comparisons.
 bool idleReleaseAllowed(){
   static const bool allowed=[]{
     wchar_t value[8]{};const DWORD n=GetEnvironmentVariableW(L"DASTE_IDLE_RELEASE",value,8);
     return !(n&&n<8&&_wcsicmp(value,L"off")==0);
   }();
   return allowed;
 }
 // A draft keeps its panel as it is: show() brings it back without a rebuild.
 void releaseHiddenDrawing(HWND hwnd);
 void trimIdleCache(HWND hwnd){
   KillTimer(hwnd,idleCacheTimer);
   if(IsWindowVisible(hwnd)||!idleCacheSince){idleCacheSince=0;idlePreviewStage=false;return;}
   const auto elapsed=GetTickCount64()-idleCacheSince;
   const UINT due=idlePreviewStage?idlePreviewDelayMs:idleCacheDelayMs;
   if(elapsed<due){if(!SetTimer(hwnd,idleCacheTimer,static_cast<UINT>(due-elapsed),nullptr)){idleCacheSince=0;idlePreviewStage=false;}return;}
   if(idlePreviewStage){
     idleCacheSince=0;idlePreviewStage=false;
     trimIdlePagePreviews();
     releaseHiddenDrawing(hwnd);
     optimizeHeapResources();
     auto trims=reinterpret_cast<UINT_PTR>(GetPropW(hwnd,L"Daste.IdlePreviewTrims"));
     SetPropW(hwnd,L"Daste.IdlePreviewTrims",reinterpret_cast<HANDLE>(trims+1));
     publishMemoryCounters();
     return;
   }
   // Keep idleCacheSince: the preview stage counts from the same hide.
   idlePreviewStage=SetTimer(hwnd,idleCacheTimer,idlePreviewDelayMs-idleCacheDelayMs,nullptr)!=0;
   if(!idlePreviewStage)idleCacheSince=0;
   // Keep the swap chain, material host, window and page for a quick reopening.
   // Only disposable render caches are released at this stage.
   renderer.clearBitmaps();
   // A preview left open behind a hidden panel is always closed by the next
   // show(); its decoded pixels are not needed until then. Drafts never park.
   releaseParkedPreview();
   SetPropW(hwnd,L"Daste.HeaderLayoutCount",reinterpret_cast<HANDLE>(UINT_PTR(renderer.headerCacheSize()+1)));
   SetPropW(hwnd,L"Daste.BodyLayoutCount",reinterpret_cast<HANDLE>(UINT_PTR(renderer.bodyCacheSize()+1)));
   SetPropW(hwnd,L"Daste.BitmapCacheBytes",reinterpret_cast<HANDLE>(UINT_PTR(renderer.bitmapCacheBytes()+1)));
   SetPropW(hwnd,L"Daste.BitmapCacheCount",reinterpret_cast<HANDLE>(UINT_PTR(renderer.bitmapCacheCount()+1)));
   optimizeHeapResources();
   auto count=reinterpret_cast<UINT_PTR>(GetPropW(hwnd,L"Daste.IdleCacheTrims"));
   SetPropW(hwnd,L"Daste.IdleCacheTrims",reinterpret_cast<HANDLE>(count+1));
   publishMemoryCounters();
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
// First show of a new panel: hidden from the screen until its glass is compiled,
// then it slides in complete (see FirstFrame.h).
dk::FirstFrame firstFrame;ULONGLONG firstFrameUntil=0;
constexpr UINT_PTR firstFrameTimer=533;constexpr UINT firstFrameLimitMs=500;
bool animationPreference=true,materialPreference=true,settingsOpen=false;
// Animation speed in percent of the designed durations (Appearance > Animations).
int animationSpeedPercent=100;
constexpr int defaultMaterial=3; // Windows Desktop Acrylic.
int materialMode=defaultMaterial;
long backgroundColor=-1; // RGB, or -1 to follow the current theme.
// SettingsPage is declared in EmbeddedPanelApi.h.
const wchar_t* const settingsTabs[]={L"Appearance",L"Layout",L"History",L"System",L"Capture",L"Paste",L"Shortcuts",L"Statistics",L"Advanced",L"Filters",L"Tools",L"Shortcut behavior",L"Panel behavior",L"Device sync",L"Pairing preparation",L"Sync details",L"Display and HDR",L"AI connection (MCP)",L"iPhone sync",L"Android sync"};
constexpr int publicSettingsPages[]={appearancePage,layoutPage,historyPage,systemPage,capturePage,pastePage,shortcutsPage,statsPage,enginePage,filtersPage,toolsPage,hotkeyDetailsPage,behaviorPage,syncPage,displayPage,mcpPage};
constexpr int publicSettingsCount=static_cast<int>(std::size(publicSettingsPages));
int settingsCategoryIndex(int page){if(page==syncDevicesPage||page==syncDetailsPage||page==iphoneSyncPage||page==androidSyncPage)page=syncPage;for(int i=0;i<publicSettingsCount;++i)if(publicSettingsPages[i]==page)return i;return 0;}
dk::core::SyncSetup syncSetup;
std::wstring syncLocalName;
int settingsSelection=0,settingsPage=appearancePage;
dk::display::Snapshot displayInfo;
int hdrPreference=1; // 0 off, 1 automatic, 2 explicitly requested; no unsafe forced output.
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
// Docked edge (dk::PanelDock), side panel width and card density (0 roomy, 1 compact).
int panelDock=0,sideWidthDip=dk::sideWidthDefault,cardDensity=0;
bool sideDock(){return panelDock!=static_cast<int>(dk::PanelDock::bottom);}
bool resizingHeight=false;POINT resizeStart{};RECT resizeRect{};
bool highContrast=false,darkAppearance=false,historyReady=false;
int toolbarHover=-1,settingHover=-1,settingTabHover=-1,acrylicTint=12,materialThemeDark=-1;
 int systemAcrylicTint=12,systemAcrylicLuminosity=65;
 dk::GlassStyleSetting glassStyle{}; // look of modes 3 and 8 and of popups, per appearance
std::uint64_t hoverStarted=0;
float hoverStrength=1.f;
const wchar_t* tr(const wchar_t* s){return dk::translate(s,language==1);}
bool boardsOpen=false;
std::size_t boardSelection=0;
struct ViewRow { std::int64_t id; std::wstring summary; int kind; std::wstring time; dk::Thumbnail preview; bool favorite=false; std::wstring ownerExe; std::shared_ptr<const dk::Thumbnail> appIcon; double sortOrder=0,stickyOrder=-2147483647.; std::int64_t bytes=0; int summaryChars=0; std::int64_t crc=0; bool partial=false; std::wstring savedFormats; std::wstring ownerLabel; };
struct ViewPage { std::vector<ViewRow> rows; std::size_t pinned=0;bool pinsMore=false; bool more=false; std::vector<dk::Board> boards; dk::ClipDetail detail; std::uint64_t queryUs=0,thumbnailHits=0,thumbnailMisses=0;std::size_t thumbnailCacheBytes=0; };
struct Request { std::string query; std::int64_t before=0; int kind=0; std::int64_t board=0,detailId=0; bool favorites=false; };
using Worker=dk::LatestQuery<Request,ViewPage>;
std::unique_ptr<Worker> worker;
bool persistSyncProfile(){return dk::panel::services().allowsPersistentNativeSync();}
bool nativeCaptureActive(){return dk::panel::backend().captureControl().connected();}
void stopLiveSync();
void restoreSyncService(HWND owner)noexcept;
void chooseDeviceTransfer(HWND hwnd);
bool syncInput(HWND hwnd,const wchar_t* title,const wchar_t* hint,const std::wstring& initial,std::wstring& out,int maxLength);
void requestPreview(HWND hwnd);
ViewPage page;
// Hidden-only: drop decoded card previews (up to 8 MiB per layer). Row text
// and metadata stay; show() then runs the page query, which decodes them again.
void trimIdlePagePreviews(){
 bool released=false;
 for(auto& row:page.rows){
  if(row.preview.bgra.empty()&&!row.preview.hdrPixels)continue;
  row.preview=dk::Thumbnail{};released=true;
 }
 page.thumbnailCacheBytes=0;
 if(released)idlePreviewsTrimmed=true;
}
std::string query;
std::vector<std::int64_t> cursors{0},previousPageCursors;
bool loading=false;
int filter=0;
std::int64_t board=0;
bool favorites=false;
int themeMode=0,accentIndex=0;
constexpr UINT32 accentColors[]={0xff9f0a,0xffb020,0x3b82f6,0x14b8a6,0xa78bfa,0xef5da8};
constexpr const wchar_t* accentNames[]={L"Orange",L"Amber",L"Blue",L"Teal",L"Violet",L"Pink"};
// Hover uses its own highlight: 0 is neutral white (gray on light themes),
// 1..6 reuse accentColors. Glow strength scales both card halos.
int hoverAccentIndex=0,glowPercent=100;
constexpr const wchar_t* hoverAccentNames[]={L"White",L"Orange",L"Amber",L"Blue",L"Teal",L"Violet",L"Pink"};
constexpr int panelPositionSetting=7;
int settingCount(){return 8;}
// 0 automatic: software drawing for SDR, the GPU for HDR; 1 always the GPU.
bool renderDeviceGpu(){return dk::panel::PanelProfile::GetProfileLong(L"DasteRenderDevice",0)==1;}
dk::app::McpSharing mcpState()noexcept{
 const auto* session=dk::panel::boundHost?dk::panel::boundHost->mcpSession():nullptr;
 return session?session->state():dk::app::McpSharing::restricted;
}
bool syncReadOnly(int i);
bool mcpHttpActive();
bool iphoneSyncReadOnly(int i);
bool androidSyncReadOnly(int i);
bool nativeSettingSupported(int){return true;}
bool nativeSettingReadOnly(int i){
 if(settingsPage==iphoneSyncPage)return iphoneSyncReadOnly(i);
 if(settingsPage==androidSyncPage)return androidSyncReadOnly(i);
 if(settingsPage==mcpPage)return (i==6&&mcpHttpActive())||
    ((i==0||i==2||i==3||i==4||i==6)&&mcpState()==dk::app::McpSharing::restricted);
 if(syncReadOnly(i))return true;
 return (settingsPage==enginePage&&i==2)||
        (settingsPage==historyPage&&i==4)||
        (settingsPage==layoutPage&&(i==4||(i==5&&sideDock())))||
        (settingsPage==statsPage&&i<5)||
        (settingsPage==systemPage&&i==6&&!dk::panel::services().allowsPersistentNativeSync());
}
int settingBank(){return (settingsCategoryIndex(settingsPage)/4)*4;}
bool privateSyncPage(){return settingsPage==syncDevicesPage||settingsPage==syncDetailsPage||settingsPage==iphoneSyncPage||settingsPage==androidSyncPage;}
int settingTabCount(){return privateSyncPage()?1:(std::min)(4,publicSettingsCount-settingBank());}
int settingTabPage(int i){return privateSyncPage()?settingsPage:publicSettingsPages[settingBank()+i];}
int activeSettingTab(){return privateSyncPage()?0:settingsCategoryIndex(settingsPage)-settingBank();}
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
// A preview left open behind a hidden panel is always closed by the next
// show(); its decoded pixels are not needed until then. Drafts never park.
void releaseParkedPreview(){if(previewing&&!previewEditing)detail.image=dk::Thumbnail{};}
// Sizes for daste_performance, after each presented frame and each hidden trim.
void publishMemoryCounters(){
 namespace counters=dk::app::memory_counters;
 std::uint64_t cards=0;for(const auto& row:page.rows)cards+=row.preview.storageBytes();
 counters::cardPreviewBytes.store(cards,std::memory_order_relaxed);
 counters::openPreviewBytes.store(previewing?detail.image.storageBytes():0,std::memory_order_relaxed);
 counters::renderCacheBytes.store(renderer.bitmapCacheBytes(),std::memory_order_relaxed);
}
int readingMode=0; // 0 original, 11 Markdown, 12 code
dk::AiConfig aiConfig;
std::shared_ptr<dk::AiJob> aiJob;
std::int64_t aiSource=0;
constexpr UINT_PTR aiResultTimer=518,previewSaveTimer=521,clipMutationTimer=522,syncSettingsTimer=524,peerConnectionTimer=525;
dk::BackgroundTaskGate databaseTaskGate;
#ifdef DASTE_NATIVE_BACKEND_ONLY
constexpr UINT_PTR toolTimer=529,dragFileTimer=530;
// A read-only job of its own: a drop inside the panel must not wait for it.
dk::BackgroundTaskGate cardDragGate;
dk::BackgroundTaskSlot<dk::win32::tools::CardDragData> cardDragJob{cardDragGate};
unsigned cardDragSerial=0,cardDragJobSerial=0;
dk::BackgroundTaskSlot<bool> toolJob{databaseTaskGate};
#endif
dk::BackgroundTaskSlot<dk::ClipMutationResult> clipMutation{databaseTaskGate};
dk::ClipMutationRequest pendingMutation;
bool mutationQuick=false;
dk::BackgroundTaskSlot<dk::PreviewOverwriteResult> previewSave{databaseTaskGate};
dk::BackgroundTaskGate syncSettingsGate;
dk::BackgroundTaskSlot<dk::sync::win::WindowsSyncSettingsResult> syncSettingsTask{syncSettingsGate};
bool syncSettingsLoading=false,syncSettingsReady=false,syncEnabled=false,syncReceiveToClipboard=false;
std::string syncDeviceId,syncCertificatePin;
std::vector<dk::core::PairCandidate> syncTrustedPeers;
std::vector<std::string> sourceFilterIds; // device id prefixes behind the Sync source filter menu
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
} // namespace dk_native
