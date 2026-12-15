#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <commctrl.h>
#include <memory>
#include <algorithm>
#include <cmath>
#include <objidl.h> // COM interfaces required by GDI+ with WIN32_LEAN_AND_MEAN.
#include <gdiplus.h>
#pragma comment(lib,"gdiplus.lib")
#include "LiquidGlass.h"
#pragma comment(lib,"comctl32.lib")
#include "PanelTheme.h"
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
inline int px(HWND hwnd,int value){const auto dpi=GetDpiForWindow(hwnd);return MulDiv(value,dpi?dpi:96,96);}
inline int headerHeight(bool high){return high?0:40;}
inline void rounded(HDC dc,RECT r,int radius,COLORREF color){
 SetDCBrushColor(dc,color);auto brush=SelectObject(dc,GetStockObject(DC_BRUSH));auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
 RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);SelectObject(dc,pen);SelectObject(dc,brush);
}
// Solid windows can antialias directly against their known background.
inline void roundedAA(HDC dc,RECT r,int diameter,COLORREF color){
 const float w=float(r.right-r.left),h=float(r.bottom-r.top);if(w<=0||h<=0)return;
 const float d=(std::min)({float(diameter),w,h});
 Gdiplus::Graphics g(dc);if(g.GetLastStatus()!=Gdiplus::Ok){rounded(dc,r,diameter,color);return;}
 g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
 Gdiplus::SolidBrush brush(Gdiplus::Color(255,GetRValue(color),GetGValue(color),GetBValue(color)));
 if(d<=0){g.FillRectangle(&brush,float(r.left),float(r.top),w,h);return;}
 Gdiplus::GraphicsPath path;const float x=float(r.left),y=float(r.top);
 path.AddArc(x,y,d,d,180.f,90.f);path.AddArc(x+w-d,y,d,d,270.f,90.f);
 path.AddArc(x+w-d,y+h-d,d,d,0.f,90.f);path.AddArc(x,y+h-d,d,d,90.f,90.f);path.CloseFigure();
 g.FillPath(&brush,&path);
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
  if(msg==WM_SIZE&&LOWORD(lp)&&HIWORD(lp))self->scene.resize(LOWORD(lp),HIWORD(lp),float(GetDpiForWindow(hwnd)));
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
 const auto dpi=GetDpiForWindow(d->hwndItem);const int corner=MulDiv(12,dpi?dpi:96,96);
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
 if(font)SelectObject(dc,font);
 SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);DrawTextW(dc,label,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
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
    // Native standalone dialogs do not require GDI+ initialization.
    if(auto pen=CreatePen(PS_SOLID,(std::max)(1,px(hwnd,1)),rgb(self->theme.foreground))){
     auto old=SelectObject(dc,pen);
     MoveToEx(dc,x-s,y-s,nullptr);LineTo(dc,x+s+1,y+s+1);
     MoveToEx(dc,x+s,y-s,nullptr);LineTo(dc,x-s-1,y+s+1);
     SelectObject(dc,old);DeleteObject(pen);
    }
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
inline bool header(HWND hwnd,const PanelTheme& t,bool high){
 // Keep the native caption and controls in accessibility fallback mode.
 if(high)return true;
 auto state=std::make_unique<HeaderState>();state->theme=t;
 state->titleFont=font(GetDpiForWindow(hwnd),14,FW_SEMIBOLD);
 if(!state->titleFont)return false;
 RECT r{};GetClientRect(hwnd,&r);wchar_t title[256]{};GetWindowTextW(hwnd,title,256);
 auto label=CreateWindowExW(0,L"STATIC",title,WS_CHILD|WS_VISIBLE|SS_LEFT|SS_NOPREFIX|SS_CENTERIMAGE,px(hwnd,20),px(hwnd,8),(std::max)(1,int(r.right)-px(hwnd,68)),px(hwnd,24),hwnd,reinterpret_cast<HMENU>(INT_PTR(titleId)),GetModuleHandleW(nullptr),nullptr);
 auto close=CreateWindowExW(0,L"BUTTON",L"Close",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,r.right-px(hwnd,35),px(hwnd,5),px(hwnd,30),px(hwnd,30),hwnd,reinterpret_cast<HMENU>(INT_PTR(closeId)),GetModuleHandleW(nullptr),nullptr);
 if(!label||!close){if(label)DestroyWindow(label);if(close)DestroyWindow(close);return false;}
 SendMessageW(label,WM_SETFONT,reinterpret_cast<WPARAM>(state->titleFont),FALSE);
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
