#pragma once
#include <windows.h>
#include <commctrl.h>
namespace dk {
// One independent activation key, owned by a message-only HWND on the UI
// thread. Never inject a keyboard hook or evict another application's key.
class DasteHotkeyManager {
 HWND window_=nullptr,host_=nullptr;
 UINT message_=0;
 DWORD desired_=0,error_=0;
 bool registered_=false;
 static constexpr int id_=0x5A57;
 static constexpr UINT_PTR timer_=1;
 static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
   auto* self=reinterpret_cast<DasteHotkeyManager*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
   if(msg==WM_NCCREATE){
     self=static_cast<DasteHotkeyManager*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
     SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
   }
   if(self){
     if(msg==WM_TIMER&&wp==timer_){if(!self->registered_)self->retry();return 0;}
     if(msg==WM_HOTKEY&&wp==id_&&self->registered_){
       if(IsWindow(self->host_))PostMessageW(self->host_,self->message_,TRUE,id_);
       return 0;
     }
   }
   return DefWindowProcW(hwnd,msg,wp,lp);
 }
 bool release(){
   if(!registered_)return true;
   if(!UnregisterHotKey(window_,id_)){error_=GetLastError();return false;}
   registered_=false;return true;
 }
public:
 static constexpr LPARAM activationTag=id_;
 DWORD key()const{return desired_;}
 DWORD error()const{return error_;}
 bool registered()const{return registered_;}
 bool active()const{return window_!=nullptr;}
 HWND window()const{return window_;}
 bool retry(){
   if(registered_||!desired_)return registered_;
   if(!window_){error_=ERROR_INVALID_WINDOW_HANDLE;return false;}
   const UINT key=LOBYTE(LOWORD(desired_)),flags=HIBYTE(LOWORD(desired_));
   if(!key||flags&~(HOTKEYF_SHIFT|HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_EXT)){
     error_=ERROR_INVALID_PARAMETER;return false;
   }
   const UINT mods=MOD_NOREPEAT|((flags&HOTKEYF_SHIFT)?MOD_SHIFT:0)|
       ((flags&HOTKEYF_CONTROL)?MOD_CONTROL:0)|((flags&HOTKEYF_ALT)?MOD_ALT:0)|((flags&HOTKEYF_EXT)?MOD_WIN:0);
   SetLastError(ERROR_SUCCESS);
   registered_=RegisterHotKey(window_,id_,mods,key)!=FALSE;
   error_=registered_?ERROR_SUCCESS:GetLastError();
   if(!registered_&&!error_)error_=ERROR_GEN_FAILURE;
   return registered_;
 }
 bool start(HWND host,UINT message,DWORD desired){
   if(window_)return true;
   host_=host;message_=message;desired_=desired;
   WNDCLASSW cls{};cls.lpfnWndProc=proc;cls.hInstance=GetModuleHandleW(nullptr);
   cls.lpszClassName=L"Daste.GlobalHotkey";
   if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){error_=GetLastError();return false;}
   window_=CreateWindowExW(0,cls.lpszClassName,L"Daste Global Hotkey",0,0,0,0,0,HWND_MESSAGE,nullptr,cls.hInstance,this);
   if(!window_){error_=GetLastError();return false;}
   if(!SetTimer(window_,timer_,2000,nullptr)){error_=GetLastError();DestroyWindow(window_);window_=nullptr;return false;}
   retry();return true;
 }
 // Transactional rebind: preserve the previous working shortcut if the
 // proposed chord is unavailable. A failed old binding remains retryable.
 bool change(DWORD proposed,DWORD& failure){
   failure=0;
   if(proposed==desired_){if(!proposed||retry())return true;failure=error_;return false;}
   DWORD old=desired_;
   if(!release()){failure=error_;return false;}
   desired_=proposed;error_=0;
   if(!desired_||retry())return true;
   failure=error_;desired_=old;error_=0;retry();return false;
 }
 void stop(){
   if(window_){KillTimer(window_,timer_);release();DestroyWindow(window_);}
   window_=host_=nullptr;registered_=false;desired_=error_=0;
 }
};
inline DasteHotkeyManager primaryHotkey;
inline bool nativeHotkeyEnabled(){
 wchar_t mode[4]{};return !(GetEnvironmentVariableW(L"DASTE_NATIVE_PANEL",mode,4)==1&&mode[0]==L'0');
}
}
