#pragma once
#include "CompositionSurface.h"
#include "HdrPolicy.h"
#include <d3dcompiler.h>
#include <cstdint>
#include <string>
#pragma comment(lib,"d3dcompiler.lib")
namespace dk::display {
// Existing SDR palette/text/gradient/image drawing remains on BGRA8.
// One explicit D3D11 pass converts that premultiplied frame to linear scRGB.
// No ICC profile/driver-dependent color-management effect or CPU readback.
class HdrFrame {
 template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
 Ptr<ID2D1Bitmap1> scene_;
 Ptr<ID3D11Device> device_;
 Ptr<ID3D11DeviceContext> immediate_;
 Ptr<ID3D11CommandList> commands_;
 Ptr<ID2D1Bitmap1> output_;
 const char* stage_="not started";
 std::string compilerError_;
 static constexpr const char shader_[]=R"(
Texture2D<float4> Source:register(t0);
cbuffer White:register(b0){float scale;float3 unused;};
float4 vs(uint i:SV_VertexID):SV_Position {
 float2 p=float2((i<<1)&2,i&2);
 return float4(p.x*2-1,1-p.y*2,0,1);
}
float linearize(float c){
 return c<=0.04045?c/12.92:pow((c+0.055)/1.055,2.4);
}
float4 ps(float4 position:SV_Position):SV_Target {
 float4 p=Source.Load(int3(int2(position.xy),0));
 if(p.a<=0)return float4(0,0,0,0);
 float3 s=saturate(p.rgb/p.a);
 float3 linearRgb=float3(linearize(s.r),linearize(s.g),linearize(s.b));
 return float4(linearRgb*(scale*p.a),p.a);
}
)";
public:
 const char* initializationStage()const noexcept{return stage_;}
 const std::string& compilerError()const noexcept{return compilerError_;}
 bool active()const noexcept{return scene_&&device_&&immediate_&&commands_&&output_;}
 void reset()noexcept{commands_.Reset();output_.Reset();scene_.Reset();immediate_.Reset();device_.Reset();}
 HRESULT start(ID2D1DeviceContext* ctx,ID3D11Device* device,ID2D1Bitmap1* output,UINT width,UINT height,float dpi,std::uint32_t level){
  stage_="validate parameters";compilerError_.clear();
  if(!ctx||!device||!output||!width||!height||!(dpi>0)||!validWhiteLevel(level))return E_INVALIDARG;
  if(output->GetPixelFormat().format!=DXGI_FORMAT_R16G16B16A16_FLOAT||output->GetPixelFormat().alphaMode!=D2D1_ALPHA_MODE_PREMULTIPLIED)return E_INVALIDARG;
  const auto size=output->GetPixelSize();if(size.width!=width||size.height!=height)return E_INVALIDARG;
  ctx->SetTarget(nullptr);reset();
  Ptr<ID3D11Texture2D> src,dst;
  D3D11_TEXTURE2D_DESC desc{};desc.Width=width;desc.Height=height;desc.MipLevels=1;desc.ArraySize=1;
  desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_DEFAULT;
  desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
  stage_="create SDR texture";
  HRESULT hr=device->CreateTexture2D(&desc,nullptr,src.GetAddressOf());if(FAILED(hr))return hr;
  stage_="resolve DXGI surfaces";
  Ptr<IDXGISurface> srcSurface,dstSurface;
  if(FAILED(hr=src.As(&srcSurface))||FAILED(hr=output->GetSurface(dstSurface.GetAddressOf()))||FAILED(hr=dstSurface.As(&dst)))return hr;
  stage_="create D2D intermediate";
  Ptr<ID2D1Bitmap1> scene;
  auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,D2D1::PixelFormat(desc.Format,D2D1_ALPHA_MODE_PREMULTIPLIED),dpi,dpi);
  if(FAILED(hr=ctx->CreateBitmapFromDxgiSurface(srcSurface.Get(),&props,scene.GetAddressOf())))return hr;
  stage_="create GPU texture views";
  Ptr<ID3D11ShaderResourceView> srv;Ptr<ID3D11RenderTargetView> rtv;
  if(FAILED(hr=device->CreateShaderResourceView(src.Get(),nullptr,srv.GetAddressOf()))||
     FAILED(hr=device->CreateRenderTargetView(dst.Get(),nullptr,rtv.GetAddressOf())))return hr;
  Ptr<ID3DBlob> vsCode,psCode;
  constexpr UINT flags=D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3;
  auto compile=[&](const char* entry,const char* profile,Ptr<ID3DBlob>& code){
   Ptr<ID3DBlob> diagnostics;
   const auto result=D3DCompile(shader_,sizeof(shader_)-1,"Daste.HdrFrame",nullptr,nullptr,entry,profile,flags,0,code.GetAddressOf(),diagnostics.GetAddressOf());
   if(FAILED(result)&&diagnostics){
    // Only static shader source diagnostics, never frame/clipboard content.
    try{compilerError_.assign(static_cast<const char*>(diagnostics->GetBufferPointer()),diagnostics->GetBufferSize());}catch(...){}
   }
   return result;
  };
  stage_="compile vertex shader";
  if(FAILED(hr=compile("vs","vs_4_0",vsCode)))return hr;
  stage_="compile pixel shader";
  if(FAILED(hr=compile("ps","ps_4_0",psCode)))return hr;
  stage_="create GPU shaders";
  Ptr<ID3D11VertexShader> vs;Ptr<ID3D11PixelShader> ps;
  if(FAILED(hr=device->CreateVertexShader(vsCode->GetBufferPointer(),vsCode->GetBufferSize(),nullptr,vs.GetAddressOf()))||
     FAILED(hr=device->CreatePixelShader(psCode->GetBufferPointer(),psCode->GetBufferSize(),nullptr,ps.GetAddressOf())))return hr;
  stage_="create reference white buffer";
  const float scale[4]={static_cast<float>(level)/1000.f,0,0,0};
  D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(scale);bd.Usage=D3D11_USAGE_IMMUTABLE;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
  D3D11_SUBRESOURCE_DATA data{};data.pSysMem=scale;Ptr<ID3D11Buffer> constants;
  if(FAILED(hr=device->CreateBuffer(&bd,&data,constants.GetAddressOf())))return hr;
  stage_="create rasterizer";
  D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;
  Ptr<ID3D11RasterizerState> raster;
  if(FAILED(hr=device->CreateRasterizerState(&rd,raster.GetAddressOf())))return hr;
  // Record once per surface/white-level generation. Execute with immediate
  // context restoration so the shared D2D device's state is not overwritten.
  stage_="create deferred context";
  Ptr<ID3D11DeviceContext> deferred,immediate;
  if(FAILED(hr=device->CreateDeferredContext(0,deferred.GetAddressOf())))return hr;
  device->GetImmediateContext(immediate.GetAddressOf());if(!immediate)return E_FAIL;
  deferred->ClearState();
  D3D11_VIEWPORT viewport{0,0,static_cast<float>(width),static_cast<float>(height),0,1};
  deferred->RSSetViewports(1,&viewport);deferred->RSSetState(raster.Get());
  deferred->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  deferred->VSSetShader(vs.Get(),nullptr,0);deferred->PSSetShader(ps.Get(),nullptr,0);
  ID3D11ShaderResourceView* resource=srv.Get();ID3D11RenderTargetView* render=rtv.Get();ID3D11Buffer* buffer=constants.Get();
  deferred->OMSetRenderTargets(1,&render,nullptr);deferred->PSSetShaderResources(0,1,&resource);
  deferred->PSSetConstantBuffers(0,1,&buffer);deferred->Draw(3,0);
  deferred->ClearState();Ptr<ID3D11CommandList> commands;
  stage_="finish command list";
  if(FAILED(hr=deferred->FinishCommandList(FALSE,commands.GetAddressOf())))return hr;
  scene_=std::move(scene);commands_=std::move(commands);immediate_=std::move(immediate);
  device_=device;output_=output;ctx->SetTarget(scene_.Get());stage_="ready";return S_OK;
 }
 // The image is drawn only after the SDR scene has been converted. Its
 // absolute luminance must not pass through the SDR reference-white shader.
 HRESULT overlayImage(ID2D1DeviceContext* ctx,ID2D1Bitmap1* output,ID2D1Bitmap1* image,const D2D1_RECT_F& rect){
  if(!ctx||!active()||output!=output_.Get()||!image||
     image->GetPixelFormat().format!=DXGI_FORMAT_R16G16B16A16_FLOAT||rect.right<=rect.left||rect.bottom<=rect.top)return E_INVALIDARG;
  D2D1_MATRIX_3X2_F transform{};ctx->GetTransform(&transform);
  const auto blend=ctx->GetPrimitiveBlend();
  ctx->SetTarget(output);ctx->BeginDraw();ctx->SetTransform(D2D1::Matrix3x2F::Identity());
  ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
  ctx->DrawBitmap(image,&rect,1.f,D2D1_INTERPOLATION_MODE_LINEAR,nullptr,nullptr);
  const auto hr=ctx->EndDraw();
  ctx->SetPrimitiveBlend(blend);ctx->SetTransform(transform);ctx->SetTarget(scene_.Get());
  return hr;
 }
 HRESULT compose(ID2D1DeviceContext* ctx,ID2D1Bitmap1* output){
  if(!ctx||!active()||output!=output_.Get())return E_INVALIDARG;
  // Caller has already completed EndDraw; submit after D2D, not during it.
  ctx->SetTarget(nullptr);
  immediate_->ExecuteCommandList(commands_.Get(),TRUE);
  const auto hr=device_->GetDeviceRemovedReason();
  ctx->SetTarget(scene_.Get());return hr;
 }
};
}
