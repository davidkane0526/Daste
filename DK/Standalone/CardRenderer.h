#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <string_view>
#include "../UI/Renderer/PanelTheme.h"
namespace dk::standalone {
// Native owner-drawn rows with a reusable Direct2D DC target. No MFC,
// Ditto or optional compositor DLL. Native list keyboard/scroll behavior
// remains intact. On target loss the next paint recreates resources.
class CardRenderer {
 using Factory=Microsoft::WRL::ComPtr<ID2D1Factory>;
 Factory factory_;
 Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> target_;
 Microsoft::WRL::ComPtr<IDWriteFactory> write_;
 Microsoft::WRL::ComPtr<IDWriteTextFormat> body_,small_;
 Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
 UINT dpi_=0;
 bool ensure(UINT dpi){
  if(!factory_&&FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory_.GetAddressOf())))return false;
  if(!write_&&FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(write_.GetAddressOf()))))return false;
  if(!target_){
   auto p=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
   if(FAILED(factory_->CreateDCRenderTarget(&p,target_.GetAddressOf()))||FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(0xffffff),brush_.GetAddressOf()))){reset();return false;}
  }
  if(dpi_!=dpi||!body_||!small_){
   body_.Reset();small_.Reset();dpi_=dpi;
   auto make=[&](float size,IDWriteTextFormat** out){return SUCCEEDED(write_->CreateTextFormat(L"Microsoft YaHei UI",nullptr,DWRITE_FONT_WEIGHT_SEMI_BOLD,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size*dpi/96.f,L"zh-CN",out));};
   if(!make(14,body_.GetAddressOf())||!make(11,small_.GetAddressOf()))return false;
   small_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
   body_->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
   for(auto* format:{body_.Get(),small_.Get()}){
    DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};Microsoft::WRL::ComPtr<IDWriteInlineObject> sign;
    if(SUCCEEDED(write_->CreateEllipsisTrimmingSign(format,sign.GetAddressOf())))format->SetTrimming(&trim,sign.Get());
   }
  }
  return true;
 }
 void color(UINT32 rgb){brush_->SetColor(D2D1::ColorF(rgb));}
 void text(std::wstring_view s,IDWriteTextFormat* f,D2D1_RECT_F r,UINT32 rgb){
  if(s.empty()||r.right<=r.left||r.bottom<=r.top)return;color(rgb);
  target_->DrawText(s.data(),static_cast<UINT32>(s.size()),f,r,brush_.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
 }
public:
 void reset(){brush_.Reset();target_.Reset();}
 bool draw(HDC dc,const RECT& rect,UINT dpi,std::wstring_view body,std::wstring_view source,bool pin,bool star,bool selected,const dk::PanelTheme& theme){
  if(rect.right<=rect.left||rect.bottom<=rect.top||!ensure(dpi)||FAILED(target_->BindDC(dc,&rect)))return false;
  const float k=dpi/96.f,w=static_cast<float>(rect.right-rect.left),h=static_cast<float>(rect.bottom-rect.top);
  const auto r=D2D1::RoundedRect(D2D1::RectF(4*k,3*k,w-4*k,h-3*k),9*k,9*k);
  if(w<60*k||h<45*k)return false;
  target_->BeginDraw();target_->Clear(D2D1::ColorF(theme.bg));
  color(selected?theme.active:theme.card);target_->FillRoundedRectangle(r,brush_.Get());
  color(selected?theme.selection:theme.line);target_->DrawRoundedRectangle(r,brush_.Get(),selected?1.5f*k:0.8f*k);
  const bool light=theme.bg==dk::lightPanel.bg;
  text(source.empty()?L"Clipboard":source,small_.Get(),D2D1::RectF(15*k,9*k,w-78*k,26*k),theme.cardMuted);
  text(pin?L"\u25c6":L"\u25c7",small_.Get(),D2D1::RectF(w-58*k,8*k,w-38*k,28*k),pin?(light?0xb32236:0xff737a):theme.cardMuted);
  text(star?L"\u2605":L"\u2606",small_.Get(),D2D1::RectF(w-34*k,8*k,w-12*k,28*k),star?(light?0x087869:0x46d8bc):theme.cardMuted);
  text(body,body_.Get(),D2D1::RectF(15*k,29*k,w-15*k,h-10*k),theme.ink);
  const auto hr=target_->EndDraw();if(FAILED(hr)){reset();return false;}return true;
 }
};
}
