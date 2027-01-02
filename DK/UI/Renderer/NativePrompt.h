#pragma once
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include "DialogChrome.h"
#include "PromptPolicy.h"
#include "AcrylicLayer.h"
#include "WindowsDisplayCapability.h"
namespace dk {
namespace promptDetail {
inline int lastOutput=0; // 0 unknown, 1 SDR, 2 presented FP16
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
 bool requestHdr=false,hdrTransition=false;
 AcrylicLayer hdrSurface;
 static constexpr UINT_PTR hdrTimer=0xD4592;
 HWND lastFocus=nullptr,lastHover=nullptr;UINT lastButtonState=0;
 HMONITOR hdrMonitor=nullptr;
 ~Modal(){if(font)DeleteObject(font);if(bg)DeleteObject(bg);}
 bool paintHdr(HWND hwnd){
  auto* target=hdrSurface.context();RECT client{};if(!target||!GetClientRect(hwnd,&client))return false;
  const auto w=static_cast<unsigned>(client.right),h=static_cast<unsigned>(client.bottom);if(!w||!h||w>1800||h>2400)return false;
  HDC dc=CreateCompatibleDC(nullptr);if(!dc)return false;
  BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-static_cast<LONG>(h);
  info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
  void* raw=nullptr;auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&raw,nullptr,0);
  if(!bitmap||!raw){if(bitmap)DeleteObject(bitmap);DeleteDC(dc);return false;}
  auto old=SelectObject(dc,bitmap);if(!old||old==HGDI_ERROR){DeleteObject(bitmap);DeleteDC(dc);return false;}
  FillRect(dc,&client,bg);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,dialogChrome::rgb(theme.foreground));
  for(HWND child=GetWindow(hwnd,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
   if(!(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE))continue;
   RECT rect{};if(!GetWindowRect(child,&rect))continue;
   MapWindowPoints(HWND_DESKTOP,hwnd,reinterpret_cast<POINT*>(&rect),2);
   const int id=GetDlgCtrlID(child);
   if(id==dialogChrome::titleId||id==2390){
    const auto text=id==2390?message:title;
    auto f=reinterpret_cast<HFONT>(SendMessageW(child,WM_GETFONT,0,0));if(f)SelectObject(dc,f);
    DrawTextW(dc,text,-1,&rect,id==2390?DT_WORDBREAK|DT_NOPREFIX|DT_EDITCONTROL:DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
   }else if(id==dialogChrome::closeId||policy.accepts(id)){
    const int saved=SaveDC(dc);if(!saved)continue;
    SetViewportOrgEx(dc,rect.left,rect.top,nullptr);
    DRAWITEMSTRUCT d{};d.CtlType=ODT_BUTTON;d.CtlID=id;d.itemAction=ODA_DRAWENTIRE;d.hwndItem=child;d.hDC=dc;
    d.rcItem={0,0,rect.right-rect.left,rect.bottom-rect.top};
    if(!IsWindowEnabled(child))d.itemState|=ODS_DISABLED;
    if(GetFocus()==child)d.itemState|=ODS_FOCUS;
    if(SendMessageW(child,BM_GETSTATE,0,0)&BST_PUSHED)d.itemState|=ODS_SELECTED;
    SendMessageW(hwnd,WM_DRAWITEM,id,reinterpret_cast<LPARAM>(&d));RestoreDC(dc,saved);
   }
  }
  GdiFlush();
  // Preserve the same translucent glass tint; native controls still own
  // accessibility, focus, hit-testing, keyboard actions and the modal loop.
  auto* pixels=static_cast<std::uint8_t*>(raw);
  for(std::size_t i=0;i<std::size_t(w)*h;++i){
   auto* x=pixels+i*4;const auto rgb=(UINT32(x[2])<<16)|(UINT32(x[1])<<8)|x[0];
   const unsigned a=rgb==theme.bg?210u:255u;
   for(unsigned k=0;k<3;++k)x[k]=static_cast<std::uint8_t>((unsigned(x[k])*a+127)/255);x[3]=static_cast<std::uint8_t>(a);
  }
  Microsoft::WRL::ComPtr<ID2D1Bitmap> image;const auto dpi=static_cast<float>(dialogChrome::effectiveDpi(hwnd));
  auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),dpi?dpi:96.f,dpi?dpi:96.f);
  auto hr=static_cast<ID2D1RenderTarget*>(target)->CreateBitmap(D2D1::SizeU(w,h),raw,w*4,props,image.GetAddressOf());
  SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);if(FAILED(hr))return false;
  target->BeginDraw();target->Clear(D2D1::ColorF(0,0.f));auto size=target->GetSize();
  static_cast<ID2D1RenderTarget*>(target)->DrawBitmap(image.Get(),D2D1::RectF(0,0,size.width,size.height),1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
  if(FAILED(target->EndDraw())||FAILED(hdrSurface.present()))return false;
  SetPropW(hwnd,L"Daste.DialogHdrOutput",reinterpret_cast<HANDLE>(INT_PTR(2)));lastOutput=2;return true;
 }
 void stopHdr(HWND hwnd,bool restore){
  if(hdrTransition)return;hdrTransition=true;hdrSurface.reset();
  if(restore){lastOutput=1;dialogChrome::refresh(hwnd,dark,false,materialMode);}
  hdrTransition=false;
 }
 bool startHdr(HWND hwnd){
  if(!requestHdr||hdrTransition)return false;
  // Remember even an SDR or failed probe. The timer stops on SDR, so a
  // same-DPI drag to another display must re-arm it without polling.
  hdrMonitor=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
  if(!materialMode||!dialogChrome::materialAllowed(false))return false;
  const auto white=display::calibratedWhite(display::query(hdrMonitor).capability);
  RECT r{};if(!white||!GetClientRect(hwnd,&r)||r.right<=0||r.bottom<=0)return false;
  hdrTransition=true;dialogChrome::clearKeyed(hwnd);
  bool ok=hdrSurface.start(hwnd,r.right,r.bottom,float(dialogChrome::effectiveDpi(hwnd)),dark,8,true,false,white);
  ok=ok&&hdrSurface.hdrActive()&&paintHdr(hwnd);
  hdrTransition=false;
  if(!ok)stopHdr(hwnd,true);return ok;
 }
 void updateHdr(HWND hwnd){
  if(hdrTransition||!hdrSurface.hdrActive())return;
  if(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST)!=hdrMonitor){stopHdr(hwnd,true);if(!startHdr(hwnd))KillTimer(hwnd,hdrTimer);return;}
  POINT pt{};GetCursorPos(&pt);ScreenToClient(hwnd,&pt);
  auto hover=ChildWindowFromPointEx(hwnd,pt,CWP_SKIPINVISIBLE|CWP_SKIPDISABLED|CWP_SKIPTRANSPARENT);
  const auto focus=GetFocus();const UINT state=hover?static_cast<UINT>(SendMessageW(hover,BM_GETSTATE,0,0)):0;
  if(focus!=lastFocus||hover!=lastHover||state!=lastButtonState){
   lastFocus=focus;lastHover=hover;lastButtonState=state;
   if(!paintHdr(hwnd)){stopHdr(hwnd,true);KillTimer(hwnd,hdrTimer);}
  }
 }
 static INT_PTR CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
  auto* s=reinterpret_cast<Modal*>(GetWindowLongPtrW(hwnd,DWLP_USER));
  if(msg==WM_INITDIALOG){
   s=reinterpret_cast<Modal*>(lp);SetWindowLongPtrW(hwnd,DWLP_USER,reinterpret_cast<LONG_PTR>(s));
   const UINT realDpi=GetDpiForWindow(hwnd)?GetDpiForWindow(hwnd):96;const UINT dpi=dialogChrome::effectiveDpi(hwnd);
   auto px=[&](int n){return MulDiv(n,int(dpi),96);};
   MONITORINFO mi{};mi.cbSize=sizeof(mi);
   HWND owner=GetWindow(hwnd,GW_OWNER);
   if(!GetMonitorInfoW(MonitorFromWindow(owner?owner:hwnd,MONITOR_DEFAULTTONEAREST),&mi)){EndDialog(hwnd,creationFailed);return TRUE;}
   s->font=dialogChrome::font(dpi);s->bg=CreateSolidBrush(dialogChrome::rgb(s->theme.bg));
   if(!s->font||!s->bg){EndDialog(hwnd,creationFailed);return TRUE;}
   // Equal pair/triple sized by the widest candidate label's ink; the
   // dialog widens (within the work area) rather than truncating.
   const int buttonDip=dialogChrome::buttonWidthDip({s->yes,s->no,s->ok,s->cancel},86);
   const int neededDip=40+int(s->policy.count)*buttonDip+int(s->policy.count-1)*8;
   const int width=(std::min)(px((std::max)(460,neededDip)),int(mi.rcWork.right-mi.rcWork.left)-px(48));
   if(width<px(350)||width<px(neededDip)){EndDialog(hwnd,creationFailed);return TRUE;}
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
   if(!AdjustWindowRectExForDpi(&outer,static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_STYLE)),FALSE,static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)),realDpi)||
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
   const int gap=px(8),bw=px(buttonDip);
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
   lastOutput=1;
   // Start after the native dialog has shown and completed its real control layout.
   if(s->requestHdr)SetTimer(hwnd,hdrTimer,80,nullptr);
   return FALSE;
  }
  if(!s)return FALSE;
  switch(msg){
  case WM_TIMER:if(wp==hdrTimer){
   if(s->hdrTransition)return TRUE;
   if(!s->hdrSurface.hdrActive()){if(!s->startHdr(hwnd))KillTimer(hwnd,hdrTimer);}
   else s->updateHdr(hwnd);
   return TRUE;
  }break;
  case WM_PAINT:if(s->hdrSurface.hdrActive()&&!s->hdrTransition){PAINTSTRUCT ps{};BeginPaint(hwnd,&ps);EndPaint(hwnd,&ps);if(!s->paintHdr(hwnd)){s->stopHdr(hwnd,true);KillTimer(hwnd,hdrTimer);}return TRUE;}break;
  case WM_SIZE:if(s->hdrSurface.hdrActive()&&!s->hdrTransition){s->stopHdr(hwnd,true);if(s->requestHdr)SetTimer(hwnd,hdrTimer,80,nullptr);}break;
  case WM_DESTROY:KillTimer(hwnd,hdrTimer);s->stopHdr(hwnd,false);break;
  case WM_MOVE:
   if(s->requestHdr&&!s->hdrTransition&&!s->hdrSurface.hdrActive()&&MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST)!=s->hdrMonitor)
    SetTimer(hwnd,hdrTimer,80,nullptr);
   break;
  case WM_POWERBROADCAST:
   if(wp!=PBT_APMRESUMEAUTOMATIC||!s->requestHdr)return FALSE;
   [[fallthrough]];
  case WM_DISPLAYCHANGE:case WM_DPICHANGED:case WM_DWMCOMPOSITIONCHANGED:case WM_SETTINGCHANGE:case WM_THEMECHANGED:
   if(s->hdrTransition)return FALSE;
   s->stopHdr(hwnd,true);if(s->requestHdr)SetTimer(hwnd,hdrTimer,80,nullptr);return FALSE;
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
 const PanelTheme& theme,bool dark,bool high,int materialMode=0,bool requestHdr=false){
 const auto p=promptPolicy(flags);
 BOOL reader=FALSE;
 if(p.count&&!high&&!(SystemParametersInfoW(SPI_GETSCREENREADER,0,&reader,0)&&reader)&&
    (flags&~(MB_TYPEMASK|MB_ICONMASK|MB_DEFMASK))==0){
  promptDetail::Modal modal{message,title,yes,no,ok,cancel,flags,p,theme,dark,materialMode};modal.requestHdr=requestHdr;
  const auto result=modal.run(owner);
  if(p.accepts(static_cast<int>(result)))return static_cast<int>(result);
  if(result!=-1&&result!=promptDetail::Modal::creationFailed)return p.closeId;
 }
 promptDetail::lastOutput=1;return promptDetail::systemPrompt(owner,message,title,flags,p,yes,no,ok,cancel);
}
}
