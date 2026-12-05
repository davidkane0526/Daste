#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <commctrl.h>
#include <memory>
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
inline HFONT font(UINT dpi){
 return CreateFontW(-MulDiv(14,dpi?dpi:96,96),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei");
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
 BOOL on=dark&&!high;DwmSetWindowAttribute(hwnd,20,&on,sizeof(on));
 DWORD corner=high?1:2;DwmSetWindowAttribute(hwnd,33,&corner,sizeof(corner));
 DWORD none=1;DwmSetWindowAttribute(hwnd,38,&none,sizeof(none));
 BOOL hostBrush=FALSE;DwmSetWindowAttribute(hwnd,17,&hostBrush,sizeof(hostBrush));
 MARGINS clear{};DwmExtendFrameIntoClientArea(hwnd,&clear);
 const auto style=GetWindowLongPtrW(hwnd,GWL_STYLE);
 if(!(style&WS_CLIPCHILDREN))SetWindowLongPtrW(hwnd,GWL_STYLE,style|WS_CLIPCHILDREN);
 if(mode==8&&materialAllowed(high)&&ensureKeyed(hwnd,dark)){
  RemovePropW(hwnd,L"Daste.PopupSolidSafety");return;
 }
 clearKeyed(hwnd);RemovePropW(hwnd,L"Daste.PopupBackdrop");
 if(mode&&!high)SetPropW(hwnd,L"Daste.PopupSolidSafety",reinterpret_cast<HANDLE>(INT_PTR(1)));
 else RemovePropW(hwnd,L"Daste.PopupSolidSafety");
}
inline HBRUSH background(HWND hwnd,HBRUSH solid){auto* s=keyed(hwnd);return s?s->keyBrush:solid;}
inline bool erase(HWND hwnd,HDC dc){
 auto* s=keyed(hwnd);RECT r{};return s&&GetClientRect(hwnd,&r)&&FillRect(dc,&r,s->keyBrush)!=0;
}
inline HBRUSH labelBackground(HWND,HWND,HDC dc,HBRUSH solid){
 // Native labels, edit fields, sliders and buttons remain opaque to keep
 // text readable even over bright, moving or highly saturated backgrounds.
 SetBkMode(dc,TRANSPARENT);return solid;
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
 const COLORREF bg=high?GetSysColor(COLOR_BTNFACE):rgb(t.bg);
 const COLORREF surface=high?GetSysColor(pressed?COLOR_HIGHLIGHT:COLOR_BTNFACE):rgb(disabled?t.toolbar:primary?(pressed?t.active:t.selection):(pressed?t.active:t.card));
 const COLORREF border=high?GetSysColor(COLOR_WINDOWTEXT):rgb(disabled?t.line:primary?t.selection:t.line);
 const COLORREF ink=high?GetSysColor(disabled?COLOR_GRAYTEXT:pressed?COLOR_HIGHLIGHTTEXT:COLOR_BTNTEXT):rgb(disabled?t.muted:primary&&!pressed?0x171717:t.foreground);
 SetDCBrushColor(dc,bg);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
 SetDCBrushColor(dc,surface);SetDCPenColor(dc,border);
 SelectObject(dc,GetStockObject(DC_BRUSH));SelectObject(dc,GetStockObject(DC_PEN));
 RoundRect(dc,r.left+1,r.top+1,r.right-1,r.bottom-1,corner,corner);
 wchar_t label[256]{};GetWindowTextW(d->hwndItem,label,256);
 if(font)SelectObject(dc,font);
 SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);DrawTextW(dc,label,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
 if((d->itemState&ODS_FOCUS)&&!(d->itemState&ODS_NOFOCUSRECT)){InflateRect(&r,-4,-4);DrawFocusRect(dc,&r);}
 RestoreDC(dc,saved);return true;
}
}
}
