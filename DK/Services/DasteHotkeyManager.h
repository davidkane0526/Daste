#pragma once
#include <windows.h>
#include <commctrl.h>
namespace dk {
// Register directly on the Daste main-frame HWND so its existing WM_HOTKEY
// message map owns the activation event. A message-only window is used only
// for bounded retry scheduling when another application temporarily owns the chord.
class DasteHotkeyManager {
 HWND timerWindow_=nullptr,host_=nullptr;
 DWORD desired_=0,error_=0;
 bool registered_=false,editing_=false;
 HHOOK graveHook_=nullptr;
 inline static DasteHotkeyManager* graveOwner_=nullptr;
 bool graveDown_=false;
 // Some IMEs consume the physical key or translate scan 29 to another VK.
 // Also used for the explicitly selected physical-only binding.
 static LRESULT CALLBACK graveProc(int code,WPARAM wp,LPARAM lp){
   auto* self=graveOwner_;
   if(code==HC_ACTION&&self){
     const auto& event=*reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
     if((event.scanCode==0x29||event.vkCode==VK_OEM_3) && !(event.flags&LLKHF_EXTENDED)){
       if(event.flags&LLKHF_UP){
         if(self->graveDown_){self->graveDown_=false;return 1;}
       }else{
         if(self->graveDown_)return 1;
         const auto down=[](int vk){return (GetAsyncKeyState(vk)&0x8000)!=0;};
         if(down(VK_CONTROL)&&!down(VK_SHIFT)&&!down(VK_MENU)&&!down(VK_LWIN)&&!down(VK_RWIN)){
           if(PostMessageW(self->host_,WM_HOTKEY,id_,MAKELPARAM(MOD_CONTROL,VK_OEM_3))){
             self->graveDown_=true;return 1;
           }
         }
       }
     }
   }
   return CallNextHookEx(nullptr,code,wp,lp);
 }
 bool installGraveHook(){
   graveHook_=SetWindowsHookExW(WH_KEYBOARD_LL,graveProc,GetModuleHandleW(nullptr),0);
   if(graveHook_)graveOwner_=this;
   return graveHook_!=nullptr;
 }
 void removeGraveHook(){
   if(graveHook_)UnhookWindowsHookEx(graveHook_);
   if(graveOwner_==this)graveOwner_=nullptr;
   graveHook_=nullptr;graveDown_=false;
 }
 void publish()const{
   if(!IsWindow(host_))return;
   SetPropW(host_,L"Daste.HotkeyRegistered",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(registered_?1:0)));
   SetPropW(host_,L"Daste.HotkeyError",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(error_)));
   SetPropW(host_,L"Daste.HotkeyKey",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(desired_)));
 }
 static constexpr UINT id_=0x5A57;
 static constexpr UINT_PTR timer_=1;
 static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
   auto* self=reinterpret_cast<DasteHotkeyManager*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
   if(msg==WM_NCCREATE){
     self=static_cast<DasteHotkeyManager*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
     SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
   }
   if(self&&msg==WM_TIMER&&wp==timer_){if(!self->bound())self->retry();return 0;}
   return DefWindowProcW(hwnd,msg,wp,lp);
 }
 bool release(){
   if(!registered_){removeGraveHook();return true;}
   if(!IsWindow(host_)){error_=ERROR_INVALID_WINDOW_HANDLE;return false;}
   if(!UnregisterHotKey(host_,id_)){error_=GetLastError();return false;}
   removeGraveHook();registered_=false;error_=ERROR_SUCCESS;return true;
 }
public:
 static constexpr DWORD physicalGrave=0x10000u|MAKEWORD(VK_OEM_3,HOTKEYF_CONTROL);
 bool bound()const{return registered_||graveHook_!=nullptr;}
 static constexpr LPARAM activationTag=id_;
 static constexpr UINT hotkeyId(){return id_;}
 bool owns(WPARAM id)const{return bound()&&id==id_;}
 DWORD key()const{return desired_;}
 DWORD error()const{return error_;}
 bool registered()const{return registered_;}
 bool active()const{return timerWindow_!=nullptr;}
 HWND window()const{return timerWindow_;}
 HWND host()const{return host_;}
 bool retry(){
   if(editing_||bound()||!desired_){publish();return bound();}
   if(!IsWindow(host_)){error_=ERROR_INVALID_WINDOW_HANDLE;publish();return false;}
   if(!timerWindow_){error_=ERROR_INVALID_WINDOW_HANDLE;publish();return false;}
   if(desired_==physicalGrave){
     const bool ok=installGraveHook();
     error_=ok?ERROR_SUCCESS:GetLastError();publish();return ok;
   }
   const UINT key=LOBYTE(LOWORD(desired_)),flags=HIBYTE(LOWORD(desired_));
   if(!key||flags&~(HOTKEYF_SHIFT|HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_EXT)){
     error_=ERROR_INVALID_PARAMETER;publish();return false;
   }
   const UINT mods=MOD_NOREPEAT|((flags&HOTKEYF_SHIFT)?MOD_SHIFT:0)|
       ((flags&HOTKEYF_CONTROL)?MOD_CONTROL:0)|((flags&HOTKEYF_ALT)?MOD_ALT:0)|((flags&HOTKEYF_EXT)?MOD_WIN:0);
   SetLastError(ERROR_SUCCESS);
   registered_=RegisterHotKey(host_,id_,mods,key)!=FALSE;
   error_=registered_?ERROR_SUCCESS:GetLastError();
   if(desired_==MAKEWORD(VK_OEM_3,HOTKEYF_CONTROL)&&(registered_||error_==ERROR_HOTKEY_ALREADY_REGISTERED)){
     if(installGraveHook())error_=ERROR_SUCCESS;
     else if(!registered_)error_=GetLastError();
   }
   if(!bound()&&!error_)error_=ERROR_GEN_FAILURE;
   publish();return bound();
 }
 bool start(HWND host,DWORD desired){
   if(timerWindow_){publish();return host_==host;}
   if(!IsWindow(host)){error_=ERROR_INVALID_WINDOW_HANDLE;return false;}
   host_=host;desired_=desired;
   WNDCLASSW cls{};cls.lpfnWndProc=proc;cls.hInstance=GetModuleHandleW(nullptr);
   cls.lpszClassName=L"Daste.GlobalHotkey.Retry";
   if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){error_=GetLastError();publish();return false;}
   timerWindow_=CreateWindowExW(0,cls.lpszClassName,L"Daste Global Hotkey Retry",0,0,0,0,0,HWND_MESSAGE,nullptr,cls.hInstance,this);
   if(!timerWindow_){error_=GetLastError();publish();host_=nullptr;return false;}
   if(!SetTimer(timerWindow_,timer_,2000,nullptr)){error_=GetLastError();DestroyWindow(timerWindow_);timerWindow_=nullptr;publish();host_=nullptr;return false;}
   retry();publish();return true;
 }
 // Transactional rebind: preserve the previous working shortcut if the
 // proposed chord is unavailable. A failed old binding remains retryable.
 void editBinding(bool editing){
   editing_=editing;
   if(editing)release();else retry();
   publish();
 }
 bool change(DWORD proposed,DWORD& failure){
   failure=0;
   if(proposed==desired_){if(!proposed){publish();return true;}if(retry())return true;failure=error_;publish();return false;}
   DWORD old=desired_;
   if(!release()){failure=error_;publish();return false;}
   desired_=proposed;error_=0;
   if(!desired_||retry()){publish();return true;}
   failure=error_;desired_=old;error_=0;retry();publish();return false;
 }
 void stop(){
   if(timerWindow_){KillTimer(timerWindow_,timer_);release();DestroyWindow(timerWindow_);}
   if(IsWindow(host_)){RemovePropW(host_,L"Daste.HotkeyRegistered");RemovePropW(host_,L"Daste.HotkeyError");RemovePropW(host_,L"Daste.HotkeyKey");}
   removeGraveHook();timerWindow_=host_=nullptr;editing_=registered_=false;desired_=error_=0;
 }
};
inline DasteHotkeyManager primaryHotkey;
inline bool nativeHotkeyEnabled(){
 wchar_t mode[4]{};return !(GetEnvironmentVariableW(L"DASTE_NATIVE_PANEL",mode,4)==1&&mode[0]==L'0');
}
}
