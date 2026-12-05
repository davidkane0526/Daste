#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <string>
#include <algorithm>
#include <cwctype>
#include "PanelTheme.h"
#include "DialogInlineEdit.h"
#pragma comment(lib,"dwmapi.lib")
namespace dk {
struct NameDialog {
 static constexpr int inputId=2301, labelId=2300, hintId=2302;
 const wchar_t *title,*label,*hint,*ok,*cancel;
 std::wstring value;
 PanelTheme theme;
 bool dark=false,high=false;
 int materialMode=0;
 HFONT font=nullptr; HBRUSH bg=nullptr,edit=nullptr;
 bool allowEmpty=false,password=false,multiline=false,preserveWhitespace=false;
 unsigned maxLength=128;
 static COLORREF rgb(UINT32 c){return RGB((c>>16)&255,(c>>8)&255,c&255);}
 ~NameDialog(){if(font)DeleteObject(font);if(bg)DeleteObject(bg);if(edit)DeleteObject(edit);}
 static std::wstring trimmed(HWND hwnd){
   auto input=GetDlgItem(hwnd,inputId);auto count=GetWindowTextLengthW(input);std::wstring text(static_cast<size_t>(count)+1,L'\0');auto n=GetWindowTextW(input,text.data(),count+1);text.resize(static_cast<size_t>(n));
   auto self=reinterpret_cast<NameDialog*>(GetWindowLongPtrW(hwnd,DWLP_USER));if(self&&(self->preserveWhitespace||self->password))return text;
   auto first=text.find_first_not_of(L" \t\r\n"),last=text.find_last_not_of(L" \t\r\n");
   return first==std::wstring::npos?std::wstring{}:text.substr(first,last-first+1);
 }
 static INT_PTR CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
   auto* self=reinterpret_cast<NameDialog*>(GetWindowLongPtrW(hwnd,DWLP_USER));
   if(msg==WM_INITDIALOG){
     self=reinterpret_cast<NameDialog*>(lp);SetWindowLongPtrW(hwnd,DWLP_USER,reinterpret_cast<LONG_PTR>(self));
     SetWindowTextW(hwnd,self->title);auto dpi=GetDpiForWindow(hwnd);if(!dpi)dpi=96;
     auto px=[&](int v){return MulDiv(v,dpi,96);};
     self->font=dialogChrome::font(dpi);
     self->bg=CreateSolidBrush(rgb(self->theme.bg));self->edit=CreateSolidBrush(dialogChrome::editTone(self->theme));
     dialogChrome::frame(hwnd,self->dark,self->high,self->materialMode);
     // Explicit DIP sizing avoids the enormous dialog-unit scaling on high DPI.
     const int header=px(dialogChrome::headerHeight(self->high));
     RECT outer{0,0,px(self->multiline?660:368),px(self->multiline?420:170)+header};AdjustWindowRectExForDpi(&outer,static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_STYLE)),FALSE,static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)),dpi);
     RECT before{};GetWindowRect(hwnd,&before);auto ww=outer.right-outer.left,hh=outer.bottom-outer.top;
     SetWindowPos(hwnd,nullptr,(before.left+before.right-ww)/2,(before.top+before.bottom-hh)/2,ww,hh,SWP_NOZORDER|SWP_NOACTIVATE);
     RECT rc{};GetClientRect(hwnd,&rc);
     auto child=[&](const wchar_t* cls,const wchar_t* title,DWORD style,DWORD ex,int id,int x,int y,int w,int h){
       auto c=CreateWindowExW(ex,cls,title,WS_CHILD|WS_VISIBLE|style,x,y,w,h,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
       if(c&&self->font)SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(self->font),FALSE);return c;
     };
     int width=static_cast<int>(rc.right),height=static_cast<int>(rc.bottom),margin=px(20),buttonWidth=px(100),buttonY=height-px(48);
     auto label=child(L"STATIC",self->label,SS_LEFT,0,labelId,margin,header+px(16),width-2*margin,px(25));
     auto input=child(L"EDIT",self->value.c_str(),WS_TABSTOP|ES_AUTOHSCROLL|(self->password?ES_PASSWORD:0)|(self->multiline?ES_MULTILINE|ES_WANTRETURN|WS_VSCROLL|WS_HSCROLL:0),0,inputId,margin+px(2),header+px(44),width-2*margin-px(4),self->multiline?height-header-px(144):px(25));
     auto hint=child(L"STATIC",self->hint,SS_LEFT,0,hintId,margin,self->multiline?height-px(92):header+px(78),width-2*margin,px(36));
     auto ok=child(L"BUTTON",self->ok,WS_TABSTOP|BS_OWNERDRAW,0,IDOK,width-margin-2*buttonWidth-px(8),buttonY,buttonWidth,px(30));
     auto cancel=child(L"BUTTON",self->cancel,WS_TABSTOP|BS_OWNERDRAW,0,IDCANCEL,width-margin-buttonWidth,buttonY,buttonWidth,px(30));
     if(!label||!input||!hint||!ok||!cancel){EndDialog(hwnd,IDCANCEL);return TRUE;}
     if(!dialogChrome::header(hwnd,self->theme,self->high)){EndDialog(hwnd,IDCANCEL);return TRUE;}
     dialogChrome::styleButtons(hwnd);
     // Native text entry stays immediately available, with no auto-selected
     // value, no client edge, and the shared subtle focus-only surface.
     if(!dialogChrome::styleInlineEdit(input,self->theme,self->high,dialogChrome::InlineKind::text,self->ok&&self->ok[0]>=0x2e80)){EndDialog(hwnd,IDCANCEL);return TRUE;}
     SendMessageW(input,EM_SETLIMITTEXT,self->maxLength,0);SendMessageW(hwnd,DM_SETDEFID,IDOK,0);
     EnableWindow(ok,self->allowEmpty||!trimmed(hwnd).empty());SetFocus(input);
     const auto end=GetWindowTextLengthW(input);SendMessageW(input,EM_SETSEL,end,end);return FALSE;
   }
   if(!self)return FALSE;
   switch(msg){
   case WM_DWMCOMPOSITIONCHANGED:case WM_SETTINGCHANGE:case WM_THEMECHANGED:dialogChrome::refresh(hwnd,self->dark,self->high,self->materialMode);return FALSE;
   case WM_ERASEBKGND:if(dialogChrome::erase(hwnd,reinterpret_cast<HDC>(wp)))return TRUE;break;
   case WM_CTLCOLORDLG:return reinterpret_cast<INT_PTR>(dialogChrome::background(hwnd,self->bg));
   case WM_ACTIVATE:if(auto input=GetDlgItem(hwnd,inputId))InvalidateRect(input,nullptr,TRUE);break;
   case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:{
     auto dc=reinterpret_cast<HDC>(wp);auto child=reinterpret_cast<HWND>(lp);
     if(GetDlgCtrlID(child)==inputId)return reinterpret_cast<INT_PTR>(dialogChrome::inputBackground(hwnd,child,dc,self->theme,self->bg,self->edit,self->high));
     SetTextColor(dc,rgb(self->theme.muted));SetBkColor(dc,rgb(self->theme.bg));
     return reinterpret_cast<INT_PTR>(dialogChrome::labelBackground(hwnd,child,dc,self->bg));}
   case WM_DRAWITEM:{
     auto* draw=reinterpret_cast<DRAWITEMSTRUCT*>(lp);
     if(draw&&(draw->CtlID==IDOK||draw->CtlID==IDCANCEL)&&dialogChrome::button(draw,self->font,self->theme,draw->CtlID==IDOK,self->high))return TRUE;
     break;}
   case WM_COMMAND:
     if(LOWORD(wp)==inputId&&HIWORD(wp)==EN_CHANGE){EnableWindow(GetDlgItem(hwnd,IDOK),self->allowEmpty||!trimmed(hwnd).empty());return TRUE;}
     if(LOWORD(wp)==IDOK){auto text=trimmed(hwnd);if(self->allowEmpty||!text.empty()){self->value=std::move(text);EndDialog(hwnd,IDOK);}return TRUE;}
     if(LOWORD(wp)==IDCANCEL){EndDialog(hwnd,IDCANCEL);return TRUE;}break;
   case WM_CLOSE:EndDialog(hwnd,IDCANCEL);return TRUE;
   }
   return FALSE;
 }
 bool run(HWND owner){
   // DLGTEMPLATE is a WORD-packed header followed by empty menu, class and title.
   struct alignas(4) Template{DLGTEMPLATE header;WORD menu=0,cls=0,title=0;} t{};
   t.header.style=WS_POPUP|WS_SYSMENU|DS_CENTER|(high?WS_CAPTION|DS_MODALFRAME:0);
   t.header.dwExtendedStyle=high?WS_EX_DLGMODALFRAME:0;t.header.cdit=0;t.header.cx=278;t.header.cy=122;
   return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&t.header,owner,proc,reinterpret_cast<LPARAM>(this))==IDOK;
 }
};
}
