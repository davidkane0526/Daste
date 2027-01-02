#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <commctrl.h>
#include <memory>
#include <string>
#include <algorithm>
#include <cmath>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <wrl/client.h>
#pragma comment(lib,"d2d1.lib")
#pragma comment(lib,"dwrite.lib")
#include "LiquidGlass.h"
#include "LowPowerDevice.h"
#pragma comment(lib,"comctl32.lib")
#include "PanelTheme.h"
#include "../Layout/ButtonSpacing.h"
#include <initializer_list>
#include "PopupMaterialPolicy.h"
#pragma comment(lib,"advapi32.lib")
#pragma comment(lib,"dwmapi.lib")
namespace dk {
// Shared DPI-aware chrome for modal editors. Native EDIT/HOTKEY/TRACKBAR
// controls retain IME, accessibility and keyboard semantics.
namespace dialogChrome {
inline COLORREF rgb(UINT32 c){return RGB((c>>16)&255,(c>>8)&255,c&255);}
inline HFONT font(UINT dpi,int size=13,int weight=FW_NORMAL){
 // Grayscale text avoids colored ClearType fringes on the keyed foreground.
 return CreateFontW(-MulDiv(size,dpi?dpi:96,96),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei");
}
inline COLORREF mix(COLORREF a,COLORREF b,float t){
 const auto v=[&](int x,int y){return BYTE(x+(y-x)*t+.5f);};
 return RGB(v(GetRValue(a),GetRValue(b)),v(GetGValue(a),GetGValue(b)),v(GetBValue(a),GetBValue(b)));
}
// UI scale (80-125%), shared with the panel: menus and dialogs used to
// ignore it and sized only by window DPI, so they disagreed with the
// panel. The panel sets this on its UI thread whenever the setting is
// loaded or changed; modal dialogs/menus run on that same thread.
// Effective DPI = window DPI x UI scale, exactly like the panel renderer.
inline int& uiScaleSlot() noexcept {static thread_local int percent=100;return percent;}
inline void setUiScalePercent(int percent) noexcept {
 uiScaleSlot()=(std::max)(80,(std::min)(125,percent));
}
inline int uiScalePercent() noexcept {return uiScaleSlot();}
inline UINT effectiveDpi(HWND hwnd) noexcept {
 const auto dpi=GetDpiForWindow(hwnd);
 return static_cast<UINT>((std::max)(1,MulDiv(int(dpi?dpi:96),uiScaleSlot(),100)));
}
inline int px(HWND hwnd,int value){return MulDiv(value,int(effectiveDpi(hwnd)),96);}
inline int headerHeight(bool high){return high?0:40;}
inline void rounded(HDC dc,RECT r,int radius,COLORREF color){
 SetDCBrushColor(dc,color);auto brush=SelectObject(dc,GetStockObject(DC_BRUSH));auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
 RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);SelectObject(dc,pen);SelectObject(dc,brush);
}
struct DwCache {
 Microsoft::WRL::ComPtr<ID2D1Factory> d2d;
 Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> target;
 Microsoft::WRL::ComPtr<IDWriteFactory> dwrite;
 Microsoft::WRL::ComPtr<ID2D1StrokeStyle> roundCap;
 const wchar_t* family=nullptr;
 bool ensure() noexcept {
  if(!d2d&&FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,d2d.GetAddressOf())))return false;
  if(!target){
   const auto props=D2D1::RenderTargetProperties(
    dk::display::legacyTargetType(),
    D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),
    0.f,0.f,D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE,D2D1_FEATURE_LEVEL_DEFAULT);
   if(FAILED(d2d->CreateDCRenderTarget(&props,target.GetAddressOf())))return false;
  }
  if(!dwrite&&FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(dwrite.GetAddressOf()))))return false;
  if(!roundCap){
   const auto sp=D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_LINE_JOIN_ROUND);
   d2d->CreateStrokeStyle(&sp,nullptr,0,roundCap.GetAddressOf());
  }
  if(!family){
   family=L"Microsoft YaHei";
   Microsoft::WRL::ComPtr<IDWriteFontCollection> fonts;
   if(SUCCEEDED(dwrite->GetSystemFontCollection(fonts.GetAddressOf()))){
    UINT32 index=0;BOOL exists=FALSE;
    if(FAILED(fonts->FindFamilyName(family,&index,&exists))||!exists)family=L"Microsoft YaHei UI";
   }
  }
  return true;
 }
};
inline DwCache& dwCache() noexcept {
 thread_local DwCache cache;
 return cache;
}
inline UINT32 colorrefToRgb(COLORREF color) noexcept {
 return (UINT32(GetRValue(color))<<16)|(UINT32(GetGValue(color))<<8)|UINT32(GetBValue(color));
}
inline bool drawTextDW(HDC dc,const RECT& r,const wchar_t* text,int len,float dipSize,DWRITE_FONT_WEIGHT weight,COLORREF color,UINT dpi,DWORD dtFlags) noexcept {
 if(!dc||!text||r.right<=r.left||r.bottom<=r.top)return false;
 if(len<0)len=lstrlenW(text);
 if(len<=0)return true;
 auto& cache=dwCache();
 if(!cache.ensure())return false;
 const float actualDpi=float(dpi?dpi:96u);
 Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt;
 if(FAILED(cache.dwrite->CreateTextFormat(cache.family,nullptr,weight,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,dipSize,L"zh-CN",fmt.GetAddressOf())))return false;
 const bool singleLine=(dtFlags&DT_SINGLELINE)||!(dtFlags&DT_WORDBREAK);
 fmt->SetWordWrapping(singleLine?DWRITE_WORD_WRAPPING_NO_WRAP:DWRITE_WORD_WRAPPING_WRAP);
 // Single-line text (buttons, centred labels) is aligned by measured ink
 // below; only wrapped body text keeps line-box paragraph alignment.
 fmt->SetTextAlignment(singleLine?DWRITE_TEXT_ALIGNMENT_LEADING:
   (dtFlags&DT_CENTER)?DWRITE_TEXT_ALIGNMENT_CENTER:(dtFlags&DT_RIGHT)?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING);
 fmt->SetParagraphAlignment(singleLine?DWRITE_PARAGRAPH_ALIGNMENT_NEAR:
   (dtFlags&DT_VCENTER)?DWRITE_PARAGRAPH_ALIGNMENT_CENTER:(dtFlags&DT_BOTTOM)?DWRITE_PARAGRAPH_ALIGNMENT_FAR:DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
 if(dtFlags&DT_END_ELLIPSIS){
  DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
  Microsoft::WRL::ComPtr<IDWriteInlineObject> sign;
  if(SUCCEEDED(cache.dwrite->CreateEllipsisTrimmingSign(fmt.Get(),sign.GetAddressOf())))fmt->SetTrimming(&trim,sign.Get());
 }
 if(FAILED(cache.target->BindDC(dc,&r)))return false;
 cache.target->SetDpi(actualDpi,actualDpi);
 cache.target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
 Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
 if(FAILED(cache.target->CreateSolidColorBrush(D2D1::ColorF(colorrefToRgb(color),1.f),brush.GetAddressOf())))return false;
 const float wDip=float(r.right-r.left)*96.f/actualDpi;
 const float hDip=float(r.bottom-r.top)*96.f/actualDpi;
 cache.target->BeginDraw();
 if(singleLine){
  // One ink correction: overhang metrics of the real text, origin shifted
  // so ink (not line box) is centred/edge-aligned, snapped once to the
  // physical pixel grid at the effective DPI.
  Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
  if(SUCCEEDED(cache.dwrite->CreateTextLayout(text,static_cast<UINT32>(len),fmt.Get(),wDip,hDip,layout.GetAddressOf()))){
   DWRITE_OVERHANG_METRICS overhang{};
   float ox=0.f,oy=0.f;
   if(SUCCEEDED(layout->GetOverhangMetrics(&overhang))){
    const InkBounds ink{-overhang.left,-overhang.top,wDip+overhang.right,hDip+overhang.bottom};
    const int alignX=(dtFlags&DT_CENTER)?0:(dtFlags&DT_RIGHT)?1:-1;
    const int alignY=(dtFlags&DT_VCENTER)?0:(dtFlags&DT_BOTTOM)?1:-1;
    const auto origin=inkOrigin(wDip,hDip,ink,alignX,alignY);
    const float scale=actualDpi/96.f;
    ox=snapToPixelGrid(origin.x,scale);oy=snapToPixelGrid(origin.y,scale);
   }
   cache.target->PushAxisAlignedClip(D2D1::RectF(0.f,0.f,wDip,hDip),D2D1_ANTIALIAS_MODE_ALIASED);
   cache.target->DrawTextLayout(D2D1::Point2F(ox,oy),layout.Get(),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
   cache.target->PopAxisAlignedClip();
   const HRESULT hr=cache.target->EndDraw();
   if(hr==D2DERR_RECREATE_TARGET)cache.target.Reset();
   return SUCCEEDED(hr);
  }
 }
 cache.target->DrawText(text,static_cast<UINT32>(len),fmt.Get(),D2D1::RectF(0.f,0.f,wDip,hDip),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
 const HRESULT hr=cache.target->EndDraw();
 if(hr==D2DERR_RECREATE_TARGET)cache.target.Reset();
 return SUCCEEDED(hr);
}
// Measured ink width in DIP of a dialog label (zh/en alike), from the
// same DirectWrite layout that draws it. 0 when unavailable; callers keep
// their design base width then.
inline float measureTextDip(const wchar_t* text,float dipSize=13.f,
                            DWRITE_FONT_WEIGHT weight=DWRITE_FONT_WEIGHT_NORMAL) noexcept {
 if(!text||!*text)return 0.f;
 auto& cache=dwCache();
 if(!cache.ensure())return 0.f;
 Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt;
 if(FAILED(cache.dwrite->CreateTextFormat(cache.family,nullptr,weight,DWRITE_FONT_STYLE_NORMAL,
     DWRITE_FONT_STRETCH_NORMAL,dipSize,L"zh-CN",fmt.GetAddressOf())))return 0.f;
 fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
 Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
 if(FAILED(cache.dwrite->CreateTextLayout(text,static_cast<UINT32>(lstrlenW(text)),fmt.Get(),
     4096.f,64.f,layout.GetAddressOf())))return 0.f;
 DWRITE_OVERHANG_METRICS overhang{};
 if(FAILED(layout->GetOverhangMetrics(&overhang)))return 0.f;
 return 4096.f+overhang.right+overhang.left;
}
// Content-sized dialog button width in DIP: widest candidate label's ink
// plus derived padding, never below the design base width.
inline int buttonWidthDip(std::initializer_list<const wchar_t*> candidates,int baseDip,
                          ButtonDensity density=ButtonDensity::regular,float dipSize=13.f) noexcept {
 float widest=0.f;
 for(auto* candidate:candidates)widest=(std::max)(widest,measureTextDip(candidate,dipSize));
 return static_cast<int>(std::ceil(contentButtonWidth(widest,dipSize,density,float(baseDip))));
}
inline bool roundedD2D(HDC dc,const RECT& r,int diameter,COLORREF color) noexcept {
 if(!dc||r.right<=r.left||r.bottom<=r.top)return false;
 auto& cache=dwCache();
 if(!cache.ensure())return false;
 if(FAILED(cache.target->BindDC(dc,&r)))return false;
 cache.target->SetDpi(96.f,96.f);
 cache.target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
 Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
 if(FAILED(cache.target->CreateSolidColorBrush(D2D1::ColorF(colorrefToRgb(color),1.f),brush.GetAddressOf())))return false;
 const float w=float(r.right-r.left),h=float(r.bottom-r.top);
 const float radius=(std::min)({float(diameter)*.5f,w*.5f,h*.5f});
 cache.target->BeginDraw();
 if(radius>0.f)cache.target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(0.f,0.f,w,h),radius,radius),brush.Get());
 else cache.target->FillRectangle(D2D1::RectF(0.f,0.f,w,h),brush.Get());
 const HRESULT hr=cache.target->EndDraw();
 if(hr==D2DERR_RECREATE_TARGET)cache.target.Reset();
 return SUCCEEDED(hr);
}
inline bool drawCloseD2D(HDC dc,const RECT& r,int s,float strokeWidth,COLORREF ink) noexcept {
 if(!dc||r.right<=r.left||r.bottom<=r.top||s<=0)return false;
 auto& cache=dwCache();
 if(!cache.ensure())return false;
 if(FAILED(cache.target->BindDC(dc,&r)))return false;
 cache.target->SetDpi(96.f,96.f);
 cache.target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
 Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
 if(FAILED(cache.target->CreateSolidColorBrush(D2D1::ColorF(colorrefToRgb(ink),1.f),brush.GetAddressOf())))return false;
 const float cx=float(r.right-r.left)*.5f,cy=float(r.bottom-r.top)*.5f,fs=float(s);
 cache.target->BeginDraw();
 cache.target->DrawLine(D2D1::Point2F(cx-fs,cy-fs),D2D1::Point2F(cx+fs,cy+fs),brush.Get(),strokeWidth,cache.roundCap.Get());
 cache.target->DrawLine(D2D1::Point2F(cx+fs,cy-fs),D2D1::Point2F(cx-fs,cy+fs),brush.Get(),strokeWidth,cache.roundCap.Get());
 const HRESULT hr=cache.target->EndDraw();
 if(hr==D2DERR_RECREATE_TARGET)cache.target.Reset();
 return SUCCEEDED(hr);
}
// Direct2D may return background pixels one step off, and faint glyph edges land next to the
// key colour. The colour key only matches exactly, so those pixels stayed on the glass as dark
// specks around buttons and labels. Put near-key pixels back to the key.
inline void snapKey(HDC dc,const RECT& r,COLORREF key)noexcept{
 const int w=r.right-r.left,h=r.bottom-r.top;if(!dc||w<=0||h<=0)return;
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(info.bmiHeader);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;
 info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
 void* bits=nullptr;HDC mem=CreateCompatibleDC(dc);if(!mem)return;
 HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
 if(bitmap&&bits){
  auto old=SelectObject(mem,bitmap);
  if(BitBlt(mem,0,0,w,h,dc,r.left,r.top,SRCCOPY)){
   GdiFlush();
   const int kr=GetRValue(key),kg=GetGValue(key),kb=GetBValue(key);bool changed=false;
   auto* p=static_cast<BYTE*>(bits);
   for(int n=w*h;n>0;--n,p+=4){
    const int db=p[0]-kb,dg=p[1]-kg,dr=p[2]-kr;
    if((db|dg|dr)==0||db<-4||db>4||dg<-4||dg>4||dr<-4||dr>4)continue;
    p[0]=BYTE(kb);p[1]=BYTE(kg);p[2]=BYTE(kr);changed=true;
   }
   if(changed)BitBlt(dc,r.left,r.top,w,h,mem,0,0,SRCCOPY);
  }
  SelectObject(mem,old);
 }
 if(bitmap)DeleteObject(bitmap);
 DeleteDC(mem);
}
// Solid windows can antialias directly against their known background.
inline void roundedAA(HDC dc,RECT r,int diameter,COLORREF color){
 if(!roundedD2D(dc,r,diameter,color))rounded(dc,r,diameter,color);
}
inline constexpr UINT_PTR popupGlassId=0xD4581;
struct KeyedGlass {
 HWND hwnd=nullptr;LiquidGlass scene;HBRUSH keyBrush=nullptr;COLORREF key=0;bool dark=false;
 ~KeyedGlass(){scene.reset();if(keyBrush)DeleteObject(keyBrush);}
 static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR ref){
  auto* self=reinterpret_cast<KeyedGlass*>(ref);
  if(msg==WM_NCDESTROY){
   RemoveWindowSubclass(hwnd,proc,id);RemovePropW(hwnd,L"Daste.PopupKeyedGlass");
   RemovePropW(hwnd,L"Daste.PopupBackdrop");delete self;return DefSubclassProc(hwnd,msg,wp,lp);
  }
  if(msg==WM_SHOWWINDOW&&!wp)self->scene.visible(false);
  if(msg==WM_WINDOWPOSCHANGED||msg==WM_ACTIVATE||msg==WM_ACTIVATEAPP){
   self->scene.visible(IsWindowVisible(hwnd)&&!IsIconic(hwnd));self->scene.sync();
  }
  if(msg==WM_SIZE&&LOWORD(lp)&&HIWORD(lp))self->scene.resize(LOWORD(lp),HIWORD(lp),float(effectiveDpi(hwnd)));
  return DefSubclassProc(hwnd,msg,wp,lp);
 }
};
inline KeyedGlass* keyed(HWND hwnd){return reinterpret_cast<KeyedGlass*>(GetPropW(hwnd,L"Daste.PopupKeyedGlass"));}
inline bool hasMaterial(HWND hwnd)noexcept{return keyed(hwnd)!=nullptr;}
inline bool smoothShapes(HWND child,const LiquidGlass::ControlShape* shapes,std::size_t count){
 if(auto* s=keyed(GetParent(child)))return s->scene.paintControl(child,shapes,count);
 return false;
}
inline void removeShapes(HWND child){if(auto* s=keyed(GetParent(child)))s->scene.removeControl(child);}
inline void roundedControl(HWND child,HDC dc,RECT r,int diameter,COLORREF color,bool high){
 const LiquidGlass::ControlShape shape{r,float(diameter)*.5f,color};
 if(!high&&smoothShapes(child,&shape,1)){
  // The visible AA contour is behind the native HWND. Its opaque inner
  // hit target must not reach the translucent edge or blend with the key.
  InflateRect(&r,-1,-1);if(r.right>r.left&&r.bottom>r.top)rounded(dc,r,(std::max)(0,diameter-2),color);
 }else if(high||keyed(GetParent(child)))rounded(dc,r,diameter,color);
 else roundedAA(dc,r,diameter,color);
}
inline bool materialAllowed(bool high){
 if(high)return false;
 BOOL composition=FALSE,reader=FALSE;HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
 if(FAILED(DwmIsCompositionEnabled(&composition))||!composition||
    (SystemParametersInfoW(SPI_GETSCREENREADER,0,&reader,0)&&reader)||
    (SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON)))return false;
 DWORD value=1,size=sizeof(value);
 const LONG status=RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"EnableTransparency",RRF_RT_REG_DWORD,nullptr,&value,&size);
 return status==ERROR_SUCCESS?value!=0:status==ERROR_FILE_NOT_FOUND||status==ERROR_PATH_NOT_FOUND;
}
inline void clearKeyed(HWND hwnd){
 if(auto* old=keyed(hwnd)){
  RemovePropW(hwnd,L"Daste.PopupKeyedGlass");RemovePropW(hwnd,L"Daste.PopupBackdrop");
  RemoveWindowSubclass(hwnd,KeyedGlass::proc,popupGlassId);delete old;
 }
 const auto ex=GetWindowLongPtrW(hwnd,GWL_EXSTYLE);
 if(ex&(WS_EX_NOREDIRECTIONBITMAP|WS_EX_LAYERED)){
  SetWindowLongPtrW(hwnd,GWL_EXSTYLE,ex&~LONG_PTR(WS_EX_NOREDIRECTIONBITMAP|WS_EX_LAYERED));
  SetWindowPos(hwnd,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
 }
}
inline bool ensureKeyed(HWND hwnd,bool dark){
 auto* old=keyed(hwnd);if(old&&old->dark==dark&&old->scene.refracting())return true;
 clearKeyed(hwnd);
 try{
  auto state=std::make_unique<KeyedGlass>();state->hwnd=hwnd;state->dark=dark;
  // A reserved near-theme color, never the actual themed control color.
  state->key=dark?RGB(21,26,33):RGB(233,238,243);
  state->keyBrush=CreateSolidBrush(state->key);if(!state->keyBrush)return false;
  // No per-pixel GDI alpha, no SDK controller over child HWNDs.
  auto ex=GetWindowLongPtrW(hwnd,GWL_EXSTYLE);
  SetWindowLongPtrW(hwnd,GWL_EXSTYLE,(ex&~LONG_PTR(WS_EX_NOREDIRECTIONBITMAP))|WS_EX_LAYERED);
  if(!SetLayeredWindowAttributes(hwnd,state->key,255,LWA_COLORKEY|LWA_ALPHA)){clearKeyed(hwnd);return false;}
  state->scene.attach(hwnd,26.f,dark?darkPanel.bg:lightPanel.bg,12,true);
  if(!state->scene.refracting()||!GetPropW(hwnd,L"Daste.LiveBlurValue")){clearKeyed(hwnd);return false;}
  if(!SetWindowSubclass(hwnd,KeyedGlass::proc,popupGlassId,reinterpret_cast<DWORD_PTR>(state.get()))){clearKeyed(hwnd);return false;}
  if(!SetPropW(hwnd,L"Daste.PopupKeyedGlass",reinterpret_cast<HANDLE>(state.get()))){
   RemoveWindowSubclass(hwnd,KeyedGlass::proc,popupGlassId);clearKeyed(hwnd);return false;
  }
  SetPropW(hwnd,L"Daste.PopupBackdrop",reinterpret_cast<HANDLE>(INT_PTR(8)));
  state->scene.visible(IsWindowVisible(hwnd)!=FALSE);state.release();return true;
 }catch(...){clearKeyed(hwnd);return false;}
}
inline void frame(HWND hwnd,bool dark,bool high,int mode=0){
 // Native GDI controls remain SDR even when the desktop compositor is HDR.
 SetPropW(hwnd,L"Daste.DialogHdrOutput",reinterpret_cast<HANDLE>(INT_PTR(1)));
 BOOL on=dark&&!high;DwmSetWindowAttribute(hwnd,20,&on,sizeof(on));
 DWORD corner=high?1:2;DwmSetWindowAttribute(hwnd,33,&corner,sizeof(corner));
 DWORD border=0xffffffffu;DwmSetWindowAttribute(hwnd,34,&border,sizeof(border));
 DWORD none=1;DwmSetWindowAttribute(hwnd,38,&none,sizeof(none));
 BOOL hostBrush=FALSE;DwmSetWindowAttribute(hwnd,17,&hostBrush,sizeof(hostBrush));
 MARGINS clear{};DwmExtendFrameIntoClientArea(hwnd,&clear);
 const auto style=GetWindowLongPtrW(hwnd,GWL_STYLE);
 if(!(style&WS_CLIPCHILDREN))SetWindowLongPtrW(hwnd,GWL_STYLE,style|WS_CLIPCHILDREN);
 if(mode==8&&materialAllowed(high)&&ensureKeyed(hwnd,dark)){
  DWORD flat=1,noBorder=0xfffffffeu;DwmSetWindowAttribute(hwnd,33,&flat,sizeof(flat));DwmSetWindowAttribute(hwnd,34,&noBorder,sizeof(noBorder));
  DWMNCRENDERINGPOLICY noFrame=DWMNCRP_DISABLED;DwmSetWindowAttribute(hwnd,DWMWA_NCRENDERING_POLICY,&noFrame,sizeof(noFrame));
  RemovePropW(hwnd,L"Daste.PopupSolidSafety");return;
 }
 clearKeyed(hwnd);RemovePropW(hwnd,L"Daste.PopupBackdrop");
 // Restore native chrome on the solid/accessibility fallback.
 DWMNCRENDERINGPOLICY nativeFrame=DWMNCRP_USEWINDOWSTYLE;DwmSetWindowAttribute(hwnd,DWMWA_NCRENDERING_POLICY,&nativeFrame,sizeof(nativeFrame));
 DwmSetWindowAttribute(hwnd,33,&corner,sizeof(corner));DwmSetWindowAttribute(hwnd,34,&border,sizeof(border));
 if(mode&&!high)SetPropW(hwnd,L"Daste.PopupSolidSafety",reinterpret_cast<HANDLE>(INT_PTR(1)));
 else RemovePropW(hwnd,L"Daste.PopupSolidSafety");
}
inline HBRUSH background(HWND hwnd,HBRUSH solid){auto* s=keyed(hwnd);return s?s->keyBrush:solid;}
inline bool erase(HWND hwnd,HDC dc){
 auto* s=keyed(hwnd);RECT r{};return s&&GetClientRect(hwnd,&r)&&FillRect(dc,&r,s->keyBrush)!=0;
}
inline HBRUSH labelBackground(HWND hwnd,HWND child,HDC dc,HBRUSH solid){
 SetBkMode(dc,TRANSPARENT);
 wchar_t cls[32]{};GetClassNameW(child,cls,32);
 // Key out the background of ordinary static labels, never the edit or
 // hotkey controls. Their text remains on the normal GDI foreground.
 if(lstrcmpiW(cls,L"Static")==0){
  if(auto* s=keyed(hwnd)){SetBkColor(dc,s->key);return s->keyBrush;}
 }
 return solid;
}
inline void refresh(HWND hwnd,bool dark,bool high,int mode){
 frame(hwnd,dark,high,mode);
 RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}
inline bool button(DRAWITEMSTRUCT* d,HFONT font,const PanelTheme& t,bool primary,bool high){
 if(!d||d->CtlType!=ODT_BUTTON)return false;
 const bool disabled=(d->itemState&ODS_DISABLED)!=0,pressed=(d->itemState&ODS_SELECTED)!=0;
 HDC dc=d->hDC;RECT r=d->rcItem;
 const int saved=SaveDC(dc);if(!saved)return false;
 const auto dpi=effectiveDpi(d->hwndItem);const int corner=MulDiv(12,int(dpi),96);
 const auto* glass=keyed(GetParent(d->hwndItem));
 const COLORREF bg=high?GetSysColor(COLOR_BTNFACE):glass?glass->key:rgb(t.bg);
 POINT cursor{};GetCursorPos(&cursor);ScreenToClient(d->hwndItem,&cursor);
 const bool hover=!disabled&&PtInRect(&r,cursor);
 const COLORREF surface=high?GetSysColor(pressed?COLOR_HIGHLIGHT:COLOR_BTNFACE):
   primary?mix(rgb(t.selection),RGB(255,255,255),pressed?0.f:hover?.12f:0.f):
   rgb(disabled?t.toolbar:pressed||hover?t.active:t.card);
 const COLORREF ink=high?GetSysColor(disabled?COLOR_GRAYTEXT:pressed?COLOR_HIGHLIGHTTEXT:COLOR_BTNTEXT):rgb(disabled?t.muted:primary?0x171717:t.foreground);
 SetDCBrushColor(dc,bg);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
 RECT body=r;InflateRect(&body,-1,-1);
 roundedControl(d->hwndItem,dc,body,corner,surface,high);
 wchar_t label[256]{};GetWindowTextW(d->hwndItem,label,256);
 if(high||!drawTextDW(dc,r,label,-1,13.f,DWRITE_FONT_WEIGHT_NORMAL,ink,dpi,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS)){
  if(font)SelectObject(dc,font);
  SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);DrawTextW(dc,label,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
 }
 if(glass)snapKey(dc,r,glass->key);
 if((d->itemState&ODS_FOCUS)&&!(d->itemState&ODS_NOFOCUSRECT)){
  InflateRect(&r,-3,-3);auto pen=CreatePen(PS_SOLID,1,high?GetSysColor(COLOR_WINDOWTEXT):rgb(primary?0x59401b:t.selection));
  if(pen){auto p=SelectObject(dc,pen);auto b=SelectObject(dc,GetStockObject(NULL_BRUSH));RoundRect(dc,r.left,r.top,r.right,r.bottom,corner,corner);SelectObject(dc,b);SelectObject(dc,p);DeleteObject(pen);}
 }
 RestoreDC(dc,saved);return true;
}

// Keep the real BUTTON HWND and keyboard/accessibility behavior. Only
// refresh its visual state when the pointer enters or leaves.
inline LRESULT CALLBACK hoverButton(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
 if(msg==WM_NCDESTROY){removeShapes(hwnd);RemoveWindowSubclass(hwnd,hoverButton,id);return DefSubclassProc(hwnd,msg,wp,lp);}
 if(msg==WM_SHOWWINDOW&&!wp)removeShapes(hwnd);
 if(msg==WM_MOUSEMOVE&&!GetPropW(hwnd,L"Daste.ButtonHover")){
  TRACKMOUSEEVENT e{sizeof(e),TME_LEAVE,hwnd,0};TrackMouseEvent(&e);SetPropW(hwnd,L"Daste.ButtonHover",reinterpret_cast<HANDLE>(INT_PTR(1)));InvalidateRect(hwnd,nullptr,FALSE);
 }
 if(msg==WM_MOUSELEAVE){RemovePropW(hwnd,L"Daste.ButtonHover");InvalidateRect(hwnd,nullptr,FALSE);}
 return DefSubclassProc(hwnd,msg,wp,lp);
}
inline constexpr int closeId=2389,titleId=2388;
struct HeaderState{
 PanelTheme theme;HFONT titleFont=nullptr;
 ~HeaderState(){if(titleFont)DeleteObject(titleFont);}
 static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR ref){
  auto* self=reinterpret_cast<HeaderState*>(ref);
  if(msg==WM_NCDESTROY){RemoveWindowSubclass(hwnd,proc,id);RemovePropW(hwnd,L"Daste.DialogCustomHeader");delete self;return DefSubclassProc(hwnd,msg,wp,lp);}
  if(msg==WM_COMMAND&&LOWORD(wp)==closeId){PostMessageW(hwnd,WM_CLOSE,0,0);return 0;}
  if(msg==WM_DRAWITEM){
   auto* d=reinterpret_cast<DRAWITEMSTRUCT*>(lp);
   if(d&&d->CtlID==closeId){
    auto dc=d->hDC;auto r=d->rcItem;int saved=SaveDC(dc);
    auto* glass=keyed(hwnd);auto bg=glass?glass->key:rgb(self->theme.bg);
    SetDCBrushColor(dc,bg);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    const bool hot=GetPropW(d->hwndItem,L"Daste.ButtonHover")!=nullptr;
    // Small actual button surface retains a reliable hit target on keyed HWND.
    RECT body=r;const int inset=px(hwnd,2);InflateRect(&body,-inset,-inset);
    roundedControl(d->hwndItem,dc,body,px(hwnd,10),rgb(hot?self->theme.active:self->theme.toolbar),false);
    const int x=(r.left+r.right)/2,y=(r.top+r.bottom)/2,s=px(hwnd,5);
    if(!drawCloseD2D(dc,r,s,float((std::max)(1,px(hwnd,1))),rgb(self->theme.foreground))){
     if(auto pen=CreatePen(PS_SOLID,(std::max)(1,px(hwnd,1)),rgb(self->theme.foreground))){
      auto old=SelectObject(dc,pen);
      MoveToEx(dc,x-s,y-s,nullptr);LineTo(dc,x+s+1,y+s+1);
      MoveToEx(dc,x+s,y-s,nullptr);LineTo(dc,x-s-1,y+s+1);
      SelectObject(dc,old);DeleteObject(pen);
     }
    }
    if(glass)snapKey(dc,d->rcItem,glass->key);
    if(saved)RestoreDC(dc,saved);return TRUE;
   }
  }
  if(msg==WM_NCHITTEST){
   const auto result=DefSubclassProc(hwnd,msg,wp,lp);
   POINT p{short(LOWORD(lp)),short(HIWORD(lp))};ScreenToClient(hwnd,&p);
   RECT r{};GetClientRect(hwnd,&r);
   if(result==HTCLIENT&&p.y>=0&&p.y<px(hwnd,38)&&p.x>=0&&p.x<r.right-px(hwnd,46))return HTCAPTION;
   return result;
  }
  return DefSubclassProc(hwnd,msg,wp,lp);
 }
};
inline constexpr UINT_PTR labelSubclassId=0xD4586;
struct LabelState {
 float dipSize=13.f;
 DWRITE_FONT_WEIGHT weight=DWRITE_FONT_WEIGHT_NORMAL;
 UINT32 inkRgb=0,bgRgb=0;
 HBRUSH bgBrush=nullptr;
 ~LabelState(){if(bgBrush)DeleteObject(bgBrush);}
 static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR ref){
  auto* self=reinterpret_cast<LabelState*>(ref);
  if(msg==WM_NCDESTROY){
   RemoveWindowSubclass(hwnd,proc,id);RemovePropW(hwnd,L"Daste.DWLabel");delete self;
   return DefSubclassProc(hwnd,msg,wp,lp);
  }
  if(!self)return DefSubclassProc(hwnd,msg,wp,lp);
  if(msg==WM_ERASEBKGND)return 1;
  if(msg==WM_SETTEXT){
   const LRESULT res=DefSubclassProc(hwnd,msg,wp,lp);
   InvalidateRect(hwnd,nullptr,TRUE);
   return res;
  }
  if(msg==WM_PAINT){
   PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);
   if(dc){
    RECT r{};GetClientRect(hwnd,&r);
    auto* glass=keyed(GetParent(hwnd));
    FillRect(dc,&r,glass&&glass->keyBrush?glass->keyBrush:self->bgBrush);
    const int len=GetWindowTextLengthW(hwnd);
    if(len>0){
     std::wstring text(static_cast<std::size_t>(len)+1,L'\0');
     const int actual=GetWindowTextW(hwnd,text.data(),len+1);
     if(actual>0){
      const auto st=GetWindowLongPtrW(hwnd,GWL_STYLE);
      const auto typ=st&SS_TYPEMASK;
      DWORD dtFlags=(st&SS_CENTERIMAGE)?(DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS):DT_WORDBREAK;
      if(typ==SS_CENTER)dtFlags|=DT_CENTER;
      else if(typ==SS_RIGHT)dtFlags|=DT_RIGHT;
      if(st&SS_NOPREFIX)dtFlags|=DT_NOPREFIX;
      const UINT dpi=effectiveDpi(hwnd);
      const COLORREF ink=rgb(self->inkRgb);
      if(!drawTextDW(dc,r,text.c_str(),actual,self->dipSize,self->weight,ink,dpi,dtFlags)){
       const int saved=SaveDC(dc);
       if(auto f=reinterpret_cast<HFONT>(SendMessageW(hwnd,WM_GETFONT,0,0)))SelectObject(dc,f);
       SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);
       DrawTextW(dc,text.c_str(),actual,&r,dtFlags);
       if(saved)RestoreDC(dc,saved);
      }
     }
    }
    if(glass)snapKey(dc,r,glass->key);
    EndPaint(hwnd,&ps);
   }
   return 0;
  }
  return DefSubclassProc(hwnd,msg,wp,lp);
 }
};
inline bool styleLabel(HWND child,float dipSize,DWRITE_FONT_WEIGHT weight,UINT32 inkRgb,UINT32 bgRgb){
 if(!child||GetPropW(child,L"Daste.DWLabel"))return false;
 const auto typ=GetWindowLongPtrW(child,GWL_STYLE)&SS_TYPEMASK;
 if(typ!=SS_LEFT&&typ!=SS_CENTER&&typ!=SS_RIGHT&&typ!=SS_SIMPLE&&typ!=SS_LEFTNOWORDWRAP)return false;
 auto state=std::make_unique<LabelState>();
 state->dipSize=dipSize;state->weight=weight;state->inkRgb=inkRgb;state->bgRgb=bgRgb;
 state->bgBrush=CreateSolidBrush(rgb(bgRgb));
 if(!state->bgBrush)return false;
 if(!SetWindowSubclass(child,LabelState::proc,labelSubclassId,reinterpret_cast<DWORD_PTR>(state.get())))return false;
 SetPropW(child,L"Daste.DWLabel",reinterpret_cast<HANDLE>(INT_PTR(1)));
 state.release();
 InvalidateRect(child,nullptr,TRUE);
 return true;
}
inline void styleLabels(HWND hwnd,const PanelTheme& t,bool high,float dipSize=13.f,DWRITE_FONT_WEIGHT weight=DWRITE_FONT_WEIGHT_NORMAL){
 if(high)return;
 for(HWND c=GetWindow(hwnd,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)){
  wchar_t cls[32]{};GetClassNameW(c,cls,32);
  if(lstrcmpiW(cls,L"Static")==0)styleLabel(c,dipSize,weight,t.foreground,t.bg);
 }
}
inline bool header(HWND hwnd,const PanelTheme& t,bool high){
 // Keep the native caption and controls in accessibility fallback mode.
 if(high)return true;
 auto state=std::make_unique<HeaderState>();state->theme=t;
 state->titleFont=font(effectiveDpi(hwnd),14,FW_SEMIBOLD);
 if(!state->titleFont)return false;
 RECT r{};GetClientRect(hwnd,&r);wchar_t title[256]{};GetWindowTextW(hwnd,title,256);
 auto label=CreateWindowExW(0,L"STATIC",title,WS_CHILD|WS_VISIBLE|SS_LEFT|SS_NOPREFIX|SS_CENTERIMAGE,px(hwnd,20),px(hwnd,8),(std::max)(1,int(r.right)-px(hwnd,68)),px(hwnd,24),hwnd,reinterpret_cast<HMENU>(INT_PTR(titleId)),GetModuleHandleW(nullptr),nullptr);
 auto close=CreateWindowExW(0,L"BUTTON",L"Close",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,r.right-px(hwnd,35),px(hwnd,5),px(hwnd,30),px(hwnd,30),hwnd,reinterpret_cast<HMENU>(INT_PTR(closeId)),GetModuleHandleW(nullptr),nullptr);
 if(!label||!close){if(label)DestroyWindow(label);if(close)DestroyWindow(close);return false;}
 SendMessageW(label,WM_SETFONT,reinterpret_cast<WPARAM>(state->titleFont),FALSE);
 styleLabel(label,14.f,DWRITE_FONT_WEIGHT_SEMI_BOLD,t.foreground,t.bg);
 SetWindowSubclass(close,hoverButton,0xD4584,0);
 if(!SetWindowSubclass(hwnd,HeaderState::proc,0xD4585,reinterpret_cast<DWORD_PTR>(state.get()))){DestroyWindow(label);DestroyWindow(close);return false;}
 SetPropW(hwnd,L"Daste.DialogCustomHeader",reinterpret_cast<HANDLE>(INT_PTR(1)));
 state.release();return true;
}
inline void styleButtons(HWND hwnd){
 for(HWND c=GetWindow(hwnd,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)){
  wchar_t cls[32]{};GetClassNameW(c,cls,32);
  if(lstrcmpiW(cls,L"Button")==0&&(GetWindowLongPtrW(c,GWL_STYLE)&BS_TYPEMASK)==BS_OWNERDRAW)
    SetWindowSubclass(c,hoverButton,0xD4584,0);
 }
}
}
}
