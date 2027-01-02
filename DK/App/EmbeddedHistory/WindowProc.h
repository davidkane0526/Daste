// Part of EmbeddedHistory.h: panel window procedure.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
// Layout slot of every card on the current page, keyed by clip id, for
// FLIP reflow. Region 0 is the scrolling history, 1 the flat pinned row,
// 2 the pinned depth stack (which animates itself); hidden pins are omitted.
struct CardSlot {float x=0.f;int region=0;};
std::unordered_map<std::int64_t,CardSlot> flipBefore;std::size_t flipScroll=0;
std::unordered_map<std::int64_t,CardSlot> cardSlots(HWND hwnd){
 std::unordered_map<std::int64_t,CardSlot> out;
 const float w=layoutExtent(hwnd);const auto fixed=layout.fixedVisible(w);const float left=layout.ordinaryLeft(w);
 out.reserve(page.rows.size());
 for(std::size_t i=0;i<page.rows.size();++i){
   if(i<page.pinned){if(i<fixed)out[page.rows[i].id]=CardSlot{layout.depthStack()?0.f:layout.fixedX(i),layout.depthStack()?2:1};}
   else out[page.rows[i].id]=CardSlot{motion.x(i,left,layout.stride()),0};
 }
 return out;
}
// Cards that survive a refresh keep their on-screen position and travel to
// their new slot; cards that newly appear fade in. Returns true if applied.
bool reflowCards(HWND hwnd,const std::unordered_map<std::int64_t,CardSlot>& before){
 if(before.empty())return false;
 const auto now=dk::motion::nowMs();const float w=layoutExtent(hwnd),margin=layout.stride()*2.f;
 bool any=false;
 for(const auto& [id,slot]:cardSlots(hwnd)){
   if(slot.region==0&&(slot.x>w+margin||slot.x+layout.cardWidth<-margin))continue;
   const auto old=before.find(id);
   if(old!=before.end()&&old->second.region==slot.region){if(slot.region!=2){const float moved=old->second.x-slot.x;cardMotion.displace(id,sideDock()?0.f:moved,sideDock()?moved:0.f,now);}}
   else cardMotion.enter(id,now);
   any=true;
 }
 scheduleCardMotion(hwnd);
 return any;
}
// Pastes the card pressed by a double-click, found by id because cards may
// have moved or been reloaded since the first click.
void openPressedCard(HWND hwnd,std::int64_t id){
 if(id<=0||transition.closing())return;
 // Submits a search that is still pending; its result is opened below.
 if(!loading&&!currentSearchForAction(hwnd)&&!loading)return;
 if(loading){openAfterLoad=id;openAfterLoadUntil=GetTickCount64()+openAfterLoadMs;return;}
 for(std::size_t i=0;i<page.rows.size();++i)if(page.rows[i].id==id){
   cancelDrag(hwnd);selection.click(i);layout.selected=i;action(hwnd,0);return;
 }
}
// After the page changes under a still pointer, hover follows the card that
// is now under it rather than the stale index.
void rehover(HWND hwnd){
 POINT pt{};RECT bounds{};
 if(!GetCursorPos(&pt)||!ScreenToClient(hwnd,&pt)||!GetClientRect(hwnd,&bounds)||!PtInRect(&bounds,pt)){hovered=static_cast<std::size_t>(-1);cardActionHover=0;return;}
 const float scale=96.f/uiDpi(hwnd),x=pt.x*scale,y=pt.y*scale;
 hovered=cardAt(hwnd,x,y);cardActionHover=quickCardAction(hwnd,hovered,x,y);
}
// Hardware paints every display frame. Software skips the ones that would cost
// more than a core or not move the cards by a pixel; the last frame of an
// animation is always painted.
bool panelFrameDue(HWND hwnd,bool scrollOnly){
 if(!renderer.softwareDrawn())return true;
 const double pixel=layout.stride()*uiDpi(hwnd)/96.;
 const double moved=scrollOnly?std::abs(motion.value()-pacedScroll)*pixel:-1.;
 if(!framePacer.due(static_cast<double>(dk::motion::rawMs()),dk::motion::FramePump::instance().periodMs(),moved,!activeChannels))return false;
 framePacer.cost(frameCost.sample());pacedScroll=motion.value();
 SetPropW(hwnd,L"Daste.FrameCostUs",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(framePacer.cost()*1000.)+1));
 return true;
}
// One display frame: advance every armed animation channel, then paint once.
void motionFrame(HWND hwnd){
 frameClock.acknowledge();
 if(!activeChannels)return;
 if(!IsWindowVisible(hwnd)||IsIconic(hwnd)){
   // A parked panel never animates in the background.
   if(transition.closing()){parkPanel(hwnd);return;}
   if(transition.active())settleTransition(hwnd);
   resetMotion(hwnd);resetVisual(hwnd);resetHover(hwnd);resetCardMotion();resetNavigation(hwnd);
   return;
 }
 const auto now=dk::motion::nowMs();const auto channels=activeChannels;
 auto has=[&](UINT_PTR id){return (channels&channelBit(id))!=0;};
 if(has(transitionTimer)){
   auto offset=transition.offset(now);
   if(!transition.active()){if(transition.closing()){parkPanel(hwnd);return;}settleTransition(hwnd);}
   else if(const auto at=slidePosition(offset);!SetWindowPos(hwnd,nullptr,at.x,at.y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE)){if(transition.closing()){parkPanel(hwnd);return;}settleTransition(hwnd);}
 }
 bool paint=false;
 if(has(animationTimer)){motion.update(now);if(!motion.active())disarmFrame(animationTimer);paint=true;}
 if(has(pinStackTimer)){pinStack.advance(now,pinMotionAllowed());if(!pinStack.active())disarmFrame(pinStackTimer);paint=true;}
 if(has(cardMotionTimer)){if(!cardMotion.advance(now))disarmFrame(cardMotionTimer);paint=true;}
 if(has(visualTimer)){pageReveal.value(now);selectionReveal.value(now);actionPulse.value(now);settingsReveal.value(now);searchReveal.value(now);searchGrow.value(now);previewZoom.value(now);if(!pageReveal.active()&&!selectionReveal.active()&&!settingsReveal.active()&&!actionPulse.active()&&!searchReveal.active()&&!searchGrow.active()&&!previewZoom.active())disarmFrame(visualTimer);paint=true;}
 if(has(navigationTimer)){navigationTravel.value(now);if(!navigationTravel.active())disarmFrame(navigationTimer);paint=true;}
 if(has(hoverTimer)){hoverStrength=animationsAllowed()?dk::hoverEase(now-hoverStarted,uiStyle.hoverMs):1.f;if(hoverStrength>=1.f)disarmFrame(hoverTimer);paint=true;}
 if(paint&&!panelFrameDue(hwnd,(channels&~channelBit(animationTimer))==0))return;
 if(paint){InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);}
}
LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
 dk::diagnostics::noteMessage(msg);
 switch(msg) {
 case WM_MEASUREITEM:if(activeMenu&&activeMenu->measure(hwnd,reinterpret_cast<MEASUREITEMSTRUCT*>(lp)))return TRUE;break;
 case WM_DRAWITEM:if(activeMenu&&activeMenu->draw(reinterpret_cast<DRAWITEMSTRUCT*>(lp))){SetPropW(hwnd,L"Daste.MenuPainted",reinterpret_cast<HANDLE>(1));return TRUE;}break;
 case WM_GETOBJECT:
   if(static_cast<LONG>(lp)==OBJID_CLIENT){try{return dk::accessibleResult(wp,accessSnapshot(hwnd));}catch(...){return 0;}}break;
 case accessibleAction: {
   if(wp!=accessSerial||busy||transition.closing()||drag.armed())return 0;
   LONG id=static_cast<LONG>(lp);
   if(boardsOpen){if(id<=-201&&id>=-205)boardCommand(hwnd,-201-id);else if(id==-206||id==-207){dk::BoardGrid grid(clientWidth(hwnd),clientHeight(hwnd),sideDock());moveBoardSelection(hwnd,(id==-206?-1:1)*static_cast<int>(grid.capacity()));}else if(id<=-1000&&id>=-1100){auto i=static_cast<std::size_t>(-1000-id);if(i<=page.boards.size()){boardSelection=i;openSelectedBoard(hwnd);}}return 0;}
   if(settingsOpen){if(nativeUpdate.installing())return 0;if(updateView){if(id<=-401&&id>-401-updateActionCount)updateAction(hwnd,-401-id);return 0;}if(settingsIndexOpen){if(id==-305)selectSettingsCategory(hwnd);else if(id<=-700&&id>-700-publicSettingsCount)goSettingsPage(hwnd,publicSettingsPages[-700-id]);return 0;}if(id==-305)selectSettingsCategory(hwnd);else if(id<=-101&&id>-101-settingCount())changeSetting(hwnd,-101-id);else if(id<=-301&&id>-301-settingTabCount()){goSettingsPage(hwnd,settingTabPage(-301-id));}return 0;}
   if(previewing){if(id<=-110&&id>=-114)previewAction(hwnd,-110-id);return 0;}
   if(id<=quickAccessBase){const auto n=quickAccessBase-id;quickCardToggle(hwnd,static_cast<std::size_t>(n/2),static_cast<int>(n%2)+1);return 0;}
   if(id<0){switch(id){case -1:board=0;favorites=false;filter=0;cursors.assign(1,0);requestPage(hwnd);break;case -2:selectBoard(hwnd);break;case -3:favorites=!favorites;board=0;cursors.assign(1,0);requestPage(hwnd);break;case -4:selectFilter(hwnd);break;case -5:selectSettings(hwnd);break;case -6:showHiddenPins(hwnd);break;}return 0;}
   if(!loading&&id>0){for(std::size_t i=0;i<page.rows.size();++i)if(page.rows[i].id==id){layout.selected=i;selection.click(i);layout.normalize(layoutExtent(hwnd));SetFocus(hwnd);animateMotion(hwnd);NotifyWinEvent(EVENT_OBJECT_SELECTION,hwnd,OBJID_CLIENT,static_cast<LONG>(i+6));break;}}return 0;
 }
 case WM_SHOWWINDOW:
   dk::diagnostics::debug("panel_visibility","shown=%d",wp?1:0);
   if(!wp){resetFrameRecovery(hwnd);renderer.visible(false);if(searchHost)ShowWindow(searchHost,SW_HIDE);if(previewHost)ShowWindow(previewHost,SW_HIDE);stopForegroundWatch(hwnd);
     KillTimer(hwnd,searchCommitTimer);KillTimer(hwnd,searchWatchTimer);KillTimer(hwnd,historyRefreshTimer);searchImeActive=false;searchDragging=false;
     scheduleIdleCache(hwnd);
   }
   else {cancelIdleCache(hwnd);renderer.invalidateHdrDisplay();refreshDisplayInfo(hwnd,true);renderer.visible(true);if(previewEdit)placePreview(hwnd);}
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
     materialThemeDark=-1; // applyTheme below loads the light or dark material values.
     systemAcrylicTint=(std::max)(0,(std::min)(100,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteSystemAcrylicTint",12))));
     systemAcrylicLuminosity=(std::max)(0,(std::min)(100,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteSystemAcrylicLuminosity",dk::defaultAcrylicLuminosity(false)))));
     layout.stackPins=dk::panel::PanelProfile::GetProfileLong(L"DastePinnedStack",1)!=0;
     dk::display::chooseRenderDevice(renderDeviceGpu());
     themeMode=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAppearance",0));if(themeMode<0||themeMode>2)themeMode=0;animationPreference=dk::panel::PanelProfile::GetProfileLong(L"DasteAnimations",1)!=0;animationSpeedPercent=dk::motion::ScaledClock::clampPercent(static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAnimationSpeed",100)));dk::motion::setAnimationSpeed(animationSpeedPercent);materialPreference=dk::panel::PanelProfile::GetProfileLong(L"DasteAcrylic",1)!=0;materialMode=(std::max)(1,(std::min)(8,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteMaterialMode",defaultMaterial))));acrylicTint=dk::tintPercent(static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAcrylicTint",12)));accentIndex=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAccentColor",0));if(accentIndex<0||accentIndex>5)accentIndex=0;hoverAccentIndex=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteHoverAccent",0));if(hoverAccentIndex<0||hoverAccentIndex>6)hoverAccentIndex=0;glowPercent=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteGlowPercent",100));if(glowPercent<0||glowPercent>200)glowPercent=100;language=dk::panel::PanelProfile::GetProfileLong(L"DasteLanguage",1)==1?1:0;panelWidthPercent=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DastePanelWidth",100));if(panelWidthPercent<72||panelWidthPercent>100)panelWidthPercent=100;panelHeightDip=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DastePanelHeight",0));if(panelHeightDip!=0&&(panelHeightDip<240||panelHeightDip>1200))panelHeightDip=0;uiScalePercent=(std::max)(80,(std::min)(125,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteUiScale",100))));dk::dialogChrome::setUiScalePercent(uiScalePercent);cardWidthDip=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteCardWidth",220));if(cardWidthDip<184||cardWidthDip>268)cardWidthDip=220;
     panelDock=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DastePanelDock",0));if(panelDock<0||panelDock>2)panelDock=0;
     sideWidthDip=(std::clamp)(static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteSideWidth",dk::sideWidthDefault)),dk::sideWidthMin,dk::sideWidthMax);
     cardDensity=dk::panel::PanelProfile::GetProfileLong(L"DasteCardDensity",0)==1?1:0;applyPanelLayout();
     cacheMiB=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteCacheMiB",4));if(cacheMiB!=2&&cacheMiB!=4&&cacheMiB!=8&&cacheMiB!=16)cacheMiB=4;renderer.cacheBudget(cacheMiB);uiStyle=dk::UiStyle{};uiRevision=0;uiLastText.clear();updateLanguage(hwnd);applyTheme(hwnd);
     hdrPreference=static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteHdrPreference",1));if(hdrPreference<0||hdrPreference>2)hdrPreference=1;renderer.requestHdr(hdrPreference!=0);
     uiWatch.start(hwnd,uiReload);reloadUiStyle(hwnd,true);
     updateChannel=dk::updateChannelFrom(dk::panel::PanelProfile::GetProfileLong(L"DasteUpdateChannel",0));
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
   if(!dk::consumeHistoryCommit(hwnd,wp))return 0;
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
       if(previewing){detailLoading=false;if(done->value){detail=std::move(done->value->detail);showPreviewText(hwnd);}else detail={};
         // An image preview grows out of the card it was opened from.
         if(detail.image.width&&previewOriginValid){previewZoom.begin(dk::motion::nowMs(),cardMotionAllowed(),220,dk::motion::decelerate);if(previewZoom.active())startVisualTimer(hwnd);}
         previewOriginValid=false;refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
       const bool wasLive=liveRefresh,wasReflow=reflowRefresh;const auto keep=refreshSelection;liveRefresh=reflowRefresh=false;refreshSelection=0;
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
         const float viewport=layoutExtent(hwnd);
         const auto previousSlot=paginating&&layout.selected>=layout.pinned
             ?layout.slotOf(layout.selected,viewport):std::size_t(-1);
         // Same view refreshed in place (new capture, pin, delete, order):
         // remember where every card is so survivors can travel, not jump.
         const bool flip=wasLive&&!paginating&&!page.rows.empty()&&cardMotionAllowed()&&IsWindowVisible(hwnd)&&!IsIconic(hwnd)&&!transition.closing()&&(wasReflow||(layout.first==layout.pinned&&!motion.active()));
         if(flip){flipBefore=cardSlots(hwnd);flipScroll=layout.first>=layout.pinned?layout.first-layout.pinned:0;}
         renderer.clearBitmaps();page=std::move(*done->value);
         SetPropW(hwnd,L"Daste.PageGeneration",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(done->generation)));
         layout.count=page.rows.size();layout.pinned=page.pinned;layout.first=layout.pinned;
         if(returningToPreviousPage&&layout.count>layout.pinned){
           const auto visible=(std::max<std::size_t>)(1,layout.ordinaryVisible(viewport));
           const auto tailSize=(std::min)(visible,layout.count-layout.pinned);
           layout.first=layout.count-tailSize;
         }
         // A reflow keeps the scroll position; a new capture shows the newest card.
         if(!flipBefore.empty()&&wasReflow&&layout.count>layout.pinned)layout.first=(std::min)(layout.count-1,layout.pinned+flipScroll);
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
       // A quick favorite/pin pulse started at the click keeps running across
       // the refresh; resetVisual must not cut it off mid-way.
       const auto pulse=actionPulse;
       layout.normalize(layoutExtent(hwnd));resetMotion(hwnd);resetVisual(hwnd);visualSelection=layout.selected;
       if(pulse.active()&&IsWindowVisible(hwnd)&&!transition.closing()){actionPulse=pulse;startVisualTimer(hwnd);}
       const bool reflowed=!flipBefore.empty()&&historyReady&&reflowCards(hwnd,flipBefore);flipBefore.clear();
       if(wasLive){rehover(hwnd);updatePinFront(hwnd);}
       if(!reflowed&&IsWindowVisible(hwnd)&&!IsIconic(hwnd)&&!transition.closing()&&!paginating&&historyReady&&!page.rows.empty()){pageReveal.begin(dk::motion::nowMs(),animationsAllowed(),uiStyle.revealMs);if(pageReveal.active())startVisualTimer(hwnd);}
       InvalidateRect(hwnd,nullptr,FALSE);
       if(const auto id=std::exchange(openAfterLoad,0);id&&historyReady&&IsWindowVisible(hwnd)&&GetTickCount64()<openAfterLoadUntil)openPressedCard(hwnd,id);
     }
   }
   return 0;
 case WM_POWERBROADCAST:
   if(wp!=PBT_APMRESUMEAUTOMATIC)break;
   [[fallthrough]];
 case WM_DISPLAYCHANGE:
   if(msg==WM_DISPLAYCHANGE)dk::diagnostics::info("display_change","bpp=%llu width=%d height=%d monitors=%d",static_cast<unsigned long long>(wp),LOWORD(lp),HIWORD(lp),GetSystemMetrics(SM_CMONITORS));
   resetFrameRecovery(hwnd);renderer.resetHdrDisplay();
   // No old display sample is current until the next successful present.
   RemovePropW(hwnd,L"Daste.HdrDisplayState");RemovePropW(hwnd,L"Daste.HdrOutput");
   RemovePropW(hwnd,L"Daste.HdrImageOutput");RemovePropW(hwnd,L"Daste.HdrWhiteLevel");
   if(IsWindowVisible(hwnd)){refreshDisplayInfo(hwnd,true);refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
   if(msg==WM_POWERBROADCAST)return TRUE;
   break;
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
   placeSearch(hwnd); placePreview(hwnd); renderer.resize(LOWORD(lp),HIWORD(lp)); layout.normalize(layoutExtent(hwnd));resetMotion(hwnd);refreshAccess(hwnd); InvalidateRect(hwnd,nullptr,FALSE); return 0;
 case uiReload: uiWatch.acknowledge();SetTimer(hwnd,uiReloadTimer,180,nullptr);return 0;
 case frameMessage: motionFrame(hwnd);return 0;
 case WM_TIMER:
#ifdef DASTE_NATIVE_BACKEND_ONLY
   if(wp==dragFileTimer){pollCardDrag(hwnd);return 0;}
   if(wp==toolTimer){
    if(toolJob.valid()&&toolJob.wait_for(std::chrono::milliseconds(0))==std::future_status::ready){
     KillTimer(hwnd,toolTimer);busy=false;
     if(!toolJob.get())prompt(hwnd,language?L"条目缺少所需格式，或无法打开外部工具。":L"Missing format or external application unavailable.",L"Daste",MB_OK);
    }
    return 0;
   }
#endif
   if(handleMcpClipboardTimer(hwnd,wp))return 0;
   if(wp==mcpProofTimer){finishMcpProof(hwnd);return 0;}
   if(wp==aiResultTimer){completePreviewAi(hwnd);return 0;}
   if(wp==previewSaveTimer){completePreviewSave(hwnd);return 0;}
   if(wp==imagePasteTimer){completeImagePaste(hwnd);return 0;}
   if(wp==clipMutationTimer){completeClipMutation(hwnd);return 0;}
   if(wp==syncSettingsTimer){completeSyncSettings(hwnd);return 0;}
   if(wp==peerConnectionTimer){pollPeerConnection(hwnd);return 0;}
   if(wp==idleCacheTimer){trimIdleCache(hwnd);return 0;}
   if(wp==firstFrameTimer){checkFirstFrame(hwnd);return 0;}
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
   if(frameClock.isFallback(wp)){motionFrame(hwnd);return 0;}
   if(wp==nativeUpdateTimer){nativeUpdate.poll();float goal=nativeUpdate.phase()>=3&&nativeUpdate.phase()!=5?1.f:nativeUpdate.percent()/100.f;updateDisplay=animationsAllowed()?updateDisplay+(goal-updateDisplay)*.3f:goal;if(!nativeUpdate.running()){KillTimer(hwnd,nativeUpdateTimer);refreshAccess(hwnd);if(nativeUpdate.phase()==5&&IsWindowVisible(hwnd)&&updateView&&!nativeUpdate.error().empty()){busy=true;prompt(hwnd,nativeUpdate.error().c_str(),L"Daste",MB_OK|MB_ICONWARNING);busy=false;}}if(IsWindowVisible(hwnd)&&updateView)InvalidateRect(hwnd,nullptr,FALSE);return 0;}
   if(wp==focusDismissTimer){checkFocusDismiss(hwnd);return 0;}
   if(wp==historyRefreshTimer){KillTimer(hwnd,historyRefreshTimer);refreshCommittedHistory(hwnd);return 0;}
   if(wp==pasteFocusTimer){finishFocusPaste(hwnd);return 0;}
   if(wp==remoteCheckTimer){requestRemoteUi(hwnd);return 0;}
   if(wp==remoteResultTimer){completeRemoteUi(hwnd);return 0;}
   if(wp==uiReloadTimer){KillTimer(hwnd,uiReloadTimer);if(transition.closing())return 0;if(busy||resizingHeight||drag.armed()||transition.active()||(searchBox&&(searchImeActive||composing(searchBox)))){SetTimer(hwnd,uiReloadTimer,250,nullptr);return 0;}reloadUiStyle(hwnd);return 0;}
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
    break;
 case WM_DPICHANGED: {
   dk::diagnostics::info("dpi_change","dpi=%u",static_cast<unsigned>(HIWORD(wp)));
   if(transition.closing()){parkPanel(hwnd);return 0;}stopTransition(hwnd);cancelDrag(hwnd);
   UINT dpi=HIWORD(wp);if(!dpi)dpi=96;
   rebuildEditFont(hwnd,dpi);renderer.invalidateHdrDisplay();renderer.discard();
   auto* r=reinterpret_cast<RECT*>(lp);RECT desired=*r;
   MONITORINFO mi{};mi.cbSize=sizeof(mi);
   if(GetMonitorInfoW(MonitorFromRect(r,MONITOR_DEFAULTTONEAREST),&mi)){
     desired=panelBounds(mi,dpi);
   }
   SetWindowPos(hwnd,nullptr,desired.left,desired.top,desired.right-desired.left,desired.bottom-desired.top,SWP_NOZORDER|SWP_NOACTIVATE);
   GetWindowRect(hwnd,&restingRect);placeSearch(hwnd);placePreview(hwnd);layout.normalize(layoutExtent(hwnd));resetMotion(hwnd);refreshAccess(hwnd);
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
   if(wp=='N'&&(GetKeyState(VK_CONTROL)&0x8000)&&!settingsOpen&&!boardsOpen&&!previewing){createNewClipDialog(hwnd);return 0;}
   if(wp=='O'&&(GetKeyState(VK_CONTROL)&0x8000)&&!settingsOpen&&!boardsOpen&&!previewing){importClipFileDialog(hwnd);return 0;}
   if(wp==VK_F5&&(GetKeyState(VK_CONTROL)&0x8000)&&(GetKeyState(VK_SHIFT)&0x8000)){PostMessageW(hwnd,uiReload,0,0);return 0;}
   if(drag.armed()){if(wp==VK_ESCAPE){cancelDrag(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}return 0;}
   if(transition.closing())return 0;
   if(boardsOpen){dk::BoardGrid grid(clientWidth(hwnd),clientHeight(hwnd),sideDock());switch(wp){case VK_ESCAPE:closeBoards(hwnd);return 0;case VK_LEFT:moveBoardSelection(hwnd,-1);break;case VK_RIGHT:moveBoardSelection(hwnd,1);break;case VK_UP:moveBoardSelection(hwnd,-static_cast<int>(grid.columns));break;case VK_DOWN:moveBoardSelection(hwnd,static_cast<int>(grid.columns));break;case VK_PRIOR:moveBoardSelection(hwnd,-static_cast<int>(grid.capacity()));break;case VK_NEXT:moveBoardSelection(hwnd,static_cast<int>(grid.capacity()));break;case VK_HOME:moveBoardSelection(hwnd,-101);break;case VK_END:moveBoardSelection(hwnd,101);break;case VK_RETURN:case VK_SPACE:openSelectedBoard(hwnd);break;case VK_F2:boardCommand(hwnd,3);break;case VK_F3:if(boardSelection&&boardSelection<=page.boards.size())editHistoryKey(hwnd,page.boards[boardSelection-1].id,(GetKeyState(VK_SHIFT)&0x8000)?dk::HistoryShortcutAction::copyToGroup:dk::HistoryShortcutAction::pasteOrOpen);break;case VK_DELETE:boardCommand(hwnd,4);break;default:break;}return 0;}
   if(settingsOpen&&updateView){updateKeyboard=true;switch(wp){case VK_ESCAPE:updateAction(hwnd,0);break;case VK_TAB:case VK_RIGHT:case VK_DOWN:updateSelection=(updateSelection+1)%updateActionCount;break;case VK_LEFT:case VK_UP:updateSelection=(updateSelection+updateActionCount-1)%updateActionCount;break;case VK_RETURN:case VK_SPACE:updateAction(hwnd,updateSelection);break;}InvalidateRect(hwnd,nullptr,FALSE);return 0;}
   if(settingsOpen&&settingsIndexOpen){
     int count=publicSettingsCount;
     switch(wp){
       case VK_ESCAPE:case VK_F6:selectSettingsCategory(hwnd);return 0;
       case VK_LEFT:settingsIndexSelection=(settingsIndexSelection+count-1)%count;break;
       case VK_RIGHT:settingsIndexSelection=(settingsIndexSelection+1)%count;break;
       case VK_UP:settingsIndexSelection=(settingsIndexSelection+count-settingsIndexColumns())%count;break;
       case VK_DOWN:settingsIndexSelection=(settingsIndexSelection+settingsIndexColumns())%count;break;
       case VK_HOME:settingsIndexSelection=0;break;
       case VK_END:settingsIndexSelection=count-1;break;
       case VK_TAB:settingsIndexSelection=(settingsIndexSelection+count+((GetKeyState(VK_SHIFT)&0x8000)?-1:1))%count;break;
       case VK_RETURN:case VK_SPACE:goSettingsPage(hwnd,publicSettingsPages[settingsIndexSelection]);return 0;
       default:return 0;
     }
     refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;
   }
   if(settingsOpen){switch(wp){
    case VK_ESCAPE:closeSettings(hwnd);return 0;
    case VK_F6:SetPropW(hwnd,L"Daste.SettingsF6Dispatched",reinterpret_cast<HANDLE>(INT_PTR(1)));selectSettingsCategory(hwnd);return 0;
    case VK_TAB:{int count=settingTabCount();goSettingsPage(hwnd,settingTabPage((activeSettingTab()+((GetKeyState(VK_SHIFT)&0x8000)?count-1:1))%count));break;}
    case VK_UP:if(sideDock()){settingsSelection=settingAtSlot((settingSlot(settingsSelection)+settingCount()-1)%settingCount());break;}{int col=settingsSelection%2,row=settingsSelection/2;int candidate=(settingsGeometry(clientWidth(hwnd)).rows-1)*2+col;if(row>0)settingsSelection-=2;else settingsSelection=candidate<settingCount()?candidate:settingCount()-1;break;}
    case VK_DOWN:if(sideDock())settingsSelection=settingAtSlot((settingSlot(settingsSelection)+1)%settingCount());else if(settingsSelection+2<settingCount())settingsSelection+=2;else settingsSelection%=2;break;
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
     auto slot=static_cast<std::size_t>(wp-'1');auto i=layout.slotIndex(slot,layoutExtent(hwnd));
     if(i<page.rows.size()&&slot<layout.visible(layoutExtent(hwnd))&&layout.slotOf(i,layoutExtent(hwnd))==slot){
       layout.selected=i;selection.click(i);action(hwnd,0);
     }
     return 0;
   }
   switch(wp) {
   case 'A': if(!previewing&&!loading&&(GetKeyState(VK_CONTROL)&0x8000)){selection.all(page.rows.size()>page.pinned?page.pinned:0);if(!selection.contains(layout.selected)){layout.selected=page.rows.size()>page.pinned?page.pinned:0;layout.normalize(layoutExtent(hwnd));animateMotion(hwnd);}InvalidateRect(hwnd,nullptr,FALSE);return 0;}break;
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
   case VK_LEFT: layout.move(-1,layoutExtent(hwnd)); break;
   case VK_RIGHT: layout.move(1,layoutExtent(hwnd)); break;
   case VK_UP:case VK_DOWN: if(!sideDock())return DefWindowProc(hwnd,msg,wp,lp);layout.move(wp==VK_UP?-1:1,layoutExtent(hwnd)); break;
   case VK_HOME: layout.selected=layout.newest(); layout.normalize(layoutExtent(hwnd)); break;
   case VK_END: layout.selected=page.rows.empty()?0:page.rows.size()-1; layout.normalize(layoutExtent(hwnd)); break;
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
    if(boardsOpen){dk::BoardGrid grid(clientWidth(hwnd),clientHeight(hwnd),sideDock());moveBoardSelection(hwnd,steps*static_cast<int>(grid.capacity()));return 0;}
    if(page.rows.size()<=page.pinned)return 0;
    int direction=steps>0?1:-1;
    for(int n=0;n<std::abs(steps);++n){
      if(direction>0&&layout.selected+1==page.rows.size()&&page.more){navigatePage(hwnd,true);return 0;}
      if(direction<0&&layout.selected==page.pinned&&cursors.size()>1){navigatePage(hwnd,false);return 0;}
      layout.moveOrdinary(direction,layoutExtent(hwnd));
    }
    selection.click(layout.selected);}
   animateMotion(hwnd);return 0;
 case WM_SETCURSOR:
   if(LOWORD(lp)==HTCLIENT&&!busy&&!transition.closing()){
     POINT cursor{};GetCursorPos(&cursor);ScreenToClient(hwnd,&cursor);
     if(resizingHeight||resizeEdgeAt(hwnd,cursor.x*96.f/uiDpi(hwnd),cursor.y*96.f/uiDpi(hwnd))){SetCursor(LoadCursorW(nullptr,sideDock()?IDC_SIZEWE:IDC_SIZENS));return TRUE;}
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
     if(sideDock()){
       const int moved=panelDock==static_cast<int>(dk::PanelDock::right)?resizeStart.x-now.x:now.x-resizeStart.x;
       const int width=(std::clamp)(MulDiv(int(resizeRect.right-resizeRect.left)+moved,96,uiDpi(hwnd)),dk::sideWidthMin,dk::sideWidthMax);
       if(width!=sideWidthDip){sideWidthDip=width;placePanel(hwnd);}
       return 0;
     }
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
     const auto pane=previewPane(hwnd);
     const int next=previewToolbar(pane.right-pane.left).at(x-pane.left,y);
     if(next!=previewHover){previewHover=next;InvalidateRect(hwnd,nullptr,FALSE);}
     TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);return 0;
   }
   if(settingsOpen&&updateView){return 0;}
   if(settingsOpen&&settingsIndexOpen){
     int tile=-1;for(int i=0;i<publicSettingsCount;++i)if(categoryRect(clientWidth(hwnd),clientHeight(hwnd),i).contains(x,y)){tile=i;break;}
     if(tile!=settingHover){settingHover=tile;InvalidateRect(hwnd,nullptr,FALSE);}
     TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);return 0;
   }
   if(settingsOpen){int tile=-1,tab=-1;auto w=clientWidth(hwnd);for(int i=0;i<settingCount();++i)if(settingRect(w,i).contains(x,y))tile=i;for(int i=0;i<settingTabCount();++i)if(settingTab(w,i).contains(x,y))tab=i;if(tile!=settingHover||tab!=settingTabHover){settingHover=tile;settingTabHover=tab;beginHover(hwnd);}TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);return 0;}
   if(drag.armed()){
     if(!(wp&MK_LBUTTON)){cancelDrag(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
     const bool dragging=drag.active();drag.move(x,y);
     if(drag.active()){
      POINT at{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&at);
      if(!dragging){beginCardDrag(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
      dragImage.move(at);updateDragHover(hwnd,x,y);return 0;
     }
   }
   auto next=cardAt(hwnd,x,y);auto tab=geometry(hwnd).tabAt(x,y);
   auto button=quickCardAction(hwnd,next,x,y);if(next!=hovered||tab!=toolbarHover||button!=cardActionHover){hovered=next;toolbarHover=tab;cardActionHover=button;updatePinFront(hwnd);beginHover(hwnd);}
   TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,hwnd,0};TrackMouseEvent(&t);return 0;
 }
 case WM_CANCELMODE: if(activeMenu){activeMenu->cancel();return DefWindowProcW(hwnd,msg,wp,lp);}[[fallthrough]];
 case WM_CAPTURECHANGED: if(oleDragging)return 0;searchDragging=false;if(resizingHeight){endHeightResize(hwnd);return 0;}cancelDrag(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;
 case WM_LBUTTONUP: {
   if(searchDragging){searchDragging=false;if(GetCapture()==hwnd)ReleaseCapture();return 0;}
   if(resizingHeight){endHeightResize(hwnd);return 0;}
   if(!drag.armed())return 0;
   auto scale=96.f/uiDpi(hwnd);float x=GET_X_LPARAM(lp)*scale,y=GET_Y_LPARAM(lp)*scale;
   POINT at{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};RECT client{};GetClientRect(hwnd,&client);
   if(drag.active()&&!PtInRect(&client,at)){ClientToScreen(hwnd,&at);dropOutside(hwnd,at);return 0;}
   finishPanelDrop(hwnd,x,y);return 0;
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
   if(msg==WM_LBUTTONDOWN)cardPressId=openAfterLoad=0;
   if(transition.closing()||nativeUpdate.installing())return 0;
   if(msg==WM_LBUTTONDOWN&&!busy&&resizeEdgeAt(hwnd,x,y)){
     if(transition.active())settleTransition(hwnd);cancelDrag(hwnd);resizeStart={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&resizeStart);GetWindowRect(hwnd,&resizeRect);
     resizingHeight=true;SetCapture(hwnd);if(GetCapture()!=hwnd)resizingHeight=false;return 0;
   }
   if(sideDock()&&!busy&&(boardsOpen||settingsOpen)&&msg==WM_LBUTTONDOWN&&geometry(hwnd).search.contains(x,y)){
     if(boardsOpen)closeBoards(hwnd);if(settingsOpen)closeSettings(hwnd);activateSearch(hwnd);return 0;
   }
   if(sideDock()&&previewing){
     // The list stays usable beside the pane: a card switches the preview,
     // anything else closes it and is then handled as an ordinary click.
     const auto g=geometry(hwnd);
     if(x>=g.columnLeft&&x<g.columnRight){
       if(previewEditing||busy)return 0;
       const auto i=sideCardAt(hwnd,x,y);
       if(i<page.rows.size()){
         if(msg==WM_LBUTTONDBLCLK){const auto id=page.rows[i].id;closePreview(hwnd);openPressedCard(hwnd,id);return 0;}
         if(i==layout.selected)return 0;
         closePreview(hwnd,false);selection.click(i);layout.selected=i;layout.normalize(layoutExtent(hwnd));animateMotion(hwnd);
         requestPreview(hwnd);if(!previewing)placePanel(hwnd);
         return 0;
       }
       POINT at{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&at);closePreview(hwnd);ScreenToClient(hwnd,&at);
       lp=MAKELPARAM(at.x,at.y);x=at.x*scale;y=at.y*scale;
     }
   }
   if((boardsOpen||settingsOpen)&&msg==WM_LBUTTONDOWN){int tab=geometry(hwnd).tabAt(x,y);if(tab>=0){if(settingsOpen&&!updateView&&tab==4){selectSettingsCategory(hwnd);return 0;}if(boardsOpen)closeBoards(hwnd);if(settingsOpen)closeSettings(hwnd);switch(tab){case 0:board=0;favorites=false;filter=0;cursors.assign(1,0);requestPage(hwnd);break;case 1:selectBoard(hwnd);break;case 2:favorites=true;board=0;cursors.assign(1,0);requestPage(hwnd);break;case 3:selectFilter(hwnd);break;case 4:selectSettings(hwnd);break;}return 0;}}
   if(boardsOpen){dk::BoardGrid grid(clientWidth(hwnd),clientHeight(hwnd),sideDock());if(msg==WM_LBUTTONDOWN){for(int i=0;i<5;++i)if(grid.toolbar(i).contains(x,y)){boardCommand(hwnd,i);return 0;}if(grid.prev().contains(x,y)){moveBoardSelection(hwnd,-static_cast<int>(grid.capacity()));return 0;}if(grid.next().contains(x,y)){moveBoardSelection(hwnd,static_cast<int>(grid.capacity()));return 0;}}auto first=grid.first(boardSelection);for(std::size_t slot=0;slot<grid.capacity()&&first+slot<=page.boards.size();++slot)if(grid.tile(slot).contains(x,y)){boardSelection=first+slot;if(msg==WM_LBUTTONDBLCLK)openSelectedBoard(hwnd);else{refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}break;}return 0;}
   if(settingsOpen&&updateView){if(msg==WM_LBUTTONDOWN)for(int i=0;i<updateActionCount;++i)if(updateActionRect(clientWidth(hwnd),clientHeight(hwnd),i).contains(x,y)){updateKeyboard=false;updateSelection=i;updateAction(hwnd,i);break;}return 0;}
   if(settingsOpen&&settingsIndexOpen){
     if(msg==WM_LBUTTONDOWN)for(int i=0;i<publicSettingsCount;++i)if(categoryRect(clientWidth(hwnd),clientHeight(hwnd),i).contains(x,y)){goSettingsPage(hwnd,publicSettingsPages[i]);break;}
     return 0;
   }
   if(settingsOpen){if(msg==WM_LBUTTONDOWN){for(int i=0;i<settingTabCount();++i)if(settingTab(clientWidth(hwnd),i).contains(x,y)){goSettingsPage(hwnd,settingTabPage(i));return 0;}for(int i=0;i<settingCount();++i)if(settingRect(clientWidth(hwnd),i).contains(x,y)){settingsSelection=i;if(sidePickerPage()&&i==panelPositionSetting){for(int d=0;d<3;++d)if(dockChoice(settingRect(clientWidth(hwnd),i),d).contains(x,y)){setPanelDock(hwnd,d);break;}InvalidateRect(hwnd,nullptr,FALSE);}else changeSetting(hwnd,i);break;}}return 0;}
   if(previewing){
     const auto pane=previewPane(hwnd);const auto toolbar=previewToolbar(pane.right-pane.left);
     const int command=toolbar.at(x-pane.left,y);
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
   {auto g=geometry(hwnd);if(page.pinned>layout.fixedVisible(layoutExtent(hwnd))&&pinOverflowRect(g).contains(x,y)){showHiddenPins(hwnd);return 0;}if(g.prev.contains(x,y)){navigatePage(hwnd,false);return 0;}if(g.next.contains(x,y)){navigatePage(hwnd,true);return 0;}if(y>=g.footerTop)return 0;}
   bool modifier=(GetKeyState(VK_CONTROL)&0x8000)||(GetKeyState(VK_SHIFT)&0x8000);
   if(msg==WM_LBUTTONDBLCLK&&!modifier&&cardPressId){openPressedCard(hwnd,std::exchange(cardPressId,0));return 0;}
   auto index=cardAt(hwnd,x,y);
   if(index<page.rows.size()){
     if(msg==WM_LBUTTONDBLCLK&&index<page.pinned&&pinStack.active())return 0;
     if(auto button=quickCardAction(hwnd,index,x,y)){if(index==hovered||selection.contains(index)||(button==1&&page.rows[index].favorite)||(button==2&&index<page.pinned)){if(msg==WM_LBUTTONDOWN){cardPressId=-1;quickCardToggle(hwnd,index,button);}return 0;}}
     if(msg==WM_LBUTTONDOWN&&!modifier)cardPressId=page.rows[index].id;
     if(msg==WM_LBUTTONDBLCLK&&!modifier){cancelDrag(hwnd);selection.click(index);layout.selected=index;action(hwnd,0);return 0;}
     // Preserve an existing multi-selection when starting a plain drag from one of its members.
     if(!modifier&&selection.size()>1&&selection.contains(index)){layout.selected=index;SetFocus(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
     else if(!pickCard(hwnd,x,y))return 0;
     if(msg==WM_LBUTTONDOWN&&!modifier){resetMotion(hwnd);drag.arm(x,y);SetCapture(hwnd);if(GetCapture()!=hwnd)cancelDrag(hwnd);}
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
     if(!sideDock())renderer.rounded(D2D1::RectF(w/2-18,4,w/2+18,7),1.5f,palette.muted);
     else if(!previewing){const float grip=panelDock==static_cast<int>(dk::PanelDock::right)?4.f:w-7.f;renderer.rounded(D2D1::RectF(grip,h/2-18,grip+3,h/2+18),1.5f,palette.muted);}
     const auto g=geometry(hwnd);const float extent=layoutExtent(hwnd);const float cardTop=g.cardTop,cardBottom=g.cardBottom,footerTop=g.footerTop;
     layout.normalize(extent);
     if(boardsOpen){drawBoards(w,h);auto hr=presentPanel(hwnd);EndPaint(hwnd,&ps);return 0;}
     if(settingsOpen){drawSettings(w,h);auto hr=presentPanel(hwnd);EndPaint(hwnd,&ps);return 0;}
     if(previewing){
       const auto pane=previewPane(hwnd);const float px=pane.left,pr=pane.right;
       const auto toolbar=previewToolbar(pane.right-pane.left);
       auto bounds=[px](dk::PanelRect r){return D2D1::RectF(px+r.left,r.top,px+r.right,r.bottom);};
       renderer.middle(std::wstring(tr(L"Preview"))+L"  /  "+tr(kinds[(std::max)(1,(std::min)(previewKind,6))]),bounds(toolbar.title),palette.foreground);
       
       if(detailLoading)renderer.text(tr(L"Loading preview..."),D2D1::RectF(px+24,90,pr-24,160),palette.muted);
       else if(!detail.id)renderer.text(tr(L"Clip unavailable or preview could not be read."),D2D1::RectF(px+24,90,pr-24,160),palette.muted);
       else if(detail.image.width){
        const auto box=D2D1::RectF(px+30,72,pr-30,h-99);bool nativeHdr=false;
        if(previewZoom.active()){
          // Native HDR output is enabled only once the image has settled.
          const float p=previewZoom.value(dk::motion::nowMs());const auto to=dk::aspectFit({box.left,box.top,box.right,box.bottom},detail.image.width,detail.image.height);
          auto mix=[p](float a,float b){return a+(b-a)*p;};
          renderer.hdrPreview(detail.image,D2D1::RectF(mix(previewOrigin.left,to.left),mix(previewOrigin.top,to.top),mix(previewOrigin.right,to.right),mix(previewOrigin.bottom,to.bottom)),-detail.id,false);
        }else nativeHdr=renderer.hdrPreview(detail.image,box,-detail.id);
        auto info=std::to_wstring(detail.image.originalWidth)+L" \u00d7 "+std::to_wstring(detail.image.originalHeight)+L" px";
        if(detail.image.hdrEncoding!=dk::Thumbnail::HdrEncoding::none){const wchar_t* encoding=detail.image.hdrEncoding==dk::Thumbnail::HdrEncoding::hlg?L"HLG":detail.image.hdrEncoding==dk::Thumbnail::HdrEncoding::scRgb?L"scRGB":L"PQ";info+=std::wstring(L" · ")+encoding+(nativeHdr?L" HDR":L" → SDR");}
        renderer.label(info,D2D1::RectF(px+32,h-96,pr-32,h-71),palette.cardMuted);
       }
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
       renderer.label(previewSave.valid()?(language?L"\u6b63\u5728\u4fdd\u5b58...":L"Saving..."):previewEditing?(language?L"\u7f16\u8f91\u6a21\u5f0f  |  Ctrl+S \u53e6\u5b58  |  Esc \u8fd4\u56de":L"Editing | Ctrl+S saves a new clip | Esc returns"):(language?L"\u53ef\u9009\u4e2d\u6587\u5b57  |  Ctrl+C \u590d\u5236  |  F2 \u7f16\u8f91":L"Select text | Ctrl+C copies | F2 edits"),D2D1::RectF(px+20,h-41,pr-20,h-10),palette.muted);
       if(!sideDock()){
       const auto hr=presentPanel(hwnd);
       EndPaint(hwnd,&ps);return 0;
       }
       // The side panel keeps its list visible next to the pane.
       const float seam=panelDock==static_cast<int>(dk::PanelDock::right)?pr:px;renderer.line(seam,0,seam,h,palette.line,.75f);
     }
     drawNavigation(w,h);
     const auto visualNow=dk::motion::nowMs();const float reveal=pageReveal.value(visualNow),focusReveal=selectionReveal.value(visualNow);
     // Hover follows the card by id: the previous card fades out while the
     // next fades in (CardMotion), instead of the glow switching instantly.
     cardMotion.enable(cardMotionAllowed());cardMotion.hover(hovered<page.rows.size()?page.rows[hovered].id:0,visualNow);scheduleCardMotion(hwnd);
     const auto fixed=layout.fixedVisible(extent);pinStack.sync(fixed,layout.depthStack(),layout.cardGap);const float normalLeft=layout.ordinaryLeft(extent);
     if(g.vertical)drawSideCards(hwnd,g,reveal,focusReveal,visualNow);
     else{
     auto drawCard=[&](std::size_t i,float x,bool recessed=false){
       const auto& row=page.rows[i];const bool pinned=i<page.pinned;float right=x+layout.cardWidth;
       const float hoverWeight=cardMotion.hoverWeight(row.id);
       const float offset=cardPaintOffset(i,reveal).y;
       const float cardTop=g.cardTop+offset,cardBottom=g.cardBottom+offset;
       int k=row.kind>=1&&row.kind<=6?row.kind:1;
       auto rect=D2D1::RectF(x,cardTop,right,cardBottom);
       if(!highContrast&&uiStyle.cardShadow)renderer.shadow(rect,static_cast<float>(uiStyle.cardRadius),darkAppearance);
        // Selected cards glow in the selection color, hovered cards in the hover color.
        if(!highContrast&&glowPercent>0){if(selection.contains(i))renderer.hoverGlow(rect,float(uiStyle.cardRadius),palette.selection,glowScale(),darkAppearance);else if(hoverWeight>.004f)renderer.hoverGlow(rect,float(uiStyle.cardRadius),hoverHighlight(),hoverWeight*glowScale(),darkAppearance);}
       const auto cardBg=highContrast?palette.card:dk::blendRgb(palette.toolbar,palette.card,pinned?1.f:.84f+.16f*reveal);
       auto accent=highContrast?palette.ink:accents[k];
       if(highContrast)renderer.rounded(rect,static_cast<float>(uiStyle.cardRadius),cardBg);
       else{
         renderer.bottomRounded(D2D1::RectF(x,cardTop+54.f,right,cardBottom),static_cast<float>(uiStyle.cardRadius),cardBg);
         renderer.topRounded(D2D1::RectF(x,cardTop,right,cardTop+55.f),static_cast<float>(uiStyle.cardRadius),dk::blendRgb(palette.card,accent,darkAppearance?.10f:.045f));
       }
       auto iconBg=highContrast?palette.card:darkAppearance?0x394354:0xeef2f9;
       const auto iconRect=D2D1::RectF(x+12,cardTop+12,x+44,cardTop+44);
       if(!row.appIcon||!renderer.thumbnail(*row.appIcon,iconRect,static_cast<std::int64_t>(reinterpret_cast<std::intptr_t>(row.appIcon.get())),1,true)){renderer.rounded(iconRect,8,iconBg);renderer.glyph(6+k,x+18,cardTop+18,20,accent);}
       const bool showActions=i==hovered||selection.contains(i);
       const float titleRight=right-(showActions||row.favorite?67.f:pinned?37.f:10.f);
       const auto ownerTitle=_wcsicmp(row.ownerExe.c_str(),L"explorer.exe")==0?std::wstring(language?L"文件资源管理器":L"File Explorer"):row.ownerExe.empty()?std::wstring(tr(kinds[k])):!row.ownerLabel.empty()?row.ownerLabel:dk::displayOwner(row.ownerExe);
       renderer.cardHeaderText(ownerTitle,D2D1::RectF(x+53,iconRect.top,titleRight,iconRect.bottom),palette.ink,false);
       const auto timestamp=tr(row.time.c_str());
       const auto metadata=std::wstring(tr(kinds[k]))+L" \u00b7 "+timestamp;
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
       
       const auto slot=layout.slotOf(i,w);
       const bool hasSlot=(pinned||!motion.active())&&slot<9;
       const bool showPartial=row.partial&&!recessed;
       const float footerRight=showPartial?(hasSlot?right-54.f:right-30.f):(hasSlot?right-36.f:right-14.f);
       if(recessed&&!highContrast){/* Rear cards keep header and number, without distracting clipped body text. */}
       else if(k==2){
         auto area=D2D1::RectF(x+6,cardTop+59,right-6,cardBottom-31);
         auto fit=cardImageFit(row,x,right,cardTop,cardBottom);
         if(row.preview.width&&fit.right>fit.left){
           auto frame=D2D1::RectF(fit.left-2,fit.top-2,fit.right+2,fit.bottom+2);
           renderer.rounded(frame,3,palette.card);
           // The post-SDR HDR pass must never paint across the scrolling
           // clip, a transformed pin stack, or a moving/overlapping card.
           const float left=pinned?layout.outerInset-8:normalLeft-(fixed?0.f:8.f);
           const float edge=pinned?(std::min)(normalLeft-2,w-layout.outerInset+8):w-layout.outerInset+8;
           const bool nativeSafe=!motion.active()&&!cardMotion.moving(row.id)&&!drag.active()&&!(pinned&&layout.depthStack())&&fit.left>=left&&fit.right<=edge&&fit.top>=g.cardTop-8&&fit.bottom<=g.cardBottom+8;
           renderer.hdrPreview(row.preview,D2D1::RectF(fit.left,fit.top,fit.right,fit.bottom),row.id,nativeSafe);
         }else{
           renderer.rounded(area,9,palette.toolbar);
           renderer.centered(tr(L"Preview unavailable"),area,palette.cardMuted);
         }
         renderer.label(row.preview.width?std::to_wstring(row.preview.originalWidth)+L" \u00d7 "+std::to_wstring(row.preview.originalHeight)+L" px":std::wstring(tr(L"Dimensions unknown")),D2D1::RectF(x+12,cardBottom-29,footerRight,cardBottom-7),palette.cardMuted);
       }else{
         auto body=D2D1::RectF(x+14,cardTop+69,right-14,cardBottom-40);
          if(k==6){renderer.rounded(D2D1::RectF(x+9,cardTop+65,right-9,cardBottom-36),8,highContrast?palette.card:darkAppearance?0x252a33:0xf0f3f7);if(highContrast||darkAppearance)renderer.cardBodyText(row.summary,body,palette.ink);else renderer.code(row.summary,body,0x263248);}
          else if(k==3){
            renderer.cardBodyText(row.summary,D2D1::RectF(body.left,body.top,body.right,body.bottom-20),palette.ink);
            renderer.label(tr(L"Local link preview"),D2D1::RectF(body.left,body.bottom-20,body.right,body.bottom),palette.cardMuted);
          }
          else if(k==4){renderer.rounded(D2D1::RectF(x+14,cardTop+69,x+48,cardTop+110),7,palette.toolbar);renderer.glyph(10,x+19,cardTop+78,24,palette.cardMuted);renderer.cardBodyText(row.summary,D2D1::RectF(x+56,cardTop+69,right-14,cardBottom-54),palette.ink);}
          else renderer.cardBodyText(row.summary.empty()?tr(L"(No text summary)"):row.summary,body,palette.ink);
         renderer.label(std::to_wstring(row.summaryChars)+tr(L" characters")+L"  \u00b7  "+dk::sizeLabel(row.bytes),D2D1::RectF(x+14,cardBottom-29,footerRight,cardBottom-7),palette.cardMuted);
       }
       if(showPartial){
         constexpr float iconSize=13.f;
         const float iconX=hasSlot?(right-49.f):(right-25.f);
         const float iconY=cardBottom-17.5f-iconSize*.5f;
         renderer.warningGlyph(iconX,iconY,iconSize,palette.cardMuted);
       }
       if(selection.contains(i)){
         const float progress=highContrast||i!=visualSelection?1.f:focusReveal;
         renderer.insetOutline(rect,static_cast<float>(uiStyle.cardRadius),i==layout.selected?dk::blendRgb(palette.line,palette.selection,.72f+.28f*progress):palette.selection,i==layout.selected?uiStyle.selectionStroke/10.f*(.72f+.28f*progress):uiStyle.selectionStroke/10.f*.72f);
       }
       else if(i==reorderTarget){float edge=reorderBefore?x-5:right+3;renderer.rounded(D2D1::RectF(edge,cardTop,edge+4,cardBottom),2,palette.selection);}
       else if(hoverWeight>.004f)renderer.insetOutline(rect,static_cast<float>(uiStyle.cardRadius),dk::blendRgb(palette.line,hoverHighlight(),highContrast?1.f:hoverWeight*.65f),1.f);
       if(hasSlot){
         renderer.rounded(D2D1::RectF(right-31,cardBottom-28,right-9,cardBottom-7),6,palette.toolbar);
         renderer.centered(std::to_wstring(slot+1),D2D1::RectF(right-31,cardBottom-28,right-9,cardBottom-7),palette.muted);
       }
     };
     // Draw ordinary history only inside its own scrolling viewport. Fixed cards
     // are drawn separately and never receive the scroll offset.
     renderer.pushClip(D2D1::RectF(normalLeft-(fixed?0.f:8.f),cardTop-8,w-layout.outerInset+8,cardBottom+8));
     // While cards reflow, a card whose slot is just outside the viewport can
     // still be travelling through it, so two extra slots are considered.
     const std::size_t reflowSlack=cardMotion.active()?2:0;
     auto drawTravelling=[&](std::size_t i,float x){const auto id=page.rows[i].id;renderer.withOpacity(cardMotion.opacity(id),[&]{drawCard(i,x+cardPaintOffset(i,reveal).x);});};
     for(auto i=(std::max)(page.pinned,motion.firstDraw()>reflowSlack?motion.firstDraw()-reflowSlack:0);i<page.rows.size()&&motion.x(i,normalLeft,layout.stride())<w+layout.stride()*reflowSlack;i++)drawTravelling(i,motion.x(i,normalLeft,layout.stride()));
     renderer.popClip();
     if(fixed){
       renderer.pushClip(D2D1::RectF(layout.outerInset-8,cardTop-8,(std::min)(normalLeft-2,w-layout.outerInset+8),cardBottom+8));
       if(!layout.depthStack()){for(std::size_t i=0;i<fixed&&i<page.rows.size();++i)drawTravelling(i,layout.fixedX(i));}
       else {
       const auto order=pinStack.order();
       for(std::size_t layer=0;layer<fixed;++layer){
         const auto i=order[layer];if(i>=page.rows.size())continue;
         const auto pose=pinStack.pose(i,layout.outerInset,cardTop,layout.cardWidth,cardBottom-cardTop);
         renderer.projectCard(pose.scale,pose.skew,pose.x,pose.y-pose.scale*cardTop,[&]{
           const float depth=pinStack.depth(i);
           if(fixed>1&&!highContrast&&uiStyle.cardShadow){
             // Soft contact shadow, increasing continuously as a card approaches the front.
             renderer.contactShadow(D2D1::RectF(0,cardTop,layout.cardWidth,cardBottom),float(uiStyle.cardRadius),darkAppearance,depth);
           }
           renderer.withOpacity(cardMotion.opacity(page.rows[i].id),[&]{drawCard(i,0.f,depth<.45f);});
           if(depth<.999f&&!highContrast)renderer.rounded(D2D1::RectF(0,cardTop,layout.cardWidth,cardBottom),float(uiStyle.cardRadius),palette.bg,(1.f-depth)*.10f);
           if(fixed>1&&!highContrast&&!selection.contains(i)&&i!=hovered){
             const auto r=D2D1::RectF(0,cardTop,layout.cardWidth,cardBottom);
             renderer.insetOutline(r,float(uiStyle.cardRadius),dk::blendRgb(palette.line,palette.card,.42f+.25f*depth),.75f);
           }
         });
       }
       }
       renderer.popClip();
     }
     }
     if(page.rows.empty()){
       const float cx=(g.columnLeft+g.columnRight)/2;float cy=(cardTop+cardBottom)/2;
       renderer.rounded(D2D1::RectF(cx-23,cy-51,cx+23,cy-5),14,palette.toolbar);
       renderer.glyph(query.empty()?13:5,cx-13,cy-41,26,palette.muted);
       renderer.centered(loading?tr(L"Loading clipboard history..."):!historyReady?tr(L"Cannot read database"):query.empty()?tr(L"No clipboard items"):tr(L"No results"),D2D1::RectF(g.columnLeft+20,cy+4,g.columnRight-20,cy+31),palette.foreground,true);
       if(!loading&&historyReady)renderer.centered(query.empty()?tr(L"Copy something to start your history."):tr(L"Try a different search or filter."),D2D1::RectF(g.columnLeft+20,cy+34,g.columnRight-20,cy+58),palette.muted);
     }
     // Single footer row: useful page/result status, target status and page controls.
     const auto footerText=drag.active()?tr(L"Drop into any input, before / after a card, Favorites or Pinboards | Esc cancels"):(pickedOrder.id?tr(L"Card picked up: change page and right-click destination | Esc cancels"):(selection.size()>1?std::to_wstring(selection.size())+tr(L" selected | ")+status:status));
     const bool hasHidden=page.pinned>fixed;auto overflow=pinOverflowRect(g);
     renderer.labelMiddle(footerText,D2D1::RectF(g.footerStatus.left,g.footerStatus.top,hasHidden?(std::max)(g.footerStatus.left,overflow.left-8):g.footerStatus.right,g.footerStatus.bottom),darkAppearance&&!highContrast?0xffffff:palette.muted);
     if(hasHidden){auto r=D2D1::RectF(overflow.left,overflow.top,overflow.right,overflow.bottom);renderer.rounded(r,7,palette.toolbar);renderer.glyph(14,r.left+8,(r.top+r.bottom-16)/2,16,palette.muted);renderer.labelMiddle(L"+"+std::to_wstring(page.pinned-fixed)+(page.pinsMore?L"+":L""),D2D1::RectF(r.left+8+renderer.glyphInkBounds(14,16).right+dk::buttonSpacing(12.f,dk::ButtonDensity::regular).iconGap,r.top,r.right-5,r.bottom),palette.foreground);}
     
     if(g.showTarget)renderer.labelRight(tr(pasteTargetPort.validTarget()?L"Paste target bound":L"Copy only"),D2D1::RectF(g.footerTarget.left,g.footerTarget.top,g.footerTarget.right,g.footerTarget.bottom),darkAppearance&&!highContrast?0xffffff:palette.muted);
     for(int i=0;i<2;++i){auto r=i?g.next:g.prev;auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);bool enabled=i?page.more:cursors.size()>1;
       if(enabled)renderer.rounded(rect,7,palette.toolbar);
       renderer.chevron((r.left+r.right)/2,(r.top+r.bottom)/2,i!=0,enabled?palette.foreground:palette.muted);}
     const auto hr=presentPanel(hwnd);
     // The updater accepts only a successful history frame from its newly launched PID/version.
     if(SUCCEEDED(hr)&&!loading&&historyReady)SetPropW(hwnd,L"Daste.ProgramVersion",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(dk::programVersion)));
     if(SUCCEEDED(hr)&&!loading&&historyReady){SetPropW(hwnd,L"Daste.RenderRows",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(page.rows.size()+1)));SetPropW(hwnd,L"Daste.MaterialPath",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(renderer.acrylicActive()?2:1)));SetPropW(hwnd,L"Daste.CardWidth",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(layout.cardWidth)));SetPropW(hwnd,L"Daste.UiRevision",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(uiRevision+1)));SetPropW(hwnd,L"Daste.CardGap",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(layout.cardGap)));SetPropW(hwnd,L"Daste.CardRadius",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(uiStyle.cardRadius)));SetPropW(hwnd,L"Daste.VisibleCards",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(layout.visible(extent))));}
     if(SUCCEEDED(hr)&&!loading&&historyReady){SetPropW(hwnd,L"Daste.SelectedCard",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(page.rows.empty()?0:layout.selected+1)));SetPropW(hwnd,L"Daste.ScrollSettled",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(motion.active()?0:1)));SetPropW(hwnd,L"Daste.PinnedCount",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(page.pinned+1)));SetPropW(hwnd,L"Daste.FirstPinnedId",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(page.pinned?page.rows[0].id:0)));SetPropW(hwnd,L"Daste.PinnedVisible",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(fixed+1)));SetPropW(hwnd,L"Daste.OrdinaryFirst",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(layout.first+1)));SetPropW(hwnd,L"Daste.FirstPinnedX",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(fixed?pinStack.pose(0,layout.outerInset,cardTop,layout.cardWidth,cardBottom-cardTop).x+1:0)));
       const auto second=pinStack.pose(1,layout.outerInset,cardTop,layout.cardWidth,cardBottom-cardTop);
       const auto exposedSecond=pinStack.exposed(1,layout.outerInset,cardTop,layout.cardWidth,cardBottom-cardTop);
       SetPropW(hwnd,L"Daste.PinnedFront",reinterpret_cast<HANDLE>(INT_PTR(fixed?pinStack.front()+1:0)));
       SetPropW(hwnd,L"Daste.PinnedMotion",reinterpret_cast<HANDLE>(INT_PTR(pinStack.active()?2:1)));
       SetPropW(hwnd,L"Daste.PinnedSpan",reinterpret_cast<HANDLE>(INT_PTR(layout.fixedSpan(extent)+1)));
       SetPropW(hwnd,L"Daste.PinnedStyle",reinterpret_cast<HANDLE>(INT_PTR(layout.depthStack()?2:1)));
       SetPropW(hwnd,L"Daste.PanelDock",reinterpret_cast<HANDLE>(INT_PTR(panelDock+1)));
       SetPropW(hwnd,L"Daste.PinnedSecondX",reinterpret_cast<HANDLE>(INT_PTR(fixed>1?second.x+1:0)));
       SetPropW(hwnd,L"Daste.PinnedSecondWidth",reinterpret_cast<HANDLE>(INT_PTR(fixed>1?second.width*second.scale+1:0)));
       SetPropW(hwnd,L"Daste.PinnedSecondExposedX",reinterpret_cast<HANDLE>(INT_PTR(fixed>1?exposedSecond.left+1:0)));
       SetPropW(hwnd,L"Daste.PinnedSecondExposedWidth",reinterpret_cast<HANDLE>(INT_PTR(fixed>1?exposedSecond.right-exposedSecond.left+1:0)));}
     if(FAILED(hr)){RemovePropW(hwnd,L"Daste.RenderRows");RemovePropW(hwnd,L"Daste.MaterialPath");RemovePropW(hwnd,L"Daste.ScrollSettled");RemovePropW(hwnd,L"Daste.SelectedCard");RemovePropW(hwnd,L"Daste.UiRevision");RemovePropW(hwnd,L"Daste.CardGap");RemovePropW(hwnd,L"Daste.CardRadius");}
     
   } else {
     RemovePropW(hwnd,L"Daste.RenderRows");
     RemovePropW(hwnd,L"Daste.HdrDisplayState");RemovePropW(hwnd,L"Daste.HdrOutput");RemovePropW(hwnd,L"Daste.HdrImageOutput");RemovePropW(hwnd,L"Daste.HdrWhiteLevel");scheduleFrameRecovery(hwnd);
     FillRect(ps.hdc,&ps.rcPaint,GetSysColorBrush(COLOR_WINDOW));
     const wchar_t msgText[]=L"Direct2D unavailable";
     TextOutW(ps.hdc,16,16,msgText,static_cast<int>(std::size(msgText)-1));
   }
   EndPaint(hwnd,&ps); return 0;
 }
 case WM_CLOSE: if(!busy&&!databaseTaskGate.occupied()) requestClose(hwnd); return 0;
 case WM_DESTROY: // No new writes can be launched during this synchronous owner-thread teardown.
   finishMcpProof(hwnd,true);clearMcpSetupClipboard(hwnd);
   dropFirstFrame(hwnd);releaseFrames();cardMotion.reset();
   KillTimer(hwnd,clipMutationTimer);KillTimer(hwnd,previewSaveTimer);KillTimer(hwnd,syncSettingsTimer);
   KillTimer(hwnd,peerConnectionTimer);if(peerConnectionControl)peerConnectionControl->cancel();peerConnectionTask.drain();peerConnectionControl.reset();peerConnectionLast=dk::sync::PeerConnectionPhase::idle;peerConnectionMode=dk::sync::PeerConnectionMode::probe;peerConnectionPeer={};peerConnectionHistoryPath.clear();
   KillTimer(hwnd,imagePasteTimer);imagePasteTask.drain();imageRequest={};
#ifdef DASTE_NATIVE_BACKEND_ONLY
   KillTimer(hwnd,dragFileTimer);cardDragJob.drain();
   KillTimer(hwnd,toolTimer);toolJob.drain();
#endif
   clipMutation.drain();previewSave.drain();syncSettingsTask.drain();syncSettingsLoading=false;
   pendingMutation={};mutationQuick=false;RemovePropW(hwnd,L"Daste.ClipMutationPending");RemovePropW(hwnd,L"Daste.RenderDevice");RemovePropW(hwnd,L"Daste.FrameCostUs");RemovePropW(hwnd,L"Daste.IdleReleases");RemovePropW(hwnd,L"Daste.FirstRevealUs");RemovePropW(hwnd,L"Daste.ResizeCalls");RemovePropW(hwnd,L"Daste.ResizeSkipped");RemovePropW(hwnd,L"Daste.DpiCalls");RemovePropW(hwnd,L"Daste.DpiSkipped");RemovePropW(hwnd,L"Daste.HistoryRefreshArms");cancelIdleCache(hwnd);RemovePropW(hwnd,L"Daste.IdleCacheTrims");RemovePropW(hwnd,L"Daste.SearchSubmissions");resetFrameRecovery(hwnd);RemovePropW(hwnd,L"Daste.FrameRecovery");RemovePropW(hwnd,L"Daste.RenderGeneration");renderer.requestHdr(false);RemovePropW(hwnd,L"Daste.HdrRequested");RemovePropW(hwnd,L"Daste.HdrDisplayState");RemovePropW(hwnd,L"Daste.HdrOutput");RemovePropW(hwnd,L"Daste.HdrImageOutput");RemovePropW(hwnd,L"Daste.HdrWhiteLevel");displayInfo={};RemovePropW(hwnd,L"Daste.DisplayProbe");RemovePropW(hwnd,L"Daste.SyncIdentityReady");RemovePropW(hwnd,L"Daste.SyncDeviceIdLength");RemovePropW(hwnd,L"Daste.SyncCertificatePinLength");RemovePropW(hwnd,L"Daste.SyncDisplayNameLength");RemovePropW(hwnd,L"Daste.SyncEnabledState");RemovePropW(hwnd,L"Daste.ReceiveClipboardState");RemovePropW(hwnd,L"Daste.SyncOnlineCount");RemovePropW(hwnd,L"Daste.SyncWorkerCount");RemovePropW(hwnd,L"Daste.SyncSentCount");RemovePropW(hwnd,L"Daste.SyncReceivedCount");RemovePropW(hwnd,L"Daste.SyncPendingCount");aiSource=0;aiJob.reset();KillTimer(hwnd,aiResultTimer);KillTimer(hwnd,previewSaveTimer);previewSavePath.clear();previewSaveSource=0;previewSaveCloseOnSuccess=true;previewSaveAiResult=false;previewSaveWasEditing=true;previewSaveIsNew=false;RemovePropW(hwnd,L"Daste.PreviewSavePending");RemovePropW(hwnd,L"Daste.AiPending");if(searchHost){searchSurface.destroy();searchBox=nullptr;}RemovePropW(hwnd,L"Daste.SearchHost");RemovePropW(hwnd,L"Daste.SearchEdit");RemovePropW(hwnd,L"Daste.SearchFontPx");RemovePropW(hwnd,L"Daste.SearchFontWeight");RemovePropW(hwnd,L"Daste.ToolbarFontDip");KillTimer(hwnd,searchCommitTimer);KillTimer(hwnd,searchWatchTimer);searchImeActive=false;searchImeUpdating=false;searchRich=false;busy=false;resetNavigation(hwnd); cancelMaterialRetry(hwnd);RemovePropW(hwnd,L"Daste.UiScale");RemovePropW(hwnd,L"Daste.SearchWidth");RemovePropW(hwnd,L"Daste.SearchFocused");RemovePropW(hwnd,L"Daste.SearchTransparency");RemovePropW(hwnd,L"Daste.SearchKey");RemovePropW(hwnd,L"Daste.ActivationForeground");RemovePropW(hwnd,L"Daste.ActivationSearchFocus");RemovePropW(hwnd,L"Daste.HotkeyRegistered");RemovePropW(hwnd,L"Daste.HotkeyError");RemovePropW(hwnd,L"Daste.WindowReused");RemovePropW(hwnd,L"Daste.AccentIndex");searchExpanded=false;searchFraction=searchFrom=0;searchReveal.reset();KillTimer(hwnd,nativeUpdateTimer);nativeUpdate.detach();updateView=false;RemovePropW(hwnd,L"Daste.QuickFavoriteId");cardActionHover=0;lastQuickId=0;lastQuickTick=0;RemovePropW(hwnd,L"Daste.BoundRoot");RemovePropW(hwnd,L"Daste.BoundFocus");RemovePropW(hwnd,L"Daste.PinnedCount");RemovePropW(hwnd,L"Daste.FirstPinnedId");RemovePropW(hwnd,L"Daste.PinnedVisible");RemovePropW(hwnd,L"Daste.OrdinaryFirst");RemovePropW(hwnd,L"Daste.FirstPinnedX");stopForegroundWatch(hwnd);RemovePropW(hwnd,L"Daste.HistoryCommit");dk::unbindHistoryPanel(hwnd);KillTimer(hwnd,historyRefreshTimer);KillTimer(hwnd,pasteFocusTimer);historyDirty=liveRefresh=pastePending=false;KillTimer(hwnd,remoteCheckTimer);KillTimer(hwnd,remoteResultTimer);remoteManual=false;uiWatch.stop();KillTimer(hwnd,uiReloadTimer);RemovePropW(hwnd,L"Daste.UiConfigState");RemovePropW(hwnd,L"Daste.UiRevision");RemovePropW(hwnd,L"Daste.CardGap");RemovePropW(hwnd,L"Daste.CardRadius");uiStyle=dk::UiStyle{};uiRevision=0;uiLastText.clear();resizingHeight=false;RemovePropW(hwnd,L"Daste.MenuPainted");RemovePropW(hwnd,L"Daste.ScrollSettled");RemovePropW(hwnd,L"Daste.SelectedCard");resetVisual(hwnd);wheelVertical.reset();wheelHorizontal.reset();resetHover(hwnd);boardsOpen=false;pickedOrder={};RemovePropW(hwnd,L"Daste.AccessToken");cancelDrag(hwnd);RemovePropW(hwnd,L"Daste.MaterialPath");RemovePropW(hwnd,L"Daste.CardWidth");RemovePropW(hwnd,L"Daste.VisibleCards");RemovePropW(hwnd,L"Daste.RenderRows");stopTransition(hwnd);resetMotion(hwnd);settingsOpen=false;worker.reset(); previewing=detailLoading=false;readingMode=0;previewRich=previewEditing=previewCanOverwrite=false;detail={};if(previewBrush){DeleteObject(previewBrush);previewBrush=nullptr;previewBrushColor=CLR_INVALID;}destroyPreviewSurface(hwnd);if(previewFont){DeleteObject(previewFont);previewFont=nullptr;}renderer.discard(); if(searchFont){DeleteObject(searchFont);searchFont=nullptr;} brandIcon={};if(searchBrush){DeleteObject(searchBrush);searchBrush=nullptr;}searchBrushColor=CLR_INVALID; panel=nullptr; searchBox=nullptr; page={};selection.reset(0);operationNotice.clear(); layout={}; return 0;
 default: break;
 }
 return DefWindowProc(hwnd,msg,wp,lp);
}

} // namespace dk_native
