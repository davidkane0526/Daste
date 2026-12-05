#pragma once
#include "DialogChrome.h"
namespace dk::dialogChrome {
// Keep the native edit control and its text, caret, selection, tab order and
// accessibility. Paint only the unfocused presentation, without a plate.
struct InlineNumber {
 PanelTheme theme{};
 static bool editing(HWND hwnd){return GetFocus()==hwnd&&GetForegroundWindow()==GetParent(hwnd)&&IsWindowEnabled(hwnd);}
 static void paint(HWND hwnd,HDC dc,InlineNumber* state){
  RECT r{};GetClientRect(hwnd,&r);const int saved=SaveDC(dc);
  auto* glass=keyed(GetParent(hwnd));const auto bg=glass?glass->key:rgb(state->theme.bg);
  SetDCBrushColor(dc,bg);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
  auto font=reinterpret_cast<HFONT>(SendMessageW(hwnd,WM_GETFONT,0,0));
  if(font)SelectObject(dc,font);
  wchar_t value[16]{};GetWindowTextW(hwnd,value,16);
  SetBkMode(dc,TRANSPARENT);SetTextColor(dc,rgb(IsWindowEnabled(hwnd)?state->theme.foreground:state->theme.muted));
  r.right-=px(hwnd,2);
  DrawTextW(dc,value,-1,&r,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
  if(saved)RestoreDC(dc,saved);
 }
 static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR ref){
  auto* self=reinterpret_cast<InlineNumber*>(ref);
  if(msg==WM_NCDESTROY){RemovePropW(hwnd,L"Daste.InlineNumber");RemoveWindowSubclass(hwnd,proc,id);delete self;return DefSubclassProc(hwnd,msg,wp,lp);}
  if(!editing(hwnd)){
   if(msg==WM_ERASEBKGND)return 1;
   if(msg==WM_PAINT){PAINTSTRUCT ps{};auto dc=BeginPaint(hwnd,&ps);paint(hwnd,dc,self);EndPaint(hwnd,&ps);return 0;}
   if(msg==WM_PRINTCLIENT){paint(hwnd,reinterpret_cast<HDC>(wp),self);return 0;}
  }
  const auto result=DefSubclassProc(hwnd,msg,wp,lp);
  if(msg==WM_SETTEXT||msg==WM_SETFONT||msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_ENABLE||msg==EM_SETSEL){
   InvalidateRect(hwnd,nullptr,TRUE);
  }
  return result;
 }
};
inline bool styleInlineNumber(HWND hwnd,const PanelTheme& theme,bool high){
 if(high)return true;
 auto state=std::make_unique<InlineNumber>();state->theme=theme;
 if(!SetWindowSubclass(hwnd,InlineNumber::proc,0xD4588,reinterpret_cast<DWORD_PTR>(state.get())))return false;
 state.release();SetPropW(hwnd,L"Daste.InlineNumber",reinterpret_cast<HANDLE>(INT_PTR(1)));
 SendMessageW(hwnd,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(hwnd,2),px(hwnd,2)));
 InvalidateRect(hwnd,nullptr,TRUE);return true;
}
}
