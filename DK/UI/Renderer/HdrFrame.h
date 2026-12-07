#pragma once
#include "CompositionSurface.h"
#include <d2d1effects.h>
#include <cmath>
#include <cstdint>
#pragma comment(lib,"dxguid.lib")
namespace dk::display {
// One SDR intermediate retains existing palette, DirectWrite, bitmap and
// gradient semantics. Convert the composed premultiplied frame on GPU.
inline constexpr bool validWhiteLevel(std::uint32_t level) noexcept {
 // Conservative experimental limit (80-800 nits), not a Windows limit.
 return level>=1000&&level<=10000;
}
class HdrFrame {
 using Bitmap=Microsoft::WRL::ComPtr<ID2D1Bitmap1>;
 using Effect=Microsoft::WRL::ComPtr<ID2D1Effect>;
 Bitmap scene_;
 Effect linear_,white_;
public:
 bool active()const noexcept{return scene_&&linear_&&white_;}
 void reset()noexcept{white_.Reset();linear_.Reset();scene_.Reset();}
 HRESULT start(ID2D1DeviceContext* ctx,UINT width,UINT height,float dpi,std::uint32_t level){
  reset();
  if(!ctx||!width||!height||!(dpi>0)||!validWhiteLevel(level))return E_INVALIDARG;
  Bitmap scene;Effect linear,white;
  Microsoft::WRL::ComPtr<ID2D1ColorContext> srgb,scrgb;
  HRESULT hr=ctx->CreateColorContext(D2D1_COLOR_SPACE_SRGB,nullptr,0,srgb.GetAddressOf());if(FAILED(hr))return hr;
  if(FAILED(hr=ctx->CreateColorContext(D2D1_COLOR_SPACE_SCRGB,nullptr,0,scrgb.GetAddressOf())))return hr;
  auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),dpi,dpi,srgb.Get());
  if(FAILED(hr=ctx->CreateBitmap(D2D1::SizeU(width,height),nullptr,0,&props,scene.GetAddressOf())))return hr;
  if(FAILED(hr=ctx->CreateEffect(CLSID_D2D1ColorManagement,linear.GetAddressOf()))||
     FAILED(hr=linear->SetValue(D2D1_COLORMANAGEMENT_PROP_SOURCE_COLOR_CONTEXT,srgb.Get()))||
     FAILED(hr=linear->SetValue(D2D1_COLORMANAGEMENT_PROP_DESTINATION_COLOR_CONTEXT,scrgb.Get()))||
     FAILED(hr=linear->SetValue(D2D1_COLORMANAGEMENT_PROP_SOURCE_RENDERING_INTENT,D2D1_COLORMANAGEMENT_RENDERING_INTENT_ABSOLUTE_COLORIMETRIC))||
     FAILED(hr=linear->SetValue(D2D1_COLORMANAGEMENT_PROP_DESTINATION_RENDERING_INTENT,D2D1_COLORMANAGEMENT_RENDERING_INTENT_ABSOLUTE_COLORIMETRIC))||
     FAILED(hr=linear->SetValue(D2D1_COLORMANAGEMENT_PROP_ALPHA_MODE,D2D1_COLORMANAGEMENT_ALPHA_MODE_PREMULTIPLIED))||
     FAILED(hr=linear->SetValue(D2D1_COLORMANAGEMENT_PROP_QUALITY,D2D1_COLORMANAGEMENT_QUALITY_BEST))||
     FAILED(hr=linear->SetValue(D2D1_PROPERTY_PRECISION,D2D1_BUFFER_PRECISION_16BPC_FLOAT)))return hr;
  if(FAILED(hr=ctx->CreateEffect(CLSID_D2D1ColorMatrix,white.GetAddressOf())))return hr;
  D2D1_MATRIX_5X4_F m{};m._11=m._22=m._33=static_cast<float>(level)/1000.f;m._44=1.f;
  if(FAILED(hr=white->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX,m))||
     FAILED(hr=white->SetValue(D2D1_COLORMATRIX_PROP_ALPHA_MODE,D2D1_COLORMATRIX_ALPHA_MODE_PREMULTIPLIED))||
     FAILED(hr=white->SetValue(D2D1_COLORMATRIX_PROP_CLAMP_OUTPUT,FALSE))||
     FAILED(hr=white->SetValue(D2D1_PROPERTY_PRECISION,D2D1_BUFFER_PRECISION_16BPC_FLOAT)))return hr;
  linear->SetInput(0,scene.Get());white->SetInputEffect(0,linear.Get());
  scene_=std::move(scene);linear_=std::move(linear);white_=std::move(white);
  ctx->SetTarget(scene_.Get());return S_OK;
 }
 // Called only after the SDR drawing transaction has completed. Preserve
 // original DPI, transform and unit mode; no readback or CPU pixel copying.
 HRESULT compose(ID2D1DeviceContext* ctx,ID2D1Bitmap1* output){
  if(!ctx||!output||!active()||output->GetPixelFormat().format!=DXGI_FORMAT_R16G16B16A16_FLOAT)return E_INVALIDARG;
  auto size=scene_->GetPixelSize(),out=output->GetPixelSize();
  if(size.width!=out.width||size.height!=out.height)return E_INVALIDARG;
  float dx=96,dy=96,sx=96,sy=96;ctx->GetDpi(&dx,&dy);scene_->GetDpi(&sx,&sy);
  const auto units=ctx->GetUnitMode();D2D1_MATRIX_3X2_F transform{};ctx->GetTransform(&transform);
  ctx->SetTarget(output);ctx->SetDpi(sx,sy);ctx->SetUnitMode(D2D1_UNIT_MODE_DIPS);ctx->SetTransform(D2D1::Matrix3x2F::Identity());
  ctx->BeginDraw();ctx->Clear(D2D1::ColorF(0,0.f));
  ctx->DrawImage(white_.Get(),nullptr,nullptr,D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR,D2D1_COMPOSITE_MODE_SOURCE_OVER);
  const HRESULT hr=ctx->EndDraw();
  ctx->SetTarget(scene_.Get());ctx->SetTransform(transform);ctx->SetUnitMode(units);ctx->SetDpi(dx,dy);
  return hr;
 }
};
}
