// Part of EmbeddedHistory.h: show, close and application host lifetime.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
// Before showing a panel without a drawing target: makes it while still hidden, so cold
// creation cannot consume the slide, and hides the panel until its glass is compiled.
// Shown at once, the panel was see-through until then, which looked like a light theme
// over a white window.
bool prepareFirstShow(HWND hwnd){
 if(materialPreference&&(materialMode==3||materialMode==6||materialMode==8))renderer.ensure(hwnd);
 beginOpening(hwnd);
 return firstFrame.hide(hwnd,renderer.glassWindow());
}
void finishFirstShow(HWND hwnd,bool waiting){
 firstFrameUntil=GetTickCount64()+firstFrameLimitMs;
 if(waiting&&!SetTimer(hwnd,firstFrameTimer,USER_TIMER_MINIMUM,nullptr))dropFirstFrame(hwnd);
 if(!firstFrame.pending()&&transition.active()&&!armFrame(hwnd,transitionTimer))settleTransition(hwnd);
}
bool show(HWND owner,bool toggle=true) {
 // Legacy core UI is only an explicit diagnostic launch mode.
 wchar_t value[8]{};
 if(GetEnvironmentVariableW(L"DASTE_NATIVE_PANEL",value,8)==1 && value[0]==L'0') return false;
 if(panel&&IsWindow(panel)){
   if(busy||oleDragging||databaseTaskGate.occupied()||nativeUpdate.installing())return true;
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
   if(panel&&IsWindow(panel)&&newPath==path&&worker){
     startActivationSample(true);
     bool clean=historyReady&&!loading&&!historyDirty&&!idlePreviewsTrimmed&&!previewing&&!detailLoading&&!filter&&!board&&!favorites&&query.empty()&&cursors.size()==1;
     closePreview(panel);boardsOpen=settingsOpen=updateView=settingsIndexOpen=false;RemovePropW(panel,L"Daste.SettingsIndex");boardSelection=0;pickedOrder={};filter=0;board=0;favorites=false;hovered=static_cast<std::size_t>(-1);toolbarHover=-1;
     stopTransition(panel);searchExpanded=false;searchFraction=searchFrom=0;searchReveal.reset();searchGrow.reset();
     // The parked editor's pending search timer was cancelled. Clear its
     // text and explicitly submit the default page when prior data is dirty.
     cancelIdleCache(panel);KillTimer(panel,searchCommitTimer);KillTimer(panel,searchWatchTimer);
     if(searchBox&&GetWindowTextLengthW(searchBox))SetWindowTextW(searchBox,L"");
     if(!clean){idlePreviewsTrimmed=false;query.clear();cursors.assign(1,0);requestPage(panel);}
     if(clean){layout.selected=layout.newest();layout.first=layout.pinned;selection.reset(page.rows.size());if(!page.rows.empty())selection.click(layout.selected);layout.normalize(clientWidth(panel));resetMotion(panel);}
     MONITORINFO mi{};mi.cbSize=sizeof(mi);
     if(GetMonitorInfoW(MonitorFromWindow(pasteTarget.hwnd,MONITOR_DEFAULTTONEAREST),&mi)){
       auto area=mi.rcWork;auto dpi=GetDpiForWindow(panel);int width=(std::min)(int(area.right-area.left),(std::max)(int((area.right-area.left)*panelWidthPercent/100),MulDiv(320,dpi,96)));
       int height=panelPixels(area,mi.rcMonitor,dpi),x=area.left+(area.right-area.left-width)/2;
       restingRect={x,area.bottom-height,x+width,area.bottom};
       transition.begin(MulDiv(uiStyle.travel,dpi,96),dk::motion::nowMs(),false,animationsAllowed(),uiStyle.openMs,uiStyle.closeMs);
       SetWindowPos(panel,HWND_TOPMOST,x,restingRect.top+transition.offset(dk::motion::nowMs()),width,height,SWP_NOACTIVATE);
       if(renderer.hasTarget()&&transition.active()&&!armFrame(panel,transitionTimer))settleTransition(panel);
     }
     SetPropW(panel,L"Daste.BoundRoot",reinterpret_cast<HANDLE>(pasteTarget.hwnd));SetPropW(panel,L"Daste.BoundFocus",reinterpret_cast<HANDLE>(pasteTarget.focus));
     setSearchVisible(panel,true);
     // The drawing device was given back while the panel was hidden.
     const bool rebuild=!renderer.hasTarget(),waiting=rebuild&&prepareFirstShow(panel);
     ShowWindow(panel,SW_SHOW);refreshVisibleMaterial(panel);activatePanelWindow(panel);focusSearchInput(panel);watchVisiblePanel();SetPropW(panel,L"Daste.WindowReused",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(1)));refreshAccess(panel);InvalidateRect(panel,nullptr,FALSE);if(rebuild)finishFirstShow(panel,waiting);return true;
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
   transition.begin(MulDiv(uiStyle.travel,GetDpiForWindow(panel),96),dk::motion::nowMs(),false,animationsAllowed(),uiStyle.openMs,uiStyle.closeMs);
   if(!SetWindowPos(panel,HWND_TOPMOST,restingRect.left,restingRect.top+transition.offset(dk::motion::nowMs()),w,h,SWP_NOACTIVATE)){
       DestroyWindow(panel);MessageBoxW(owner,L"Daste could not position its native panel.",L"Daste",MB_OK|MB_ICONWARNING);return true;
   }
   const bool waiting=prepareFirstShow(panel);
   ShowWindow(panel,SW_SHOW);refreshVisibleMaterial(panel);activatePanelWindow(panel);focusSearchInput(panel);watchVisiblePanel();SetPropW(panel,L"Daste.WindowReused",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(0)));UpdateWindow(panel);
   finishFirstShow(panel,waiting);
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
 if(!panel)loadPersistentGlassParameters(d.dark);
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
 if(!show(owner,false))return false;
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
} // namespace dk_native
