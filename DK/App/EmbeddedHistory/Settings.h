// Part of EmbeddedHistory.h: settings pages, imports, material and advanced options.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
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
} // namespace dk_native
