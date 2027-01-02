#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <string>
#include "../../Models/HistoryPresentation.h"
#include "../Layout/ButtonSpacing.h"
#pragma comment(lib,"d2d1.lib")
#pragma comment(lib,"dwrite.lib")
namespace dk {
struct CardDragVisual{
 std::wstring label,badge;
 Thumbnail picture;      // source application, file icon or image preview
 bool photo=false;       // image clips use a wide framed preview
 unsigned count=1;
 bool dark=false,highContrast=false;
 std::uint32_t accent=0xff9f0a;
};
// The tile that follows the pointer, like a desktop icon being dragged. It is
// our own click-through layered window because the shell's drag image only
// appears over windows whose drop target asks for it. Nothing is rendered
// while the pointer moves: the window is only repositioned.
class CardDragImage{
 HWND hwnd_=nullptr;UINT dpi_=96;CardDragVisual visual_;
 static constexpr float margin=10.f,tileW=108.f,tileH=104.f,hotX=margin+tileW/2,hotY=margin+tileH-10.f;
 static const wchar_t* className(){return L"DasteCardDragImage";}
 static int pixels(float dip,UINT dpi)noexcept{return static_cast<int>(dip*dpi/96.f+.5f);}
 static D2D1_COLOR_F rgb(std::uint32_t c,float a=1.f){return D2D1::ColorF(c,a);}
 POINT origin(POINT at)const noexcept{return {at.x-pixels(hotX,dpi_),at.y-pixels(hotY,dpi_)};}
 static void picture(ID2D1RenderTarget* rt,const CardDragVisual& v,D2D1_RECT_F box){
  const auto& p=v.picture;
  if(!p.width||!p.height||p.bgra.size()!=std::size_t(p.width)*p.height*4)return;
  Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;
  const auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,p.premultiplied?D2D1_ALPHA_MODE_PREMULTIPLIED:D2D1_ALPHA_MODE_IGNORE));
  if(FAILED(rt->CreateBitmap(D2D1::SizeU(p.width,p.height),p.bgra.data(),p.width*4,props,bitmap.GetAddressOf())))return;
  InkBounds ink{0.f,0.f,float(p.width),float(p.height)};
  if(!v.photo){ // source-app/file icon: fit alpha-trimmed ink, not border
   const auto trimmed=alphaInkBounds(int(p.width),int(p.height),[&](int x,int y){
     return int(p.bgra[(std::size_t(y)*p.width+x)*4+3]);});
   if(!trimmed.empty())ink=trimmed;
  }
  const float scale=(std::min)((box.right-box.left)/ink.width(),(box.bottom-box.top)/ink.height());
  const float w=ink.width()*scale,h=ink.height()*scale,x=(box.left+box.right-w)/2,y=(box.top+box.bottom-h)/2;
  const auto source=D2D1::RectF(ink.left,ink.top,ink.right,ink.bottom);
  rt->DrawBitmap(bitmap.Get(),D2D1::RectF(x,y,x+w,y+h),1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,&source);
 }
 // Generic page when neither an application nor a file icon is known.
 static void page(ID2D1RenderTarget* rt,ID2D1SolidColorBrush* brush,D2D1_RECT_F box,std::uint32_t accent){
  const auto r=D2D1::RoundedRect(D2D1::RectF(box.left+6,box.top+1,box.right-6,box.bottom-1),5,5);
  brush->SetColor(rgb(0xffffff,.95f));rt->FillRoundedRectangle(r,brush);
  brush->SetColor(rgb(accent));rt->DrawRoundedRectangle(r,brush,1.5f);
  for(int i=0;i<4;++i){const float y=box.top+12+i*7.f;rt->DrawLine(D2D1::Point2F(box.left+13,y),D2D1::Point2F(box.right-(i==3?22.f:13.f),y),brush,1.8f);}
 }
 static HRESULT text(IDWriteFactory* write,ID2D1RenderTarget* rt,ID2D1Brush* brush,const std::wstring& s,D2D1_RECT_F box,float size,DWRITE_FONT_WEIGHT weight){
  if(s.empty())return S_OK;
  Microsoft::WRL::ComPtr<IDWriteTextFormat> format;Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;Microsoft::WRL::ComPtr<IDWriteInlineObject> dots;
  HRESULT hr=write->CreateTextFormat(L"Microsoft YaHei UI",nullptr,weight,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"zh-CN",format.GetAddressOf());if(FAILED(hr))return hr;
  format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
  if(SUCCEEDED(write->CreateEllipsisTrimmingSign(format.Get(),dots.GetAddressOf())))format->SetTrimming(&trim,dots.Get());
  const float w=box.right-box.left,h=box.bottom-box.top;
  hr=write->CreateTextLayout(s.data(),static_cast<UINT32>(s.size()),format.Get(),w,h,layout.GetAddressOf());if(FAILED(hr))return hr;
  // Centre the measured ink in the pill/bubble, once (overhang metrics).
  DWRITE_OVERHANG_METRICS overhang{};float ox=0.f,oy=0.f;
  if(SUCCEEDED(layout->GetOverhangMetrics(&overhang))){
   const InkBounds ink{-overhang.left,-overhang.top,w+overhang.right,h+overhang.bottom};
   const auto origin=inkOrigin(w,h,ink,0,0);ox=origin.x;oy=origin.y;
  }
  rt->PushAxisAlignedClip(box,D2D1_ANTIALIAS_MODE_ALIASED);
  rt->DrawTextLayout(D2D1::Point2F(box.left+ox,box.top+oy),layout.Get(),brush,D2D1_DRAW_TEXT_OPTIONS_CLIP);
  rt->PopAxisAlignedClip();return S_OK;
 }
 static float inkWidth(IDWriteFactory* write,const std::wstring& s,float size,DWRITE_FONT_WEIGHT weight){
  Microsoft::WRL::ComPtr<IDWriteTextFormat> format;Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
  if(FAILED(write->CreateTextFormat(L"Microsoft YaHei UI",nullptr,weight,DWRITE_FONT_STYLE_NORMAL,
      DWRITE_FONT_STRETCH_NORMAL,size,L"zh-CN",format.GetAddressOf())))return 0.f;
  format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  if(FAILED(write->CreateTextLayout(s.data(),static_cast<UINT32>(s.size()),format.Get(),4096.f,64.f,
      layout.GetAddressOf())))return 0.f;
  DWRITE_OVERHANG_METRICS overhang{};
  if(FAILED(layout->GetOverhangMetrics(&overhang)))return 0.f;
  return 4096.f+overhang.right+overhang.left;
 }
 static HRESULT draw(HDC dc,int width,int height,UINT dpi,const CardDragVisual& v){
  using Microsoft::WRL::ComPtr;
  ComPtr<ID2D1Factory> factory;ComPtr<ID2D1DCRenderTarget> rt;ComPtr<IDWriteFactory> write;ComPtr<ID2D1SolidColorBrush> brush;
  HRESULT hr=D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf());if(FAILED(hr))return hr;
  // Software: one small bitmap must not keep a GPU device alive.
  const auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
  hr=factory->CreateDCRenderTarget(&props,rt.GetAddressOf());if(FAILED(hr))return hr;
  hr=DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(write.GetAddressOf()));if(FAILED(hr))return hr;
  RECT all{0,0,width,height};hr=rt->BindDC(dc,&all);if(FAILED(hr))return hr;
  rt->SetDpi(static_cast<float>(dpi),static_cast<float>(dpi));rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  hr=rt->CreateSolidColorBrush(rgb(0),brush.GetAddressOf());if(FAILED(hr))return hr;
  rt->BeginDraw();rt->Clear(D2D1::ColorF(0,0.f));
  const float l=margin,t=margin,r=margin+tileW,b=margin+tileH,center=(l+r)/2;
  const auto tile=D2D1::RoundedRect(D2D1::RectF(l+.5f,t+.5f,r-.5f,b-.5f),12,12);
  brush->SetColor(v.highContrast?rgb(v.dark?0x000000:0xffffff):rgb(v.dark?0x1b222c:0xf4f8fd,v.dark?.66f:.62f));rt->FillRoundedRectangle(tile,brush.Get());
  brush->SetColor(rgb(v.highContrast&&!v.dark?0x000000:0xffffff,v.highContrast?1.f:v.dark?.34f:.85f));rt->DrawRoundedRectangle(tile,brush.Get(),v.highContrast?2.f:1.f);
  const auto icon=v.photo?D2D1::RectF(l+10,t+9,r-10,t+63):D2D1::RectF(center-26,t+9,center+26,t+61);
  if(v.picture.width)picture(rt.Get(),v,icon);else page(rt.Get(),brush.Get(),icon,v.accent);
  if(!v.badge.empty()){
   const float pillWidth=contentButtonWidth(inkWidth(write.Get(),v.badge,10.f,DWRITE_FONT_WEIGHT_SEMI_BOLD),
                                             10.f,ButtonDensity::compact,30.f);
   const float half=pillWidth/2;
   const auto pill=D2D1::RoundedRect(D2D1::RectF(center-half,t+53,center+half,t+70),5,5);
   brush->SetColor(rgb(0,.18f));rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(center-half-.5f,t+53.5f,center+half+.5f,t+71.5f),5.5f,5.5f),brush.Get());
   brush->SetColor(rgb(0xffffff));rt->FillRoundedRectangle(pill,brush.Get());
   brush->SetColor(rgb(0x1f2937));hr=text(write.Get(),rt.Get(),brush.Get(),v.badge,pill.rect,10.f,DWRITE_FONT_WEIGHT_SEMI_BOLD);
  }
  brush->SetColor(rgb(v.dark?0xf4f7fb:0x1c2735));
  if(SUCCEEDED(hr))hr=text(write.Get(),rt.Get(),brush.Get(),v.label,D2D1::RectF(l+7,t+74,r-7,b-7),12.5f,DWRITE_FONT_WEIGHT_NORMAL);
  if(v.count>1&&SUCCEEDED(hr)){
   const auto number=v.count>99?std::wstring(L"99+"):std::to_wstring(v.count);
   const auto bubble=D2D1::RectF(r-(v.count>99?22.f:14.f),t-8,r+8,t+14);
   brush->SetColor(rgb(v.accent));rt->FillRoundedRectangle(D2D1::RoundedRect(bubble,11,11),brush.Get());
   brush->SetColor(rgb(0xffffff));hr=text(write.Get(),rt.Get(),brush.Get(),number,bubble,11.5f,DWRITE_FONT_WEIGHT_BOLD);
  }
  const auto ended=rt->EndDraw();return FAILED(hr)?hr:ended;
 }
 bool paint(POINT at){
  Bitmap image(visual_,dpi_);if(!image)return false;
  POINT src{},pos=origin(at);SIZE size{image.width,image.height};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
  return UpdateLayeredWindow(hwnd_,nullptr,&pos,&size,image.dc,&src,0,&blend,ULW_ALPHA)!=FALSE;
 }
public:
 // Memory bitmap with the finished tile; also the unit test's view of it.
 struct Bitmap{
  int width=0,height=0;HDC dc=nullptr;HBITMAP bitmap=nullptr;HGDIOBJ old=nullptr;void* bits=nullptr;
  Bitmap(const CardDragVisual& v,UINT dpi):width(pixels(tileW+margin*2,dpi)),height(pixels(tileH+margin*2,dpi)){
   dc=CreateCompatibleDC(nullptr);if(!dc)return;
   BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB};
   bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
   if(bitmap){old=SelectObject(dc,bitmap);if(FAILED(draw(dc,width,height,dpi,v)))bits=nullptr;GdiFlush();}
  }
  ~Bitmap(){if(old)SelectObject(dc,old);if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);}
  Bitmap(const Bitmap&)=delete;Bitmap& operator=(const Bitmap&)=delete;
  explicit operator bool()const noexcept{return bits!=nullptr;}
 };
 CardDragImage()=default;CardDragImage(const CardDragImage&)=delete;CardDragImage& operator=(const CardDragImage&)=delete;
 ~CardDragImage(){hide();}
 bool visible()const noexcept{return hwnd_!=nullptr;}
 HWND window()const noexcept{return hwnd_;}
 bool show(CardDragVisual visual,POINT at){
  hide();visual_=std::move(visual);
  WNDCLASSW cls{};cls.lpfnWndProc=DefWindowProcW;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=className();
  if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){visual_={};return false;}
  hwnd_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,className(),L"",WS_POPUP,at.x,at.y,1,1,nullptr,nullptr,cls.hInstance,nullptr);
  if(!hwnd_){visual_={};return false;}
  dpi_=(std::max)(96u,GetDpiForWindow(hwnd_));
  if(!paint(at)){hide();return false;}
  ShowWindow(hwnd_,SW_SHOWNOACTIVATE);return true;
 }
 void move(POINT at){
  if(!hwnd_)return;
  const auto p=origin(at);
  SetWindowPos(hwnd_,HWND_TOPMOST,p.x,p.y,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
  // Redraw only when the tile reached a display with another scale.
  if(const auto dpi=(std::max)(96u,GetDpiForWindow(hwnd_));dpi!=dpi_){dpi_=dpi;paint(at);}
 }
 void update(CardDragVisual visual,POINT at){if(!hwnd_)return;visual_=std::move(visual);paint(at);}
 const CardDragVisual& visual()const noexcept{return visual_;}
 void hide()noexcept{if(hwnd_){DestroyWindow(hwnd_);hwnd_=nullptr;}visual_={};}
};
}
