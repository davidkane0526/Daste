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
 {L"Add device",L"Local device name",L"Manage sync devices",L"Automatic sending",L"Apply received clips to clipboard",L"Sync status and queue",L"Advanced sync settings",L"iPhone wireless sync"},
 {L"Manage sync devices",L"Add device draft",L"Verify and trust device",L"Rename device draft",L"Revoke trusted device",L"Clear device drafts",L"Device transfer",L"Back to secure sync"},
 {L"Default sync port",L"New device sync formats",L"Notify on received clip",L"Append sender device name",L"Log sync errors",L"Automatic sync allowed apps",L"Automatic sync excluded apps",L"Back to secure sync"},
 {L"Active display",L"Advanced color support",L"Advanced color state",L"Display color space",L"Display bit depth",L"SDR reference white",L"HDR mode and output",L"HDR surface details"},
 {L"MCP over HTTP",L"Client setup",L"Listen address",L"Local port",L"Access token",L"Connection status",L"Local STDIO",L"Share one item"},
 {L"iPhone wireless sync",L"Setup wizard / pair iPhone",L"Send to iPhone",L"Receive from iPhone",L"Include password manager copies",L"Source app rules & endpoint",L"Reconnect / prepare developer service",L"Back to secure sync"}};
 static_assert(std::size(names)==std::size(settingsTabs));
 if(settingsPage==mcpPage&&i==0&&mcpHttpActive())return L"HTTP + STDIO";
 if(settingsPage==iphoneSyncPage&&i==6)return language?L"重连、DDI 与诊断":L"Reconnect, DDI & diagnostics";
 if(settingsPage==iphoneSyncPage&&i==7)return language?L"返回设备同步":L"Back to device sync";
 if(settingsPage==enginePage&&i==1)return language?L"隐私保护（拦截密码与隐私剪贴板）":L"Privacy protection (block password/private clips)";
 if(settingsPage==enginePage&&i==2)return language?L"捕获期间持续监听剪贴板":L"Listen while capture is enabled";
 if(settingsPage==enginePage&&i==3)return language?L"覆盖编辑后更新条目描述":L"Update description on overwrite";
 if(settingsPage==enginePage&&i==5)return language?L"捕获与复制延迟（毫秒）":L"Capture & copy delays (ms)";
 if(settingsPage==enginePage&&i==6)return language?L"拖出单条内容时导出为文件":L"Export single card as file on drag out";
 if(settingsPage==capturePage&&i==4)return language?L"内容排除规则":L"Content exclusions";
 if(settingsPage==capturePage&&i==5)return language?L"按应用设置复制、剪切和粘贴":L"Copy, cut and paste by app";
 if(settingsPage==capturePage&&i==0)return language?L"剪贴板格式":L"Clipboard formats";
 if(settingsPage==capturePage&&i==6)return language?L"高级捕获设置":L"Advanced capture settings";
 if(settingsPage==systemPage&&i==6)return language?L"合并历史 / 恢复备份":L"Merge history / restore backup";
 return tr(names[settingsPage][i]);
}
int startupState(){return static_cast<int>(dk::panel::backend().startup().state());}
void toggleStartup(HWND hwnd){
 wchar_t debug[4]{};if(GetEnvironmentVariableW(L"DASTE_DEBUG_SESSION",debug,4)==1&&debug[0]==L'1'){prompt(hwnd,tr(L"Startup changes are disabled in debug sessions."),L"Daste",MB_OK);return;}
 auto& startup=dk::panel::backend().startup();const auto state=startup.state();
 if(!startup.canChange(state)){prompt(hwnd,language?L"临时会话或其他配置的启动项不能在此更改。":L"Startup changes are unavailable in this session or for another profile.",L"Daste",MB_OK|MB_ICONINFORMATION);return;}
 if(state==dk::StartupState::otherOrUnavailable&&prompt(hwnd,tr(L"Remove the existing Daste startup entry? Ditto is not affected."),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
 if(startup.setEnabled(state==dk::StartupState::disabled)!=dk::StartupChange::changed)prompt(hwnd,tr(L"Could not change startup setting."),L"Daste",MB_OK|MB_ICONWARNING);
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
const wchar_t* materialName(int mode){
 const wchar_t* names[]={L"Solid",L"Mica Glass",L"Mica Alt Glass",L"Desktop Acrylic",L"Aero Glass",L"Gaussian Blur",L"Liquid Glass",L"Alpha Transparency",L"Persistent live Acrylic"};
 return tr(names[(std::max)(0,(std::min)(8,mode))]);
}
void saveAcrylicParameters(){
 dk::panel::PanelProfile::SetThemedLong(L"DasteSystemAcrylicTint",darkAppearance,systemAcrylicTint,12);
 dk::panel::PanelProfile::SetThemedLong(L"DasteSystemAcrylicLuminosity",darkAppearance,systemAcrylicLuminosity,dk::defaultAcrylicLuminosity(true)); // fallback = what dark inherits
 dk::panel::PanelProfile::SetThemedLong(L"DasteAcrylicTint",darkAppearance,acrylicTint,12);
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
void previewGlassTone(HWND hwnd,int strength){
 glassToneStrength=dk::clampGlassTone(strength);
 dk::LiquidGlass::setGlassTone(glassToneStrength,darkAppearance);
 renderer.glassTone(glassToneStrength);
 InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
}
void chooseAcrylicParameters(HWND hwnd){
 if(!materialPreference||(materialMode!=3&&materialMode!=8))return;
 if(materialMode==8){
  const auto old=dk::LiquidGlass::persistentParameters();
  dk::AcrylicTuningDialog dialog{};
  dialog.owner=hwnd;dialog.chinese=language==1;dialog.dark=darkAppearance;dialog.high=highContrast;dialog.materialMode=8;
  dialog.theme=palette;dialog.live=true;dialog.liveParameters=old;dialog.previewLive=previewPersistentGlass;
  const int oldTone=glassToneStrength;dialog.tone=oldTone;dialog.previewTone=previewGlassTone;
  busy=true;const bool ok=dialog.run();busy=false;
  if(ok){savePersistentGlassParameters(dk::LiquidGlass::persistentParameters());saveGlassTone(dialog.tone);}
  else{previewPersistentGlass(hwnd,old);previewGlassTone(hwnd,oldTone);}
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
 const int oldTone=glassToneStrength;dialog.tone=oldTone;dialog.previewTone=previewGlassTone;
 busy=true;const bool ok=dialog.run();busy=false;
 if(ok){saveAcrylicParameters();saveGlassTone(dialog.tone);}
 else{previewAcrylicParameters(hwnd,oldTint,oldLum,oldOverlay);previewGlassTone(hwnd,oldTone);}
}
void choosePopupGlassEdge(HWND hwnd){
 const int popupMode=dk::popupMaterialMode(materialPreference,materialMode);
 if(!popupMode)return;
 const auto old=dk::LiquidGlass::popupEdge();
 auto edge=old;const dk::PopupGlassEdge d{};
 dk::MaterialSliderDialog dialog{};
 dialog.title=language==1?L"\u5f39\u7a97\u73bb\u7483\u539a\u5ea6":L"Popup glass thickness";
 dialog.hint=language==1?L"\u53ea\u4f5c\u7528\u4e8e\u83dc\u5355\u548c\u5bf9\u8bdd\u6846\uff0c\u672c\u7a97\u53e3\u5b9e\u65f6\u9884\u89c8":L"Menus and dialogs only, live preview here";
 dialog.rows[0]={language==1?L"\u73bb\u7483\u539a\u5ea6":L"Glass thickness",L"px",0,16,2,d.thickness,&edge.thickness};
 dialog.rows[1]={language==1?L"\u5149\u7167\u65b9\u5411":L"Light direction",L"\u00b0",0,359,15,d.light,&edge.light};
 dialog.rows[2]={language==1?L"\u8fb9\u7f18\u9ad8\u5149":L"Edge highlight",L"%",0,200,10,d.intensity,&edge.intensity};
 dialog.firstRowGates=true; // light and highlight only matter while the edge is drawn
 dialog.owner=hwnd;dialog.chinese=language==1;dialog.dark=darkAppearance;dialog.high=highContrast;dialog.materialMode=popupMode;
 dialog.theme=palette;dialog.preview=[&edge]{dk::LiquidGlass::setPopupEdge(edge);};
 busy=true;const bool ok=dialog.run();busy=false;
 if(ok)savePopupGlassEdge(edge);else dk::LiquidGlass::setPopupEdge(old);
}
void previewGlassStyle(HWND hwnd){
 glassStyle.normalize();applyGlassStyleSetting();
 InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
}
void chooseGlassStyle(HWND hwnd){
 if(!glassStyleDrawn())return;
 const auto old=glassStyle;const dk::GlassStyleSetting d{};
 dk::MaterialSliderDialog dialog{};
 dialog.title=language==1?L"\u65b0\u6750\u8d28\u6837\u5f0f\u53c2\u6570":L"New glass style parameters";
 dialog.hint=language==1?L"0 \u8d85\u8584\uff0c33 \u8584\uff0c67 \u6807\u51c6\uff0c100 \u539a\uff0c\u5b9e\u65f6\u9884\u89c8":L"0 ultra thin, 33 thin, 67 regular, 100 thick; live preview";
 dialog.rows[0]={language==1?L"\u6750\u8d28\u539a\u5ea6":L"Material thickness",L"%",0,100,10,d.thickness,&glassStyle.thickness};
 dialog.rows[1]={language==1?L"\u5f3a\u8c03\u8272\u6d53\u5ea6":L"Accent color strength",L"%",0,100,10,d.accent,&glassStyle.accent};
 dialog.rows[2]={language==1?L"\u5361\u7247\u5e95\u8272":L"Card fill",L"%",0,100,10,d.fill,&glassStyle.fill};
 dialog.owner=hwnd;dialog.chinese=language==1;dialog.dark=darkAppearance;dialog.high=highContrast;
 dialog.materialMode=dk::popupMaterialMode(materialPreference,materialMode);dialog.theme=palette;
 dialog.preview=[hwnd]{previewGlassStyle(hwnd);};
 busy=true;const bool ok=dialog.run();busy=false;
 if(ok)saveGlassStyle();else{glassStyle=old;previewGlassStyle(hwnd);}
}
void chooseMaterial(HWND hwnd){
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(int i=0;i<=8;++i){if(i==5)continue; /* Gaussian blur is not implemented */ auto label=std::wstring(materialName(i));if(i==4)label+=L" ("+std::wstring(tr(L"Experimental system blur"))+L")";AppendMenuW(menu,MF_STRING|((materialPreference?materialMode:0)==i?MF_CHECKED:0),4200+i,label.c_str());}
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 const auto tuning=themedMaterialLabel(materialMode==8?(language==1?L"\u5e38\u9a7b\u6bdb\u73bb\u7483\u53c2\u6570...":L"Persistent glass parameters..."):tr(L"Acrylic parameters..."));
 const auto colorLabel=themedMaterialLabel(tr(L"Background color..."));
 // Only entries that change the current material are listed. The style replaces every
 // classic parameter, so one of the two parameter dialogs is shown, never both.
 const bool styleMode=materialPreference&&(materialMode==3||materialMode==8);
 if(styleMode&&!glassStyle.on)AppendMenuW(menu,MF_STRING,4212,tuning.c_str());
 if(styleMode)AppendMenuW(menu,MF_STRING|(glassStyle.on?MF_CHECKED:0),4214,themedMaterialLabel(language==1?L"\u65b0\u6750\u8d28\u6837\u5f0f":L"New glass style").c_str());
 if(styleMode&&glassStyle.on)AppendMenuW(menu,MF_STRING,4215,themedMaterialLabel(language==1?L"\u65b0\u6750\u8d28\u6837\u5f0f\u53c2\u6570...":L"New glass style parameters...").c_str());
 // Menus and dialogs only; the main panel keeps its own rim.
 if(dk::popupMaterialMode(materialPreference,materialMode))AppendMenuW(menu,MF_STRING,4213,language==1?L"\u5f39\u7a97\u73bb\u7483\u539a\u5ea6...":L"Popup glass thickness...");
 if(!glassStyleDrawn()){
  AppendMenuW(menu,MF_STRING,4210,colorLabel.c_str());
  AppendMenuW(menu,MF_STRING|(backgroundColor<0?MF_CHECKED:0),4211,tr(L"Use theme background color"));
 }
 RECT r{};GetWindowRect(hwnd,&r);busy=true;auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+180,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(id==4212){chooseAcrylicParameters(hwnd);return;}
 if(id==4213){choosePopupGlassEdge(hwnd);return;}
 if(id==4214){glassStyle.on=!glassStyle.on;saveGlassStyle();previewGlassStyle(hwnd);return;}
 if(id==4215){chooseGlassStyle(hwnd);return;}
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
   dk::panel::PanelProfile::SetThemedLong(L"DasteBackgroundColor",darkAppearance,backgroundColor,-1);applyTheme(hwnd);return;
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
 acrylicTint=value;if(!glassStyleDrawn())renderer.tint(value);InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
}
void previewStyleFill(HWND hwnd,int value){glassStyle.fill=value;previewGlassStyle(hwnd);}
void chooseOpacity(HWND hwnd){
 if(glassStyleDrawn()){ // the style replaces the panel overlay with its card fill
  const int old=glassStyle.fill;
  const auto title=themedMaterialLabel(tr(L"Background opacity"));const int value=chooseRange(hwnd,title.c_str(),old,0,100,L"%",previewStyleFill);
  previewStyleFill(hwnd,value<0?old:value);if(value>=0)saveGlassStyle();
  return;
 }
 const int old=acrylicTint;
 const auto title=themedMaterialLabel(tr(L"Background opacity"));const int value=chooseRange(hwnd,title.c_str(),old,0,100,L"%",previewOpacity);
 if(value<0){previewOpacity(hwnd,old);return;}
 previewOpacity(hwnd,value);dk::panel::PanelProfile::SetThemedLong(L"DasteAcrylicTint",darkAppearance,value,12);
}
void previewGlow(HWND hwnd,int value){
 if(glowPercent==value)return;
 glowPercent=value;InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
}
// One flat menu: the styled menu has no submenus. Grayed rows are headings.
void chooseAccent(HWND hwnd){
 HMENU menu=CreatePopupMenu();if(!menu)return;
 AppendMenuW(menu,MF_STRING|MF_GRAYED,5199,tr(L"Selection highlight"));
 for(int i=0;i<6;++i)AppendMenuW(menu,MF_STRING|(accentIndex==i?MF_CHECKED:0),5200+i,tr(accentNames[i]));
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING|MF_GRAYED,5209,tr(L"Hover highlight"));
 for(int i=0;i<7;++i)AppendMenuW(menu,MF_STRING|(hoverAccentIndex==i?MF_CHECKED:0),5210+i,tr(hoverAccentNames[i]));
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 const auto glowLabel=std::wstring(tr(L"Glow strength"))+L"  "+std::to_wstring(glowPercent)+L"%";
 AppendMenuW(menu,MF_STRING,5220,glowLabel.c_str());
 RECT r{};GetWindowRect(hwnd,&r);busy=true;
 auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+190,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);
 if(id>=5200&&id<=5205){accentIndex=static_cast<int>(id-5200);dk::panel::PanelProfile::SetProfileLong(L"DasteAccentColor",accentIndex);applyTheme(hwnd);return;}
 if(id>=5210&&id<=5216){hoverAccentIndex=static_cast<int>(id-5210);dk::panel::PanelProfile::SetProfileLong(L"DasteHoverAccent",hoverAccentIndex);InvalidateRect(hwnd,nullptr,FALSE);return;}
 if(id==5220){
   const int old=glowPercent;
   const int value=chooseRange(hwnd,tr(L"Glow strength"),old,0,200,L"%",previewGlow);
   if(value<0){previewGlow(hwnd,old);return;}
   previewGlow(hwnd,value);dk::panel::PanelProfile::SetProfileLong(L"DasteGlowPercent",value);
 }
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
 const int rows=(publicSettingsCount+3)/4;
 const float height=(std::max)(1.f,(h-top-20.f-(rows-1)*gap)/rows);
 const float x=left+(i%4)*(width+gap),y=top+(i/4)*(height+gap);
 return {x,y,x+width,y+height};
}
void selectSettingsCategory(HWND hwnd){
 if(busy||updateView)return;
 settingsIndexOpen=!settingsIndexOpen;settingsIndexSelection=settingsCategoryIndex(settingsPage);settingHover=settingTabHover=-1;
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
 if(id<=0||busy||!sameDatabase())return;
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
   const bool sound=dk::panel::PanelProfile::GetProfileLong(nativeBufferSoundKeys[i],0)!=0;
   auto label=std::wstring(tr(L"Buffer copy sound"))+L" "+std::to_wstring(i+1);
   AppendMenuW(menu,MF_STRING|(sound?MF_CHECKED:0),5900+i,label.c_str());
  }
 }
 RECT r{};GetWindowRect(hwnd,&r);busy=true;auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(id>=5800&&id<5800+count)editSecondaryKey(hwnd,{selectedGroup,static_cast<unsigned>(id-5800)});
 else if(group==1&&id>=5820&&id<5820+plainCount)editSecondaryKey(hwnd,{dk::ShortcutGroup::positionPlain,static_cast<unsigned>(id-5820)});
 else if(group==3&&id>=5900&&id<5905){
  const int idx=id-5900;
  dk::panel::PanelProfile::SetProfileLong(nativeBufferSoundKeys[idx],!dk::panel::PanelProfile::GetProfileLong(nativeBufferSoundKeys[idx],0));
 }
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
std::wstring optionText(const std::wstring& s){return s.empty()?std::wstring(tr(L"Empty")):std::wstring(s.c_str(),s.size());}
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
 const long saveDelay=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeClipboardSaveDelayMs",100);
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
  if(choice==1)key=L"DasteNativePrivacyProtection";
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
 if(settingsPage>=enginePage)return;
 if(choice==7){goSettingsPage(hwnd,systemPage);return;}
 if(settingsPage==shortcutsPage){
  switch(choice){case 0:changePrimaryHotkey(hwnd);break;case 1:selectShortcut(hwnd,0);break;case 2:selectShortcut(hwnd,1);break;case 3:editSecondaryKey(hwnd,{dk::ShortcutGroup::textOnly,0});break;case 4:selectShortcut(hwnd,2);break;case 5:selectShortcut(hwnd,3);break;}
 }
}
bool advancedToggle(int i,bool& on){
#ifdef DASTE_NATIVE_BACKEND_ONLY
 if(settingsPage==toolsPage){
  if(i!=5&&i!=6)return false;
  on=dk::panel::PanelProfile::GetProfileLong(dk::win32::tools::keys[i],i==5)!=0;return true;
 }
#endif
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
 if(settingsPage==enginePage){if(i==0){key=L"DasteNativeCaptureAllFormats";fallback=1;}if(i==1){key=L"DasteNativePrivacyProtection";fallback=0;}if(i==3){key=L"DasteNativeUpdateDescription";fallback=1;}if(i==4)key=L"DasteNativeUpdateOrderOnCopy";if(i==6)key=L"DasteNativeDragExport";}
 if(key){on=dk::panel::PanelProfile::GetProfileLong(key,fallback)!=0;return true;}
 if(settingsPage==capturePage||settingsPage==filtersPage||settingsPage==enginePage||settingsPage==pastePage)return false;
 return false;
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
         std::to_wstring(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeClipboardSaveDelayMs",100))+L" / "+
         std::to_wstring(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeCopySaveDelay",0));
 }
 if(settingsPage==enginePage&&i==2)return language?L"始终开启":L"Always on";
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
 bool on=false;if(advancedToggle(i,on))return tr(on?L"On":L"Off");
 if(i==7)return tr(L"Open basic settings");
 if(settingsPage==shortcutsPage){if(i==0)return hotkeyDisplay({dk::ShortcutGroup::primary,0});if(i==3)return hotkeyDisplay({dk::ShortcutGroup::textOnly,0});return tr(L"Configure");}
 if(settingsPage==statsPage){switch(i){case 4:try{return std::to_wstring(dk::panel::engineCompatibility().clipCount());}catch(...){return tr(L"Unavailable");}case 5:return tr(L"Reset");case 6:return L"Alpha "+std::to_wstring(dk::programVersion);}}
 return {};
}
} // namespace dk_native
