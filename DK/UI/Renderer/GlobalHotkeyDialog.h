#pragma once
#include "DialogChrome.h"
#include <vector>
#include <string>
namespace dk {
struct GlobalHotkeyDialog {
 struct Row {std::wstring description,chord,status;bool good=false,disabled=false;};
 std::vector<Row> rows;
 PanelTheme theme{};bool chinese=false,dark=false,high=false;int materialMode=0;
 HFONT font=nullptr;HBRUSH bg=nullptr;
 HWND list=nullptr;
 ~GlobalHotkeyDialog(){if(font)DeleteObject(font);if(bg)DeleteObject(bg);}
 const wchar_t* tr(const wchar_t* en,const wchar_t* zh)const{return chinese?zh:en;}
 static constexpr int listId=2391;
 static INT_PTR CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
  auto* s=reinterpret_cast<GlobalHotkeyDialog*>(GetWindowLongPtrW(h,DWLP_USER));
  if(msg==WM_INITDIALOG){
   s=reinterpret_cast<GlobalHotkeyDialog*>(lp);SetWindowLongPtrW(h,DWLP_USER,reinterpret_cast<LONG_PTR>(s));
   SetWindowTextW(h,s->tr(L"Global hotkeys",L"\u5168\u5c40\u70ed\u952e"));
   const int header=dialogChrome::headerHeight(s->high);const UINT realDpi=GetDpiForWindow(h)?GetDpiForWindow(h):96;const UINT dpi=dialogChrome::effectiveDpi(h);
   auto px=[&](int n){return MulDiv(n,int(dpi),96);};
   const int body=(std::min)(360,(std::max)(132,static_cast<int>(s->rows.size())*30+16));
   RECT r{0,0,px(540),px(header+body+90)};
   AdjustWindowRectExForDpi(&r,DWORD(GetWindowLongPtrW(h,GWL_STYLE)),FALSE,DWORD(GetWindowLongPtrW(h,GWL_EXSTYLE)),realDpi);
   RECT old{};GetWindowRect(h,&old);const int w=r.right-r.left,ht=r.bottom-r.top;
   SetWindowPos(h,nullptr,(old.left+old.right-w)/2,(old.top+old.bottom-ht)/2,w,ht,SWP_NOZORDER|SWP_NOACTIVATE);
   s->font=dialogChrome::font(dpi);s->bg=CreateSolidBrush(dialogChrome::rgb(s->theme.bg));
   dialogChrome::frame(h,s->dark,s->high,s->materialMode);
   auto child=[&](const wchar_t* cls,const wchar_t* title,DWORD style,int id,int x,int y,int width,int height){
    auto c=CreateWindowExW(0,cls,title,WS_CHILD|WS_VISIBLE|style,px(x),px(y+header),px(width),px(height),h,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
    if(c&&s->font)SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(s->font),TRUE);return c;};
   child(L"STATIC",s->tr(L"Description",L"\u63cf\u8ff0"),SS_CENTERIMAGE,2392,24,5,244,28);
   child(L"STATIC",s->tr(L"Shortcut",L"\u70ed\u952e"),SS_CENTERIMAGE,2393,270,5,140,28);
   child(L"STATIC",s->tr(L"Registered",L"\u6ce8\u518c"),SS_CENTERIMAGE,2394,414,5,102,28);
   s->list=child(L"LISTBOX",L"",WS_TABSTOP|WS_VSCROLL|LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT,listId,20,35,500,body);
   const int closeW=dialogChrome::buttonWidthDip({L"Close",L"\u5173\u95ed"},106);
   auto close=child(L"BUTTON",s->tr(L"Close",L"\u5173\u95ed"),WS_TABSTOP|BS_OWNERDRAW,IDCANCEL,520-closeW,body+48,closeW,30);
   if(!s->list||!close||!s->font||!s->bg||!dialogChrome::header(h,s->theme,s->high)){EndDialog(h,0);return TRUE;}
   SendMessageW(s->list,LB_SETITEMHEIGHT,0,px(30));
   for(const auto& row:s->rows){const auto accessible=row.description+L"  "+row.chord+L"  "+row.status;SendMessageW(s->list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(accessible.c_str()));}
   dialogChrome::styleButtons(h);SendMessageW(h,DM_SETDEFID,IDCANCEL,0);
   SetPropW(h,L"Daste.HotkeyRows",reinterpret_cast<HANDLE>(INT_PTR(s->rows.size())));
   if(!s->rows.empty())SetPropW(h,L"Daste.PrimaryHotkeyStatus",reinterpret_cast<HANDLE>(INT_PTR(s->rows[0].disabled?1:s->rows[0].good?2:3)));
   SetPropW(h,L"Daste.GlobalHotkeyDialog",reinterpret_cast<HANDLE>(INT_PTR(1)));
   SetFocus(close);return FALSE;
  }
  if(!s)return FALSE;
  if(msg==WM_DWMCOMPOSITIONCHANGED||msg==WM_SETTINGCHANGE||msg==WM_THEMECHANGED){dialogChrome::refresh(h,s->dark,s->high,s->materialMode);return FALSE;}
  if(msg==WM_ERASEBKGND&&dialogChrome::erase(h,reinterpret_cast<HDC>(wp)))return TRUE;
  if(msg==WM_CTLCOLORDLG||msg==WM_CTLCOLORLISTBOX)return reinterpret_cast<INT_PTR>(dialogChrome::background(h,s->bg));
  if(msg==WM_CTLCOLORSTATIC){auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,s->high?GetSysColor(COLOR_WINDOWTEXT):dialogChrome::rgb(s->theme.muted));return reinterpret_cast<INT_PTR>(dialogChrome::labelBackground(h,reinterpret_cast<HWND>(lp),dc,s->bg));}
  if(msg==WM_MEASUREITEM){auto* m=reinterpret_cast<MEASUREITEMSTRUCT*>(lp);if(m&&m->CtlID==listId){m->itemHeight=dialogChrome::px(h,30);return TRUE;}}
  if(msg==WM_DRAWITEM){
   auto* d=reinterpret_cast<DRAWITEMSTRUCT*>(lp);
   if(d&&d->CtlID==IDCANCEL&&dialogChrome::button(d,s->font,s->theme,true,s->high))return TRUE;
   if(d&&d->CtlID==listId){
    auto dc=d->hDC;auto r=d->rcItem;int saved=SaveDC(dc);auto rgb=dialogChrome::rgb;
    auto px=[&](int n){return dialogChrome::px(h,n);};
    FillRect(dc,&r,dialogChrome::background(h,s->bg));
    if(d->itemID<s->rows.size()){
     const auto& row=s->rows[d->itemID];const bool selected=(d->itemState&ODS_SELECTED)!=0;
     if(selected){RECT inner=r;InflateRect(&inner,-px(2),-px(2));dialogChrome::rounded(dc,inner,px(10),s->high?GetSysColor(COLOR_HIGHLIGHT):rgb(s->theme.active));}
     SelectObject(dc,s->font);SetBkMode(dc,TRANSPARENT);
     auto column=[&](const std::wstring& str,int left,int right,COLORREF color){RECT t{r.left+px(left),r.top,(std::min)(r.right-px(4),r.left+px(right)),r.bottom};SetTextColor(dc,color);DrawTextW(dc,str.c_str(),-1,&t,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);};
     auto ink=s->high?GetSysColor(selected?COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT):rgb(s->theme.foreground);
     column(row.description,4,244,ink);column(row.chord,250,392,ink);
     column(row.status,394,495,s->high?ink:rgb(row.disabled?s->theme.muted:row.good?(s->dark?0x75d8b2:0x18784e):(s->dark?0xffa5a5:0xb83d3d)));
     if(d->itemState&ODS_FOCUS){RECT focus=r;InflateRect(&focus,-px(2),-px(2));DrawFocusRect(dc,&focus);}
    }
    if(saved)RestoreDC(dc,saved);return TRUE;
   }
  }
  if(msg==WM_CLOSE||(msg==WM_COMMAND&&(LOWORD(wp)==IDCANCEL||LOWORD(wp)==IDOK))){EndDialog(h,1);return TRUE;}
  return FALSE;
 }
 bool run(HWND owner){
  struct alignas(4) Template{DLGTEMPLATE header;WORD menu=0,cls=0,title=0;} t{};
  t.header.style=WS_POPUP|WS_SYSMENU|DS_CENTER|(high?WS_CAPTION|DS_MODALFRAME:0);t.header.cx=360;t.header.cy=150;
  return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&t.header,owner,proc,reinterpret_cast<LPARAM>(this))==1;
 }
};
}
