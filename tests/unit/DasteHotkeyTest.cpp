#include "../../DK/Services/DasteHotkeyManager.h"
#include <cassert>
static int delivered=0;
static UINT deliveredId=0;
static LRESULT CALLBACK hostProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
 if(msg==WM_HOTKEY){++delivered;deliveredId=static_cast<UINT>(wp);return 0;}
 return DefWindowProcW(hwnd,msg,wp,lp);
}
int main(){
 const auto instance=GetModuleHandleW(nullptr);
 WNDCLASSW cls{};cls.lpfnWndProc=hostProc;cls.hInstance=instance;cls.lpszClassName=L"DasteHotkeyTestHost";
 assert(RegisterClassW(&cls)||GetLastError()==ERROR_CLASS_ALREADY_EXISTS);
 auto host=CreateWindowExW(0,cls.lpszClassName,L"test host",0,0,0,0,0,HWND_MESSAGE,nullptr,instance,nullptr);
 assert(host);
 const UINT mods=MOD_CONTROL|MOD_ALT|MOD_SHIFT;
 const DWORD occupied=MAKEWORD(VK_F9,HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_SHIFT);
 const DWORD available=MAKEWORD(VK_F10,HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_SHIFT);
 assert(RegisterHotKey(host,1,mods,VK_F9));
 dk::DasteHotkeyManager manager;
 assert(manager.start(host,occupied));
 assert(!manager.registered()&&manager.error()==ERROR_HOTKEY_ALREADY_REGISTERED);
 assert(reinterpret_cast<INT_PTR>(GetPropW(host,L"Daste.HotkeyRegistered"))==0);
 assert(reinterpret_cast<INT_PTR>(GetPropW(host,L"Daste.HotkeyError"))==ERROR_HOTKEY_ALREADY_REGISTERED);
 assert(UnregisterHotKey(host,1));
 assert(manager.retry()&&manager.registered()&&manager.host()==host);
 assert(reinterpret_cast<INT_PTR>(GetPropW(host,L"Daste.HotkeyRegistered"))==1);
 assert(reinterpret_cast<INT_PTR>(GetPropW(host,L"Daste.HotkeyError"))==ERROR_SUCCESS);
 assert(RegisterHotKey(host,1,mods,VK_F10));
 DWORD failure=0;
 assert(!manager.change(available,failure));
 assert(failure==ERROR_HOTKEY_ALREADY_REGISTERED);
 assert(manager.key()==occupied&&manager.registered());
 assert(UnregisterHotKey(host,1));
 assert(manager.change(available,failure)&&manager.registered());
 assert(manager.owns(manager.hotkeyId()));
 assert(PostMessageW(host,WM_HOTKEY,manager.hotkeyId(),MAKELPARAM(mods,VK_F10)));
 MSG msg{};
 while(PeekMessageW(&msg,host,WM_HOTKEY,WM_HOTKEY,PM_REMOVE))DispatchMessageW(&msg);
 assert(delivered==1&&deliveredId==manager.hotkeyId());
 assert(manager.change(0,failure)&&!manager.registered()&&!manager.key());
 assert(!manager.retry());
 // A user may explicitly bind just the physical grave chord when an IME
 // or another application owns the corresponding virtual shortcut.
 assert(RegisterHotKey(host,2,MOD_CONTROL,VK_OEM_3));
 assert(manager.change(MAKEWORD(VK_OEM_3,HOTKEYF_CONTROL),failure));
 assert(manager.bound()&&!manager.registered()&&manager.error()==ERROR_SUCCESS);
 assert(manager.change(dk::DasteHotkeyManager::physicalGrave,failure));
 assert(manager.bound()&&!manager.registered()&&manager.owns(manager.hotkeyId()));
 manager.editBinding(true);
 assert(!manager.bound()&&!manager.retry());
 manager.editBinding(false);
 assert(manager.bound());
 assert(manager.change(0,failure)&&!manager.bound());
 assert(UnregisterHotKey(host,2));
 manager.stop();
 assert(RegisterHotKey(host,1,mods,VK_F10));
 UnregisterHotKey(host,1);
 DestroyWindow(host);
}
