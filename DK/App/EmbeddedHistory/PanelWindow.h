// Part of EmbeddedHistory.h: geometry, hover and motion, focus and page loading.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
// Toolbar and card hit regions are derived from PanelGeometry.
HFONT searchFont=nullptr,previewFont=nullptr;
int previewKind=1;
float previewScroll=0.f;
int previewHover=-1;
dk::WheelSteps previewWheel;
dk::Thumbnail brandIcon;
float searchOffset=0.f;DWORD searchAnchor=0;bool searchDragging=false;
dk::VisualProgress searchReveal;dk::motion::Tween searchGrow,previewZoom;dk::PanelRect previewOrigin{};bool previewOriginValid=false;bool searchExpanded=false;float searchFrom=0.f,searchFraction=0.f;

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
bool historyDirty=false,liveRefresh=false,reflowRefresh=false,pastePending=false;
dk::FocusPastePolicy focusPastePolicy;
std::int64_t refreshSelection=0;unsigned commitEvents=0;DWORD pasteSequence=0;std::vector<std::int64_t> nativePasteIds;
bool busy=false, legacy=false;
UINT uiDpi(HWND hwnd){auto dpi=GetDpiForWindow(hwnd);return static_cast<UINT>((std::max)(1,MulDiv(dpi?dpi:96,uiScalePercent,100)));}
int panelPixels(RECT work,RECT monitor,UINT dpi){return dk::panelHeightPixels(static_cast<int>(work.bottom-work.top),static_cast<int>(monitor.bottom-monitor.top),dpi,panelHeightDip);}
constexpr UINT queryDone=WM_APP+1,accessibleAction=WM_APP+42,uiReload=WM_APP+43;
ULONG_PTR accessSerial=0;
constexpr int searchId=100;
dk::NativeMenu* activeMenu=nullptr;
bool cardMotionAllowed();
UINT styledMenu(HWND hwnd,HMENU menu,UINT flags,int x,int y,int,HWND,void*){
 dk::dialogChrome::setUiScalePercent(uiScalePercent);
 if(activeMenu||highContrast){dk::NativeMenu::recordSystemFallback();return TrackPopupMenu(menu,flags,x,y,0,hwnd,nullptr);}
 RemovePropW(hwnd,L"Daste.MenuPainted");
 try{dk::NativeMenu style;if(style.prepare(hwnd,menu,palette,language==1,uiStyle.menuFont,uiStyle.menuRow,uiStyle.menuRadius,uiStyle.menuHighlightRadius,materialPreference,darkAppearance,materialMode,acrylicTint,renderer.hdrRequested(),uiScalePercent)){style.entranceMotion(cardMotionAllowed());activeMenu=&style;auto result=style.track(hwnd,flags,x,y);activeMenu=nullptr;return result;}}catch(...){activeMenu=nullptr;}
 dk::NativeMenu::recordSystemFallback();return TrackPopupMenu(menu,flags,x,y,0,hwnd,nullptr);
}
int prompt(HWND hwnd,const wchar_t* message,const wchar_t* title,UINT flags){
 struct ModalGuard{ModalGuard(){++modalDepth;}~ModalGuard(){--modalDepth;}} guard;
 dk::dialogChrome::setUiScalePercent(panel?uiScalePercent:
   (std::max)(80,(std::min)(125,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteUiScale",100)))));
 if(!panel){
  const bool zh=dk::panel::PanelProfile::GetProfileLong(L"DasteLanguage",1)==1;
  const int appearance=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAppearance",0));
  const bool dark=appearance==2||(appearance==0&&dk::panel::services().darkSystem());
  HIGHCONTRASTW hc{sizeof(hc)};
  const bool high=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON);
  auto theme=dark?uiStyle.dark:uiStyle.light;
  const int accent=(std::clamp)(static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAccentColor",0)),0,5);
  theme.selection=accentColors[accent];
  const int mat=dk::popupMaterialMode(dk::panel::PanelProfile::GetProfileLong(L"DasteAcrylic",1)!=0,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteMaterialMode",defaultMaterial)));
  loadPersistentGlassParameters(dark);
  return dk::nativePrompt(hwnd,message,title,flags,zh?L"是":L"Yes",zh?L"否":L"No",zh?L"确定":L"OK",zh?L"取消":L"Cancel",theme,dark,high,mat,false);
 }
 return dk::nativePrompt(hwnd,message,title,flags,tr(L"Yes"),tr(L"No"),tr(L"OK"),tr(L"Cancel"),palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode),renderer.hdrRequested());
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
// Every panel animation runs on one display-paced frame clock (see
// UI/Motion/FrameClock.h). Each animation is a channel; the clock is armed
// only while at least one channel is moving and is released when the panel
// is parked, so an idle or hidden panel requests no frames at all.
dk::motion::FrameClock frameClock;HWND frameHost=nullptr;
// Dynamic refresh rate while the processor draws the panel (FramePacer.h).
dk::motion::FramePacer framePacer;dk::motion::ProcessCost frameCost;float pacedScroll=0.f;
constexpr UINT frameMessage=WM_APP+175;
constexpr UINT_PTR frameFallbackTimer=531,cardMotionTimer=532;
constexpr UINT_PTR motionChannels[]={transitionTimer,animationTimer,pinStackTimer,cardMotionTimer,visualTimer,navigationTimer,hoverTimer};
unsigned activeChannels=0;
unsigned channelBit(UINT_PTR id){for(unsigned i=0;i<std::size(motionChannels);++i)if(motionChannels[i]==id)return 1u<<i;return 0;}
bool armFrame(HWND hwnd,UINT_PTR channel){
 const auto bit=channelBit(channel);if(!bit||!hwnd)return false;
 if(frameHost!=hwnd){frameClock.bind(hwnd,frameMessage,frameFallbackTimer);frameHost=hwnd;activeChannels=0;}
 activeChannels|=bit;
 if(frameClock.arm())return true;
 activeChannels&=~bit;return false;
}
void disarmFrame(UINT_PTR channel){activeChannels&=~channelBit(channel);if(!activeChannels)frameClock.disarm();}
void releaseFrames(){activeChannels=0;frameClock.release();frameHost=nullptr;}
// Respect both Daste's animation switch and Windows "Show animations".
bool cardMotionAllowed(){return animationsAllowed()&&!highContrast&&dk::motion::systemAnimationsEnabled();}
// Per-card hover, reflow and entrance motion, keyed by clip id.
dk::motion::CardMotion cardMotion;
void scheduleCardMotion(HWND hwnd){if(cardMotion.active()&&!armFrame(hwnd,cardMotionTimer))cardMotion.settle();}
void resetCardMotion(){disarmFrame(cardMotionTimer);cardMotion.reset();}
float glassLightX=.45f;
dk::VisualProgress navigationTravel;
int navigationTarget=-1;
float navigationStart=0.f;
void resetNavigation(HWND hwnd){
 disarmFrame(navigationTimer);
 navigationTravel.reset();
 navigationTarget=-1;
}
float navigationPosition(HWND hwnd,int target){
 const auto now=dk::motion::nowMs();
 float position=navigationStart+(navigationTarget-navigationStart)*navigationTravel.value(now);
 if(navigationTarget!=target){
   navigationStart=navigationTarget<0?static_cast<float>(target):position;
   navigationTarget=target;
   navigationTravel.begin(now,animationsAllowed()&&!highContrast&&navigationStart!=target,180);
   if(navigationTravel.active()&&!armFrame(hwnd,navigationTimer))navigationTravel.reset();
   position=navigationStart+(target-navigationStart)*navigationTravel.value(now);
 }
 return position;
}

float clientWidth(HWND hwnd);
float layoutExtent(HWND hwnd);
bool pinMotionAllowed(){
 BOOL enabled=TRUE;
 return animationsAllowed()&&!highContrast&&(!SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0)||enabled);
}
void resetPinStack(HWND hwnd){disarmFrame(pinStackTimer);pinStack.reset();}
void syncPinStack(HWND hwnd){pinStack.sync(layout.fixedVisible(layoutExtent(hwnd)),layout.depthStack(),layout.cardGap);}
void updatePinFront(HWND hwnd){
 syncPinStack(hwnd);
 const auto fixed=layout.fixedVisible(layoutExtent(hwnd));
 const auto target=hovered<fixed?hovered:layout.selected<fixed?layout.selected:0;
 pinStack.retarget(target,dk::motion::nowMs(),pinMotionAllowed());
 if(pinStack.active()&&!armFrame(hwnd,pinStackTimer))pinStack.advance(dk::motion::nowMs(),false);
 if(!pinStack.active())disarmFrame(pinStackTimer);
 InvalidateRect(hwnd,nullptr,FALSE);
}
void resetHover(HWND hwnd){disarmFrame(hoverTimer);hoverStrength=1.f;settingHover=settingTabHover=-1;}
void beginHover(HWND hwnd){disarmFrame(hoverTimer);hoverStarted=dk::motion::nowMs();hoverStrength=animationsAllowed()?0.f:1.f;if(hoverStrength==0&&!armFrame(hwnd,hoverTimer))hoverStrength=1.f;InvalidateRect(hwnd,nullptr,FALSE);}
void resetMotion(HWND hwnd){disarmFrame(animationTimer);motion.reset(layout.first);}
void resetVisual(HWND hwnd){resetPinStack(hwnd);disarmFrame(visualTimer);pageReveal.reset();selectionReveal.reset();actionPulse.reset();settingsReveal.reset();searchReveal.reset();searchGrow.reset();previewZoom.reset();searchFraction=searchExpanded?1.f:0.f;visualSelection=static_cast<std::size_t>(-1);}
void startVisualTimer(HWND hwnd){if(!IsWindowVisible(hwnd)||IsIconic(hwnd)||transition.closing()){resetVisual(hwnd);return;}if(!armFrame(hwnd,visualTimer))resetVisual(hwnd);}
void animateMotion(HWND hwnd){
 updatePinFront(hwnd);
 if(layout.selected!=visualSelection){
   visualSelection=layout.selected;selectionReveal.begin(dk::motion::nowMs(),animationsAllowed(),uiStyle.revealMs);
   if(selectionReveal.active())startVisualTimer(hwnd);
 }
 motion.retarget(layout.first,dk::motion::nowMs(),animationsAllowed(),uiStyle.scrollMs);
 if(motion.active()){if(!armFrame(hwnd,animationTimer))resetMotion(hwnd);}
 else disarmFrame(animationTimer);
 InvalidateRect(hwnd,nullptr,FALSE);
}
void stopTransition(HWND hwnd){disarmFrame(transitionTimer);transition.cancel();}
// Window position while sliding: along the vertical axis for the bottom panel,
// away from the docked edge for a side panel.
POINT slidePosition(int offset){
 if(panelDock==static_cast<int>(dk::PanelDock::left))return {restingRect.left-offset,restingRect.top};
 if(panelDock==static_cast<int>(dk::PanelDock::right))return {restingRect.left+offset,restingRect.top};
 return {restingRect.left,restingRect.top+offset};
}
void settleTransition(HWND hwnd){stopTransition(hwnd);SetWindowPos(hwnd,nullptr,restingRect.left,restingRect.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);}
void beginOpening(HWND hwnd){
 transition.begin(MulDiv(uiStyle.travel,GetDpiForWindow(hwnd),96),dk::motion::nowMs(),false,animationsAllowed(),uiStyle.openMs,uiStyle.closeMs);
 const auto at=slidePosition(transition.offset(dk::motion::nowMs()));SetWindowPos(hwnd,nullptr,at.x,at.y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
}
void dropFirstFrame(HWND hwnd){if(firstFrame.pending()){KillTimer(hwnd,firstFrameTimer);firstFrame.reveal();}}
void recordReveal(HWND hwnd);
void checkFirstFrame(HWND hwnd){
 if(!firstFrame.pending()){KillTimer(hwnd,firstFrameTimer);return;}
 firstFrame.follow(renderer.glassWindow());
 if(!renderer.glassReady()&&GetTickCount64()<firstFrameUntil)return;
 beginOpening(hwnd);dropFirstFrame(hwnd);recordReveal(hwnd);
 if(transition.active()&&!armFrame(hwnd,transitionTimer))settleTransition(hwnd);
}
void cancelDrag(HWND hwnd);
void parkPanel(HWND hwnd){
 openAfterLoad=0;cardPressId=0;
 resetNavigation(hwnd);
  cancelMaterialRetry(hwnd);
 searchDragging=false;if(GetCapture()==hwnd)ReleaseCapture();KillTimer(hwnd,focusDismissTimer);stopTransition(hwnd);resetMotion(hwnd);resetVisual(hwnd);resetHover(hwnd);resetCardMotion();renderer.visible(false);if(previewHost)ShowWindow(previewHost,SW_HIDE);ShowWindow(hwnd,SW_HIDE);dropFirstFrame(hwnd);
}
void releaseHiddenDrawing(HWND hwnd){
 if(!idleReleaseAllowed()||busy||previewEditing||IsWindowVisible(hwnd)||!renderer.hasTarget())return;
 renderer.releaseHidden();
 if(!renderer.hasTarget())SetPropW(hwnd,L"Daste.IdleReleases",reinterpret_cast<HANDLE>(reinterpret_cast<UINT_PTR>(GetPropW(hwnd,L"Daste.IdleReleases"))+1));
}
void requestClose(HWND hwnd){
 if(busy||oleDragging||databaseTaskGate.occupied()||transition.closing())return;
 if(previewEditing)return; // Preserve the draft during external focus changes.
 if(firstFrame.pending()){parkPanel(hwnd);return;} // never reached the screen
 if(previewHost)ShowWindow(previewHost,SW_HIDE);
 if(searchHost&&IsWindowVisible(searchHost)){if(GetFocus()==searchBox)SetFocus(hwnd);ShowWindow(searchHost,SW_HIDE);}
 cancelDrag(hwnd);
 if(!animationsAllowed()){parkPanel(hwnd);return;}
 if(transition.active())settleTransition(hwnd);
 resetMotion(hwnd);resetVisual(hwnd);resetHover(hwnd);GetWindowRect(hwnd,&restingRect);
 transition.begin(MulDiv((std::min)(uiStyle.travel,22),GetDpiForWindow(hwnd),96),dk::motion::nowMs(),true,true,uiStyle.openMs,(std::min)(uiStyle.closeMs,90));
 if(!transition.active()){parkPanel(hwnd);return;}
 if(!armFrame(hwnd,transitionTimer))parkPanel(hwnd);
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
 if(busy||oleDragging||activeMenu||modalDepth||!IsWindowEnabled(hwnd)||GetCapture()==hwnd){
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
void placePanel(HWND hwnd);
// resize=false keeps a widened side panel while another preview opens at once.
void closePreview(HWND hwnd,bool resize=true){
 if(!previewing)return;
 aiSource=0; // Never deliver an earlier preview's AI result to another clip.
 previewing=detailLoading=false;previewZoom.reset();previewOriginValid=false;readingMode=0;previewRich=previewEditing=previewCanOverwrite=false;previewScroll=0.f;previewHover=-1;previewWheel.reset();RemovePropW(hwnd,L"Daste.PreviewSaveFailed");RemovePropW(hwnd,L"Daste.PreviewEditing");RemovePropW(hwnd,L"Daste.PreviewCanOverwrite");detail={};activeGeneration=0;refreshAccess(hwnd);renderer.clearBitmaps();resetMotion(hwnd);
 destroyPreviewSurface(hwnd);if(previewFont){DeleteObject(previewFont);previewFont=nullptr;}if(previewBrush){DeleteObject(previewBrush);previewBrush=nullptr;previewBrushColor=CLR_INVALID;}
 if(resize&&sideDock())placePanel(hwnd);
 setSearchVisible(hwnd,true);
 SetFocus(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
}
void cancelDrag(HWND hwnd){drag.cancel();if(!oleDragging)dragImage.hide();dropTarget=dk::CardDrop::none;reorderTarget=static_cast<std::size_t>(-1);if(GetCapture()==hwnd)ReleaseCapture();}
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
       auto append=[&](auto& rows){for(auto& row:rows)out.rows.push_back({row.id,wide(row.summary),row.kind,timeLabel(row.date),std::move(row.preview),row.favorite,wide(row.ownerExe),std::move(row.appIcon),row.sortOrder,row.stickyOrder,row.bytes,row.summaryChars,row.crc,row.partial,wide(row.savedFormats),wide(row.ownerLabel)});};out.rows.reserve(pins.rows.size()+result.rows.size());append(pins.rows);append(result.rows);
       finish();return out;
     },[hwnd]() noexcept { PostMessageW(hwnd,queryDone,0,0); });
}
dk::PanelGeometry geometry(HWND hwnd);
// Decode card previews no larger than the cards draw them, with 25% headroom
// for hover and motion. Never above the previous 512 px first tier.
void updateCardPreviewEdge(HWND hwnd){
 const auto g=geometry(hwnd);
 const float dip=g.vertical?114.f:(std::max)(layout.cardWidth-16.f,g.cardBottom-g.cardTop-94.f);
 const float px=dip*static_cast<float>(uiDpi(hwnd))/96.f*1.25f;
 dk::cardPreviewEdge.store(static_cast<unsigned>((std::min)(512.f,(std::max)(160.f,std::ceil(px)))),std::memory_order_relaxed);
}
void requestPage(HWND hwnd) {
 if(previewEditing){historyDirty=true;return;} // Never discard a draft during a background refresh.
 previousPageCursors.clear();
 liveRefresh=reflowRefresh=false;refreshSelection=0;historyDirty=false;KillTimer(hwnd,historyRefreshTimer);
 closeBoards(hwnd);
 if(pickedOrder.id&&(pickedOrder.scope!=board||favorites||filter||!query.empty()))pickedOrder={};
 cancelDrag(hwnd);
 closePreview(hwnd);
 if(!worker) return;
 loading=true;historyReady=false;refreshAccess(hwnd);RemovePropW(hwnd,L"Daste.RenderRows");
 layout.favoritesView=favorites;resetPinStack(hwnd);
 page={};layout.count=0;resetCardMotion();
 layout.pinned=page.pinned;layout.first=layout.pinned;layout.selected=0;selection.reset(page.rows.size());resetMotion(hwnd);resetVisual(hwnd);wheelVertical.reset();wheelHorizontal.reset();renderer.clearBitmaps();hovered=static_cast<std::size_t>(-1);status=tr(L"Searching...");
 try { updateCardPreviewEdge(hwnd);activeGeneration=worker->submit(Request{query,cursors.back(),filter,board,0,favorites}); }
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
 if(!historyDirty||!IsWindowVisible(hwnd))return;
 if(boardsOpen||previewing||settingsOpen||transition.closing())return;
 if(busy||loading||drag.armed()||resizingHeight||transition.active()||(searchBox&&GetFocus()==searchBox&&(searchImeActive||composing(searchBox)))){scheduleHistoryRefresh(hwnd,180);return;}
 if(cursors.size()!=1){historyDirty=false;status=tr(L"New clips saved; return to first page");InvalidateRect(hwnd,nullptr,FALSE);return;}
 if(!worker)return;
 // Keep the existing page visible until its replacement is available.
 // A user browsing away from the first card keeps the selected record by ID.
 refreshSelection=layout.selected!=layout.newest()&&layout.selected<page.rows.size()&&selection.size()==1?page.rows[layout.selected].id:0;
 historyDirty=false;liveRefresh=true;loading=true;
 try{updateCardPreviewEdge(hwnd);activeGeneration=worker->submit(Request{query,0,filter,board,0,favorites});}
 catch(...){liveRefresh=false;loading=false;historyDirty=true;scheduleHistoryRefresh(hwnd,300);}
}
// Refresh after a pin, delete, order or favorite change on this page.
// The current cards stay on screen until the replacement arrives; then
// surviving cards travel to their new slots (queryDone) instead of the page
// blanking and fading in again. Anything else uses a normal page request.
void reflowPage(HWND hwnd,std::int64_t keep=0){
 if(previewEditing||previewing||boardsOpen||settingsOpen||!worker||!IsWindowVisible(hwnd)||IsIconic(hwnd)||transition.closing()||page.rows.empty()||!previousPageCursors.empty()){
   requestPage(hwnd);refreshSelection=keep;return;
 }
 historyDirty=false;KillTimer(hwnd,historyRefreshTimer);cancelDrag(hwnd);
 refreshSelection=keep;liveRefresh=reflowRefresh=true;loading=true;
 try{updateCardPreviewEdge(hwnd);activeGeneration=worker->submit(Request{query,cursors.back(),filter,board,0,favorites});}
 catch(...){liveRefresh=reflowRefresh=false;loading=false;requestPage(hwnd);refreshSelection=keep;return;}
 InvalidateRect(hwnd,nullptr,FALSE);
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
   updateCardPreviewEdge(hwnd);activeGeneration=worker->submit(Request{query,cursors.back(),filter,board,0,favorites});
   refreshSelection=layout.selected<page.pinned?page.rows[layout.selected].id:0;
   loading=true;
 }catch(...){cursors.swap(previousPageCursors);previousPageCursors.clear();}

}
float clientWidth(HWND hwnd) {
 RECT r{}; GetClientRect(hwnd,&r);
 auto dpi=uiDpi(hwnd);return (r.right-r.left)*96.f/(dpi?dpi:96);
}
float clientHeight(HWND hwnd){RECT r{};GetClientRect(hwnd,&r);auto dpi=uiDpi(hwnd);return (r.bottom-r.top)*96.f/(dpi?dpi:96);}
// History column and preview pane of a side panel. The pane exists only while
// a preview is open and always lies on the inner side, away from the edge.
struct SideColumns {float listLeft=0,listWidth=0,paneLeft=0,paneWidth=0;};
SideColumns sideColumns(HWND hwnd){
 const float w=clientWidth(hwnd);SideColumns c{0,w,0,0};
 if(!sideDock()||!previewing)return c;
 c.listWidth=(std::min)(w,(std::max)(200.f,(std::min)(float(sideWidthDip),w-280.f)));c.paneWidth=w-c.listWidth;
 if(panelDock==static_cast<int>(dk::PanelDock::right))c.listLeft=c.paneWidth;else c.paneLeft=c.listWidth;
 return c;
}
// Preview pane bounds inside the client area; the whole panel at the bottom.
dk::PanelRect previewPane(HWND hwnd){
 if(!sideDock())return {0,0,clientWidth(hwnd),clientHeight(hwnd)};
 const auto c=sideColumns(hwnd);return {c.paneLeft,0,c.paneLeft+c.paneWidth,clientHeight(hwnd)};
}
dk::PanelGeometry geometry(HWND hwnd){
 if(!sideDock())return dk::PanelGeometry(clientWidth(hwnd),clientHeight(hwnd));
 const auto c=sideColumns(hwnd);return dk::PanelGeometry::side(c.listLeft,c.listWidth,clientHeight(hwnd));
}
// Length of the axis that cards are laid out on.
float layoutExtent(HWND hwnd){if(!sideDock())return clientWidth(hwnd);const auto g=geometry(hwnd);return g.cardBottom-g.cardTop;}
void applyPanelLayout(){
 layout.vertical=sideDock();
 layout.cardWidth=!sideDock()?static_cast<float>(cardWidthDip):cardDensity?56.f:112.f;
 layout.outerInset=sideDock()?0.f:static_cast<float>(uiStyle.cardInset);
 layout.cardGap=sideDock()?8.f:static_cast<float>(uiStyle.cardGap);
}
// Resting window rectangle on the given monitor for the current position.
RECT panelBounds(const MONITORINFO& mi,UINT dpi){
 const auto area=mi.rcWork;
 if(sideDock()){
  const auto r=dk::sidePanelBounds({area.left,area.top,area.right,area.bottom},static_cast<unsigned>(MulDiv(dpi?dpi:96,uiScalePercent,100)),sideWidthDip,previewing?int(dk::sidePreviewWidth):0,panelDock==static_cast<int>(dk::PanelDock::left));
  return {r.left,r.top,r.right,r.bottom};
 }
 const int width=(std::min)(int(area.right-area.left),(std::max)(int((area.right-area.left)*panelWidthPercent/100),MulDiv(320,dpi,96)));
 const int height=panelPixels(area,mi.rcMonitor,dpi);const LONG x=area.left+(area.right-area.left-width)/2;
 return {x,area.bottom-height,x+width,area.bottom};
}
void placePanel(HWND hwnd){
 if(transition.closing())return;
 if(transition.active())settleTransition(hwnd);
 MONITORINFO mi{};mi.cbSize=sizeof(mi);if(!GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&mi))return;
 const auto r=panelBounds(mi,GetDpiForWindow(hwnd));
 if(SetWindowPos(hwnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE))GetWindowRect(hwnd,&restingRect);
}
// Strip on the free edge that resizes the panel. Fixed while a preview is open.
bool resizeEdgeAt(HWND hwnd,float x,float y){
 if(!sideDock())return y<9;
 return !previewing&&(panelDock==static_cast<int>(dk::PanelDock::right)?x<9:x>=clientWidth(hwnd)-9);
}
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
} // namespace dk_native
