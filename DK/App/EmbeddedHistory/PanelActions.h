// Part of EmbeddedHistory.h: theme, remote UI, updates, favorites and board edits.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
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
   publishMemoryCounters();
   SetPropW(hwnd,L"Daste.FrameRecovery",reinterpret_cast<HANDLE>(UINT_PTR(1)));
   SetPropW(hwnd,L"Daste.RenderGeneration",reinterpret_cast<HANDLE>(renderer.targetGeneration()));
   SetPropW(hwnd,L"Daste.ResizeCalls",reinterpret_cast<HANDLE>(renderer.resizeCalls()+1));
   SetPropW(hwnd,L"Daste.ResizeSkipped",reinterpret_cast<HANDLE>(renderer.resizeSkipped()+1));
   SetPropW(hwnd,L"Daste.DpiCalls",reinterpret_cast<HANDLE>(renderer.dpiCalls()+1));
   SetPropW(hwnd,L"Daste.DpiSkipped",reinterpret_cast<HANDLE>(renderer.dpiSkipped()+1));
   if(IsWindowVisible(hwnd))finishActivationSample(hwnd);
   SetPropW(hwnd,L"Daste.HdrPreference",reinterpret_cast<HANDLE>(INT_PTR(hdrPreference+1)));
   SetPropW(hwnd,L"Daste.HdrRequested",reinterpret_cast<HANDLE>(INT_PTR(renderer.hdrRequested()?2:1)));
   SetPropW(hwnd,L"Daste.HdrDisplayState",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(renderer.hdrSignal())));
   SetPropW(hwnd,L"Daste.HdrOutput",reinterpret_cast<HANDLE>(INT_PTR(renderer.hdrActive()?2:1)));
   SetPropW(hwnd,L"Daste.HdrWhiteLevel",reinterpret_cast<HANDLE>(UINT_PTR(renderer.hdrWhiteLevel()+1)));
   SetPropW(hwnd,L"Daste.HdrImageOutput",reinterpret_cast<HANDLE>(INT_PTR(renderer.hdrImagePresented()?2:1)));
   // Anonymous aggregate counts for physical acceptance (no peer IDs,
   // endpoints, invitation secrets or clipboard text).
   std::uint64_t sent=0,received=0,pending=0;
   for(const auto& worker:liveSync.workers()){sent+=worker->sent();received+=worker->received();pending+=worker->pending();}
   const auto counter=[&](const wchar_t* name,std::uint64_t n){SetPropW(hwnd,name,reinterpret_cast<HANDLE>(UINT_PTR((std::min)(n,std::uint64_t(0x7fffffff))+1)));};
   counter(L"Daste.SyncOnlineCount",liveSync.online());counter(L"Daste.SyncWorkerCount",liveSync.workers().size());
   counter(L"Daste.SyncSentCount",sent);counter(L"Daste.SyncReceivedCount",received);counter(L"Daste.SyncPendingCount",pending);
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
 if(FAILED(hr)){static unsigned presentFailures=0;if(++presentFailures<=20||presentFailures%500==0)dk::diagnostics::logf(dk::diagnostics::Level::warn,"render_present_failed","code=0x%08lx count=%u",static_cast<unsigned long>(hr),presentFailures);RemovePropW(hwnd,L"Daste.HdrDisplayState");RemovePropW(hwnd,L"Daste.HdrOutput");RemovePropW(hwnd,L"Daste.HdrImageOutput");RemovePropW(hwnd,L"Daste.HdrWhiteLevel");scheduleFrameRecovery(hwnd);}
 scheduleMaterialRetry(hwnd);
 return hr;
}
// Glass thickness of menus and dialogs (one value for both appearances).
void loadPopupGlassEdge(){
 using P=dk::panel::PanelProfile;
 const dk::PopupGlassEdge d{};dk::PopupGlassEdge e;
 e.thickness=static_cast<int>(P::GetProfileLong(L"DastePopupEdgeThickness",d.thickness));
 e.light=static_cast<int>(P::GetProfileLong(L"DastePopupEdgeLight",d.light));
 e.intensity=static_cast<int>(P::GetProfileLong(L"DastePopupEdgeIntensity",d.intensity));
 dk::LiquidGlass::setPopupEdge(e);
}
void savePopupGlassEdge(dk::PopupGlassEdge e){
 using P=dk::panel::PanelProfile;e.normalize();
 P::SetProfileLong(L"DastePopupEdgeThickness",e.thickness);
 P::SetProfileLong(L"DastePopupEdgeLight",e.light);P::SetProfileLong(L"DastePopupEdgeIntensity",e.intensity);
 dk::LiquidGlass::setPopupEdge(e);
}
// The style's colour cast uses the panel accent colour.
UINT32 glassStyleAccent(){return accentColors[(std::clamp)(static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteAccentColor",0)),0,5)];}
bool glassStyleDrawn(){return materialPreference&&glassStyle.on&&(materialMode==3||materialMode==8);}
// The style brings its own card fill, so the panel stops painting its overlay on top.
void applyGlassStyleSetting(){
 const auto accent=glassStyleAccent();
 dk::LiquidGlass::setGlassStyle(glassStyle,accent);renderer.glassStyle(glassStyle,accent);
 if(glassStyleDrawn())renderer.tintExact(0);else renderer.tint(acrylicTint);
}
void loadGlassStyle(bool dark){
 using P=dk::panel::PanelProfile;const dk::GlassStyleSetting d{};
 glassStyle.on=P::GetThemedLong(L"DasteGlassStyle",dark,0)!=0;
 glassStyle.thickness=static_cast<int>(P::GetThemedLong(L"DasteGlassStyleThickness",dark,d.thickness));
 glassStyle.accent=static_cast<int>(P::GetThemedLong(L"DasteGlassStyleAccent",dark,d.accent));
 glassStyle.fill=static_cast<int>(P::GetThemedLong(L"DasteGlassStyleFill",dark,d.fill));
 glassStyle.normalize();
 dk::LiquidGlass::setGlassStyle(glassStyle,glassStyleAccent());
}
void saveGlassStyle(){
 using P=dk::panel::PanelProfile;const dk::GlassStyleSetting d{};
 P::SetThemedLong(L"DasteGlassStyle",darkAppearance,glassStyle.on?1:0,0);
 P::SetThemedLong(L"DasteGlassStyleThickness",darkAppearance,glassStyle.thickness,d.thickness);
 P::SetThemedLong(L"DasteGlassStyleAccent",darkAppearance,glassStyle.accent,d.accent);
 P::SetThemedLong(L"DasteGlassStyleFill",darkAppearance,glassStyle.fill,d.fill);
}
void loadPersistentGlassParameters(bool dark){
 using P=dk::panel::PanelProfile;
 dk::PersistentGlassParameters p;
 p.blur=static_cast<int>(P::GetThemedLong(L"DasteLiveBlur",dark,26));
 p.tint=static_cast<int>(P::GetThemedLong(L"DasteLiveTint",dark,12));
 p.saturation=static_cast<int>(P::GetThemedLong(L"DasteLiveSaturation",dark,100));
 p.brightness=static_cast<int>(P::GetThemedLong(L"DasteLiveBrightness",dark,100));
 p.overlay=static_cast<int>(P::GetThemedLong(L"DasteAcrylicTint",dark,12));
 p.color=static_cast<int>(P::GetThemedLong(L"DasteBackgroundColor",dark,-1));
 dk::LiquidGlass::setPersistentParameters(p);
 loadPopupGlassEdge();
 glassToneStrength=dk::clampGlassTone(static_cast<int>(P::GetThemedLong(L"DasteGlassTone",dark,0)));
 dk::LiquidGlass::setGlassTone(glassToneStrength,dark);
 loadGlassStyle(dark);
}
void saveGlassTone(int strength){
 glassToneStrength=dk::clampGlassTone(strength);
 dk::panel::PanelProfile::SetThemedLong(L"DasteGlassTone",darkAppearance,glassToneStrength,0);
}
void savePersistentGlassParameters(dk::PersistentGlassParameters p){
 using P=dk::panel::PanelProfile;
 P::SetThemedLong(L"DasteLiveBlur",darkAppearance,p.blur,26);
 P::SetThemedLong(L"DasteLiveTint",darkAppearance,p.tint,12);
 P::SetThemedLong(L"DasteLiveSaturation",darkAppearance,p.saturation,100);
 P::SetThemedLong(L"DasteLiveBrightness",darkAppearance,p.brightness,100);
 P::SetThemedLong(L"DasteAcrylicTint",darkAppearance,p.overlay,12);
}
// Load the material values saved for one appearance (light or dark).
void loadThemeMaterial(bool dark){
 using P=dk::panel::PanelProfile;
 materialThemeDark=dark?1:0;
 backgroundColor=P::GetThemedLong(L"DasteBackgroundColor",dark,-1);
 acrylicTint=dk::tintPercent(static_cast<int>(P::GetThemedLong(L"DasteAcrylicTint",dark,12)));
 systemAcrylicTint=(std::max)(0,(std::min)(100,static_cast<int>(P::GetThemedLong(L"DasteSystemAcrylicTint",dark,12))));
 systemAcrylicLuminosity=(std::max)(0,(std::min)(100,static_cast<int>(P::GetThemedLong(L"DasteSystemAcrylicLuminosity",dark,dk::defaultAcrylicLuminosity(dark)))));
 loadPersistentGlassParameters(dark);
}
void resetThemeMaterial(){
 using P=dk::panel::PanelProfile;
 P::SetBothThemesLong(L"DasteLiveBlur",26);P::SetBothThemesLong(L"DasteLiveTint",12);
 P::SetBothThemesLong(L"DasteLiveSaturation",100);P::SetBothThemesLong(L"DasteLiveBrightness",100);
 P::SetBothThemesLong(L"DasteAcrylicTint",12);P::SetBothThemesLong(L"DasteBackgroundColor",-1);
 P::SetBothThemesLong(L"DasteSystemAcrylicTint",12);P::SetThemedLong(L"DasteSystemAcrylicLuminosity",false,dk::defaultAcrylicLuminosity(false),dk::defaultAcrylicLuminosity(false));P::SetThemedLong(L"DasteSystemAcrylicLuminosity",true,dk::defaultAcrylicLuminosity(true),dk::defaultAcrylicLuminosity(true));
 savePopupGlassEdge({});
 P::SetBothThemesLong(L"DasteGlassTone",0);
 const dk::GlassStyleSetting style{};
 P::SetBothThemesLong(L"DasteGlassStyle",0);P::SetBothThemesLong(L"DasteGlassStyleThickness",style.thickness);
 P::SetBothThemesLong(L"DasteGlassStyleAccent",style.accent);P::SetBothThemesLong(L"DasteGlassStyleFill",style.fill);
 materialThemeDark=-1;
}
std::wstring themedMaterialLabel(std::wstring label){
 const bool dots=label.size()>=3&&label.compare(label.size()-3,3,L"...")==0;
 if(dots)label.resize(label.size()-3);
 label+=language==1?(darkAppearance?L"\uff08\u6df1\u8272\u6a21\u5f0f\uff09":L"\uff08\u6d45\u8272\u6a21\u5f0f\uff09"):(darkAppearance?L" (dark mode)":L" (light mode)");
 if(dots)label+=L"...";
 return label;
}
UINT32 hoverHighlight(){
 if(highContrast)return palette.muted;
 if(hoverAccentIndex<=0)return darkAppearance?0xffffffu:palette.muted;
 return accentColors[(std::min)(5,hoverAccentIndex-1)];
}
float glowScale(){return static_cast<float>((std::max)(0,(std::min)(200,glowPercent)))/100.f;}
void applyTheme(HWND hwnd){
 HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
 bool high=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON);highContrast=high;
 darkAppearance=themeMode==2||(themeMode==0&&dk::panel::services().darkSystem());palette=darkAppearance?uiStyle.dark:uiStyle.light;
 if(materialThemeDark!=(darkAppearance?1:0))loadThemeMaterial(darkAppearance);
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
 applyGlassStyleSetting();
 renderer.acrylicParameters(backgroundColor<0?palette.bg:static_cast<UINT32>(backgroundColor),systemAcrylicTint,systemAcrylicLuminosity);
 renderer.glassTone(glassToneStrength);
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
   if(!dk::panel::services().allowsPersistentNativeSync()){prompt(hwnd,L"Review profiles cannot update the installed application.",L"Daste",MB_OK);return;}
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
} // namespace dk_native
