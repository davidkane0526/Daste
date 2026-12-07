#pragma once
#include <windows.h>
#include <dxgi1_4.h>
#include <d3d11.h>
#include <d2d1_1.h>
#include <d2d1_1helper.h>
#include <wrl/client.h>
#include <utility>
namespace dk::display {
// Shared native composition surface primitives. The caller must supply
// linear scRGB pixels for Float16; selecting a format does not convert SDR.
enum class SurfaceEncoding { Bgra8, ScRgbFloat16 };
inline DXGI_FORMAT format(SurfaceEncoding e) noexcept {
 return e==SurfaceEncoding::ScRgbFloat16?DXGI_FORMAT_R16G16B16A16_FLOAT:DXGI_FORMAT_B8G8R8A8_UNORM;
}
inline HRESULT negotiate(IDXGISwapChain1* swap,SurfaceEncoding e) noexcept {
 if(!swap)return E_POINTER;
 if(e==SurfaceEncoding::Bgra8)return S_OK; // unchanged default SDR interpretation
 Microsoft::WRL::ComPtr<IDXGISwapChain3> s;
 HRESULT hr=swap->QueryInterface(IID_PPV_ARGS(s.GetAddressOf()));
 if(FAILED(hr))return hr;
 constexpr auto color=DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709;
 UINT support=0;
 hr=s->CheckColorSpaceSupport(color,&support);
 if(FAILED(hr))return hr;
 if(!(support&DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT))return DXGI_ERROR_UNSUPPORTED;
 return s->SetColorSpace1(color);
}
inline HRESULT createCompositionSwapChain(IDXGIFactory2* factory,ID3D11Device* device,UINT width,UINT height,SurfaceEncoding encoding,Microsoft::WRL::ComPtr<IDXGISwapChain1>& out) noexcept {
 out.Reset();
 if(!factory||!device||!width||!height)return E_INVALIDARG;
 DXGI_SWAP_CHAIN_DESC1 desc{};desc.Width=width;desc.Height=height;desc.Format=format(encoding);
 desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;
 desc.Scaling=DXGI_SCALING_STRETCH;desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;desc.AlphaMode=DXGI_ALPHA_MODE_PREMULTIPLIED;
 Microsoft::WRL::ComPtr<IDXGISwapChain1> candidate;
 HRESULT hr=factory->CreateSwapChainForComposition(device,&desc,nullptr,candidate.GetAddressOf());
 if(FAILED(hr))return hr;
 if(FAILED(hr=negotiate(candidate.Get(),encoding)))return hr;
 DXGI_SWAP_CHAIN_DESC1 actual{};
 if(FAILED(hr=candidate->GetDesc1(&actual)))return hr;
 if(actual.Format!=desc.Format||actual.AlphaMode!=DXGI_ALPHA_MODE_PREMULTIPLIED)return E_FAIL;
 out=std::move(candidate);return S_OK;
}
inline HRESULT bindCompositionTarget(ID2D1DeviceContext* context,IDXGISwapChain1* swap,SurfaceEncoding encoding,float dpi,Microsoft::WRL::ComPtr<ID2D1Bitmap1>& target) noexcept {
 if(!context||!swap||!(dpi>0))return E_INVALIDARG;
 context->SetTarget(nullptr);target.Reset();
 Microsoft::WRL::ComPtr<IDXGISurface> buffer;
 HRESULT hr=swap->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf()));
 if(FAILED(hr))return hr;
 DXGI_SURFACE_DESC desc{};
 if(FAILED(hr=buffer->GetDesc(&desc)))return hr;
 if(desc.Format!=format(encoding))return E_INVALIDARG;
 Microsoft::WRL::ComPtr<ID2D1ColorContext> color;
 if(encoding==SurfaceEncoding::ScRgbFloat16){
  if(FAILED(hr=context->CreateColorContext(D2D1_COLOR_SPACE_SCRGB,nullptr,0,color.GetAddressOf())))return hr;
 }
 auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
  D2D1::PixelFormat(desc.Format,D2D1_ALPHA_MODE_PREMULTIPLIED),dpi,dpi,color.Get());
 if(FAILED(hr=context->CreateBitmapFromDxgiSurface(buffer.Get(),&props,target.GetAddressOf())))return hr;
 context->SetTarget(target.Get());context->SetDpi(dpi,dpi);
 context->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
 return S_OK;
}
inline HRESULT resizeCompositionTarget(ID2D1DeviceContext* context,IDXGISwapChain1* swap,UINT width,UINT height,SurfaceEncoding encoding,float dpi,Microsoft::WRL::ComPtr<ID2D1Bitmap1>& target) noexcept {
 if(!context||!swap||!width||!height||!(dpi>0))return E_INVALIDARG;
 context->SetTarget(nullptr);target.Reset();
 HRESULT hr=swap->ResizeBuffers(0,width,height,DXGI_FORMAT_UNKNOWN,0);
 if(FAILED(hr))return hr;
 if(FAILED(hr=negotiate(swap,encoding)))return hr;
 return bindCompositionTarget(context,swap,encoding,dpi,target);
}
}
