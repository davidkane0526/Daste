#pragma once
#include <windows.h>
namespace dk {
// The real EDIT/RichEdit remains responsible for text, selection and IME.
// Only its owned foreground HWND, color key and geometry are centralized.
struct OwnedTextSurface {
 HWND hwnd=nullptr;
 COLORREF key=CLR_INVALID;
 bool keyed=false;
 UINT ownerCommand=0;
 static void fill(HDC dc,const RECT& r,COLORREF color){
  const auto old=SetDCBrushColor(dc,color==CLR_INVALID?RGB(0,0,0):color);
  FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
  if(old!=CLR_INVALID)SetDCBrushColor(dc,old);
 }
 static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
  if(msg==WM_NCCREATE){
   auto cs=reinterpret_cast<CREATESTRUCTW*>(lp);
   SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
  }
  auto* self=reinterpret_cast<OwnedTextSurface*>(GetWindowLongPtrW(h,GWLP_USERDATA));
  if(!self)return DefWindowProcW(h,msg,wp,lp);
  const auto owner=GetWindow(h,GW_OWNER);
  if(self->ownerCommand&&msg==self->ownerCommand&&owner)return SendMessageW(owner,msg,wp,lp);
  switch(msg){
  case WM_COMMAND:case WM_NOTIFY:case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:
   if(owner)return SendMessageW(owner,msg,wp,lp);break;
  case WM_KEYDOWN:
   if(self->ownerCommand&&owner)return SendMessageW(owner,msg,wp,lp);break;
  case WM_ERASEBKGND:{RECT r{};GetClientRect(h,&r);fill(reinterpret_cast<HDC>(wp),r,self->key);return 1;}
  case WM_PAINT:{PAINTSTRUCT ps{};BeginPaint(h,&ps);fill(ps.hdc,ps.rcPaint,self->key);EndPaint(h,&ps);return 0;}
  case WM_CLOSE:
   if(self->ownerCommand&&owner)PostMessageW(owner,self->ownerCommand,0,0);
   else ShowWindow(h,SW_HIDE);
   return 0;
  case WM_NCDESTROY:
   RemovePropW(h,L"Daste.OwnedTextSurface");
   SetWindowLongPtrW(h,GWLP_USERDATA,0);
   if(self->hwnd==h){self->hwnd=nullptr;self->key=CLR_INVALID;self->keyed=false;}
   break;
  }
  return DefWindowProcW(h,msg,wp,lp);
 }
 bool create(HWND owner,const wchar_t* name,UINT command=0){
  if(hwnd&&IsWindow(hwnd))return GetWindow(hwnd,GW_OWNER)==owner;
  hwnd=nullptr;key=CLR_INVALID;keyed=false;ownerCommand=command;
  WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=name;wc.hCursor=LoadCursorW(nullptr,IDC_IBEAM);
  if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
  hwnd=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_LAYERED,name,L"",WS_POPUP|WS_CLIPCHILDREN,0,0,1,1,owner,nullptr,wc.hInstance,this);
  if(!hwnd)return false;
  SetPropW(hwnd,L"Daste.OwnedTextSurface",reinterpret_cast<HANDLE>(INT_PTR(1)));
  return true;
 }
 void hide(){if(hwnd&&IsWindowVisible(hwnd))ShowWindow(hwnd,SW_HIDE);}
 void destroy(){if(hwnd){hide();DestroyWindow(hwnd);}hwnd=nullptr;key=CLR_INVALID;keyed=false;}
 static bool matches(HWND h,COLORREF expected){
  COLORREF actual=CLR_INVALID;BYTE alpha=0;DWORD flags=0;
  return GetLayeredWindowAttributes(h,&actual,&alpha,&flags)&&actual==expected&&alpha==255&&(flags&(LWA_COLORKEY|LWA_ALPHA))==(LWA_COLORKEY|LWA_ALPHA);
 }
 COLORREF apply(COLORREF solid,bool high){
  COLORREF bg=RGB(GetRValue(solid)^1,GetGValue(solid)^1,GetBValue(solid)^1);
  keyed=false;
  if(hwnd&&!high){
   const auto ex=GetWindowLongPtrW(hwnd,GWL_EXSTYLE);
   if(!(ex&WS_EX_LAYERED))SetWindowLongPtrW(hwnd,GWL_EXSTYLE,ex|WS_EX_LAYERED);
   // Avoid resetting a live redirection surface when the actual key
   // and opacity already match. Verify the OS state, not a cached flag.
   keyed=matches(hwnd,bg)||(SetLayeredWindowAttributes(hwnd,bg,255,LWA_COLORKEY|LWA_ALPHA)&&matches(hwnd,bg));
  }
  if(!keyed){
   bg=solid;
   if(hwnd){auto ex=GetWindowLongPtrW(hwnd,GWL_EXSTYLE);if(ex&WS_EX_LAYERED)SetWindowLongPtrW(hwnd,GWL_EXSTYLE,ex&~LONG_PTR(WS_EX_LAYERED));}
  }
  key=bg;return bg;
 }
 struct GeometryChange {bool valid=false,repaint=false;};
 GeometryChange sync(HWND owner,HWND edit,POINT origin,int width,int height){
  if(!hwnd||!edit||width<=0||height<=0)return {};
  RECT actual{},child{};if(!GetWindowRect(hwnd,&actual)||!GetClientRect(edit,&child))return {};
  const bool resized=actual.right-actual.left!=width||actual.bottom-actual.top!=height;
  const bool childResized=child.right!=width||child.bottom!=height;
  const bool moved=actual.left!=origin.x||actual.top!=origin.y;
  const bool top=(GetWindowLongPtrW(owner,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
  const bool bandChanged=top!=((GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0);
  if(moved||resized||bandChanged){
   UINT flags=SWP_NOACTIVATE|SWP_NOOWNERZORDER;
   if(!bandChanged)flags|=SWP_NOZORDER;
   if(!SetWindowPos(hwnd,top?HWND_TOPMOST:HWND_NOTOPMOST,origin.x,origin.y,width,height,flags))return {};
  }
  if(childResized&&!SetWindowPos(edit,nullptr,0,0,width,height,SWP_NOACTIVATE|SWP_NOZORDER))return {};
  return {true,resized||childResized||bandChanged};
 }
 void show(HWND edit,bool repaint){
  if(!hwnd||!edit)return;
  const bool reveal=!IsWindowVisible(hwnd)||!IsWindowVisible(edit);
  if(reveal){ShowWindow(edit,SW_SHOWNA);ShowWindow(hwnd,SW_SHOWNA);}
  if(reveal||repaint)RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
 }
};
}
