#pragma once
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <string>
#include "PanelTheme.h"
#include "DialogChrome.h"
#include "DialogSlider.h"
#include "DialogInlineNumber.h"
#include "../Layout/VisualMetrics.h"
#pragma comment(lib,"comctl32.lib")
namespace dk {
struct AcrylicTuningDialog {
 HWND owner=nullptr;
 bool chinese=false,dark=false,high=false,nativeActive=false,live=false;int materialMode=0;
 PanelTheme theme{};
 int tint=12,luminosity=65,overlay=12;
 int tone=0; // "keep from greying" 0..100, last slider in both layouts
 PersistentGlassParameters liveParameters{};
 void(*preview)(HWND,int,int,int)=nullptr;
 void(*previewLive)(HWND,PersistentGlassParameters)=nullptr;
 void(*previewTone)(HWND,int)=nullptr;
 HFONT font=nullptr;HBRUSH bg=nullptr;
 HWND sliders[6]{},values[6]{};
 bool syncing=false;HBRUSH valueBrush=nullptr;
 const wchar_t* label(const wchar_t* en,const wchar_t* zh)const{return chinese?zh:en;}
 int count()const{return live?6:4;}
 int toneIndex()const{return live?5:3;}
 static COLORREF color(UINT32 c){return RGB(c>>16,(c>>8)&255,c&255);}
 ~AcrylicTuningDialog(){if(font)DeleteObject(font);if(bg)DeleteObject(bg);if(valueBrush)DeleteObject(valueBrush);}
 void sync(bool apply,HWND preserveEdit=nullptr){
  int* nativeData[]={&tint,&luminosity,&overlay,&tone};
  int* liveData[]={&liveParameters.blur,&liveParameters.tint,&liveParameters.overlay,&liveParameters.saturation,&liveParameters.brightness,&tone};
  syncing=true;
  for(int i=0;i<count();++i){auto* value=live?liveData[i]:nativeData[i];*value=static_cast<int>(SendMessageW(sliders[i],TBM_GETPOS,0,0));auto s=std::to_wstring(*value);wchar_t old[16]{};GetWindowTextW(values[i],old,16);if(values[i]!=preserveEdit&&s!=old)SetWindowTextW(values[i],s.c_str());}
  syncing=false;
  if(apply){if(live&&previewLive)previewLive(owner,liveParameters);else if(preview)preview(owner,tint,luminosity,overlay);if(previewTone)previewTone(owner,tone);}
 }
 static INT_PTR CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
  auto* s=reinterpret_cast<AcrylicTuningDialog*>(GetWindowLongPtrW(h,DWLP_USER));
  if(m==WM_INITDIALOG){
   s=reinterpret_cast<AcrylicTuningDialog*>(lp);SetWindowLongPtrW(h,DWLP_USER,reinterpret_cast<LONG_PTR>(s));
   SetWindowTextW(h,s->live?s->label(L"Persistent glass parameters",L"\u5e38\u9a7b\u6bdb\u73bb\u7483\u53c2\u6570"):s->label(L"Acrylic parameters",L"\u4e9a\u514b\u529b\u53c2\u6570"));
   UINT dpi=GetDpiForWindow(h);if(!dpi)dpi=96;auto px=[&](int n){return MulDiv(n,dpi,96);};
   const int header=dialogChrome::headerHeight(s->high);
   RECT r{0,0,px(408),px((s->live?403:299)+header)};AdjustWindowRectExForDpi(&r,static_cast<DWORD>(GetWindowLongPtrW(h,GWL_STYLE)),FALSE,static_cast<DWORD>(GetWindowLongPtrW(h,GWL_EXSTYLE)),dpi);
   RECT before{};GetWindowRect(h,&before);int w=r.right-r.left,ht=r.bottom-r.top;
   SetWindowPos(h,nullptr,(before.left+before.right-w)/2,(before.top+before.bottom-ht)/2,w,ht,SWP_NOZORDER|SWP_NOACTIVATE);
   s->font=dialogChrome::font(dpi);
   s->bg=CreateSolidBrush(color(s->theme.bg));s->valueBrush=CreateSolidBrush(dialogChrome::editTone(s->theme));dialogChrome::frame(h,s->dark,s->high,s->materialMode);
   auto child=[&](const wchar_t* cls,const wchar_t* text,DWORD style,int id,int x,int y,int w,int ht){
    HWND c=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,px(x),px(y+header),px(w),px(ht),h,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
    if(c&&s->font)SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(s->font),TRUE);return c;
   };
   auto status=s->live?s->label(L"Live preview",L"\u5b9e\u65f6\u6750\u8d28\u9884\u89c8"):s->nativeActive?s->label(L"System Acrylic controller active",L"\u7cfb\u7edf\u4e9a\u514b\u529b\u63a7\u5236\u5668\u5df2\u542f\u7528"):s->label(L"Preset fallback: system sliders unavailable",L"\u9884\u8bbe\u56de\u9000\uff1a\u7cfb\u7edf\u53c2\u6570\u6682\u4e0d\u53ef\u8c03");
   child(L"STATIC",status,SS_LEFT,100,20,0,368,20);
   // Light theme: keeps a white glass light over dark windows; dark theme: keeps a black glass dark over light windows.
   const wchar_t* toneName=s->dark?s->label(L"Keep dark over light backdrops",L"\u767d\u5e95\u9632\u53d1\u7070"):s->label(L"Keep light over dark backdrops",L"\u9ed1\u5e95\u9632\u53d1\u7070");
   const wchar_t* names[]={s->label(L"Tint opacity",L"\u8272\u8c03\u4e0d\u900f\u660e\u5ea6"),s->label(L"Luminosity opacity",L"\u4eae\u5ea6\u4e0d\u900f\u660e\u5ea6"),s->label(L"Panel overlay opacity",L"\u9762\u677f\u53e0\u52a0\u4e0d\u900f\u660e\u5ea6"),toneName};
   const wchar_t* liveNames[]={s->label(L"Blur radius",L"\u6a21\u7cca\u534a\u5f84"),s->label(L"Tint opacity",L"\u67d3\u8272\u6d53\u5ea6"),s->label(L"Panel overlay opacity",L"\u80cc\u666f\u4e0d\u900f\u660e\u5ea6"),s->label(L"Saturation",L"\u9971\u548c\u5ea6"),s->label(L"Light / dark balance",L"\u660e\u6697\u8c03\u8282"),toneName};
   int initial[]={s->tint,s->luminosity,s->overlay,s->tone};
   int liveInitial[]={s->liveParameters.blur,s->liveParameters.tint,s->liveParameters.overlay,s->liveParameters.saturation,s->liveParameters.brightness,s->tone};
   for(int i=0;i<s->count();++i){
    int y=27+52*i;child(L"STATIC",s->live?liveNames[i]:names[i],SS_LEFT,110+i,20,y,278,22);
    s->values[i]=child(L"EDIT",L"",WS_TABSTOP|ES_NUMBER|ES_RIGHT|ES_AUTOHSCROLL,120+i,308,y,55,22);
    child(L"STATIC",s->live&&i==0?L"px":L"%",SS_LEFT|SS_CENTERIMAGE,150+i,368,y,20,22);
    s->sliders[i]=child(TRACKBAR_CLASSW,L"",WS_TABSTOP|TBS_HORZ|TBS_NOTICKS,130+i,20,y+23,368,24);
    if(!s->sliders[i]||!s->values[i]){EndDialog(h,IDCANCEL);return TRUE;}
    SendMessageW(s->sliders[i],TBM_SETRANGE,TRUE,MAKELPARAM(0,s->live&&(i==3||i==4)?200:100));SendMessageW(s->sliders[i],TBM_SETPOS,TRUE,s->live?liveInitial[i]:initial[i]);
    SendMessageW(s->sliders[i],TBM_SETPAGESIZE,0,10);EnableWindow(s->sliders[i],s->live||s->nativeActive||i==2);
    EnableWindow(s->values[i],IsWindowEnabled(s->sliders[i]));SendMessageW(s->values[i],EM_SETLIMITTEXT,3,0);
    if(!dialogChrome::styleInlineNumber(s->values[i],s->theme,s->high)){EndDialog(h,IDCANCEL);return TRUE;}
    if(!dialogChrome::styleSlider(s->sliders[i],s->theme,s->high)){EndDialog(h,IDCANCEL);return TRUE;}
   }
   const int footer=s->live?359:255;
   child(L"BUTTON",s->label(L"Reset",L"\u6062\u590d\u9ed8\u8ba4"),WS_TABSTOP|BS_OWNERDRAW,140,20,footer,98,30);
   child(L"BUTTON",s->label(L"Cancel",L"\u53d6\u6d88"),WS_TABSTOP|BS_OWNERDRAW,IDCANCEL,207,footer,86,30);
   child(L"BUTTON",s->label(L"Apply",L"\u5e94\u7528"),WS_TABSTOP|BS_OWNERDRAW,IDOK,302,footer,86,30);
   if(!dialogChrome::header(h,s->theme,s->high)){EndDialog(h,IDCANCEL);return TRUE;}
   dialogChrome::styleButtons(h);SendMessageW(h,DM_SETDEFID,IDOK,0);s->sync(false);
   // Avoid Windows' initial edit-control auto-selection on every open.
   SetFocus(GetDlgItem(h,IDOK));return FALSE;
  }
  if(!s)return FALSE;
  if(m==WM_DWMCOMPOSITIONCHANGED||m==WM_SETTINGCHANGE||m==WM_THEMECHANGED){dialogChrome::refresh(h,s->dark,s->high,s->materialMode);return FALSE;}
  if(m==WM_ERASEBKGND&&dialogChrome::erase(h,reinterpret_cast<HDC>(wp)))return TRUE;
  if(m==WM_CTLCOLORDLG)return reinterpret_cast<INT_PTR>(dialogChrome::background(h,s->bg));
  if(m==WM_CTLCOLORSTATIC){auto dc=reinterpret_cast<HDC>(wp);auto control=reinterpret_cast<HWND>(lp);const int id=GetDlgCtrlID(control);SetTextColor(dc,color(id>=150&&id<156?s->theme.muted:s->theme.foreground));SetBkColor(dc,color(s->theme.bg));return reinterpret_cast<INT_PTR>(dialogChrome::labelBackground(h,control,dc,s->bg));}
  if(m==WM_CTLCOLOREDIT){
   auto dc=reinterpret_cast<HDC>(wp);auto control=reinterpret_cast<HWND>(lp);
   return reinterpret_cast<INT_PTR>(dialogChrome::inputBackground(h,control,dc,s->theme,s->bg,s->valueBrush,s->high));
  }
  if(m==WM_ACTIVATE){for(auto field:s->values)if(field)InvalidateRect(field,nullptr,TRUE);}
  if(m==WM_HSCROLL){for(auto slider:s->sliders)if(reinterpret_cast<HWND>(lp)==slider){s->sync(true);return TRUE;}}
  if(m==WM_DRAWITEM){auto* d=reinterpret_cast<DRAWITEMSTRUCT*>(lp);if(d&&(d->CtlID==140||d->CtlID==IDOK||d->CtlID==IDCANCEL)&&dialogChrome::button(d,s->font,s->theme,d->CtlID==IDOK,s->high))return TRUE;}
  if(m==WM_COMMAND){
   const int id=LOWORD(wp);
   if(id>=120&&id<120+s->count()&&!s->syncing&&(HIWORD(wp)==EN_CHANGE||HIWORD(wp)==EN_KILLFOCUS)){
    const int i=id-120;wchar_t text[8]{};GetWindowTextW(s->values[i],text,8);
    if(!text[0]){if(HIWORD(wp)==EN_KILLFOCUS)s->sync(false);return TRUE;}
    int value=0;for(const wchar_t* p=text;*p;++p){if(*p<L'0'||*p>L'9'){if(HIWORD(wp)==EN_KILLFOCUS)s->sync(false);return TRUE;}value=value*10+(*p-L'0');}
    const int limit=s->live&&(i==3||i==4)?200:100;
    SendMessageW(s->sliders[i],TBM_SETPOS,TRUE,(std::min)(value,limit));
    // Do not rewrite the active field on each keypress; clamp the preview
    // immediately but normalize the displayed text only on commit/blur.
    s->sync(true,HIWORD(wp)==EN_CHANGE&&dialogChrome::InlineNumber::editing(s->values[i])?s->values[i]:nullptr);return TRUE;
   }
   switch(id){
    case 140:{int defaults[]={12,static_cast<int>(defaultAcrylicLuminosity(s->dark)),12,0},liveDefaults[]={26,12,12,100,100,0};for(int i=0;i<s->count();++i)if(IsWindowEnabled(s->sliders[i]))SendMessageW(s->sliders[i],TBM_SETPOS,TRUE,s->live?liveDefaults[i]:defaults[i]);s->sync(true);return TRUE;}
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
