#pragma once
#include <windows.h>
#include <commctrl.h>
#include <functional>
#include <string>
#include "PanelTheme.h"
#include "DialogChrome.h"
#include "DialogSlider.h"
#include "DialogInlineNumber.h"
#pragma comment(lib,"comctl32.lib")
namespace dk {
// Three sliders with a live preview: popup glass thickness and new glass style.
// The dialog is itself a popup, so it shows the material it is changing.
struct MaterialSliderDialog {
 struct Row{const wchar_t* name=L"";const wchar_t* unit=L"";int minimum=0,maximum=100,page=10,initial=0;int* value=nullptr;};
 const wchar_t* title=L"";const wchar_t* hint=L"";
 Row rows[3];
 HWND owner=nullptr;
 bool chinese=false,dark=false,high=false;int materialMode=0;
 PanelTheme theme{};
 std::function<void()> preview;
 HFONT font=nullptr;HBRUSH bg=nullptr;HBRUSH valueBrush=nullptr;
 HWND sliders[3]{},values[3]{};
 bool syncing=false;
 const wchar_t* label(const wchar_t* en,const wchar_t* zh)const{return chinese?zh:en;}
 static COLORREF color(UINT32 c){return RGB(c>>16,(c>>8)&255,c&255);}
 ~MaterialSliderDialog(){if(font)DeleteObject(font);if(bg)DeleteObject(bg);if(valueBrush)DeleteObject(valueBrush);}
 int* field(int i){return rows[i].value;}
 void sync(bool apply,HWND preserveEdit=nullptr){
  syncing=true;
  for(int i=0;i<3;++i){*field(i)=static_cast<int>(SendMessageW(sliders[i],TBM_GETPOS,0,0));auto s=std::to_wstring(*field(i));wchar_t old[16]{};GetWindowTextW(values[i],old,16);if(values[i]!=preserveEdit&&s!=old)SetWindowTextW(values[i],s.c_str());}
  syncing=false;
  if(apply&&preview)preview();
 }
 static INT_PTR CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
  auto* s=reinterpret_cast<MaterialSliderDialog*>(GetWindowLongPtrW(h,DWLP_USER));
  if(m==WM_INITDIALOG){
   s=reinterpret_cast<MaterialSliderDialog*>(lp);SetWindowLongPtrW(h,DWLP_USER,reinterpret_cast<LONG_PTR>(s));
   SetWindowTextW(h,s->title);
   const UINT realDpi=GetDpiForWindow(h)?GetDpiForWindow(h):96;const UINT dpi=dialogChrome::effectiveDpi(h);auto px=[&](int n){return MulDiv(n,int(dpi),96);};
   const int header=dialogChrome::headerHeight(s->high);
   RECT r{0,0,px(408),px(247+header)};AdjustWindowRectExForDpi(&r,static_cast<DWORD>(GetWindowLongPtrW(h,GWL_STYLE)),FALSE,static_cast<DWORD>(GetWindowLongPtrW(h,GWL_EXSTYLE)),realDpi);
   RECT before{};GetWindowRect(h,&before);int w=r.right-r.left,ht=r.bottom-r.top;
   SetWindowPos(h,nullptr,(before.left+before.right-w)/2,(before.top+before.bottom-ht)/2,w,ht,SWP_NOZORDER|SWP_NOACTIVATE);
   s->font=dialogChrome::font(dpi);
   s->bg=CreateSolidBrush(color(s->theme.bg));s->valueBrush=CreateSolidBrush(dialogChrome::editTone(s->theme));dialogChrome::frame(h,s->dark,s->high,s->materialMode);
   auto child=[&](const wchar_t* cls,const wchar_t* text,DWORD style,int id,int x,int y,int w,int ht){
    HWND c=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,px(x),px(y+header),px(w),px(ht),h,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
    if(c&&s->font)SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(s->font),TRUE);return c;
   };
   child(L"STATIC",s->hint,SS_LEFT,100,20,0,368,20);
   for(int i=0;i<3;++i){
    const auto& row=s->rows[i];
    int y=27+52*i;child(L"STATIC",row.name,SS_LEFT,110+i,20,y,278,22);
    s->values[i]=child(L"EDIT",L"",WS_TABSTOP|ES_NUMBER|ES_RIGHT|ES_AUTOHSCROLL,120+i,308,y,55,22);
    child(L"STATIC",row.unit,SS_LEFT|SS_CENTERIMAGE,150+i,368,y,20,22);
    s->sliders[i]=child(TRACKBAR_CLASSW,L"",WS_TABSTOP|TBS_HORZ|TBS_NOTICKS,130+i,20,y+23,368,24);
    if(!s->sliders[i]||!s->values[i]){EndDialog(h,IDCANCEL);return TRUE;}
    SendMessageW(s->sliders[i],TBM_SETRANGE,TRUE,MAKELPARAM(row.minimum,row.maximum));SendMessageW(s->sliders[i],TBM_SETPOS,TRUE,*s->field(i));
    SendMessageW(s->sliders[i],TBM_SETPAGESIZE,0,row.page);SendMessageW(s->values[i],EM_SETLIMITTEXT,3,0);
    if(!dialogChrome::styleInlineNumber(s->values[i],s->theme,s->high)){EndDialog(h,IDCANCEL);return TRUE;}
    if(!dialogChrome::styleSlider(s->sliders[i],s->theme,s->high)){EndDialog(h,IDCANCEL);return TRUE;}
   }
   const int footer=203;
   const int resetW=dialogChrome::buttonWidthDip({L"Reset",L"\u6062\u590d\u9ed8\u8ba4"},98);
   const int cancelW=dialogChrome::buttonWidthDip({L"Cancel",L"\u53d6\u6d88"},86);
   const int applyW=dialogChrome::buttonWidthDip({L"Apply",L"\u5e94\u7528"},86);
   child(L"BUTTON",s->label(L"Reset",L"\u6062\u590d\u9ed8\u8ba4"),WS_TABSTOP|BS_OWNERDRAW,140,20,footer,resetW,30);
   child(L"BUTTON",s->label(L"Cancel",L"\u53d6\u6d88"),WS_TABSTOP|BS_OWNERDRAW,IDCANCEL,388-applyW-9-cancelW,footer,cancelW,30);
   child(L"BUTTON",s->label(L"Apply",L"\u5e94\u7528"),WS_TABSTOP|BS_OWNERDRAW,IDOK,388-applyW,footer,applyW,30);
   if(!dialogChrome::header(h,s->theme,s->high)){EndDialog(h,IDCANCEL);return TRUE;}
   dialogChrome::styleButtons(h);SendMessageW(h,DM_SETDEFID,IDOK,0);s->sync(true);
   SetFocus(GetDlgItem(h,IDOK));return FALSE;
  }
  if(!s)return FALSE;
  if(m==WM_DWMCOMPOSITIONCHANGED||m==WM_SETTINGCHANGE||m==WM_THEMECHANGED){dialogChrome::refresh(h,s->dark,s->high,s->materialMode);return FALSE;}
  if(m==WM_ERASEBKGND&&dialogChrome::erase(h,reinterpret_cast<HDC>(wp)))return TRUE;
  if(m==WM_CTLCOLORDLG)return reinterpret_cast<INT_PTR>(dialogChrome::background(h,s->bg));
  if(m==WM_CTLCOLORSTATIC){auto dc=reinterpret_cast<HDC>(wp);auto control=reinterpret_cast<HWND>(lp);const int id=GetDlgCtrlID(control);SetTextColor(dc,color(id>=150&&id<153?s->theme.muted:s->theme.foreground));SetBkColor(dc,color(s->theme.bg));return reinterpret_cast<INT_PTR>(dialogChrome::labelBackground(h,control,dc,s->bg));}
  if(m==WM_CTLCOLOREDIT){
   auto dc=reinterpret_cast<HDC>(wp);auto control=reinterpret_cast<HWND>(lp);
   return reinterpret_cast<INT_PTR>(dialogChrome::inputBackground(h,control,dc,s->theme,s->bg,s->valueBrush,s->high));
  }
  if(m==WM_ACTIVATE){for(auto f:s->values)if(f)InvalidateRect(f,nullptr,TRUE);}
  if(m==WM_HSCROLL){for(auto slider:s->sliders)if(reinterpret_cast<HWND>(lp)==slider){s->sync(true);return TRUE;}}
  if(m==WM_DRAWITEM){auto* d=reinterpret_cast<DRAWITEMSTRUCT*>(lp);if(d&&(d->CtlID==140||d->CtlID==IDOK||d->CtlID==IDCANCEL)&&dialogChrome::button(d,s->font,s->theme,d->CtlID==IDOK,s->high))return TRUE;}
  if(m==WM_COMMAND){
   const int id=LOWORD(wp);
   if(id>=120&&id<123&&!s->syncing&&(HIWORD(wp)==EN_CHANGE||HIWORD(wp)==EN_KILLFOCUS)){
    const int i=id-120;wchar_t text[8]{};GetWindowTextW(s->values[i],text,8);
    if(!text[0]){if(HIWORD(wp)==EN_KILLFOCUS)s->sync(false);return TRUE;}
    int value=0;for(const wchar_t* p=text;*p;++p){if(*p<L'0'||*p>L'9'){if(HIWORD(wp)==EN_KILLFOCUS)s->sync(false);return TRUE;}value=value*10+(*p-L'0');}
    SendMessageW(s->sliders[i],TBM_SETPOS,TRUE,(std::max)(s->rows[i].minimum,(std::min)(value,s->rows[i].maximum)));
    s->sync(true,HIWORD(wp)==EN_CHANGE&&dialogChrome::InlineNumber::editing(s->values[i])?s->values[i]:nullptr);return TRUE;
   }
   switch(id){
    case 140:for(int i=0;i<3;++i)SendMessageW(s->sliders[i],TBM_SETPOS,TRUE,s->rows[i].initial);s->sync(true);return TRUE;
    case IDOK:s->sync(true);EndDialog(h,IDOK);return TRUE;
    case IDCANCEL:EndDialog(h,IDCANCEL);return TRUE;
   }
  }
  if(m==WM_CLOSE){EndDialog(h,IDCANCEL);return TRUE;}return FALSE;
 }
 bool run(){
  INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_BAR_CLASSES};if(!InitCommonControlsEx(&cc))return false;
  struct alignas(4) Template{DLGTEMPLATE header;WORD menu=0,cls=0,title=0;} t{};
  t.header.style=WS_POPUP|WS_SYSMENU|DS_CENTER|(high?WS_CAPTION|DS_MODALFRAME:0);t.header.dwExtendedStyle=high?WS_EX_DLGMODALFRAME:0;t.header.cx=300;t.header.cy=210;
  return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&t.header,owner,proc,reinterpret_cast<LPARAM>(this))==IDOK;
 }
};
}
