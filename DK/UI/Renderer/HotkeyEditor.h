#pragma once
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include "PanelTheme.h"
#include "DialogInlineEdit.h"
namespace dk {
struct HotkeyEditor{
 PanelTheme theme{};bool chinese=false,dark=false,high=false;DWORD key=0;int materialMode=0;
 HFONT font=nullptr;HBRUSH bg=nullptr;
 ~HotkeyEditor(){if(font)DeleteObject(font);if(bg)DeleteObject(bg);}
 const wchar_t* tr(const wchar_t* en,const wchar_t* zh)const{return chinese?zh:en;}
 static COLORREF rgb(UINT32 c){return RGB(c>>16,(c>>8)&255,c&255);}
 static INT_PTR CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
  auto* s=reinterpret_cast<HotkeyEditor*>(GetWindowLongPtrW(hwnd,DWLP_USER));
  if(msg==WM_INITDIALOG){
   s=reinterpret_cast<HotkeyEditor*>(lp);SetWindowLongPtrW(hwnd,DWLP_USER,reinterpret_cast<LONG_PTR>(s));
   SetWindowTextW(hwnd,s->tr(L"Edit shortcut",L"\u7f16\u8f91\u5feb\u6377\u952e"));
   const UINT realDpi=GetDpiForWindow(hwnd)?GetDpiForWindow(hwnd):96;const UINT dpi=dialogChrome::effectiveDpi(hwnd);auto px=[&](int n){return MulDiv(n,int(dpi),96);};
   const int header=dialogChrome::headerHeight(s->high);
   RECT outer{0,0,px(390),px(190+header)};AdjustWindowRectExForDpi(&outer,static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_STYLE)),FALSE,static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)),realDpi);
   RECT r{};GetWindowRect(hwnd,&r);int w=outer.right-outer.left,h=outer.bottom-outer.top;SetWindowPos(hwnd,nullptr,(r.left+r.right-w)/2,(r.top+r.bottom-h)/2,w,h,SWP_NOZORDER|SWP_NOACTIVATE);
   s->font=dialogChrome::font(dpi);
   s->bg=CreateSolidBrush(rgb(s->theme.bg));dialogChrome::frame(hwnd,s->dark,s->high,s->materialMode);
   auto child=[&](const wchar_t* cls,const wchar_t* text,DWORD style,int id,int x,int y,int w,int h){
    auto c=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,px(x),px(y+header),px(w),px(h),hwnd,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);if(c&&s->font)SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(s->font),TRUE);return c;};
   child(L"STATIC",s->tr(L"Press the desired shortcut.",L"\u6309\u4e0b\u6240\u9700\u7684\u5feb\u6377\u952e\u3002"),SS_LEFT,100,20,18,350,24);
   auto edit=child(HOTKEY_CLASSW,L"",WS_TABSTOP|(s->high?WS_BORDER:0),2310,20,48,350,28);
   auto win=child(L"BUTTON",L"Windows (Win)",WS_TABSTOP|BS_AUTOCHECKBOX,2311,20,86,200,24);
   const int disableW=dialogChrome::buttonWidthDip({L"Disable",L"\u7981\u7528"},96);
   const int applyW=dialogChrome::buttonWidthDip({L"Apply",L"\u5e94\u7528"},96);
   const int cancelW=dialogChrome::buttonWidthDip({L"Cancel",L"\u53d6\u6d88"},96);
   child(L"BUTTON",s->tr(L"Disable",L"\u7981\u7528"),WS_TABSTOP|BS_OWNERDRAW,2312,20,139,disableW,30);
   child(L"BUTTON",s->tr(L"Apply",L"\u5e94\u7528"),WS_TABSTOP|BS_OWNERDRAW,IDOK,370-cancelW-10-applyW,139,applyW,30);
   child(L"BUTTON",s->tr(L"Cancel",L"\u53d6\u6d88"),WS_TABSTOP|BS_OWNERDRAW,IDCANCEL,370-cancelW,139,cancelW,30);
   if(!edit||!win){EndDialog(hwnd,IDCANCEL);return TRUE;}
   if(!dialogChrome::header(hwnd,s->theme,s->high)){EndDialog(hwnd,IDCANCEL);return TRUE;}
   dialogChrome::styleButtons(hwnd);
   if(!dialogChrome::styleInlineEdit(edit,s->theme,s->high,dialogChrome::InlineKind::shortcut,s->chinese)){EndDialog(hwnd,IDCANCEL);return TRUE;}
   SendMessageW(edit,HKM_SETHOTKEY,MAKEWORD(LOBYTE(s->key),HIBYTE(s->key)&~HOTKEYF_EXT),0);
   CheckDlgButton(hwnd,2311,(HIBYTE(s->key)&HOTKEYF_EXT)?BST_CHECKED:BST_UNCHECKED);SendMessageW(hwnd,DM_SETDEFID,IDOK,0);SetFocus(edit);return FALSE;
  }
  if(!s)return FALSE;
  if(msg==WM_DWMCOMPOSITIONCHANGED||msg==WM_SETTINGCHANGE||msg==WM_THEMECHANGED){dialogChrome::refresh(hwnd,s->dark,s->high,s->materialMode);return FALSE;}
  if(msg==WM_ACTIVATE){if(auto edit=GetDlgItem(hwnd,2310))InvalidateRect(edit,nullptr,TRUE);}
  if(msg==WM_ERASEBKGND&&dialogChrome::erase(hwnd,reinterpret_cast<HDC>(wp)))return TRUE;
  if(msg==WM_CTLCOLORDLG)return reinterpret_cast<INT_PTR>(dialogChrome::background(hwnd,s->bg));
  if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLORBTN){auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,rgb(s->theme.foreground));SetBkColor(dc,rgb(s->theme.bg));return reinterpret_cast<INT_PTR>(dialogChrome::labelBackground(hwnd,reinterpret_cast<HWND>(lp),dc,s->bg));}
  if(msg==WM_DRAWITEM){auto* d=reinterpret_cast<DRAWITEMSTRUCT*>(lp);if(d&&(d->CtlID==2312||d->CtlID==IDOK||d->CtlID==IDCANCEL)&&dialogChrome::button(d,s->font,s->theme,d->CtlID==IDOK,s->high))return TRUE;}
  if(msg==WM_COMMAND){switch(LOWORD(wp)){
   case 2312:s->key=0;EndDialog(hwnd,IDOK);return TRUE;
   case IDOK:{auto k=static_cast<DWORD>(SendDlgItemMessageW(hwnd,2310,HKM_GETHOTKEY,0,0));if(!LOBYTE(k))return TRUE;auto mods=(HIBYTE(k)&~HOTKEYF_EXT)|(IsDlgButtonChecked(hwnd,2311)==BST_CHECKED?HOTKEYF_EXT:0);s->key=MAKEWORD(LOBYTE(k),mods);EndDialog(hwnd,IDOK);return TRUE;}
   case IDCANCEL:EndDialog(hwnd,IDCANCEL);return TRUE;}}
  if(msg==WM_CLOSE){EndDialog(hwnd,IDCANCEL);return TRUE;}return FALSE;
 }
 bool run(HWND hwnd){
  INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_HOTKEY_CLASS};if(!InitCommonControlsEx(&cc))return false;
  struct alignas(4) Template{DLGTEMPLATE header;WORD menu=0,cls=0,title=0;} t{};
  t.header.style=WS_POPUP|WS_SYSMENU|DS_CENTER|(high?WS_CAPTION|DS_MODALFRAME:0);t.header.cdit=0;t.header.cx=290;t.header.cy=140;
  return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&t.header,hwnd,proc,reinterpret_cast<LPARAM>(this))==IDOK;
 }
};
}
