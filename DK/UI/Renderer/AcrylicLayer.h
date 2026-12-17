#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d2d1_1.h>
#include <d2d1_1helper.h>
#include <dcomp.h>
#include "LiquidGlass.h"
#include "LiveGlassAlpha.h"
#include "NativeAcrylicBridge.h"
#include "MaterialEngine.h"
#include "CompositionSurface.h"
#include "HdrFrame.h"
#include "../../Models/HistoryPresentation.h"
#include <wrl/client.h>
#include <algorithm>
#include <vector>
#include <cmath>
#pragma comment(lib,"dwmapi.lib")
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"dxgi.lib")
#pragma comment(lib,"dcomp.lib")
#pragma comment(lib,"d2d1.lib")
#pragma comment(lib,"advapi32.lib")
namespace dk {
class AcrylicLayer {
 template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
 LiquidGlass lens_;
 NativeAcrylicBridge native_;
 dk::material::MaterialSession nativeSession_;
 enum class MaterialCandidate{Sdk=0,Dwm=1,Composition=2};
 static MaterialCandidate materialCandidate() noexcept {
  wchar_t buf[32]{};
  const DWORD n=GetEnvironmentVariableW(L"DASTE_MATERIAL_CANDIDATE",buf,32);
  if(n>0&&n<32){
   if(_wcsicmp(buf,L"dwm")==0)return MaterialCandidate::Dwm;
   if(_wcsicmp(buf,L"composition")==0)return MaterialCandidate::Composition;
  }
  return MaterialCandidate::Sdk;
 }
 static dk::material::MaterialKind materialKindFor(int mode) noexcept {
  using dk::material::MaterialKind;
  switch(mode){
   case 1:return MaterialKind::Mica;
   case 2:return MaterialKind::MicaAlt;
   case 3:return MaterialKind::DesktopAcrylic;
   case 4:return MaterialKind::Aero;
   case 6:return MaterialKind::LiquidGlass;
   case 7:return MaterialKind::AlphaTransparency;
   case 8:return MaterialKind::PersistentAcrylic;
   default:return MaterialKind::Solid;
  }
 }
 dk::material::GlassParamsV1 makeNativeSessionParams(bool dark) const noexcept {
  dk::material::GlassParamsV1 gp{};
  gp.rgb=nativeRgb_;
  gp.tint=static_cast<float>(nativeTint_);
  gp.systemLuminosity=static_cast<float>(nativeLuminosity_);
  gp.overlay=0.f;
  gp.cornerRadiusDip=mainPanel_?static_cast<float>(dk::mainPanelCornerDip):8.f;
  gp.blendPolicy=dk::material::BlendPolicy::DasteMultiLayer;
  gp.flags=dark?dk::material::kGlassFlagDark:dk::material::kGlassFlagNone;
  return gp;
 }
 void writeSessionDiagnostics(int requestedMode,const dk::material::MaterialResult& res) const noexcept {
  if(!hwnd_)return;
  SetPropW(hwnd_,L"Daste.MaterialRequestedMode",reinterpret_cast<HANDLE>(INT_PTR(requestedMode)));
  SetPropW(hwnd_,L"Daste.MaterialBackend",reinterpret_cast<HANDLE>(INT_PTR(static_cast<int>(res.actual))));
  SetPropW(hwnd_,L"Daste.MaterialFallbackReason",reinterpret_cast<HANDLE>(UINT_PTR(res.fallbackReason)));
  SetPropW(hwnd_,L"Daste.MaterialHResult",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT32>(res.hresult))));
  SetPropW(hwnd_,L"Daste.BackdropState",reinterpret_cast<HANDLE>(UINT_PTR(res.state)));
 }
 bool compositionAcrylicActive()const{return nativeComposing_&&nativeSession_.active();}
 bool dwmSessionActive()const{return !nativeComposing_&&nativeSession_.active();}
 bool nativeWanted_=false;UINT32 nativeRgb_=0xf4f7fa;int nativeTint_=12,nativeLuminosity_=65;
 bool nativeDark_=true;int nativeRequestedMode_=0;bool nativeComposing_=false;
 HWND hwnd_=nullptr;bool accent_=false;bool alphaProbeDone_=false;bool mainPanel_=false;
 Ptr<ID3D11Device> d3d_;
 Ptr<ID2D1Factory1> factory_;
 Ptr<ID2D1Device> device_;
 Ptr<ID2D1DeviceContext> context_;
 Ptr<ID2D1Bitmap1> surface_;
 display::HdrFrame hdrFrame_;
 struct HdrImageEntry{
  Ptr<ID2D1Bitmap1> bitmap;
  std::shared_ptr<const std::vector<std::uint16_t>> source;
  D2D1_RECT_F rect{};
  bool pending=false;
 };
 std::vector<HdrImageEntry> hdrImages_;
 bool hdrImagePresented_=false;
 display::SurfaceEncoding encoding_=display::SurfaceEncoding::Bgra8;
 std::uint32_t whiteLevel_=0;
 Ptr<IDXGISwapChain1> swap_;
 Ptr<IDCompositionDevice> composition_;
 Ptr<IDCompositionTarget> compositionTarget_;
 Ptr<IDCompositionVisual> visual_;
 static bool accentBlur(HWND hwnd,int state,bool dark=false){struct Policy{int state,flags;DWORD color;int animation;};struct Data{int attribute;void* data;SIZE_T size;};using Fn=BOOL(WINAPI*)(HWND,Data*);auto fn=reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetWindowCompositionAttribute"));Policy policy{state,0,dark?0xA010141Cu:0x22f4f7fau,0};Data data{19,&policy,sizeof(policy)};return fn&&fn(hwnd,&data);}
 static void redirect(HWND hwnd,bool composition,bool layered=false){
   const auto style=GetWindowLongPtrW(hwnd,GWL_EXSTYLE);
   auto next=style;
   if(composition){
     next|=WS_EX_NOREDIRECTIONBITMAP;
     if(layered)next|=WS_EX_LAYERED;
     else next&=~LONG_PTR(WS_EX_LAYERED);
   }else next&=~LONG_PTR(WS_EX_NOREDIRECTIONBITMAP|WS_EX_LAYERED);
   if(style!=next)SetWindowLongPtrW(hwnd,GWL_EXSTYLE,next);
   if(composition&&layered){
     const BOOL ok=SetLayeredWindowAttributes(hwnd,0,255,LWA_ALPHA);
     SetPropW(hwnd,L"Daste.LensLayeredAlpha",reinterpret_cast<HANDLE>(UINT_PTR(ok?S_OK:HRESULT_FROM_WIN32(GetLastError()))));
   }
   if(style!=next||composition)SetWindowPos(hwnd,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
 }
public:
 ~AcrylicLayer(){reset();}
 static bool allowed(){
  BOOL composition=FALSE;HIGHCONTRASTW high{};high.cbSize=sizeof(high);
  DWORD value=1,size=sizeof(value);
  const LONG transparency=RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"EnableTransparency",RRF_RT_REG_DWORD,nullptr,&value,&size);
  const bool transparencyEnabled=transparency==ERROR_SUCCESS?value!=0:(transparency==ERROR_FILE_NOT_FOUND||transparency==ERROR_PATH_NOT_FOUND);
  return SUCCEEDED(DwmIsCompositionEnabled(&composition))&&composition&&transparencyEnabled&&
    !(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(high),&high,0)&&(high.dwFlags&HCF_HIGHCONTRASTON));
 }
 bool refracting()const{return lens_.refracting()||compositionAcrylicActive();}
 bool panelContour()const{return mainPanel_&&refracting();}
 float panelRadiusPx()const{return panelContour()?float(mainPanelCornerPx(hwnd_)):0.f;}
 bool nativeAcrylicActive()const{return native_.mode()==3||compositionAcrylicActive();}
 bool nativeParameters(UINT32 rgb,int tint,int luminosity){
  const bool changed=!nativeWanted_||nativeRgb_!=rgb||nativeTint_!=tint||nativeLuminosity_!=luminosity;
  nativeWanted_=true;nativeRgb_=rgb;nativeTint_=tint;nativeLuminosity_=luminosity;
  bool ok=true;
  if(changed&&native_.active())ok=native_.update(rgb,tint,luminosity);
  if(changed&&nativeSession_.active())ok=nativeSession_.update(makeNativeSessionParams(nativeDark_))&&ok;
  return ok;
 }
 void visible(bool value){lens_.visible(value);if(compositionAcrylicActive())nativeSession_.setVisible(value);}
 void reset(){
  lens_.reset();
  native_.reset();
  nativeSession_.detach();
  nativeComposing_=false;nativeRequestedMode_=0;
  if(hwnd_){RemovePropW(hwnd_,L"Daste.AcrylicBackend");RemovePropW(hwnd_,L"Daste.PanelCornerAA");RemovePropW(hwnd_,L"Daste.PanelCornerTipAlpha");RemovePropW(hwnd_,L"Daste.LensBackbufferBGRA");RemovePropW(hwnd_,L"Daste.LensBackbufferAlpha");RemovePropW(hwnd_,L"Daste.LensBackbufferFP16");RemovePropW(hwnd_,L"Daste.MaterialBackend");RemovePropW(hwnd_,L"Daste.MaterialRequestedMode");RemovePropW(hwnd_,L"Daste.MaterialFallbackReason");RemovePropW(hwnd_,L"Daste.MaterialHResult");}
  alphaProbeDone_=false;
  if(context_)context_->SetTarget(nullptr);
  clearHdrImage();hdrFrame_.reset();surface_.Reset();context_.Reset();encoding_=display::SurfaceEncoding::Bgra8;whiteLevel_=0;
  if(compositionTarget_)compositionTarget_->SetRoot(nullptr);
  if(composition_&&SUCCEEDED(composition_->Commit()))composition_->WaitForCommitCompletion();
  visual_.Reset();compositionTarget_.Reset();composition_.Reset();swap_.Reset();device_.Reset();factory_.Reset();d3d_.Reset();
  if(hwnd_&&IsWindow(hwnd_)){
   if(accent_)accentBlur(hwnd_,0,false);
   liveGlassAlpha::disable(hwnd_);
   DWORD none=1;DwmSetWindowAttribute(hwnd_,38,&none,sizeof(none));
   MARGINS margins{};DwmExtendFrameIntoClientArea(hwnd_,&margins);
   redirect(hwnd_,false);
  }
  hwnd_=nullptr;accent_=false;mainPanel_=false;
 }
 ID2D1DeviceContext* context()const{return context_.Get();}
 bool hdrActive()const noexcept{return encoding_==display::SurfaceEncoding::ScRgbFloat16&&hdrFrame_.active();}
 std::uint32_t hdrWhiteLevel()const noexcept{return hdrActive()?whiteLevel_:0;}
 void clearHdrImage()noexcept{hdrImages_.clear();hdrImagePresented_=false;}
 void beginHdrImageFrame()noexcept{for(auto& entry:hdrImages_)entry.pending=false;hdrImagePresented_=false;}
 bool hdrImagePresented()const noexcept{return hdrImagePresented_;}
 bool queueHdrImage(const Thumbnail& image,const D2D1_RECT_F& rect){
  if(!hdrActive()||!image.hdrPixels||!image.hdrWidth||!image.hdrHeight||image.hdrWidth>1024||image.hdrHeight>1024||
    image.hdrPixels->size()!=std::size_t(image.hdrWidth)*image.hdrHeight*4||rect.right<=rect.left||rect.bottom<=rect.top)return false;
  auto overlaps=[](const D2D1_RECT_F& a,const D2D1_RECT_F& b){return a.left<b.right&&a.right>b.left&&a.top<b.bottom&&a.bottom>b.top;};
  for(const auto& entry:hdrImages_)if(entry.pending&&overlaps(entry.rect,rect))return false;
  for(auto& entry:hdrImages_)if(!entry.pending&&entry.source==image.hdrPixels){entry.pending=true;entry.rect=rect;return true;}
  // Hard cap for cached CPU + GPU HDR images; evict only unused entries.
  constexpr std::size_t budget=12u*1024u*1024u;
  const auto bytes=image.hdrPixels->size()*sizeof(std::uint16_t);
  auto total=[&]{std::size_t n=0;for(const auto& entry:hdrImages_)n+=entry.source->size()*sizeof(std::uint16_t);return n;};
  while(hdrImages_.size()>=16||total()+bytes>budget){
   auto old=std::find_if(hdrImages_.begin(),hdrImages_.end(),[](const auto& v){return !v.pending;});
   if(old==hdrImages_.end())return false;hdrImages_.erase(old);
  }
  try{
   HdrImageEntry entry;Ptr<ID2D1ColorContext> color;
   if(FAILED(context_->CreateColorContext(D2D1_COLOR_SPACE_SCRGB,nullptr,0,color.GetAddressOf())))return false;
   auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,D2D1::PixelFormat(DXGI_FORMAT_R16G16B16A16_FLOAT,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96,color.Get());
   if(FAILED(context_->CreateBitmap(D2D1::SizeU(image.hdrWidth,image.hdrHeight),image.hdrPixels->data(),image.hdrWidth*8,&props,entry.bitmap.GetAddressOf())))return false;
   entry.source=image.hdrPixels;entry.rect=rect;entry.pending=true;hdrImages_.push_back(std::move(entry));return true;
  }catch(...){return false;}
 }
 void syncBackdrop(){lens_.sync();if(nativeSession_.active())nativeSession_.sync();}
 bool backdrop(bool dark,int mode){
  if(!hwnd_)return false;
  nativeDark_=dark;nativeRequestedMode_=mode;
  if(mode!=6&&mode!=8)lens_.reset();
  const auto candidate=materialCandidate();
  if(candidate!=MaterialCandidate::Sdk&&(mode==1||mode==2||mode==3||mode==4)){
   native_.reset();
   if(accent_){accentBlur(hwnd_,0);accent_=false;}
   const bool wantComposition=(candidate==MaterialCandidate::Composition&&mode==3);
   if(nativeSession_.active()&&(nativeSession_.queryResult().requested!=materialKindFor(mode)||nativeComposing_!=wantComposition)){
    nativeSession_.detach();nativeComposing_=false;
   }
   if(nativeSession_.active()){
    const bool updated=nativeSession_.update(makeNativeSessionParams(dark));
    writeSessionDiagnostics(mode,nativeSession_.queryResult());
    return updated;
   }
   if(wantComposition){
    BOOL darkMode=dark;DwmSetWindowAttribute(hwnd_,20,&darkMode,sizeof(darkMode));
    DWORD none=1;DwmSetWindowAttribute(hwnd_,38,&none,sizeof(none));
    MARGINS frame{};DwmExtendFrameIntoClientArea(hwnd_,&frame);
    redirect(hwnd_,false,false);
    if(!liveGlassAlpha::enable(hwnd_))return false;
    dk::material::EngineOptions opts{};
    opts.acrylicStrategy=dk::material::DesktopAcrylicStrategy::CalibratedComposition;
    opts.manageDwmFrame=true;
    const auto role=mainPanel_?dk::material::SurfaceRole::MainPanel:dk::material::SurfaceRole::Other;
    const bool ok=nativeSession_.attach(reinterpret_cast<std::uintptr_t>(hwnd_),role,materialKindFor(mode),makeNativeSessionParams(dark),opts);
    const auto res=nativeSession_.queryResult();
    nativeComposing_=ok&&(res.actual==dk::material::Backend::CompositionGlass);
    writeSessionDiagnostics(mode,res);
    if(!ok)return false;
    const INT_PTR backendTag=nativeComposing_?4:((res.actual==dk::material::Backend::DwmSystem)?2:3);
    SetPropW(hwnd_,L"Daste.AcrylicBackend",reinterpret_cast<HANDLE>(backendTag));
    if(!nativeComposing_){
     liveGlassAlpha::disable(hwnd_);
     redirect(hwnd_,true,false);
     return true;
    }
    if(context_){nativeSession_.setVisible(true);InvalidateRect(hwnd_,nullptr,TRUE);}
    return true;
   }
   redirect(hwnd_,true,false);
   dk::material::EngineOptions opts{};
   opts.acrylicStrategy=dk::material::DesktopAcrylicStrategy::DwmTransient;
   opts.manageDwmFrame=true;
   const auto role=mainPanel_?dk::material::SurfaceRole::MainPanel:dk::material::SurfaceRole::Other;
   const bool ok=nativeSession_.attach(reinterpret_cast<std::uintptr_t>(hwnd_),role,materialKindFor(mode),makeNativeSessionParams(dark),opts);
   nativeComposing_=false;
   const auto res=nativeSession_.queryResult();
   writeSessionDiagnostics(mode,res);
   if(!ok)return false;
   if(mode==3){
    const INT_PTR backendTag=(res.actual==dk::material::Backend::DwmSystem)?2:3;
    SetPropW(hwnd_,L"Daste.AcrylicBackend",reinterpret_cast<HANDLE>(backendTag));
   }
   return true;
  }
  if(nativeSession_.active()){nativeSession_.detach();nativeComposing_=false;}
  const int nativeMode=mode==1||mode==2?mode:mode==3&&nativeWanted_?3:0;
  if(native_.active()&&native_.mode()!=nativeMode)native_.reset();
  BOOL darkMode=dark;DwmSetWindowAttribute(hwnd_,20,&darkMode,sizeof(darkMode));
  if(accent_){accentBlur(hwnd_,0);accent_=false;}
  DWORD none=1;
  DwmSetWindowAttribute(hwnd_,38,&none,sizeof(none));
  if(nativeMode){
   if(native_.active()&&native_.update(nativeRgb_,nativeTint_,nativeLuminosity_,dark))return true;
   redirect(hwnd_,true,false);
   if(native_.start(hwnd_,nativeRgb_,nativeTint_,nativeLuminosity_,nativeMode,dark)){
    SetPropW(hwnd_,L"Daste.MaterialRequestedMode",reinterpret_cast<HANDLE>(INT_PTR(mode)));
    SetPropW(hwnd_,L"Daste.MaterialBackend",reinterpret_cast<HANDLE>(INT_PTR(static_cast<int>(dk::material::Backend::LegacyAppSdk))));
    if(mode==3)SetPropW(hwnd_,L"Daste.AcrylicBackend",reinterpret_cast<HANDLE>(INT_PTR(1)));
    return true;
   }
   // Preserve the previous redirection policy for DWM Mica fallback.
   redirect(hwnd_,mode==1||mode==2,false);
  }
  if(mode==7){
   SetPropW(hwnd_,L"Daste.MaterialRequestedMode",reinterpret_cast<HANDLE>(INT_PTR(mode)));
   SetPropW(hwnd_,L"Daste.MaterialBackend",reinterpret_cast<HANDLE>(INT_PTR(static_cast<int>(dk::material::Backend::AlphaSurface))));
   return true;
  }
  if(mode==6||mode==8){
   if(!liveGlassAlpha::enable(hwnd_))return false;
   if(mode==8){
    // This is the same persistent scene in foreground and background.
    // No SDK backdrop controller or Accent policy participates.
    lens_.reset();
    lens_.attach(hwnd_,26.f,nativeRgb_,dark?12:10,false,mainPanel_);
    if(!lens_.refracting()||!GetPropW(hwnd_,L"Daste.LiveBlurValue"))return false;
   }else lens_.attach(hwnd_,0.f,0,0,false,mainPanel_);
   if(!lens_.refracting())return false;
   SetPropW(hwnd_,L"Daste.MaterialRequestedMode",reinterpret_cast<HANDLE>(INT_PTR(mode)));
   SetPropW(hwnd_,L"Daste.MaterialBackend",reinterpret_cast<HANDLE>(INT_PTR(static_cast<int>(mode==8?dk::material::Backend::CompositionGlass:dk::material::Backend::OpticalGlass))));
   // A new scene starts hidden. start() shows it once the surface exists;
   // a theme change rebuilds it in place on a live surface, so show it now
   // (otherwise the material stays missing until the panel is hidden and shown).
   if(context_)lens_.visible(true);
   InvalidateRect(hwnd_,nullptr,TRUE);
   return true;
  }
  MARGINS frame{};
  DwmExtendFrameIntoClientArea(hwnd_,&frame);
  if(mode==4){
    accent_=accentBlur(hwnd_,3,dark);
    if(accent_){
     SetPropW(hwnd_,L"Daste.MaterialRequestedMode",reinterpret_cast<HANDLE>(INT_PTR(mode)));
     SetPropW(hwnd_,L"Daste.MaterialBackend",reinterpret_cast<HANDLE>(INT_PTR(static_cast<int>(dk::material::Backend::LegacyAccent))));
     return true;
    }
  }
  DWORD type=mode==1?2:mode==2?4:3;
  frame={-1,-1,-1,-1};
  if(SUCCEEDED(DwmSetWindowAttribute(hwnd_,38,&type,sizeof(type)))&&
     SUCCEEDED(DwmExtendFrameIntoClientArea(hwnd_,&frame))){
    SetPropW(hwnd_,L"Daste.MaterialRequestedMode",reinterpret_cast<HANDLE>(INT_PTR(mode)));
    SetPropW(hwnd_,L"Daste.MaterialBackend",reinterpret_cast<HANDLE>(INT_PTR(static_cast<int>(dk::material::Backend::DwmSystem))));
    if(mode==3)SetPropW(hwnd_,L"Daste.AcrylicBackend",reinterpret_cast<HANDLE>(INT_PTR(2)));
    return true;
  }
  accent_=accentBlur(hwnd_,4,dark);
  if(accent_){
   SetPropW(hwnd_,L"Daste.MaterialRequestedMode",reinterpret_cast<HANDLE>(INT_PTR(mode)));
   SetPropW(hwnd_,L"Daste.MaterialBackend",reinterpret_cast<HANDLE>(INT_PTR(static_cast<int>(dk::material::Backend::LegacyAccent))));
   if(mode==3)SetPropW(hwnd_,L"Daste.AcrylicBackend",reinterpret_cast<HANDLE>(INT_PTR(3)));
  }
  return accent_;
 }
 bool start(HWND hwnd,UINT width,UINT height,float dpi,bool dark,int mode=3,bool topmost=true,bool mainPanel=false,std::uint32_t hdrWhiteLevel=0){
  reset();if(!width||!height||mode==0||mode==5||!allowed())return false;
  hwnd_=hwnd;mainPanel_=mainPanel;
  // Opt-in only for alpha transparency or persistent live glass main panel.
  if(hdrWhiteLevel){if(!display::hdrMaterial(mode)||!display::validWhiteLevel(hdrWhiteLevel)){reset();return false;}
   encoding_=display::SurfaceEncoding::ScRgbFloat16;whiteLevel_=hdrWhiteLevel;
  }
  // Desktop Acrylic extends the DWM frame into the redirection surface.
  // Liquid Glass also needs that surface for its per-pixel alpha policy.
  redirect(hwnd,mode!=3&&mode!=6&&mode!=8,false);
  if(!backdrop(dark,mode)){reset();return false;}
  auto fail=[&](){reset();return false;};
  if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,d3d_.GetAddressOf(),nullptr,nullptr))&&
     FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,d3d_.GetAddressOf(),nullptr,nullptr)))return fail();
  // Rendering is event-driven on hardware and WARP alike.
  Ptr<IDXGIDevice> dxgi;Ptr<IDXGIAdapter> adapter;Ptr<IDXGIFactory2> dxFactory;
  if(FAILED(d3d_.As(&dxgi))||FAILED(dxgi->GetAdapter(adapter.GetAddressOf()))||FAILED(adapter->GetParent(IID_PPV_ARGS(dxFactory.GetAddressOf()))))return fail();
  if(FAILED(display::createCompositionSwapChain(dxFactory.Get(),d3d_.Get(),width,height,encoding_,swap_)))return fail();
  if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory_.GetAddressOf()))||
     FAILED(factory_->CreateDevice(dxgi.Get(),device_.GetAddressOf()))||
     FAILED(device_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,context_.GetAddressOf())))return fail();
  if(FAILED(display::bindCompositionTarget(context_.Get(),swap_.Get(),encoding_,dpi,surface_)))return fail();
  if(whiteLevel_&&FAILED(hdrFrame_.start(context_.Get(),d3d_.Get(),surface_.Get(),width,height,dpi,whiteLevel_)))return fail();
  if(FAILED(DCompositionCreateDevice(dxgi.Get(),IID_PPV_ARGS(composition_.GetAddressOf())))||
     FAILED(composition_->CreateTargetForHwnd(hwnd,(topmost||native_.active()||dwmSessionActive())?TRUE:FALSE,compositionTarget_.GetAddressOf()))||
     FAILED(composition_->CreateVisual(visual_.GetAddressOf()))||
     FAILED(visual_->SetContent(swap_.Get()))||FAILED(compositionTarget_->SetRoot(visual_.Get()))||FAILED(composition_->Commit()))return fail();
  if(mode==6||mode==8)lens_.visible(true);
  if(compositionAcrylicActive())nativeSession_.setVisible(true);
  return true;
 }
 bool resize(UINT width,UINT height,float dpi){
  if(!context_||!swap_||!width||!height)return false;
  context_->SetTarget(nullptr);clearHdrImage();hdrFrame_.reset();
  if(FAILED(display::resizeCompositionTarget(context_.Get(),swap_.Get(),width,height,encoding_,dpi,surface_)))return false;
  if(whiteLevel_&&FAILED(hdrFrame_.start(context_.Get(),d3d_.Get(),surface_.Get(),width,height,dpi,whiteLevel_)))return false;
  if(whiteLevel_)alphaProbeDone_=false;
  lens_.resize(width,height,GetDpiForWindow(hwnd_));
  if(nativeSession_.active())nativeSession_.resize(width,height,GetDpiForWindow(hwnd_));
  return true;
 }
 void probeGlassBackbufferAlpha() noexcept {
  if(alphaProbeDone_||!refracting()||!swap_||!d3d_||!context_||!surface_||!hwnd_)return;
  alphaProbeDone_=true;
  Ptr<ID2D1Image> previousTarget;context_->GetTarget(previousTarget.GetAddressOf());
  context_->SetTarget(nullptr);
  UINT32 packed=0;UINT alpha=0;bool fp16=false;
  do {
   Ptr<ID3D11Texture2D> source;
   if(FAILED(swap_->GetBuffer(0,IID_PPV_ARGS(source.GetAddressOf()))))break;
   D3D11_TEXTURE2D_DESC desc{};source->GetDesc(&desc);
   fp16=desc.Format==DXGI_FORMAT_R16G16B16A16_FLOAT;
   if((!fp16&&desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM)||desc.Width<=30||desc.Height<=64||desc.SampleDesc.Count!=1)break;
   desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.MiscFlags=0;
   Ptr<ID3D11Texture2D> staging;
   if(FAILED(d3d_->CreateTexture2D(&desc,nullptr,staging.GetAddressOf())))break;
   Ptr<ID3D11DeviceContext> immediate;d3d_->GetImmediateContext(immediate.GetAddressOf());
   if(!immediate)break;
   immediate->CopyResource(staging.Get(),source.Get());
   D3D11_MAPPED_SUBRESOURCE mapped{};
   if(FAILED(immediate->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)))break;
   auto at=[&](UINT x,UINT y){
    const auto* pixel=static_cast<const BYTE*>(mapped.pData)+UINT64(y)*mapped.RowPitch+UINT64(x)*(fp16?8:4);
    if(!fp16)return UINT(pixel[3]);
    const UINT half=UINT(pixel[6])|(UINT(pixel[7])<<8),exp=(half>>10)&31,mantissa=half&1023;
    if((half&0x8000u)||exp==31)return 0u;
    const float value=exp?std::ldexp(1.f+mantissa/1024.f,int(exp)-15):std::ldexp(mantissa/1024.f,-14);
    return UINT((std::min)(1.f,value)*255.f+.5f);
   };
   alpha=at(30,64);
   if(!fp16){const auto* pixel=static_cast<const BYTE*>(mapped.pData)+UINT64(64)*mapped.RowPitch+UINT64(30)*4;
    packed=UINT32(pixel[0])|(UINT32(pixel[1])<<8)|(UINT32(pixel[2])<<16)|(UINT32(pixel[3])<<24);
   }
   if(panelContour()){
    const UINT r=(std::min)({UINT(panelRadiusPx()),desc.Width/2,desc.Height/2});
    UINT partial=0,tip=0;
    if(r>=2){
     for(UINT corner=0;corner<4;++corner){
      auto sample=[&](UINT x,UINT y){return at(corner&1?desc.Width-1-x:x,corner&2?desc.Height-1-y:y);};
      tip=(std::max)(tip,sample(0,0));
      for(UINT y=0;y<r;++y)for(UINT x=0;x<r;++x){
       const float dx=float(r)-float(x)-.5f,dy=float(r)-float(y)-.5f;
       if(std::abs(std::sqrt(dx*dx+dy*dy)-float(r))>1.1f)continue;
       const UINT a=sample(x,y);
       if(a>0&&a<alpha)++partial;
      }
     }
    }
    SetPropW(hwnd_,L"Daste.PanelCornerAA",reinterpret_cast<HANDLE>(UINT_PTR(partial+1)));
    SetPropW(hwnd_,L"Daste.PanelCornerTipAlpha",reinterpret_cast<HANDLE>(UINT_PTR(tip+1)));
   }
   immediate->Unmap(staging.Get(),0);
  } while(false);
  context_->SetTarget(previousTarget.Get());
  if(alpha){
   if(fp16){RemovePropW(hwnd_,L"Daste.LensBackbufferBGRA");SetPropW(hwnd_,L"Daste.LensBackbufferFP16",reinterpret_cast<HANDLE>(UINT_PTR(1)));}
   else{RemovePropW(hwnd_,L"Daste.LensBackbufferFP16");SetPropW(hwnd_,L"Daste.LensBackbufferBGRA",reinterpret_cast<HANDLE>(UINT_PTR(packed)));}
   SetPropW(hwnd_,L"Daste.LensBackbufferAlpha",reinterpret_cast<HANDLE>(UINT_PTR(alpha)));
  }
 }
 HRESULT present(){
  hdrImagePresented_=false;if(!swap_)return E_FAIL;
  if(whiteLevel_){
   auto hr=hdrFrame_.compose(context_.Get(),surface_.Get());if(FAILED(hr))return hr;
   for(const auto& entry:hdrImages_)if(entry.pending){hr=hdrFrame_.overlayImage(context_.Get(),surface_.Get(),entry.bitmap.Get(),entry.rect);if(FAILED(hr))return hr;}
   hdrImages_.erase(std::remove_if(hdrImages_.begin(),hdrImages_.end(),[](const auto& entry){return !entry.pending;}),hdrImages_.end());
  }
  probeGlassBackbufferAlpha();syncBackdrop();const auto hr=swap_->Present(1,0);
  hdrImagePresented_=SUCCEEDED(hr)&&!hdrImages_.empty()&&hdrActive();return hr;
 }
};
}
