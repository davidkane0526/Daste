#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <commctrl.h>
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
// The Win32 child HWNDs are not rendered into the D2D premultiplied
// swapchain. SDK bottom targets and zero-alpha GDI backgrounds can hide
// the entire client area on real GPUs. Until a composited native-control
// surface is visually validated, keep modal controls fully opaque.
inline bool hasMaterial(HWND)noexcept{return false;}
inline void frame(HWND hwnd,bool dark,bool high,int mode=0){
 BOOL on=dark&&!high;DwmSetWindowAttribute(hwnd,20,&on,sizeof(on));
 DWORD corner=high?1:2;DwmSetWindowAttribute(hwnd,33,&corner,sizeof(corner));
 DWORD none=1;DwmSetWindowAttribute(hwnd,38,&none,sizeof(none));
 BOOL hostBrush=FALSE;DwmSetWindowAttribute(hwnd,17,&hostBrush,sizeof(hostBrush));
 MARGINS clear{};DwmExtendFrameIntoClientArea(hwnd,&clear);
 const auto style=GetWindowLongPtrW(hwnd,GWL_STYLE);
 const auto ex=GetWindowLongPtrW(hwnd,GWL_EXSTYLE);
 if(!(style&WS_CLIPCHILDREN)||ex&(WS_EX_NOREDIRECTIONBITMAP|WS_EX_LAYERED)){
  SetWindowLongPtrW(hwnd,GWL_STYLE,style|WS_CLIPCHILDREN);
  SetWindowLongPtrW(hwnd,GWL_EXSTYLE,ex&~LONG_PTR(WS_EX_NOREDIRECTIONBITMAP|WS_EX_LAYERED));
  SetWindowPos(hwnd,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
 }
 RemovePropW(hwnd,L"Daste.PopupBackdrop");
 if(mode&&!high)SetPropW(hwnd,L"Daste.PopupSolidSafety",reinterpret_cast<HANDLE>(INT_PTR(1)));
 else RemovePropW(hwnd,L"Daste.PopupSolidSafety");
}
inline HBRUSH background(HWND,HBRUSH solid){return solid;}
inline bool erase(HWND,HDC){return false;} // DefDlgProc erases with the opaque themed brush.
inline HBRUSH labelBackground(HWND,HWND,HDC dc,HBRUSH solid){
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
