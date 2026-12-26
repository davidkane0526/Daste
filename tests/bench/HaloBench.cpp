// CPU cost of drawing the halos of a full panel: every layer, or kept pictures.
#include "HaloCache.h"
#include <d3d11.h>
#include <cstdio>
using Microsoft::WRL::ComPtr;
static double cpu(){FILETIME a,b,k,u;GetProcessTimes(GetCurrentProcess(),&a,&b,&k,&u);auto v=[](FILETIME f){return double((ULONGLONG(f.dwHighDateTime)<<32)|f.dwLowDateTime)/1e4;};return v(k)+v(u);}
int main(){
 ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context)))return 1;
 constexpr UINT W=1706,H=355;D3D11_TEXTURE2D_DESC d{};d.Width=W;d.Height=H;d.MipLevels=d.ArraySize=1;d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;d.SampleDesc.Count=1;d.BindFlags=D3D11_BIND_RENDER_TARGET;
 ComPtr<ID3D11Texture2D> texture,copy;device->CreateTexture2D(&d,nullptr,&texture);d.BindFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;device->CreateTexture2D(&d,nullptr,&copy);
 ComPtr<IDXGISurface> surface;texture.As(&surface);ComPtr<ID2D1Factory> factory;D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf());
 ComPtr<ID2D1RenderTarget> target;auto p=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);if(FAILED(factory->CreateDxgiSurfaceRenderTarget(surface.Get(),&p,&target)))return 2;
 ComPtr<ID2D1SolidColorBrush> brush;target->CreateSolidColorBrush(D2D1::ColorF(0),&brush);
 auto layers=[&](ID2D1RenderTarget* on,D2D1_RECT_F r,float){for(int i=3;i>=1;--i){float s=i*.65f;brush->SetColor(D2D1::ColorF(0,.008f));on->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.left-s,r.top+s*.35f,r.right+s,r.bottom+s*1.3f),14+s,14+s),brush.Get());}};
 dk::HaloCache halos;
 auto run=[&](int mode){constexpr int frames=1200;const double t=cpu();for(int f=0;f<frames;++f){target->BeginDraw();target->Clear(D2D1::ColorF(0xf0f0f0));
   for(int c=0;c<8;++c){auto r=D2D1::RectF(-100+c*232+f*.37f-int(f*.37f/232)*232,90,0,325);r.right=r.left+220;if(mode==1)layers(target.Get(),r,1.f);if(mode==2)halos.draw(target.Get(),r,14,3,dk::HaloCache::key(2,14,0,false),1.f,false,layers);if(mode<3){brush->SetColor(D2D1::ColorF(0xffffff));target->FillRoundedRectangle(D2D1::RoundedRect(r,14,14),brush.Get());}}
   target->EndDraw();context->CopyResource(copy.Get(),texture.Get());D3D11_MAPPED_SUBRESOURCE m;context->Map(copy.Get(),0,D3D11_MAP_READ,0,&m);context->Unmap(copy.Get(),0);}return (cpu()-t)/frames;};
 run(2);PROCESS_INFORMATION unused{};(void)unused;
 for(int i=0;i<3;++i){const double none=run(0),direct=run(1),kept=run(2);std::printf("ms of CPU per frame: cards only %.3f, shadows drawn %.3f (+%.3f), shadows kept %.3f (+%.3f)\n",none,direct,direct-none,kept,kept-none);}
}
