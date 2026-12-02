#include "../../DK/Services/DasteHotkeyManager.h"
#include <cassert>
int main(){
 const auto instance=GetModuleHandleW(nullptr);
 auto host=CreateWindowExW(0,L"STATIC",L"test host",0,0,0,0,0,HWND_MESSAGE,nullptr,instance,nullptr);
 assert(host);
 const UINT mods=MOD_CONTROL|MOD_ALT|MOD_SHIFT;
 const DWORD occupied=MAKEWORD(VK_F9,HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_SHIFT);
 const DWORD available=MAKEWORD(VK_F10,HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_SHIFT);
 assert(RegisterHotKey(host,1,mods,VK_F9));
 dk::DasteHotkeyManager manager;
 assert(manager.start(host,WM_APP+10,occupied));
 assert(!manager.registered()&&manager.error()==ERROR_HOTKEY_ALREADY_REGISTERED);
 assert(UnregisterHotKey(host,1));
 assert(manager.retry()&&manager.registered());
 assert(RegisterHotKey(host,1,mods,VK_F10));
 DWORD failure=0;
 assert(!manager.change(available,failure));
 assert(failure==ERROR_HOTKEY_ALREADY_REGISTERED);
 assert(manager.key()==occupied&&manager.registered());
 assert(UnregisterHotKey(host,1));
 assert(manager.change(available,failure)&&manager.registered());
 assert(manager.change(0,failure)&&!manager.registered()&&!manager.key());
 assert(!manager.retry());
 manager.stop();
 assert(RegisterHotKey(host,1,mods,VK_F10));
 UnregisterHotKey(host,1);
 DestroyWindow(host);
}
