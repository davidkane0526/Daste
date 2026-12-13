// Part of EmbeddedHistory.h: settings commands and settings geometry.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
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
} // namespace dk_native
