#pragma once
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include "DialogChrome.h"
#include "PromptPolicy.h"
namespace dk {
namespace promptDetail {
inline const wchar_t* label(int id,const wchar_t* yes,const wchar_t* no,const wchar_t* ok,const wchar_t* cancel){
 switch(id){case IDYES:return yes;case IDNO:return no;case IDOK:return ok;default:return cancel;}
}
inline int systemPrompt(HWND owner,const wchar_t* message,const wchar_t* title,UINT flags,
 const PromptPolicy& p,const wchar_t* yes,const wchar_t* no,const wchar_t* ok,const wchar_t* cancel){
 if(!p.count)return MessageBoxW(owner,message,title,flags);
 TASKDIALOG_BUTTON buttons[3]{};
 for(unsigned i=0;i<p.count;++i)buttons[i]={p.ids[i],label(p.ids[i],yes,no,ok,cancel)};
 TASKDIALOGCONFIG config{};config.cbSize=sizeof(config);config.hwndParent=owner;
 config.dwFlags=TDF_POSITION_RELATIVE_TO_WINDOW|TDF_ALLOW_DIALOG_CANCELLATION|TDF_SIZE_TO_CONTENT;
 config.pszWindowTitle=title;config.pszContent=message;config.cButtons=p.count;config.pButtons=buttons;
 config.nDefaultButton=p.defaultId;
 switch(flags&MB_ICONMASK){
 case MB_ICONWARNING:config.pszMainIcon=TD_WARNING_ICON;break;
 case MB_ICONERROR:config.pszMainIcon=TD_ERROR_ICON;break;
 default:config.pszMainIcon=TD_INFORMATION_ICON;break;
 }
 int result=0;
 if(FAILED(TaskDialogIndirect(&config,&result,nullptr,nullptr))){
  unsigned index=0;while(index<p.count&&p.ids[index]!=p.defaultId)++index;
  result=MessageBoxW(owner,message,title,(flags&~MB_DEFMASK)|(index<<8));
 }
 return p.accepts(result)?result:p.closeId;
}
struct Modal {
 static constexpr INT_PTR creationFailed=-2;
 const wchar_t *message,*title,*yes,*no,*ok,*cancel;
 UINT flags;PromptPolicy policy;PanelTheme theme;bool dark;int materialMode=0;
 HFONT font=nullptr;HBRUSH bg=nullptr;
 ~Modal(){if(font)DeleteObject(font);if(bg)DeleteObject(bg);}
 static INT_PTR CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
  auto* s=reinterpret_cast<Modal*>(GetWindowLongPtrW(hwnd,DWLP_USER));
  if(msg==WM_INITDIALOG){
   s=reinterpret_cast<Modal*>(lp);SetWindowLongPtrW(hwnd,DWLP_USER,reinterpret_cast<LONG_PTR>(s));
   auto dpi=GetDpiForWindow(hwnd);if(!dpi)dpi=96;
   auto px=[&](int n){return MulDiv(n,dpi,96);};
   MONITORINFO mi{};mi.cbSize=sizeof(mi);
   HWND owner=GetWindow(hwnd,GW_OWNER);
   if(!GetMonitorInfoW(MonitorFromWindow(owner?owner:hwnd,MONITOR_DEFAULTTONEAREST),&mi)){EndDialog(hwnd,creationFailed);return TRUE;}
   s->font=dialogChrome::font(dpi);s->bg=CreateSolidBrush(dialogChrome::rgb(s->theme.bg));
   if(!s->font||!s->bg){EndDialog(hwnd,creationFailed);return TRUE;}
   const int width=(std::min)(px(460),int(mi.rcWork.right-mi.rcWork.left)-px(48));
   if(width<px(350)){EndDialog(hwnd,creationFailed);return TRUE;}
   const int margin=px(20),textWidth=width-2*margin;
   HDC dc=GetDC(hwnd);if(!dc){EndDialog(hwnd,creationFailed);return TRUE;}
   auto previous=SelectObject(dc,s->font);RECT bounds{0,0,textWidth,0};
   DrawTextW(dc,s->message,-1,&bounds,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX|DT_EDITCONTROL);
   if(previous)SelectObject(dc,previous);ReleaseDC(hwnd,dc);
   // Long or unbreakable messages stay in the system Task Dialog; never clip.
   const int textHeight=(std::max)(px(48),int(bounds.bottom)+px(4));
   const int header=px(dialogChrome::headerHeight(false));
   const int height=header+margin+textHeight+px(66);
   RECT outer{0,0,width,height};
   if(!AdjustWindowRectExForDpi(&outer,static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_STYLE)),FALSE,static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)),dpi)||
      bounds.right>textWidth||outer.bottom-outer.top>mi.rcWork.bottom-mi.rcWork.top-px(32)||outer.right-outer.left>mi.rcWork.right-mi.rcWork.left){EndDialog(hwnd,creationFailed);return TRUE;}
   const int ww=outer.right-outer.left,hh=outer.bottom-outer.top;
   RECT anchor=mi.rcWork;
   if(owner&&IsWindowVisible(owner)){RECT r{};if(GetWindowRect(owner,&r))anchor=r;}
   const int x=(std::max)(int(mi.rcWork.left),(std::min)(int((anchor.left+anchor.right-ww)/2),int(mi.rcWork.right)-ww));
   const int y=(std::max)(int(mi.rcWork.top),(std::min)(int((anchor.top+anchor.bottom-hh)/2),int(mi.rcWork.bottom)-hh));
   SetWindowTextW(hwnd,s->title);dialogChrome::frame(hwnd,s->dark,false,s->materialMode);
   SetWindowPos(hwnd,nullptr,x,y,ww,hh,SWP_NOZORDER|SWP_NOACTIVATE);
   auto child=[&](const wchar_t* cls,const wchar_t* text,DWORD style,int id,int cx,int cy,int cw,int ch){
    auto c=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,cx,cy,cw,ch,hwnd,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
    if(c)SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(s->font),FALSE);
    return c;
   };
   if(!child(L"STATIC",s->message,SS_LEFT|SS_NOPREFIX,2390,margin,margin+header,textWidth,textHeight)){EndDialog(hwnd,creationFailed);return TRUE;}
   const int gap=px(8),bw=(std::min)(px(116),(textWidth-gap*int(s->policy.count-1))/int(s->policy.count));
   int bx=width-margin-int(s->policy.count)*bw-int(s->policy.count-1)*gap;
   for(unsigned i=0;i<s->policy.count;++i){
    const int id=s->policy.ids[i];
    if(!child(L"BUTTON",label(id,s->yes,s->no,s->ok,s->cancel),WS_TABSTOP|BS_OWNERDRAW,id,bx,height-px(46),bw,px(30))){EndDialog(hwnd,creationFailed);return TRUE;}
    bx+=bw+gap;
   }
   if(!dialogChrome::header(hwnd,s->theme,false)){EndDialog(hwnd,creationFailed);return TRUE;}
   dialogChrome::styleButtons(hwnd);
   SendMessageW(hwnd,DM_SETDEFID,s->policy.defaultId,0);
   SetFocus(GetDlgItem(hwnd,s->policy.defaultId));
   SetPropW(hwnd,L"Daste.PromptDefault",reinterpret_cast<HANDLE>(INT_PTR(s->policy.defaultId)));
   SetPropW(hwnd,L"Daste.PromptButtons",reinterpret_cast<HANDLE>(INT_PTR(s->policy.count)));
   RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
   return FALSE;
  }
  if(!s)return FALSE;
  switch(msg){
  case WM_DWMCOMPOSITIONCHANGED:case WM_SETTINGCHANGE:case WM_THEMECHANGED:dialogChrome::refresh(hwnd,s->dark,false,s->materialMode);return FALSE;
  case WM_ERASEBKGND:if(dialogChrome::erase(hwnd,reinterpret_cast<HDC>(wp)))return TRUE;break;
  case WM_CTLCOLORDLG:return reinterpret_cast<INT_PTR>(dialogChrome::background(hwnd,s->bg));
  case WM_CTLCOLORSTATIC:{
   auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,dialogChrome::rgb(s->theme.foreground));SetBkColor(dc,dialogChrome::rgb(s->theme.bg));return reinterpret_cast<INT_PTR>(dialogChrome::labelBackground(hwnd,reinterpret_cast<HWND>(lp),dc,s->bg));}
  case WM_DRAWITEM:{
   auto* d=reinterpret_cast<DRAWITEMSTRUCT*>(lp);
   if(d&&s->policy.accepts(int(d->CtlID))&&dialogChrome::button(d,s->font,s->theme,int(d->CtlID)==s->policy.defaultId,false))return TRUE;break;}
  case WM_COMMAND:{
   const int id=LOWORD(wp);
   if(id==IDCANCEL){EndDialog(hwnd,s->policy.closeId);return TRUE;}
   if(s->policy.accepts(id)){EndDialog(hwnd,id);return TRUE;}
   break;}
  case WM_CLOSE:EndDialog(hwnd,s->policy.closeId);return TRUE;
  }
  return FALSE;
 }
 INT_PTR run(HWND owner){
  struct alignas(4) Template{DLGTEMPLATE header;WORD menu=0,cls=0,title=0;} t{};
  t.header.style=WS_POPUP|WS_SYSMENU|WS_CLIPCHILDREN|DS_CENTER;
  t.header.dwExtendedStyle=0;t.header.cx=290;t.header.cy=120;
  return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&t.header,owner,proc,reinterpret_cast<LPARAM>(this));
 }
};
}
inline int nativePrompt(HWND owner,const wchar_t* message,const wchar_t* title,UINT flags,
 const wchar_t* yes,const wchar_t* no,const wchar_t* ok,const wchar_t* cancel,
 const PanelTheme& theme,bool dark,bool high,int materialMode=0){
 const auto p=promptPolicy(flags);
 BOOL reader=FALSE;
 if(p.count&&!high&&!(SystemParametersInfoW(SPI_GETSCREENREADER,0,&reader,0)&&reader)&&
    (flags&~(MB_TYPEMASK|MB_ICONMASK|MB_DEFMASK))==0){
  promptDetail::Modal modal{message,title,yes,no,ok,cancel,flags,p,theme,dark,materialMode};
  const auto result=modal.run(owner);
  if(p.accepts(static_cast<int>(result)))return static_cast<int>(result);
  if(result!=-1&&result!=promptDetail::Modal::creationFailed)return p.closeId;
 }
 return promptDetail::systemPrompt(owner,message,title,flags,p,yes,no,ok,cancel);
}
}
