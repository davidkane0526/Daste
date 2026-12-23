#pragma once
#include <windows.h>
#include <dwmapi.h>
namespace dk {
// Shows a window and the companion glass behind it in one step.
//
// Windows compiles the glass effects after the first frame, so a window shown at
// once appears without its material and gains it some frames later. Windows also
// composes cloaked windows but keeps them off the screen: the window is shown
// cloaked, painted, and revealed when the glass reports ready.
//
// Uncloaking two windows one after the other can still land in two frames. An owned
// window shares the cloak of its owner, so for that moment the glass owns the window
// and a single change reveals both.
class FirstFrame {
 HWND window_=nullptr,glass_=nullptr;
 static bool cloak(HWND hwnd,bool on)noexcept{const BOOL value=on;return hwnd&&SUCCEEDED(DwmSetWindowAttribute(hwnd,DWMWA_CLOAK,&value,sizeof(value)));}
 // Runs change() while glass owns window. The flushes keep the ownership change
 // (window manager) and the cloak change (DWM) in order.
 template<class Change> static void linked(HWND window,HWND glass,Change&& change)noexcept{
  const auto owner=GetWindowLongPtrW(window,GWLP_HWNDPARENT);
  SetWindowLongPtrW(window,GWLP_HWNDPARENT,reinterpret_cast<LONG_PTR>(glass));
  change();
  SetWindowLongPtrW(window,GWLP_HWNDPARENT,owner);
 }
public:
 // The post-update self test keeps every window off the screen.
 inline static bool keepHidden=false;
 FirstFrame()=default;
 ~FirstFrame(){reveal();}
 FirstFrame(const FirstFrame&)=delete;FirstFrame& operator=(const FirstFrame&)=delete;
 // Before the window is shown. The companion is cloaked first, so a failure leaves
 // both visible. Without companion glass there is nothing to wait for.
 bool hide(HWND window,HWND glass)noexcept{
  reveal();
  if(!glass||!cloak(glass,true))return false;
  if(!cloak(window,true)){cloak(glass,false);return false;}
  window_=window;glass_=glass;return true;
 }
 bool pending()const noexcept{return window_!=nullptr;}
 // The glass was rebuilt meanwhile (display or theme change): hide the new companion too.
 void follow(HWND glass)noexcept{if(window_&&glass&&glass!=glass_&&cloak(glass,true))glass_=glass;}
 // For modal popups, after the first paint. ready() turns true through this thread's
 // messages, so they keep running; alive() ends the wait early.
 template<class Ready,class Alive> void wait(Ready&& ready,Alive&& alive,DWORD limitMs){
  if(!window_)return;
  const auto end=GetTickCount64()+limitMs;
  while(alive()&&!ready()&&GetTickCount64()<end){
   MSG msg{};
   while(alive()&&PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
    if(msg.message==WM_QUIT){PostQuitMessage(static_cast<int>(msg.wParam));return;}
    TranslateMessage(&msg);DispatchMessageW(&msg);
   }
   if(alive()&&!ready())MsgWaitForMultipleObjectsEx(0,nullptr,2,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
  }
 }
 void reveal()noexcept{
  if(!window_)return;
  const HWND window=window_,glass=glass_;window_=glass_=nullptr;
  if(keepHidden)return;
  if(!IsWindow(window)||!IsWindow(glass)||!IsWindowVisible(window)){cloak(glass,false);cloak(window,false);return;}
  linked(window,glass,[&]{cloak(window,false);DwmFlush();cloak(glass,false);DwmFlush();});
 }
 // The reverse, before a popup is torn down: otherwise its empty glass can stay for a frame.
 static void vanish(HWND window,HWND glass)noexcept{
  if(keepHidden||!glass||!IsWindow(window)||!IsWindow(glass)||!IsWindowVisible(window))return;
  linked(window,glass,[&]{DwmFlush();if(cloak(glass,true)){DwmFlush();cloak(window,true);}});
 }
};
}
