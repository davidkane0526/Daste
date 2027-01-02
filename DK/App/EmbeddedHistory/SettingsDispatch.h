// Part of EmbeddedHistory.h: settings commands and settings geometry.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
// Animation speeds offered in Appearance > Animations, slowest first.
constexpr int animationSpeeds[]={50,75,100,150,200};
std::wstring animationSpeedName(int percent,bool menu){
 const wchar_t* zh=nullptr;const wchar_t* en=nullptr;
 switch(percent){
  case 50:zh=L"很慢";en=L"Very slow";break;
  case 75:zh=L"较慢";en=L"Slow";break;
  case 100:zh=L"标准";en=L"Normal";break;
  case 150:zh=L"较快";en=L"Fast";break;
  case 200:zh=L"很快";en=L"Very fast";break;
 }
 std::wstring factor=std::to_wstring(percent/100);
 if(percent%100){factor+=L".";factor+=std::to_wstring(percent%100/10);if(percent%10)factor+=std::to_wstring(percent%10);}
 factor+=L"\u00d7";
 if(!zh)return factor;
 std::wstring name=language?zh:en;
 return menu?name+L"  "+factor:name;
}
void setPanelDock(HWND hwnd,int dock);
void choosePanelDock(HWND hwnd);
void chooseSideWidth(HWND hwnd);
void toggleCardDensity(HWND hwnd);
const wchar_t* dockName(int dock);
void changeSetting(HWND hwnd,int choice){
 if(choice<0||choice>=settingCount()||busy||nativeSettingReadOnly(choice))return;
 if(settingsPage==mcpPage)mcpSetting(hwnd,choice);
 else if(settingsPage==iphoneSyncPage)iphoneSetting(hwnd,choice);
 else if(settingsPage==androidSyncPage)androidSetting(hwnd,choice);
 else if(settingsPage==displayPage){
  if(choice==6){
   HMENU menu=CreatePopupMenu();if(!menu)return;
   const wchar_t* labels[]={language?L"关闭 HDR":L"Off",language?L"自动（推荐）":L"Auto (recommended)",language?L"开启 / 重新尝试":L"On / retry"};
   for(int i=0;i<3;++i)AppendMenuW(menu,MF_STRING|(hdrPreference==i?MF_CHECKED:0),7250+i,labels[i]);
   RECT r{};GetWindowRect(hwnd,&r);busy=true;auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
   if(selected>=7250&&selected<=7252){hdrPreference=static_cast<int>(selected-7250);dk::panel::PanelProfile::SetProfileLong(L"DasteHdrPreference",hdrPreference);if(hdrPreference==2)renderer.requestHdr(false);renderer.requestHdr(hdrPreference!=0);refreshDisplayInfo(hwnd,true);refreshVisibleMaterial(hwnd);}
  }else if(choice==7){
   auto label=[&](int output)->const wchar_t*{return output==2?L"FP16 scRGB":output==1?L"SDR":language?L"尚无呈现记录":L"Not yet presented";};
   const auto actual=static_cast<int>(reinterpret_cast<INT_PTR>(GetPropW(hwnd,L"Daste.HdrOutput")));
   std::wstring info=std::wstring(language?L"主面板：":L"Main panel: ")+label(actual)+L"\n"+syncSettingValue(6);
   if(actual==2)info+=L"\n"+std::wstring(language?L"参考白亮度：":L"Reference white: ")+std::to_wstring(static_cast<unsigned>(renderer.hdrWhiteLevel()*.08f+.5f))+L" nit";
   info+=L"\n"+std::wstring(language?L"最近的菜单：":L"Last root menu: ")+label(dk::NativeMenu::lastRootOutput());
   info+=L"\n"+std::wstring(language?L"最近的子菜单：":L"Last submenu: ")+label(dk::NativeMenu::lastChildOutput());
   info+=L"\n"+std::wstring(language?L"最近的消息对话框：":L"Last message dialog: ")+label(dk::promptDetail::lastOutput);
   info+=language?L"\n原生编辑控件：Windows SDR（保留输入法及无障碍）\nHDR 图片独立使用 FP16；实体显示器仍需验收。":L"\nNative edit controls: Windows SDR (IME and accessibility preserved)\nHDR images use an independent FP16 path; physical display validation is still required.";
   prompt(hwnd,info.c_str(),tr(L"HDR surface details"),MB_OK);
  }
 }
 else if(settingsPage>=syncPage){syncSetupSetting(hwnd,choice);}
 else if(settingsPage>=capturePage){advancedSetting(hwnd,choice);}
 else if(settingsPage==appearancePage){
   switch(choice){
   case 0:themeMode=(themeMode+1)%3;dk::panel::PanelProfile::SetProfileLong(L"DasteAppearance",themeMode);applyTheme(hwnd);break;
   case 1:language=1-language;dk::panel::PanelProfile::SetProfileLong(L"DasteLanguage",language);updateLanguage(hwnd);break;
   case 2:{
    // Off plus five speeds; every animation reads the same scaled clock.
    HMENU menu=CreatePopupMenu();if(!menu)break;
    AppendMenuW(menu,MF_STRING|(!animationPreference?MF_CHECKED:0),7260,language?L"关闭动画":L"Animations off");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    for(int i=0;i<static_cast<int>(std::size(animationSpeeds));++i)AppendMenuW(menu,MF_STRING|(animationPreference&&animationSpeedPercent==animationSpeeds[i]?MF_CHECKED:0),7261+i,animationSpeedName(animationSpeeds[i],true).c_str());
    RECT r{};GetWindowRect(hwnd,&r);busy=true;auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
    if(selected<7260||selected>=7261+static_cast<UINT>(std::size(animationSpeeds)))break;
    const bool enable=selected!=7260;
    if(enable){animationSpeedPercent=animationSpeeds[selected-7261];dk::motion::setAnimationSpeed(animationSpeedPercent);dk::panel::PanelProfile::SetProfileLong(L"DasteAnimationSpeed",animationSpeedPercent);}
    if(enable!=animationPreference){animationPreference=enable;dk::panel::PanelProfile::SetProfileLong(L"DasteAnimations",animationPreference?1:0);}
    if(!animationPreference){resetNavigation(hwnd);resetMotion(hwnd);resetVisual(hwnd);resetHover(hwnd);if(transition.active())settleTransition(hwnd);}
    break;
   }
   case 3:chooseMaterial(hwnd);break;
   case 4:if(sideDock()){chooseSideWidth(hwnd);break;}{const int value=chooseRange(hwnd,tr(L"Panel width"),panelWidthPercent,72,100,L"%",previewPanelWidth);if(value>=0)dk::panel::PanelProfile::SetProfileLong(L"DastePanelWidth",value);break;}
   case 5:{const int values[]={2,4,8,16};cacheMiB=nextChoice(cacheMiB,values,4);dk::panel::PanelProfile::SetProfileLong(L"DasteCacheMiB",cacheMiB);renderer.cacheBudget(cacheMiB);break;}
   case 6:chooseAccent(hwnd);break;
   case 7:chooseOpacity(hwnd);break;
   }
 }else if(settingsPage==historyPage){
   if(choice<4){
    const wchar_t* keys[]={L"DasteNativeLimitEnabled",L"DasteNativeMaxEntries",L"DasteNativeExpireEnabled",L"DasteNativeRetentionDays"};
    if(choice==0||choice==2){auto on=dk::panel::PanelProfile::GetProfileLong(keys[choice],0);if(on||confirmRetention(hwnd))dk::panel::PanelProfile::SetProfileLong(keys[choice],!on);}
    else {auto v=editCoreNumber(hwnd,settingName(choice),dk::panel::PanelProfile::GetProfileLong(keys[choice],choice==1?1000:30),choice==1?1000000:36500);if(v>0&&(!dk::panel::PanelProfile::GetProfileLong(keys[choice-1],0)||confirmRetention(hwnd)))dk::panel::PanelProfile::SetProfileLong(keys[choice],v);}
    InvalidateRect(hwnd,nullptr,FALSE);return;
   }
   if(choice==5){dk::panel::services().localCaptureSettings(hwnd);if(!IsWindow(hwnd))return;}
   else if(choice==6)goSettingsPage(hwnd,capturePage);
   else if(choice==7)goSettingsPage(hwnd,statsPage);
 }else if(settingsPage==systemPage){
   if(choice==0)toggleStartup(hwnd);
   else if(choice==1){changePrimaryHotkey(hwnd);if(!IsWindow(hwnd))return;}
   else if(choice==2)toggleCapture(hwnd);
   else if(choice==3){dk::panel::services().manageLocalHistory(hwnd);}
   else if(choice==5)updateCenter(hwnd);
   else if(choice==6)dk::panel::services().openLocalImport(hwnd);
   else if(choice==7)goSettingsPage(hwnd,shortcutsPage);
   else if(choice==4){backgroundColor=-1;dk::panel::PanelProfile::SetProfileLong(L"DasteBackgroundColor",-1);themeMode=0;accentIndex=0;dk::panel::PanelProfile::SetProfileLong(L"DasteAccentColor",0);hoverAccentIndex=0;dk::panel::PanelProfile::SetProfileLong(L"DasteHoverAccent",0);glowPercent=100;dk::panel::PanelProfile::SetProfileLong(L"DasteGlowPercent",100);animationPreference=materialPreference=true;materialMode=defaultMaterial;dk::panel::PanelProfile::SetProfileLong(L"DasteMaterialMode",defaultMaterial);panelWidthPercent=100;cacheMiB=4;acrylicTint=12;systemAcrylicTint=12;systemAcrylicLuminosity=65;dk::LiquidGlass::setPersistentParameters({});resetThemeMaterial();dk::panel::PanelProfile::SetProfileLong(L"DasteAppearance",0);dk::panel::PanelProfile::SetProfileLong(L"DasteAnimations",1);animationSpeedPercent=100;dk::motion::setAnimationSpeed(100);dk::panel::PanelProfile::SetProfileLong(L"DasteAnimationSpeed",100);dk::panel::PanelProfile::SetProfileLong(L"DasteAcrylic",1);dk::panel::PanelProfile::SetProfileLong(L"DastePanelWidth",100);dk::panel::PanelProfile::SetProfileLong(L"DasteCacheMiB",4);renderer.cacheBudget(4);applyTheme(hwnd);resizePanelWidth(hwnd);}
 }else{
   if(choice==panelPositionSetting)choosePanelDock(hwnd);
   else if(sideDock()&&choice==0)chooseSideWidth(hwnd);
   else if(sideDock()&&choice==1)toggleCardDensity(hwnd);
   else if(choice==0){const int values[]={0,360,386,440,500};panelHeightDip=nextChoice(panelHeightDip,values,5);dk::panel::PanelProfile::SetProfileLong(L"DastePanelHeight",panelHeightDip);resizePanelWidth(hwnd);}
   else if(choice==1){const int value=chooseRange(hwnd,tr(L"Card width"),cardWidthDip,184,268,L"DIP",previewCardWidth);if(value>=0)dk::panel::PanelProfile::SetProfileLong(L"DasteCardWidth",value);}
   else if(choice==3){const int value=chooseRange(hwnd,tr(L"Display scaling"),uiScalePercent,80,125,L"%",previewUiScale);if(value>=0)dk::panel::PanelProfile::SetProfileLong(L"DasteUiScale",value);}
   else if(choice==5){
     layout.stackPins=!layout.stackPins;
     dk::panel::PanelProfile::SetProfileLong(L"DastePinnedStack",layout.stackPins?1:0);
     hovered=std::size_t(-1);cardActionHover=0;resetPinStack(hwnd);layout.normalize(layoutExtent(hwnd));resetMotion(hwnd);
   }
   else if(choice==6){
     HMENU menu=CreatePopupMenu();if(!menu)return;
     const bool gpu=renderDeviceGpu();
     AppendMenuW(menu,MF_STRING|(!gpu?MF_CHECKED:0),7270,language?L"自动：省内存（推荐）":L"Automatic: less memory (recommended)");
     AppendMenuW(menu,MF_STRING|(gpu?MF_CHECKED:0),7271,language?L"显卡：滚动时省处理器":L"Graphics card: less processor use");
     RECT r{};GetWindowRect(hwnd,&r);busy=true;auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
     if((selected==7270||selected==7271)&&(selected==7271)!=gpu){
       dk::panel::PanelProfile::SetProfileLong(L"DasteRenderDevice",selected==7271?1:0);
       dk::display::chooseRenderDevice(selected==7271);renderer.renderDeviceChanged();refreshVisibleMaterial(hwnd);
     }
   }
   else if(choice==2){panelWidthPercent=100;panelHeightDip=0;cardWidthDip=220;uiScalePercent=100;dk::dialogChrome::setUiScalePercent(100);layout.stackPins=true;dk::panel::PanelProfile::SetProfileLong(L"DastePinnedStack",1);resetPinStack(hwnd);dk::panel::PanelProfile::SetProfileLong(L"DasteUiScale",100);dk::panel::PanelProfile::SetProfileLong(L"DastePanelWidth",100);dk::panel::PanelProfile::SetProfileLong(L"DastePanelHeight",0);dk::panel::PanelProfile::SetProfileLong(L"DasteCardWidth",220);sideWidthDip=dk::sideWidthDefault;cardDensity=0;dk::panel::PanelProfile::SetProfileLong(L"DasteSideWidth",sideWidthDip);dk::panel::PanelProfile::SetProfileLong(L"DasteCardDensity",0);applyPanelLayout();renderer.dpi(static_cast<float>(uiDpi(hwnd)));rebuildEditFont(hwnd,GetDpiForWindow(hwnd));resizePanelWidth(hwnd);}
 }
 if(IsWindow(hwnd)){refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
}
void animateSettings(HWND hwnd){refreshDisplayInfo(hwnd,true);settingsReveal.begin(dk::motion::nowMs(),animationsAllowed(),140);if(settingsReveal.active())startVisualTimer(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
void selectSettings(HWND hwnd){
 if(transition.closing()||busy)return;
 auto savedName=dk::panel::PanelProfile::GetProfileString(L"DasteSyncDisplayName",L"");syncLocalName=savedName.c_str();
 if(!dk::core::validDeviceName(utf8(syncLocalName)))syncLocalName.clear();
 resetMotion(hwnd);resetHover(hwnd);settingsOpen=true;settingsIndexOpen=false;RemovePropW(hwnd,L"Daste.SettingsIndex");updateView=false;settingsPage=appearancePage;settingsSelection=0;refreshAccess(hwnd);animateSettings(hwnd);
 setSearchVisible(hwnd,false);SetFocus(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
}
// The side panel lists settings in one column. Its layout page starts with the
// position picker, which is the last setting everywhere else.
bool sidePickerPage(){return sideDock()&&settingsPage==layoutPage;}
int settingSlot(int i){return !sidePickerPage()?i:i==panelPositionSetting?0:i+1;}
int settingAtSlot(int slot){return !sidePickerPage()?slot:slot==0?panelPositionSetting:slot-1;}
dk::SettingsGeometry settingsGeometry(float w){
 if(sideDock())return dk::SettingsGeometry(w,static_cast<float>(uiStyle.settingsWidth),static_cast<float>(uiStyle.settingsHeight),static_cast<float>(uiStyle.settingsGap),panel?clientHeight(panel):836.f,settingCount(),true,sidePickerPage()?128.f:0.f);
 return dk::SettingsGeometry(w,static_cast<float>(uiStyle.settingsWidth),static_cast<float>(uiStyle.settingsHeight),static_cast<float>(uiStyle.settingsGap),panel?clientHeight(panel):386.f,(settingCount()+1)/2);
}
float settingInset(float w){return settingsGeometry(w).edge;}
dk::PanelRect settingRect(float w,int i){return settingsGeometry(w).tile(settingSlot(i));}
dk::PanelRect settingTab(float w,int i){return settingsGeometry(w).tab(i);}
std::wstring settingValue(int i){
 if(settingsPage==historyPage&&i<4){const wchar_t* keys[]={L"DasteNativeLimitEnabled",L"DasteNativeMaxEntries",L"DasteNativeExpireEnabled",L"DasteNativeRetentionDays"};const auto v=dk::panel::PanelProfile::GetProfileLong(keys[i],i==1?1000:i==3?30:0);return i==0||i==2?std::wstring(tr(v?L"On":L"Off")):std::to_wstring(v);}
 if(settingsPage==historyPage&&i==5)return dk::panel::services().localCaptureSummary();
 if(settingsPage==historyPage&&i==4)return language?L"收藏及置顶保留":L"Favorites and pins retained";
 if(settingsPage==systemPage&&i==6)return language?L"合并历史 / 恢复备份":L"Merge history / restore backup";
 if(settingsPage==systemPage&&i==3)return dk::panel::PanelProfile::GetDBPath();
 auto on=[](bool b){return tr(b?L"On":L"Off");};
 if(settingsPage==mcpPage)return mcpSettingValue(i);
 if(settingsPage==iphoneSyncPage)return iphoneSettingValue(i);
 if(settingsPage==androidSyncPage)return androidSettingValue(i);
 if(settingsPage>=syncPage)return syncSettingValue(i);
 if(settingsPage>=capturePage)return advancedValue(i);
 if(settingsPage==appearancePage){
   switch(i){
    case 0:return tr(themeMode==0?L"Follow system":themeMode==1?L"Light":L"Dark");
    case 1:return language?L"\u7b80\u4f53\u4e2d\u6587":L"English";
    case 2:return animationPreference?std::wstring(tr(L"On"))+L" \u00b7 "+animationSpeedName(animationSpeedPercent,false):std::wstring(tr(L"Off"));
    case 3:return std::wstring(materialName(materialPreference?materialMode:0))+((materialPreference&&!renderer.acrylicActive())?std::wstring(L" / ")+tr(L"Solid fallback"):L"");
    case 4:return sideDock()?std::to_wstring(sideWidthDip)+L" DIP":std::to_wstring(panelWidthPercent)+L"%";
    case 5:return std::to_wstring(cacheMiB)+L" MiB";
    case 6:return std::wstring(tr(accentNames[(std::max)(0,(std::min)(5,accentIndex))]))+L" \u00b7 "+tr(hoverAccentNames[(std::max)(0,(std::min)(6,hoverAccentIndex))])+L" \u00b7 "+std::to_wstring(glowPercent)+L"%";
    case 7:return std::to_wstring(glassStyleDrawn()?glassStyle.fill:acrylicTint)+L"%";
   }
 }else if(settingsPage==historyPage){
   switch(i){case 6:return tr(L"Open");case 7:return tr(L"Open");}
 }else if(settingsPage==systemPage){
   switch(i){case 0:{auto state=startupState();return state==2?tr(L"Other entry / unavailable"):on(state==1);}case 1:{const auto key=dk::panel::backend().shortcuts().binding({dk::ShortcutGroup::primary,0});if(!key.code)return tr(L"Not configured");std::wstring display=dk::panel::nativeText(key.display);display+=L" | ";if(key.report.bound()&&!(key.report.state==dk::ShortcutState::registered))display+=tr(L"Physical key priority");else if((key.report.state==dk::ShortcutState::registered))display+=language?L"\u5df2\u6ce8\u518c (Daste)":L"Registered (Daste)";else{display+=tr(L"Not registered");display+=L" ("+std::to_wstring(key.report.nativeError)+L")";}return display;}
   case 2:return dk::panel::backend().captureControl().requested()?tr(dk::panel::backend().captureControl().connected()?L"Capturing":L"Requested / connecting"):tr(L"Paused");
   case 7:return tr(L"Capture / paste / shortcuts / statistics");case 4:return tr(L"Restore visual defaults only");case 5:{auto rev=std::to_wstring(remoteHighwater);rev.insert(0,4-rev.size(),L'0');return nativeAvailable>dk::programVersion?nativeStatusText():std::to_wstring(dk::programVersion)+L" | "+remoteStatusText()+L" | a"+rev;}}
 }else{
   if(i==panelPositionSetting)return dockName(panelDock);
   if(sideDock()&&i==0)return std::to_wstring(sideWidthDip)+L" DIP";
   if(sideDock()&&i==1)return tr(cardDensity?L"Compact cards":L"Roomy cards");
   if(sideDock()&&i==5)return tr(L"Single-line rows");
   switch(i){case 0:return panelHeightDip?std::to_wstring(panelHeightDip)+L" DIP":std::wstring(tr(L"Auto: one third of screen"));case 1:return std::to_wstring(cardWidthDip)+L" DIP";case 2:return tr(L"Restore default dimensions");case 3:return std::to_wstring(uiScalePercent)+L"%";case 4:return std::to_wstring(panel?layout.visible(layoutExtent(panel)):0);case 5:return tr(layout.stackPins?L"Depth stack":L"Classic tiles");case 6:return tr(renderDeviceGpu()?L"Graphics card":L"Automatic");}
 }
 return {};
}
} // namespace dk_native
