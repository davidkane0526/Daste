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
#include <wrl/client.h>
#include <algorithm>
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
 bool nativeWanted_=false;UINT32 nativeRgb_=0xf4f7fa;int nativeTint_=12,nativeLuminosity_=65;
 HWND hwnd_=nullptr;bool accent_=false;bool alphaProbeDone_=false;bool mainPanel_=false;
 Ptr<ID3D11Device> d3d_;
 Ptr<ID2D1Factory1> factory_;
 Ptr<ID2D1Device> device_;
 Ptr<ID2D1DeviceContext> context_;
 Ptr<ID2D1Bitmap1> surface_;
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
 bool refracting()const{return lens_.refracting();}
 bool panelContour()const{return mainPanel_&&lens_.refracting();}
 float panelRadiusPx()const{return panelContour()?float(mainPanelCornerPx(hwnd_)):0.f;}
 bool nativeAcrylicActive()const{return native_.mode()==3;}
 bool nativeParameters(UINT32 rgb,int tint,int luminosity){
  const bool changed=!nativeWanted_||nativeRgb_!=rgb||nativeTint_!=tint||nativeLuminosity_!=luminosity;
  nativeWanted_=true;nativeRgb_=rgb;nativeTint_=tint;nativeLuminosity_=luminosity;
  return !changed||!native_.active()||native_.update(rgb,tint,luminosity);
 }
 void visible(bool value){lens_.visible(value);}
 void reset(){
  lens_.reset();
  native_.reset();
  if(hwnd_){RemovePropW(hwnd_,L"Daste.AcrylicBackend");RemovePropW(hwnd_,L"Daste.PanelCornerAA");RemovePropW(hwnd_,L"Daste.PanelCornerTipAlpha");}
  alphaProbeDone_=false;
  if(context_)context_->SetTarget(nullptr);
  surface_.Reset();context_.Reset();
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
 bool backdrop(bool dark,int mode){
  if(!hwnd_)return false;
  if(mode!=6&&mode!=8)lens_.reset();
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
    if(mode==3)SetPropW(hwnd_,L"Daste.AcrylicBackend",reinterpret_cast<HANDLE>(INT_PTR(1)));
    return true;
   }
   // Preserve the previous redirection policy for DWM Mica fallback.
   redirect(hwnd_,mode==1||mode==2,false);
  }
  if(mode==7)return true;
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
   InvalidateRect(hwnd_,nullptr,TRUE);
   return true;
  }
  MARGINS frame{};
  DwmExtendFrameIntoClientArea(hwnd_,&frame);
  if(mode==4){
    accent_=accentBlur(hwnd_,3,dark);
    if(accent_)return true;
  }
  DWORD type=mode==1?2:mode==2?4:3;
  frame={-1,-1,-1,-1};
  if(SUCCEEDED(DwmSetWindowAttribute(hwnd_,38,&type,sizeof(type)))&&
     SUCCEEDED(DwmExtendFrameIntoClientArea(hwnd_,&frame))){
    if(mode==3)SetPropW(hwnd_,L"Daste.AcrylicBackend",reinterpret_cast<HANDLE>(INT_PTR(2)));
    return true;
  }
  accent_=accentBlur(hwnd_,4,dark);
  if(mode==3&&accent_)SetPropW(hwnd_,L"Daste.AcrylicBackend",reinterpret_cast<HANDLE>(INT_PTR(3)));
  return accent_;
 }
 bool start(HWND hwnd,UINT width,UINT height,float dpi,bool dark,int mode=3,bool topmost=true,bool mainPanel=false){
  reset();if(!width||!height||mode==0||mode==5||!allowed())return false;
  hwnd_=hwnd;mainPanel_=mainPanel;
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
  DXGI_SWAP_CHAIN_DESC1 desc{};desc.Width=width;desc.Height=height;desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;desc.Scaling=DXGI_SCALING_STRETCH;
  desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;desc.AlphaMode=DXGI_ALPHA_MODE_PREMULTIPLIED;
  if(FAILED(dxFactory->CreateSwapChainForComposition(d3d_.Get(),&desc,nullptr,swap_.GetAddressOf())))return fail();
  if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory_.GetAddressOf()))||
     FAILED(factory_->CreateDevice(dxgi.Get(),device_.GetAddressOf()))||
     FAILED(device_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,context_.GetAddressOf())))return fail();
  Ptr<IDXGISurface> buffer;
  if(FAILED(swap_->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf()))))return fail();
  auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),dpi,dpi);
  if(FAILED(context_->CreateBitmapFromDxgiSurface(buffer.Get(),&props,surface_.GetAddressOf())))return fail();
  context_->SetTarget(surface_.Get());context_->SetDpi(dpi,dpi);context_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  if(FAILED(DCompositionCreateDevice(dxgi.Get(),IID_PPV_ARGS(composition_.GetAddressOf())))||
     FAILED(composition_->CreateTargetForHwnd(hwnd,(topmost||native_.active())?TRUE:FALSE,compositionTarget_.GetAddressOf()))||
     FAILED(composition_->CreateVisual(visual_.GetAddressOf()))||
     FAILED(visual_->SetContent(swap_.Get()))||FAILED(compositionTarget_->SetRoot(visual_.Get()))||FAILED(composition_->Commit()))return fail();
  if(mode==6||mode==8)lens_.visible(true);
  return true;
 }
 bool resize(UINT width,UINT height,float dpi){
  if(!context_||!swap_||!width||!height)return false;
  context_->SetTarget(nullptr);surface_.Reset();
  if(FAILED(swap_->ResizeBuffers(0,width,height,DXGI_FORMAT_UNKNOWN,0)))return false;
  Ptr<IDXGISurface> buffer;if(FAILED(swap_->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf()))))return false;
  auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),dpi,dpi);
  if(FAILED(context_->CreateBitmapFromDxgiSurface(buffer.Get(),&props,surface_.GetAddressOf())))return false;
  context_->SetTarget(surface_.Get());context_->SetDpi(dpi,dpi);lens_.resize(width,height,GetDpiForWindow(hwnd_));return true;
 }
 void probeGlassBackbufferAlpha() noexcept {
  if(alphaProbeDone_||!lens_.refracting()||!swap_||!d3d_||!context_||!surface_||!hwnd_)return;
  alphaProbeDone_=true;
  context_->SetTarget(nullptr);
  UINT32 packed=0;UINT alpha=0;
  do {
   Ptr<ID3D11Texture2D> source;
   if(FAILED(swap_->GetBuffer(0,IID_PPV_ARGS(source.GetAddressOf()))))break;
   D3D11_TEXTURE2D_DESC desc{};source->GetDesc(&desc);
   if(desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||desc.Width<=30||desc.Height<=64||desc.SampleDesc.Count!=1)break;
   desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.MiscFlags=0;
   Ptr<ID3D11Texture2D> staging;
   if(FAILED(d3d_->CreateTexture2D(&desc,nullptr,staging.GetAddressOf())))break;
   Ptr<ID3D11DeviceContext> immediate;d3d_->GetImmediateContext(immediate.GetAddressOf());
   if(!immediate)break;
   immediate->CopyResource(staging.Get(),source.Get());
   D3D11_MAPPED_SUBRESOURCE mapped{};
   if(FAILED(immediate->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)))break;
   const auto* pixel=static_cast<const BYTE*>(mapped.pData)+UINT64(64)*mapped.RowPitch+UINT64(30)*4;
   packed=UINT32(pixel[0])|(UINT32(pixel[1])<<8)|(UINT32(pixel[2])<<16)|(UINT32(pixel[3])<<24);
   alpha=pixel[3];
   if(panelContour()){
    auto at=[&](UINT x,UINT y){return UINT(static_cast<const BYTE*>(mapped.pData)[UINT64(y)*mapped.RowPitch+UINT64(x)*4+3]);};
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
  context_->SetTarget(surface_.Get());
  if(alpha){
   SetPropW(hwnd_,L"Daste.LensBackbufferBGRA",reinterpret_cast<HANDLE>(UINT_PTR(packed)));
   SetPropW(hwnd_,L"Daste.LensBackbufferAlpha",reinterpret_cast<HANDLE>(UINT_PTR(alpha)));
  }
 }
 HRESULT present(){if(!swap_)return E_FAIL;probeGlassBackbufferAlpha();lens_.sync();return swap_->Present(1,0);}
};
}
