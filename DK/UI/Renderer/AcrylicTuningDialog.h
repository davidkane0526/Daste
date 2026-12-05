#pragma once
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <string>
#include "PanelTheme.h"
#include "DialogChrome.h"
#pragma comment(lib,"comctl32.lib")
namespace dk {
struct AcrylicTuningDialog {
 HWND owner=nullptr;
 bool chinese=false,dark=false,high=false,nativeActive=false,live=false;int materialMode=0;
 PanelTheme theme{};
 int tint=12,luminosity=65,overlay=12;
 PersistentGlassParameters liveParameters{};
 void(*preview)(HWND,int,int,int)=nullptr;
 void(*previewLive)(HWND,PersistentGlassParameters)=nullptr;
 HFONT font=nullptr;HBRUSH bg=nullptr;
 HWND sliders[5]{},values[5]{};
 const wchar_t* label(const wchar_t* en,const wchar_t* zh)const{return chinese?zh:en;}
 static COLORREF color(UINT32 c){return RGB(c>>16,(c>>8)&255,c&255);}
 ~AcrylicTuningDialog(){if(font)DeleteObject(font);if(bg)DeleteObject(bg);}
 void sync(bool apply){
  int* nativeData[]={&tint,&luminosity,&overlay};
  int* liveData[]={&liveParameters.blur,&liveParameters.tint,&liveParameters.overlay,&liveParameters.saturation,&liveParameters.brightness};
  for(int i=0;i<(live?5:3);++i){auto* value=live?liveData[i]:nativeData[i];*value=static_cast<int>(SendMessageW(sliders[i],TBM_GETPOS,0,0));auto s=std::to_wstring(*value)+(live&&i==0?L" px":L"%");SetWindowTextW(values[i],s.c_str());}
  if(apply){if(live&&previewLive)previewLive(owner,liveParameters);else if(preview)preview(owner,tint,luminosity,overlay);}
 }
 static INT_PTR CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
  auto* s=reinterpret_cast<AcrylicTuningDialog*>(GetWindowLongPtrW(h,DWLP_USER));
  if(m==WM_INITDIALOG){
   s=reinterpret_cast<AcrylicTuningDialog*>(lp);SetWindowLongPtrW(h,DWLP_USER,reinterpret_cast<LONG_PTR>(s));
   SetWindowTextW(h,s->live?s->label(L"Persistent glass parameters",L"\u5e38\u9a7b\u6bdb\u73bb\u7483\u53c2\u6570"):s->label(L"Acrylic parameters",L"\u4e9a\u514b\u529b\u53c2\u6570"));
   UINT dpi=GetDpiForWindow(h);if(!dpi)dpi=96;auto px=[&](int n){return MulDiv(n,dpi,96);};
   RECT r{0,0,px(420),px(s->live?416:300)};AdjustWindowRectExForDpi(&r,static_cast<DWORD>(GetWindowLongPtrW(h,GWL_STYLE)),FALSE,static_cast<DWORD>(GetWindowLongPtrW(h,GWL_EXSTYLE)),dpi);
   RECT before{};GetWindowRect(h,&before);int w=r.right-r.left,ht=r.bottom-r.top;
   SetWindowPos(h,nullptr,(before.left+before.right-w)/2,(before.top+before.bottom-ht)/2,w,ht,SWP_NOZORDER|SWP_NOACTIVATE);
   s->font=dialogChrome::font(dpi);
   s->bg=CreateSolidBrush(color(s->theme.bg));dialogChrome::frame(h,s->dark,s->high,s->materialMode);
   auto child=[&](const wchar_t* cls,const wchar_t* text,DWORD style,int id,int x,int y,int w,int ht){
    HWND c=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,px(x),px(y),px(w),px(ht),h,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
    if(c&&s->font)SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(s->font),TRUE);return c;
   };
   auto status=s->live?s->label(L"Live GPU preview (all glass popups)",L"GPU \u5b9e\u65f6\u9884\u89c8\uff08\u6240\u6709\u6bdb\u73bb\u7483\u5f39\u7a97\uff09"):s->nativeActive?s->label(L"System Acrylic controller active",L"\u7cfb\u7edf\u4e9a\u514b\u529b\u63a7\u5236\u5668\u5df2\u542f\u7528"):s->label(L"Preset fallback: system sliders unavailable",L"\u9884\u8bbe\u56de\u9000\uff1a\u7cfb\u7edf\u53c2\u6570\u6682\u4e0d\u53ef\u8c03");
   child(L"STATIC",status,SS_LEFT,100,20,16,380,22);
   const wchar_t* names[]={s->label(L"Tint opacity",L"\u8272\u8c03\u4e0d\u900f\u660e\u5ea6"),s->label(L"Luminosity opacity",L"\u4eae\u5ea6\u4e0d\u900f\u660e\u5ea6"),s->label(L"Panel overlay opacity",L"\u9762\u677f\u53e0\u52a0\u4e0d\u900f\u660e\u5ea6")};
   const wchar_t* liveNames[]={s->label(L"Blur radius",L"\u6a21\u7cca\u534a\u5f84"),s->label(L"Tint opacity",L"\u67d3\u8272\u6d53\u5ea6"),s->label(L"Panel overlay opacity",L"\u80cc\u666f\u4e0d\u900f\u660e\u5ea6"),s->label(L"Saturation",L"\u9971\u548c\u5ea6"),s->label(L"Light / dark balance",L"\u660e\u6697\u8c03\u8282")};
   int initial[]={s->tint,s->luminosity,s->overlay};
   int liveInitial[]={s->liveParameters.blur,s->liveParameters.tint,s->liveParameters.overlay,s->liveParameters.saturation,s->liveParameters.brightness};
   for(int i=0;i<(s->live?5:3);++i){
    int y=48+58*i;child(L"STATIC",s->live?liveNames[i]:names[i],SS_LEFT,110+i,20,y,300,21);
    s->values[i]=child(L"STATIC",L"",SS_RIGHT,120+i,350,y,50,21);
    s->sliders[i]=child(TRACKBAR_CLASSW,L"",WS_TABSTOP|TBS_HORZ|TBS_NOTICKS,130+i,20,y+22,380,28);
    if(!s->sliders[i]||!s->values[i]){EndDialog(h,IDCANCEL);return TRUE;}
    SendMessageW(s->sliders[i],TBM_SETRANGE,TRUE,MAKELPARAM(0,s->live&&i>=3?200:100));SendMessageW(s->sliders[i],TBM_SETPOS,TRUE,s->live?liveInitial[i]:initial[i]);
    SendMessageW(s->sliders[i],TBM_SETPAGESIZE,0,10);EnableWindow(s->sliders[i],s->live||s->nativeActive||i==2);
   }
   child(L"BUTTON",s->label(L"Reset",L"\u6062\u590d\u9ed8\u8ba4"),WS_TABSTOP|BS_OWNERDRAW,140,20,s->live?367:251,112,30);
   child(L"BUTTON",s->label(L"Apply",L"\u5e94\u7528"),WS_TABSTOP|BS_OWNERDRAW,IDOK,190,s->live?367:251,100,30);
   child(L"BUTTON",s->label(L"Cancel",L"\u53d6\u6d88"),WS_TABSTOP|BS_OWNERDRAW,IDCANCEL,300,s->live?367:251,100,30);
   SendMessageW(h,DM_SETDEFID,IDOK,0);s->sync(false);return TRUE;
  }
  if(!s)return FALSE;
  if(m==WM_DWMCOMPOSITIONCHANGED||m==WM_SETTINGCHANGE||m==WM_THEMECHANGED){dialogChrome::refresh(h,s->dark,s->high,s->materialMode);return FALSE;}
  if(m==WM_ERASEBKGND&&dialogChrome::erase(h,reinterpret_cast<HDC>(wp)))return TRUE;
  if(m==WM_CTLCOLORDLG)return reinterpret_cast<INT_PTR>(dialogChrome::background(h,s->bg));
  if(m==WM_CTLCOLORSTATIC){auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,color(s->theme.foreground));SetBkColor(dc,color(s->theme.bg));return reinterpret_cast<INT_PTR>(dialogChrome::labelBackground(h,reinterpret_cast<HWND>(lp),dc,s->bg));}
  if(m==WM_HSCROLL){for(auto slider:s->sliders)if(reinterpret_cast<HWND>(lp)==slider){s->sync(true);return TRUE;}}
  if(m==WM_DRAWITEM){auto* d=reinterpret_cast<DRAWITEMSTRUCT*>(lp);if(d&&(d->CtlID==140||d->CtlID==IDOK||d->CtlID==IDCANCEL)&&dialogChrome::button(d,s->font,s->theme,d->CtlID==IDOK,s->high))return TRUE;}
  if(m==WM_COMMAND){
   switch(LOWORD(wp)){
    case 140:{int defaults[]={12,65,12},liveDefaults[]={26,12,12,100,100};for(int i=0;i<(s->live?5:3);++i)if(IsWindowEnabled(s->sliders[i]))SendMessageW(s->sliders[i],TBM_SETPOS,TRUE,s->live?liveDefaults[i]:defaults[i]);s->sync(true);return TRUE;}
    case IDOK:s->sync(true);EndDialog(h,IDOK);return TRUE;
    case IDCANCEL:EndDialog(h,IDCANCEL);return TRUE;
   }
  }
  if(m==WM_CLOSE){EndDialog(h,IDCANCEL);return TRUE;}return FALSE;
 }
 bool run(){
  INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_BAR_CLASSES};if(!InitCommonControlsEx(&cc))return false;
  struct alignas(4) Template{DLGTEMPLATE header;WORD menu=0,cls=0,title=0;} t{};
  t.header.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;t.header.dwExtendedStyle=WS_EX_DLGMODALFRAME;t.header.cx=300;t.header.cy=210;
  return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&t.header,owner,proc,reinterpret_cast<LPARAM>(this))==IDOK;
 }
};
}
