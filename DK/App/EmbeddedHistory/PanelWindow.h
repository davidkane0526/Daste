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
 if(activeMenu||highContrast){dk::NativeMenu::recordSystemFallback();return TrackPopupMenu(menu,flags,x,y,0,hwnd,nullptr);}
 RemovePropW(hwnd,L"Daste.MenuPainted");
 try{dk::NativeMenu style;if(style.prepare(hwnd,menu,palette,language==1,uiStyle.menuFont,uiStyle.menuRow,uiStyle.menuRadius,uiStyle.menuHighlightRadius,materialPreference,darkAppearance,materialMode,acrylicTint,renderer.hdrRequested())){activeMenu=&style;auto result=style.track(hwnd,flags,x,y);activeMenu=nullptr;return result;}}catch(...){activeMenu=nullptr;}
 dk::NativeMenu::recordSystemFallback();return TrackPopupMenu(menu,flags,x,y,0,hwnd,nullptr);
}
int prompt(HWND hwnd,const wchar_t* message,const wchar_t* title,UINT flags){
 struct ModalGuard{ModalGuard(){++modalDepth;}~ModalGuard(){--modalDepth;}} guard;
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
void syncPinStack(HWND hwnd){pinStack.sync(layout.fixedVisible(clientWidth(hwnd)),layout.depthStack(),layout.cardGap);}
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
       auto append=[&](auto& rows){for(auto& row:rows)out.rows.push_back({row.id,wide(row.summary),row.kind,timeLabel(row.date),std::move(row.preview),row.favorite,wide(row.ownerExe),std::move(row.appIcon),row.sortOrder,row.stickyOrder,row.bytes,row.summaryChars,row.crc,row.partial,wide(row.savedFormats),wide(row.ownerLabel)});};out.rows.reserve(pins.rows.size()+result.rows.size());append(pins.rows);append(result.rows);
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
 layout.favoritesView=favorites;resetPinStack(hwnd);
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
} // namespace dk_native
