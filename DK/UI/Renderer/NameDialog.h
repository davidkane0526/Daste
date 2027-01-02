#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <string>
#include <algorithm>
#include <cwctype>
#include "PanelTheme.h"
#include "DialogInlineEdit.h"
#include "DialogSlider.h"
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
 // Optional range editor shares the same dialog, label, input and action IDs.
 bool numeric=false,syncing=false;int minimum=0,maximum=100,number=0;
 const wchar_t* unit=L"%";HWND slider=nullptr;
 void (*preview)(HWND,int)=nullptr;HWND previewOwner=nullptr;
 static constexpr int sliderId=2303,unitId=2304;
 bool outlined=false;
 int readNumber(HWND h)const{
  wchar_t text[16]{};GetWindowTextW(GetDlgItem(h,inputId),text,16);
  if(!text[0])return number;
  int n=0;for(const wchar_t* p=text;*p;++p){if(*p<L'0'||*p>L'9')return number;n=(std::min)(100000,n*10+int(*p-L'0'));}
  return (std::max)(minimum,(std::min)(maximum,n));
 }
 void setNumber(HWND h,int n,bool normalize,bool notify){
  number=(std::max)(minimum,(std::min)(maximum,n));syncing=true;
  if(slider)SendMessageW(slider,TBM_SETPOS,TRUE,number);
  if(normalize){const auto text=std::to_wstring(number);wchar_t old[16]{};GetWindowTextW(GetDlgItem(h,inputId),old,16);if(text!=old)SetWindowTextW(GetDlgItem(h,inputId),text.c_str());}
  syncing=false;if(notify&&preview)preview(previewOwner,number);
 }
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
     SetWindowTextW(hwnd,self->title);const UINT realDpi=GetDpiForWindow(hwnd)?GetDpiForWindow(hwnd):96;const UINT dpi=dialogChrome::effectiveDpi(hwnd);
     auto px=[&](int v){return MulDiv(v,dpi,96);};
     self->font=dialogChrome::font(dpi);
     self->bg=CreateSolidBrush(rgb(self->theme.bg));self->edit=CreateSolidBrush(dialogChrome::editTone(self->theme));
     dialogChrome::frame(hwnd,self->dark,self->high,self->materialMode);
     // Explicit DIP sizing avoids the enormous dialog-unit scaling on high DPI.
     const int header=px(dialogChrome::headerHeight(self->high));
     RECT outer{0,0,px(self->multiline?660:368),px(self->multiline?420:170)+header};AdjustWindowRectExForDpi(&outer,static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_STYLE)),FALSE,static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)),realDpi);
     RECT before{};GetWindowRect(hwnd,&before);auto ww=outer.right-outer.left,hh=outer.bottom-outer.top;
     SetWindowPos(hwnd,nullptr,(before.left+before.right-ww)/2,(before.top+before.bottom-hh)/2,ww,hh,SWP_NOZORDER|SWP_NOACTIVATE);
     RECT rc{};GetClientRect(hwnd,&rc);
     auto child=[&](const wchar_t* cls,const wchar_t* title,DWORD style,DWORD ex,int id,int x,int y,int w,int h){
       auto c=CreateWindowExW(ex,cls,title,WS_CHILD|WS_VISIBLE|style,x,y,w,h,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
       if(c&&self->font)SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(self->font),FALSE);return c;
     };
     int width=static_cast<int>(rc.right),height=static_cast<int>(rc.bottom),margin=px(20),buttonY=height-px(48);
     // Equal pair sized by the widest candidate label's measured ink.
     const int buttonDip=(std::min)(dialogChrome::buttonWidthDip({self->ok,self->cancel},100),
                                    (self->multiline?660:368)-48);
     const int buttonWidth=px(buttonDip);
     auto label=child(L"STATIC",self->label,SS_LEFT|SS_CENTERIMAGE,0,labelId,margin,header+px(16),width-2*margin-(self->numeric?px(94):0),px(25));
     auto input=child(L"EDIT",self->value.c_str(),WS_TABSTOP|ES_AUTOHSCROLL|(self->numeric?ES_NUMBER|ES_RIGHT:0)|(self->password?ES_PASSWORD:0)|(self->multiline?ES_MULTILINE|ES_WANTRETURN|WS_VSCROLL|WS_HSCROLL:0),0,inputId,self->numeric?width-margin-px(94):margin+px(2),header+px(self->numeric?16:44),self->numeric?px(58):width-2*margin-px(4),self->multiline?height-header-px(144):px(25));
     if(self->numeric){
      child(L"STATIC",self->unit,SS_LEFT|SS_CENTERIMAGE,0,unitId,width-margin-px(30),header+px(16),px(30),px(25));
      self->slider=child(TRACKBAR_CLASSW,L"",WS_TABSTOP|TBS_HORZ|TBS_NOTICKS,0,sliderId,margin,header+px(46),width-2*margin,px(26));
      if(!self->slider||!dialogChrome::styleSlider(self->slider,self->theme,self->high)){EndDialog(hwnd,IDCANCEL);return TRUE;}
      SendMessageW(self->slider,TBM_SETRANGE,TRUE,MAKELPARAM(self->minimum,self->maximum));
      SendMessageW(self->slider,TBM_SETPAGESIZE,0,(std::max)(1,(self->maximum-self->minimum)/10));
      self->setNumber(hwnd,self->number,true,false);
     }
     auto hint=child(L"STATIC",self->hint,SS_LEFT,0,hintId,margin,self->multiline?height-px(92):header+px(78),width-2*margin,px(36));
     auto ok=child(L"BUTTON",self->ok,WS_TABSTOP|BS_OWNERDRAW,0,IDOK,width-margin-2*buttonWidth-px(8),buttonY,buttonWidth,px(30));
     auto cancel=child(L"BUTTON",self->cancel,WS_TABSTOP|BS_OWNERDRAW,0,IDCANCEL,width-margin-buttonWidth,buttonY,buttonWidth,px(30));
     if(!label||!input||!hint||!ok||!cancel){EndDialog(hwnd,IDCANCEL);return TRUE;}
     if(!dialogChrome::header(hwnd,self->theme,self->high)){EndDialog(hwnd,IDCANCEL);return TRUE;}
     dialogChrome::styleButtons(hwnd);
     dialogChrome::styleLabels(hwnd,self->theme,self->high);
     // Native text entry stays immediately available, with no auto-selected
     // value, no client edge, and the shared subtle focus-only surface.
     if(self->outlined&&!self->high){
       SendMessageW(input,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(8),px(8)));
     }else if(!dialogChrome::styleInlineEdit(input,self->theme,self->high,self->numeric?dialogChrome::InlineKind::number:dialogChrome::InlineKind::text,self->ok&&self->ok[0]>=0x2e80)){EndDialog(hwnd,IDCANCEL);return TRUE;}
     SendMessageW(input,EM_SETLIMITTEXT,self->numeric?6:self->maxLength,0);SendMessageW(hwnd,DM_SETDEFID,IDOK,0);
     EnableWindow(ok,self->allowEmpty||!trimmed(hwnd).empty());SetFocus(input);
     const auto end=GetWindowTextLengthW(input);SendMessageW(input,EM_SETSEL,end,end);return FALSE;
   }
   if(!self)return FALSE;
   switch(msg){
   case WM_DWMCOMPOSITIONCHANGED:case WM_SETTINGCHANGE:case WM_THEMECHANGED:dialogChrome::refresh(hwnd,self->dark,self->high,self->materialMode);return FALSE;
   case WM_ERASEBKGND:
    if(self->outlined&&!self->high){
     HDC dc=reinterpret_cast<HDC>(wp);RECT client{};GetClientRect(hwnd,&client);
     if(!dialogChrome::erase(hwnd,dc))FillRect(dc,&client,self->bg);
     auto input=GetDlgItem(hwnd,inputId);RECT r{};
     if(input&&GetWindowRect(input,&r)){
      MapWindowPoints(HWND_DESKTOP,hwnd,reinterpret_cast<POINT*>(&r),2);
      InflateRect(&r,dialogChrome::px(hwnd,2),dialogChrome::px(hwnd,4));
      dialogChrome::rounded(dc,r,dialogChrome::px(hwnd,8),rgb(GetFocus()==input?self->theme.selection:self->theme.line));
      InflateRect(&r,-1,-1);
      dialogChrome::rounded(dc,r,dialogChrome::px(hwnd,7),dialogChrome::editTone(self->theme));
     }
     return TRUE;
    }
    if(dialogChrome::erase(hwnd,reinterpret_cast<HDC>(wp)))return TRUE;break;
   case WM_CTLCOLORDLG:return reinterpret_cast<INT_PTR>(dialogChrome::background(hwnd,self->bg));
   case WM_ACTIVATE:if(auto input=GetDlgItem(hwnd,inputId))InvalidateRect(input,nullptr,TRUE);break;
   case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:{
     auto dc=reinterpret_cast<HDC>(wp);auto child=reinterpret_cast<HWND>(lp);
     if(self->outlined&&!self->high&&GetDlgCtrlID(child)==inputId){
      SetTextColor(dc,rgb(self->theme.foreground));SetBkColor(dc,dialogChrome::editTone(self->theme));
      return reinterpret_cast<INT_PTR>(self->edit);
     }
     if(GetDlgCtrlID(child)==inputId)return reinterpret_cast<INT_PTR>(dialogChrome::inputBackground(hwnd,child,dc,self->theme,self->bg,self->edit,self->high));
     SetTextColor(dc,rgb(GetDlgCtrlID(child)==hintId?self->theme.muted:self->theme.foreground));SetBkColor(dc,rgb(self->theme.bg));
     return reinterpret_cast<INT_PTR>(dialogChrome::labelBackground(hwnd,child,dc,self->bg));}
   case WM_DRAWITEM:{
     auto* draw=reinterpret_cast<DRAWITEMSTRUCT*>(lp);
     if(draw&&(draw->CtlID==IDOK||draw->CtlID==IDCANCEL)&&dialogChrome::button(draw,self->font,self->theme,draw->CtlID==IDOK,self->high))return TRUE;
     break;}
   case WM_HSCROLL:
     if(self->numeric&&reinterpret_cast<HWND>(lp)==self->slider){self->setNumber(hwnd,int(SendMessageW(self->slider,TBM_GETPOS,0,0)),true,true);return TRUE;}break;
   case WM_COMMAND:
     if(self->outlined&&LOWORD(wp)==inputId&&(HIWORD(wp)==EN_SETFOCUS||HIWORD(wp)==EN_KILLFOCUS))InvalidateRect(hwnd,nullptr,TRUE);
     if(self->numeric&&LOWORD(wp)==inputId&&(HIWORD(wp)==EN_CHANGE||HIWORD(wp)==EN_KILLFOCUS)){
       if(!self->syncing)self->setNumber(hwnd,self->readNumber(hwnd),HIWORD(wp)==EN_KILLFOCUS,true);return TRUE;
     }
     if(self->numeric&&LOWORD(wp)==IDOK){self->setNumber(hwnd,self->readNumber(hwnd),true,true);self->value=std::to_wstring(self->number);EndDialog(hwnd,IDOK);return TRUE;}
     if(LOWORD(wp)==inputId&&HIWORD(wp)==EN_CHANGE){EnableWindow(GetDlgItem(hwnd,IDOK),self->allowEmpty||!trimmed(hwnd).empty());return TRUE;}
     if(LOWORD(wp)==IDOK){auto text=trimmed(hwnd);if(self->allowEmpty||!text.empty()){self->value=std::move(text);EndDialog(hwnd,IDOK);}return TRUE;}
     if(LOWORD(wp)==IDCANCEL){EndDialog(hwnd,IDCANCEL);return TRUE;}break;
   case WM_CLOSE:EndDialog(hwnd,IDCANCEL);return TRUE;
   }
   return FALSE;
 }
 bool run(HWND owner){
   previewOwner=owner;if(numeric){INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_BAR_CLASSES};if(!InitCommonControlsEx(&cc))return false;}
   // DLGTEMPLATE is a WORD-packed header followed by empty menu, class and title.
   struct alignas(4) Template{DLGTEMPLATE header;WORD menu=0,cls=0,title=0;} t{};
   t.header.style=WS_POPUP|WS_SYSMENU|DS_CENTER|(high?WS_CAPTION|DS_MODALFRAME:0);
   t.header.dwExtendedStyle=high?WS_EX_DLGMODALFRAME:0;t.header.cdit=0;t.header.cx=278;t.header.cy=122;
   return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&t.header,owner,proc,reinterpret_cast<LPARAM>(this))==IDOK;
 }
};
}
