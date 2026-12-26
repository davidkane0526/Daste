#include "CompositionSurface.h"
#include "HdrFrame.h"
#include "LowPowerDevice.h"
#include "HaloCache.h"
#include <dcomp.h>
#include <cassert>
#include <iostream>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <cstdint>
using Microsoft::WRL::ComPtr;
using namespace dk::display;
static float half(std::uint16_t n){
 const int exponent=(n>>10)&31;const int fraction=n&1023;
 float value=exponent?std::ldexp(1.f+fraction/1024.f,exponent-15):std::ldexp(fraction/1024.f,-14);
 return n&0x8000?-value:value;
}
static void sample(ID3D11Device* device,ID3D11Texture2D* source,float r,float g,float b,float a,const char* label="FP16 primitive",UINT x=0,UINT y=0){
 D3D11_TEXTURE2D_DESC d{};source->GetDesc(&d);
 assert(d.Format==DXGI_FORMAT_R16G16B16A16_FLOAT);
 d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.MiscFlags=0;
 ComPtr<ID3D11Texture2D> staging;assert(SUCCEEDED(device->CreateTexture2D(&d,nullptr,staging.GetAddressOf())));
 ComPtr<ID3D11DeviceContext> immediate;device->GetImmediateContext(immediate.GetAddressOf());
 immediate->CopyResource(staging.Get(),source);
 D3D11_MAPPED_SUBRESOURCE m{};assert(SUCCEEDED(immediate->Map(staging.Get(),0,D3D11_MAP_READ,0,&m)));
 assert(x<d.Width&&y<d.Height);
 const auto* p=reinterpret_cast<const std::uint16_t*>(static_cast<const BYTE*>(m.pData)+y*m.RowPitch+x*8);
 const float expected[]{r,g,b,a},actual[]{half(p[0]),half(p[1]),half(p[2]),half(p[3])};
 immediate->Unmap(staging.Get(),0);
 std::cerr<<label<<" @ "<<x<<","<<y<<" actual RGBA "<<actual[0]<<","<<actual[1]<<","<<actual[2]<<","<<actual[3]<<" expected "<<r<<","<<g<<","<<b<<","<<a<<std::endl;
 for(int i=0;i<4;++i)assert(std::isfinite(actual[i])&&std::abs(actual[i]-expected[i])<.01f);
}
static ComPtr<IDXGIAdapter> adapterOf(ID3D11Device* device){
 ComPtr<IDXGIDevice> dxgi;ComPtr<IDXGIAdapter> adapter;
 assert(SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(dxgi.GetAddressOf())))&&SUCCEEDED(dxgi->GetAdapter(adapter.GetAddressOf())));
 return adapter;
}
static void renderDeviceChoice(){
 assert(parseRenderDevice(nullptr)==RenderDevice::automatic&&parseRenderDevice(L"")==RenderDevice::automatic&&parseRenderDevice(L"other")==RenderDevice::automatic);
 assert(parseRenderDevice(L"gpu")==RenderDevice::gpu&&parseRenderDevice(L"WARP")==RenderDevice::warp);
 assert(softwareFirst(RenderDevice::automatic,false)&&!softwareFirst(RenderDevice::automatic,true));
 assert(!softwareFirst(RenderDevice::gpu,false)&&!softwareFirst(RenderDevice::gpu,true));
 assert(softwareFirst(RenderDevice::warp,false)&&softwareFirst(RenderDevice::warp,true));
 // An SDR surface must not bring a GPU driver into the process.
 ComPtr<ID3D11Device> sdr,hdr;
 assert(SUCCEEDED(createRenderDevice(D3D11_CREATE_DEVICE_BGRA_SUPPORT,false,sdr.GetAddressOf()))&&isSoftwareAdapter(adapterOf(sdr.Get()).Get()));
 // The Settings choice applies to surfaces created afterwards.
 assert(renderDevicePreference()==RenderDevice::automatic&&legacyTargetType()==D2D1_RENDER_TARGET_TYPE_SOFTWARE);
 chooseRenderDevice(true);assert(renderDevicePreference()==RenderDevice::gpu&&legacyTargetType()==D2D1_RENDER_TARGET_TYPE_DEFAULT);
 chooseRenderDevice(false);assert(renderDevicePreference()==RenderDevice::automatic);
 // Runners without a GPU fall back to software here.
 assert(SUCCEEDED(createRenderDevice(D3D11_CREATE_DEVICE_BGRA_SUPPORT,true,hdr.GetAddressOf())));
}
// Card halos: the kept nine-part picture looks like drawing every layer.
static void haloPictures(){
 ComPtr<ID3D11Device> device;assert(SUCCEEDED(dk::display::createSoftwareDevice(D3D11_CREATE_DEVICE_BGRA_SUPPORT,device.GetAddressOf())));
 ComPtr<ID2D1Factory> factory;assert(SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf())));
 constexpr UINT W=480,H=300;bool within=true;
 for(float dpi:{96.f,144.f,192.f}){
  D3D11_TEXTURE2D_DESC d{};d.Width=W;d.Height=H;d.MipLevels=d.ArraySize=1;d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;d.SampleDesc.Count=1;d.BindFlags=D3D11_BIND_RENDER_TARGET;
  ComPtr<ID3D11Texture2D> texture,copy;assert(SUCCEEDED(device->CreateTexture2D(&d,nullptr,texture.GetAddressOf())));
  d.BindFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;assert(SUCCEEDED(device->CreateTexture2D(&d,nullptr,copy.GetAddressOf())));
  ComPtr<IDXGISurface> surface;assert(SUCCEEDED(texture.As(&surface)));
  ComPtr<ID2D1RenderTarget> target;const auto properties=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),dpi,dpi);
  assert(SUCCEEDED(factory->CreateDxgiSurfaceRenderTarget(surface.Get(),&properties,target.GetAddressOf())));
  ComPtr<ID2D1SolidColorBrush> brush;assert(SUCCEEDED(target->CreateSolidColorBrush(D2D1::ColorF(0),brush.GetAddressOf())));
  int calls=0;
  auto layers=[&](ID2D1RenderTarget* on,D2D1_RECT_F r,float opacity){++calls;for(int i=5;i>=1;--i){const float s=i*.75f,t=(6-i)/5.f;brush->SetColor(D2D1::ColorF(0x2f6fe0,.065f*t*t*opacity));on->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.left-s,r.top-s,r.right+s,r.bottom+s),12+s,12+s),brush.Get());}};
  auto frame=[&](auto&& body){target->BeginDraw();target->Clear(D2D1::ColorF(0xf0f0f0));body();assert(SUCCEEDED(target->EndDraw()));
   ComPtr<ID3D11DeviceContext> immediate;device->GetImmediateContext(immediate.GetAddressOf());immediate->CopyResource(copy.Get(),texture.Get());
   D3D11_MAPPED_SUBRESOURCE m{};assert(SUCCEEDED(immediate->Map(copy.Get(),0,D3D11_MAP_READ,0,&m)));std::vector<BYTE> out(W*H*4);for(UINT y=0;y<H;++y)std::memcpy(out.data()+y*W*4,static_cast<BYTE*>(m.pData)+y*m.RowPitch,W*4);immediate->Unmap(copy.Get(),0);return out;};
  dk::HaloCache halos;const auto key=dk::HaloCache::key(1,12.f,0x2f6fe0,false);
  for(float shift:{0.f,.37f}){
   const auto card=D2D1::RectF(16+shift,16,16+shift+180,16+110);
   const auto direct=frame([&]{layers(target.Get(),card,.8f);});
   for(int i=0;i<2;++i)frame([&]{halos.draw(target.Get(),card,12.f,5*.75f,key,.8f,true,layers);});
   calls=0;const auto kept=frame([&]{halos.draw(target.Get(),card,12.f,5*.75f,key,.8f,true,layers);});
   assert(calls==0&&halos.size()==1);
   // Differences in levels of 255: how many bytes differ by 1, 2, 3...
   int worst=0,levels[8]={};UINT at=0;for(std::size_t i=0;i<direct.size();++i){const int d=std::abs(int(direct[i])-int(kept[i]));++levels[(std::min)(d,7)];if(d>worst){worst=d;at=UINT(i/4);}}
   std::fprintf(stderr,"halo dpi=%.0f shift=%.2f largest difference=%d at %u,%u; counts 1:%d 2:%d 3:%d 4:%d 5:%d 6:%d 7+:%d\n",dpi,shift,worst,at%W,at/W,levels[1],levels[2],levels[3],levels[4],levels[5],levels[6],levels[7]);
   // Direct drawing itself rounds each of the five layers to a whole level. A
   // card between two pixels adds the filtering of its edge.
   within=within&&worst<=(shift==0.f?3:5);
   // Only the part under the card is left out for an opaque card.
   const auto open=frame([&]{halos.draw(target.Get(),card,12.f,5*.75f,key,.8f,false,layers);});
   const float scale=dpi/96.f;for(UINT y=0;y<H;++y)for(UINT x=0;x<W;++x)if(std::memcmp(&open[(y*W+x)*4],&kept[(y*W+x)*4],4)){const float dx=x/scale,dy=y/scale;assert(dx>card.left+4&&dx<card.right-4&&dy>card.top+4&&dy<card.bottom-4);}
  }
  // Values that change every frame are drawn directly and not kept.
  frame([&]{for(int i=0;i<60;++i)halos.draw(target.Get(),D2D1::RectF(16,16,196,126),12.f,5*.75f,dk::HaloCache::key(3,12.f,1000+i,false),1.f,true,layers);});assert(halos.size()==1);
  halos.clear();assert(!halos.size());
 }
 assert(within);
}
int main(){
 renderDeviceChoice();
 haloPictures();
 // Real D3D/D2D and DXGI composition resources; no fake HDR monitor.
 ComPtr<ID3D11Device> d3d;
 HRESULT hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,d3d.GetAddressOf(),nullptr,nullptr);
 if(FAILED(hr))assert(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,d3d.ReleaseAndGetAddressOf(),nullptr,nullptr)));
 ComPtr<IDXGIDevice> dxgi;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory2> factory;
 assert(SUCCEEDED(d3d.As(&dxgi))&&SUCCEEDED(dxgi->GetAdapter(adapter.GetAddressOf()))&&SUCCEEDED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))));
 ComPtr<ID2D1Factory1> d2d;ComPtr<ID2D1Device> device;ComPtr<ID2D1DeviceContext> ctx;
 assert(SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,d2d.GetAddressOf())));
 assert(SUCCEEDED(d2d->CreateDevice(dxgi.Get(),device.GetAddressOf()))&&SUCCEEDED(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,ctx.GetAddressOf())));
 ComPtr<IDXGISwapChain1> swap;ComPtr<ID2D1Bitmap1> target;
 assert(FAILED(createCompositionSwapChain(factory.Get(),d3d.Get(),0,32,SurfaceEncoding::ScRgbFloat16,swap))&&!swap);
 // Require real SDR fallback to remain functional on every runner.
 assert(SUCCEEDED(createCompositionSwapChain(factory.Get(),d3d.Get(),64,32,SurfaceEncoding::Bgra8,swap)));
 assert(SUCCEEDED(bindCompositionTarget(ctx.Get(),swap.Get(),SurfaceEncoding::Bgra8,96,target)));
 assert(FAILED(bindCompositionTarget(ctx.Get(),swap.Get(),SurfaceEncoding::ScRgbFloat16,96,target)));
 assert(SUCCEEDED(bindCompositionTarget(ctx.Get(),swap.Get(),SurfaceEncoding::Bgra8,96,target)));
 assert(SUCCEEDED(resizeCompositionTarget(ctx.Get(),swap.Get(),80,40,SurfaceEncoding::Bgra8,120,target)));
 assert(target->GetPixelSize().width==80&&target->GetPixelFormat().format==DXGI_FORMAT_B8G8R8A8_UNORM);
 ctx->SetTarget(nullptr);target.Reset();swap.Reset();
 // A float render target readback is mandatory even on SDR desktops.
 D3D11_TEXTURE2D_DESC tex{};tex.Width=16;tex.Height=16;tex.MipLevels=1;tex.ArraySize=1;tex.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
 tex.SampleDesc.Count=1;tex.Usage=D3D11_USAGE_DEFAULT;tex.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
 ComPtr<ID3D11Texture2D> floatTexture;assert(SUCCEEDED(d3d->CreateTexture2D(&tex,nullptr,floatTexture.GetAddressOf())));
 ComPtr<IDXGISurface> surface;assert(SUCCEEDED(floatTexture.As(&surface)));
 ComPtr<ID2D1ColorContext> color;assert(SUCCEEDED(ctx->CreateColorContext(D2D1_COLOR_SPACE_SCRGB,nullptr,0,color.GetAddressOf())));
 auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,D2D1::PixelFormat(tex.Format,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96,color.Get());
 assert(SUCCEEDED(ctx->CreateBitmapFromDxgiSurface(surface.Get(),&props,target.GetAddressOf())));
 auto paint=[&](ID3D11Texture2D* source){
  ctx->BeginDraw();ctx->Clear(D2D1::ColorF(0,0.f));
  ComPtr<ID2D1SolidColorBrush> brush;
  assert(SUCCEEDED(ctx->CreateSolidColorBrush(D2D1::ColorF(4.f,1.f,.5f,.5f),brush.GetAddressOf())));
  ctx->FillRectangle(D2D1::RectF(0,0,8,8),brush.Get());
  assert(SUCCEEDED(ctx->EndDraw()));
  ctx->SetTarget(nullptr);
  sample(d3d.Get(),source,2.f,.5f,.25f,.5f);
 };
 ctx->SetTarget(target.Get());paint(floatTexture.Get());
 // Exercise the identical production color pass against a real GPU FP16
 // texture, including >1 white, a midtone and unchanged fractional alpha.
 HdrFrame pass;
 assert(!validWhiteLevel(0)&&!validWhiteLevel(10001)&&validWhiteLevel(2500));
 assert(FAILED(pass.start(ctx.Get(),d3d.Get(),target.Get(),16,16,96,0)));
 const auto startHr=pass.start(ctx.Get(),d3d.Get(),target.Get(),16,16,96,2500);
 std::cerr<<"HdrFrame initialization: "<<pass.initializationStage()<<" HRESULT 0x"<<std::hex<<static_cast<unsigned long>(startHr)<<std::dec<<" "<<pass.compilerError()<<std::endl;
 assert(SUCCEEDED(startHr));
 auto checkColor=[&](const char* label,D2D1_COLOR_F color,float r,float g,float b,float a){
  ctx->BeginDraw();ctx->Clear(color);assert(SUCCEEDED(ctx->EndDraw()));
  assert(SUCCEEDED(pass.compose(ctx.Get(),target.Get())));
  ctx->SetTarget(nullptr);sample(d3d.Get(),floatTexture.Get(),r,g,b,a,label);sample(d3d.Get(),floatTexture.Get(),r,g,b,a,label,15,15);
  // Exercise repeated execution on the identical resource generation.
  // compose restores the source; temporarily unbind only for readback.
  // Reattach by invoking a second pass with the same command list.
  assert(SUCCEEDED(pass.compose(ctx.Get(),target.Get())));
 };
 auto srgb=[](float x){return x<=.04045f?x/12.92f:std::pow((x+.055f)/1.055f,2.4f);};
 checkColor("200 nit opaque white",D2D1::ColorF(1.f,1.f,1.f,1.f),2.5f,2.5f,2.5f,1.f);
 // BGRA8 drivers can quantize the exact .5 tie to 127 or 128.
 // Feed the precise alpha byte used by the reference, keeping the FP16 tolerance.
 constexpr float alpha=128.f/255;
 checkColor("half-alpha midtone",D2D1::ColorF(.5f,.25f,1.f,alpha),srgb(.5f)*2.5f*alpha,srgb(.25f)*2.5f*alpha,2.5f*alpha,alpha);
 checkColor("sRGB near-black branch",D2D1::ColorF(5.f/255,10.f/255,11.f/255,1.f),srgb(5.f/255)*2.5f,srgb(10.f/255)*2.5f,srgb(11.f/255)*2.5f,1.f);
 checkColor("transparent black",D2D1::ColorF(0,0.f),0,0,0,0);
 // Draw the native image after the SDR conversion. No SDR white multiplier
 // may be applied to its absolute scRGB luminance.
 const std::uint16_t nativePixels[]={0x4a40,0x4400,0x4000,0x3c00}; // 12.5,4,2,1
 ComPtr<ID2D1Bitmap1> nativeImage;
 auto imageProps=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,D2D1::PixelFormat(tex.Format,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96,color.Get());
 assert(SUCCEEDED(ctx->CreateBitmap(D2D1::SizeU(1,1),nativePixels,8,&imageProps,nativeImage.GetAddressOf())));
 assert(SUCCEEDED(pass.overlayImage(ctx.Get(),target.Get(),nativeImage.Get(),D2D1::RectF(4,4,12,12))));
 ctx->SetTarget(nullptr);sample(d3d.Get(),floatTexture.Get(),12.5f,4.f,2.f,1.f,"native HDR image",8,8);sample(d3d.Get(),floatTexture.Get(),0,0,0,0,"outside HDR image",0,0);
 assert(SUCCEEDED(pass.overlayImage(ctx.Get(),target.Get(),nativeImage.Get(),D2D1::RectF(0,0,2,2))));
 ctx->SetTarget(nullptr);sample(d3d.Get(),floatTexture.Get(),12.5f,4.f,2.f,1.f,"second HDR overlay",1,1);sample(d3d.Get(),floatTexture.Get(),12.5f,4.f,2.f,1.f,"first HDR overlay remains",8,8);
 nativeImage.Reset();
 ctx->SetTarget(nullptr);pass.reset();
 assert(SUCCEEDED(pass.start(ctx.Get(),d3d.Get(),target.Get(),16,16,96,3000)));
 ctx->BeginDraw();ctx->Clear(D2D1::ColorF(0,0.f));
 {ComPtr<ID2D1SolidColorBrush> tint;assert(SUCCEEDED(ctx->CreateSolidColorBrush(D2D1::ColorF(1.f,1.f,1.f,.2f),tint.GetAddressOf())));ctx->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(0,0,16,16),7,7),tint.Get());}
 assert(SUCCEEDED(ctx->EndDraw())&&SUCCEEDED(pass.compose(ctx.Get(),target.Get())));
 ctx->SetTarget(nullptr);sample(d3d.Get(),floatTexture.Get(),.6f,.6f,.6f,.2f,"rounded glass center",8,8);sample(d3d.Get(),floatTexture.Get(),0,0,0,0,"rounded glass corner",0,0);
 pass.reset();target.Reset();
 std::cout<<"SDR to linear scRGB white compensation and alpha readback passed\n";
 // Only actual reported scRGB support may activate the swap chain. If the
 // runner lacks it, report HRESULT explicitly; the float test above still ran.
 hr=createCompositionSwapChain(factory.Get(),d3d.Get(),64,32,SurfaceEncoding::ScRgbFloat16,swap);
 if(FAILED(hr)){
  std::cout<<"scRGB swap-chain unavailable on runner: HRESULT 0x"<<std::hex<<static_cast<unsigned long>(hr)<<" (real FP16 texture and SDR fallback passed)\n";
  assert(!swap);
  assert(SUCCEEDED(createCompositionSwapChain(factory.Get(),d3d.Get(),64,32,SurfaceEncoding::Bgra8,swap)));
  assert(SUCCEEDED(bindCompositionTarget(ctx.Get(),swap.Get(),SurfaceEncoding::Bgra8,96,target)));
  ctx->SetTarget(nullptr);target.Reset();return 0;
 }
 assert(SUCCEEDED(bindCompositionTarget(ctx.Get(),swap.Get(),SurfaceEncoding::ScRgbFloat16,96,target)));
 assert(target->GetPixelFormat().format==DXGI_FORMAT_R16G16B16A16_FLOAT&&target->GetPixelFormat().alphaMode==D2D1_ALPHA_MODE_PREMULTIPLIED);
 {ComPtr<ID2D1ColorContext> actual;target->GetColorContext(actual.GetAddressOf());assert(actual&&actual->GetColorSpace()==D2D1_COLOR_SPACE_SCRGB);}
 {ComPtr<ID3D11Texture2D> buffer;assert(SUCCEEDED(swap->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf()))));paint(buffer.Get());}
 assert(SUCCEEDED(resizeCompositionTarget(ctx.Get(),swap.Get(),96,48,SurfaceEncoding::ScRgbFloat16,96,target)));
 assert(target->GetPixelSize().width==96&&target->GetPixelFormat().format==DXGI_FORMAT_R16G16B16A16_FLOAT);
 assert(SUCCEEDED(pass.start(ctx.Get(),d3d.Get(),target.Get(),96,48,96,3000)));
 ctx->BeginDraw();ctx->Clear(D2D1::ColorF(0,0.f));
 {ComPtr<ID2D1SolidColorBrush> tint;assert(SUCCEEDED(ctx->CreateSolidColorBrush(D2D1::ColorF(1.f,1.f,1.f,.2f),tint.GetAddressOf())));
 ctx->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(0,0,96,48),10,10),tint.Get());}
 assert(SUCCEEDED(ctx->EndDraw())&&SUCCEEDED(pass.compose(ctx.Get(),target.Get())));
 ctx->SetTarget(nullptr);
 {ComPtr<ID3D11Texture2D> buffer;assert(SUCCEEDED(swap->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf()))));
 sample(d3d.Get(),buffer.Get(),.6f,.6f,.6f,.2f,"resized glass center",48,24);
 sample(d3d.Get(),buffer.Get(),0,0,0,0,"resized glass corner",0,0);}
 pass.reset();ctx->SetTarget(target.Get());
 // Actual DirectComposition attachment on an isolated test window, never the
 // user's panel or a display-settings change.
 HWND hwnd=CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP,L"STATIC",L"Daste FP16 fixture",WS_POPUP,0,0,96,48,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 assert(hwnd);
 ComPtr<IDCompositionDevice> comp;ComPtr<IDCompositionTarget> root;ComPtr<IDCompositionVisual> visual;
 assert(SUCCEEDED(DCompositionCreateDevice(dxgi.Get(),IID_PPV_ARGS(comp.GetAddressOf()))));
 assert(SUCCEEDED(comp->CreateTargetForHwnd(hwnd,TRUE,root.GetAddressOf()))&&SUCCEEDED(comp->CreateVisual(visual.GetAddressOf())));
 assert(SUCCEEDED(visual->SetContent(swap.Get()))&&SUCCEEDED(root->SetRoot(visual.Get()))&&SUCCEEDED(comp->Commit()));
 ctx->BeginDraw();ctx->Clear(D2D1::ColorF(1.f,1.f,1.f,.5f));assert(SUCCEEDED(ctx->EndDraw()));
 assert(SUCCEEDED(swap->Present(1,0)));
 ctx->SetTarget(nullptr);target.Reset();root->SetRoot(nullptr);comp->Commit();
 visual.Reset();root.Reset();comp.Reset();DestroyWindow(hwnd);
 std::cout<<"FP16 scRGB composition, extended range, premultiplied alpha and resize passed\n";
}
