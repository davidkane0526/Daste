#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <string>
#include <algorithm>
#include <cwctype>
#include "PanelTheme.h"
#pragma comment(lib,"dwmapi.lib")
namespace dk {
struct NameDialog {
 static constexpr int inputId=2301, labelId=2300, hintId=2302;
 const wchar_t *title,*label,*hint,*ok,*cancel;
 std::wstring value;
 PanelTheme theme;
 bool dark=false,high=false;
 HFONT font=nullptr; HBRUSH bg=nullptr,edit=nullptr;
 static COLORREF rgb(UINT32 c){return RGB((c>>16)&255,(c>>8)&255,c&255);}
 ~NameDialog(){if(font)DeleteObject(font);if(bg)DeleteObject(bg);if(edit)DeleteObject(edit);}
 static std::wstring trimmed(HWND hwnd){
   wchar_t b[129]{};GetDlgItemTextW(hwnd,inputId,b,129);std::wstring text=b;
   auto first=text.find_first_not_of(L" \t\r\n"),last=text.find_last_not_of(L" \t\r\n");
   return first==std::wstring::npos?std::wstring{}:text.substr(first,last-first+1);
 }
 static INT_PTR CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
   auto* self=reinterpret_cast<NameDialog*>(GetWindowLongPtrW(hwnd,DWLP_USER));
   if(msg==WM_INITDIALOG){
     self=reinterpret_cast<NameDialog*>(lp);SetWindowLongPtrW(hwnd,DWLP_USER,reinterpret_cast<LONG_PTR>(self));
     SetWindowTextW(hwnd,self->title);auto dpi=GetDpiForWindow(hwnd);if(!dpi)dpi=96;
     auto px=[&](int v){return MulDiv(v,dpi,96);};
     self->font=CreateFontW(-px(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
     self->bg=CreateSolidBrush(rgb(self->theme.bg));self->edit=CreateSolidBrush(rgb(self->theme.search));
     if(!self->high){BOOL on=self->dark;DwmSetWindowAttribute(hwnd,20,&on,sizeof(on));DWORD corner=2;DwmSetWindowAttribute(hwnd,33,&corner,sizeof(corner));}
     RECT rc{};GetClientRect(hwnd,&rc);
     auto child=[&](const wchar_t* cls,const wchar_t* title,DWORD style,DWORD ex,int id,int x,int y,int w,int h){
       auto c=CreateWindowExW(ex,cls,title,WS_CHILD|WS_VISIBLE|style,x,y,w,h,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
       if(c&&self->font)SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(self->font),FALSE);return c;
     };
     int width=static_cast<int>(rc.right),height=static_cast<int>(rc.bottom),margin=px(20),buttonWidth=px(100),buttonY=height-px(48);
     auto label=child(L"STATIC",self->label,SS_LEFT,0,labelId,margin,px(16),width-2*margin,px(25));
     auto input=child(L"EDIT",self->value.c_str(),WS_TABSTOP|ES_AUTOHSCROLL|WS_BORDER,0,inputId,margin,px(46),width-2*margin,px(32));
     auto hint=child(L"STATIC",self->hint,SS_LEFT,0,hintId,margin,px(88),width-2*margin,px(33));
     auto ok=child(L"BUTTON",self->ok,WS_TABSTOP|BS_DEFPUSHBUTTON,0,IDOK,width-margin-2*buttonWidth-px(8),buttonY,buttonWidth,px(30));
     auto cancel=child(L"BUTTON",self->cancel,WS_TABSTOP|BS_PUSHBUTTON,0,IDCANCEL,width-margin-buttonWidth,buttonY,buttonWidth,px(30));
     if(!label||!input||!hint||!ok||!cancel){EndDialog(hwnd,IDCANCEL);return TRUE;}
     SendMessageW(input,EM_SETLIMITTEXT,128,0);SendMessageW(input,EM_SETSEL,0,-1);SendMessageW(hwnd,DM_SETDEFID,IDOK,0);
     EnableWindow(ok,!trimmed(hwnd).empty());SetFocus(input);return FALSE;
   }
   if(!self)return FALSE;
   switch(msg){
   case WM_CTLCOLORDLG:return reinterpret_cast<INT_PTR>(self->bg);
   case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:{
     auto dc=reinterpret_cast<HDC>(wp);bool input=GetDlgCtrlID(reinterpret_cast<HWND>(lp))==inputId;
     SetTextColor(dc,rgb(input?self->theme.ink:self->theme.foreground));SetBkColor(dc,rgb(input?self->theme.search:self->theme.bg));
     return reinterpret_cast<INT_PTR>(input?self->edit:self->bg);}
   case WM_COMMAND:
     if(LOWORD(wp)==inputId&&HIWORD(wp)==EN_CHANGE){EnableWindow(GetDlgItem(hwnd,IDOK),!trimmed(hwnd).empty());return TRUE;}
     if(LOWORD(wp)==IDOK){auto text=trimmed(hwnd);if(!text.empty()){self->value=std::move(text);EndDialog(hwnd,IDOK);}return TRUE;}
     if(LOWORD(wp)==IDCANCEL){EndDialog(hwnd,IDCANCEL);return TRUE;}break;
   case WM_CLOSE:EndDialog(hwnd,IDCANCEL);return TRUE;
   }
   return FALSE;
 }
 bool run(HWND owner){
   // DLGTEMPLATE is a WORD-packed header followed by empty menu, class and title.
   struct alignas(4) Template{DLGTEMPLATE header;WORD menu=0,cls=0,title=0;} t{};
   t.header.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
   t.header.dwExtendedStyle=WS_EX_DLGMODALFRAME;t.header.cdit=0;t.header.cx=278;t.header.cy=122;
   return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&t.header,owner,proc,reinterpret_cast<LPARAM>(this))==IDOK;
 }
};
}
