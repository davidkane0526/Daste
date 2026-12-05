#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <commctrl.h>
#include <memory>
#include "NativeAcrylicBridge.h"
#include "LiquidGlass.h"
#include "LiveGlassAlpha.h"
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
inline bool materialAllowed(bool high){
 if(high)return false;
 BOOL composition=FALSE;HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
 if(FAILED(DwmIsCompositionEnabled(&composition))||!composition||
    (SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON)))return false;
 BOOL reader=FALSE;if(SystemParametersInfoW(SPI_GETSCREENREADER,0,&reader,0)&&reader)return false;
 DWORD value=1,size=sizeof(value);
 const LONG status=RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"EnableTransparency",RRF_RT_REG_DWORD,nullptr,&value,&size);
 return status==ERROR_SUCCESS?value!=0:status==ERROR_FILE_NOT_FOUND||status==ERROR_PATH_NOT_FOUND;
}
inline bool hasMaterial(HWND hwnd){return GetPropW(hwnd,L"Daste.PopupBackdrop")!=nullptr;}
inline constexpr UINT_PTR backdropSubclassId=0xD457E;
struct PopupNativeBackdrop{
 NativeAcrylicBridge bridge;
 LiquidGlass live;
 HWND window=nullptr;
 bool dark=false;int mode=0;
 static constexpr UINT focusMessage=WM_APP+0x34A;
 UINT32 tintRgb()const noexcept{return dark?0x20242b:0xf4f7fa;}
 bool startNative(){
  DWORD none=1;MARGINS all{-1,-1,-1,-1};
  DwmSetWindowAttribute(window,38,&none,sizeof(none));
  if(FAILED(DwmExtendFrameIntoClientArea(window,&all)))return false;
  return bridge.start(window,tintRgb(),12,65,mode,dark);
 }
 void stopLive(){
  live.reset();liveGlassAlpha::disable(window);
  RemovePropW(window,L"Daste.FocusGlassFallback");
 }
 ~PopupNativeBackdrop(){stopLive();}
 bool startLive(){
  if(live.refracting()){live.visible(true);return true;}
  bridge.reset();DWORD none=1;DwmSetWindowAttribute(window,38,&none,sizeof(none));
  MARGINS all{-1,-1,-1,-1};
  if(FAILED(DwmExtendFrameIntoClientArea(window,&all))||!liveGlassAlpha::enable(window))return false;
  // Slightly denser dialog tint protects text contrast on arbitrary desktops.
  live.attach(window,liveGlassAlpha::radiusFor(mode),tintRgb(),dark?48:38);
  if(!live.refracting()||!GetPropW(window,L"Daste.LiveBlurAmount")){stopLive();return false;}
  SetPropW(window,L"Daste.FocusGlassFallback",reinterpret_cast<HANDLE>(INT_PTR(mode)));
  live.visible(true);return true;
 }
 void focus(){
  if(!IsWindowVisible(window))return;
  const HWND fg=GetForegroundWindow();
  const bool active=fg==window||IsChild(window,fg);
  if(!active){
   if(live.refracting())return;
   if(!startLive()){stopLive();startNative();}
  }else{
   if(!live.refracting()&&bridge.active())return;
   stopLive();if(!startNative())startLive();
  }
  // On a failed native and independent path keep the original OS preset.
  if(!bridge.active()&&!live.refracting()){
   const DWORD type=popupSystemBackdrop(mode);MARGINS all{-1,-1,-1,-1};
   DwmSetWindowAttribute(window,38,&type,sizeof(type));DwmExtendFrameIntoClientArea(window,&all);
  }
  RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
 }
 static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR ref){
  auto* p=reinterpret_cast<PopupNativeBackdrop*>(ref);
  if(msg==WM_NCDESTROY){
   RemoveWindowSubclass(hwnd,proc,id);
   RemovePropW(hwnd,L"Daste.PopupNativeSession");
   RemovePropW(hwnd,L"Daste.PopupBackdrop");
   delete p;
   return DefSubclassProc(hwnd,msg,wp,lp);
  }
  if(msg==focusMessage){try{p->focus();}catch(...){}return 0;}
  if(msg==WM_ACTIVATE||msg==WM_ACTIVATEAPP)PostMessageW(hwnd,focusMessage,0,0);
  if(msg==WM_SHOWWINDOW){if(!wp)p->live.visible(false);else PostMessageW(hwnd,focusMessage,0,0);}
  if(msg==WM_WINDOWPOSCHANGED&&p->live.refracting())p->live.sync();
  if(msg==WM_SIZE&&p->live.refracting())p->live.resize(LOWORD(lp),HIWORD(lp),float(GetDpiForWindow(hwnd)));
  return DefSubclassProc(hwnd,msg,wp,lp);
 }
};
inline void destroyNative(HWND hwnd){
 auto* p=reinterpret_cast<PopupNativeBackdrop*>(RemovePropW(hwnd,L"Daste.PopupNativeSession"));
 if(p){RemoveWindowSubclass(hwnd,PopupNativeBackdrop::proc,backdropSubclassId);delete p;}
}
inline bool ensureNative(HWND hwnd,bool dark,int mode){
 auto* old=reinterpret_cast<PopupNativeBackdrop*>(GetPropW(hwnd,L"Daste.PopupNativeSession"));
 if(old&&old->mode==mode&&old->dark==dark&&(old->bridge.active()||old->live.refracting()))return true;
 destroyNative(hwnd);
 try{
  auto state=std::make_unique<PopupNativeBackdrop>();
  state->window=hwnd;state->mode=mode;state->dark=dark;
  // Keep normal HWND redirection for native child controls.
  if(!state->startNative())return false;
  if(!SetWindowSubclass(hwnd,PopupNativeBackdrop::proc,backdropSubclassId,reinterpret_cast<DWORD_PTR>(state.get())))return false;
  if(!SetPropW(hwnd,L"Daste.PopupNativeSession",reinterpret_cast<HANDLE>(state.get()))){
   RemoveWindowSubclass(hwnd,PopupNativeBackdrop::proc,backdropSubclassId);return false;
  }
  state.release();return true;
 }catch(...){return false;}
}
inline void frame(HWND hwnd,bool dark,bool high,int mode=0){
 if(!high){BOOL on=dark;DwmSetWindowAttribute(hwnd,20,&on,sizeof(on));DWORD corner=2;DwmSetWindowAttribute(hwnd,33,&corner,sizeof(corner));}
 RemovePropW(hwnd,L"Daste.PopupBackdrop");
 // Do not set WS_EX_NOREDIRECTIONBITMAP: EDIT, HOTKEY and TRACKBAR
 // need the ordinary Win32 child-control surface.
 if(mode&&materialAllowed(high)){
  const DWORD type=popupSystemBackdrop(mode);DWORD actual=0;MARGINS all{-1,-1,-1,-1};
  if(type!=1&&ensureNative(hwnd,dark,mode)){
   SetPropW(hwnd,L"Daste.PopupBackdrop",reinterpret_cast<HANDLE>(INT_PTR(type)));return;
  }
  // System preset is a compatibility fallback and may follow OS focus policy.
  destroyNative(hwnd);
  if(type!=1&&SUCCEEDED(DwmSetWindowAttribute(hwnd,38,&type,sizeof(type)))&&
     SUCCEEDED(DwmExtendFrameIntoClientArea(hwnd,&all))&&
     SUCCEEDED(DwmGetWindowAttribute(hwnd,38,&actual,sizeof(actual)))&&actual==type){
   SetPropW(hwnd,L"Daste.PopupBackdrop",reinterpret_cast<HANDLE>(INT_PTR(actual)));return;
  }
 }
 destroyNative(hwnd);
 DWORD none=1;MARGINS clear{};DwmSetWindowAttribute(hwnd,38,&none,sizeof(none));DwmExtendFrameIntoClientArea(hwnd,&clear);
}
inline HBRUSH background(HWND hwnd,HBRUSH solid){
 return hasMaterial(hwnd)?static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)):solid;
}
inline bool erase(HWND hwnd,HDC dc){
 if(!hasMaterial(hwnd))return false;
 RECT r{};if(!GetClientRect(hwnd,&r))return false;
 // A zeroed redirection surface exposes the real DWM backdrop.
 return PatBlt(dc,0,0,r.right,r.bottom,BLACKNESS)!=FALSE;
}
inline HBRUSH labelBackground(HWND hwnd,HWND child,HDC dc,HBRUSH solid){
 // Only passive text uses the glass background. Native editing, checkbox
 // and trackbar controls retain their normal opaque themed surfaces.
 if(hasMaterial(hwnd)){
  wchar_t cls[32]{};
  if(GetClassNameW(child,cls,32)&&lstrcmpiW(cls,L"STATIC")==0){
   SetBkMode(dc,TRANSPARENT);SetBkColor(dc,RGB(0,0,0));
   return static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
  }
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
 const COLORREF bg=high?GetSysColor(COLOR_BTNFACE):hasMaterial(GetParent(d->hwndItem))?RGB(0,0,0):rgb(t.bg);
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
