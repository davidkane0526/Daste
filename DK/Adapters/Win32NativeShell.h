#pragma once
#include "Win32HostWindow.h"
#include "../Services/ShortcutRegistry.h"
#include "../Services/SettingsStore.h"
#include <commctrl.h>
#include <shellapi.h>
#include <array>
#include <optional>
namespace dk::win32 {
// Native shell uses explicit logical action callbacks. Only activation
// slots have a handler here; copy-buffer/position/save slots remain unavailable
// until the application supplies their complete behavior. No global hook.
class NativeShortcutRegistry final:public IShortcutRegistry{
 ISettingsStore& settings_;HWND host_=nullptr;DWORD owner_=GetCurrentThreadId();
 struct Slot{DWORD code=0,error=0;bool bound=false;};
 std::array<Slot,25> keys_{};
 static int index(ShortcutSlot s){if(!validShortcutSlot(s))return -1;if(s.group==ShortcutGroup::primary)return 0;if(s.group==ShortcutGroup::activation)return 1+static_cast<int>(s.index);if(s.group==ShortcutGroup::position)return 3+static_cast<int>(s.index);if(s.group==ShortcutGroup::textOnly)return 13;if(s.group==ShortcutGroup::save&&s.index==0)return 14;if(s.group==ShortcutGroup::buffer&&s.index%3!=2)return 15+static_cast<int>(s.index/3*2+s.index%3);return -1;}
 static ShortcutSlot slot(int i){if(i==0)return {};if(i<3)return {ShortcutGroup::activation,static_cast<unsigned>(i-1)};if(i<13)return {ShortcutGroup::position,static_cast<unsigned>(i-3)};if(i==13)return {ShortcutGroup::textOnly,0};if(i==14)return {ShortcutGroup::save,0};return {ShortcutGroup::buffer,static_cast<unsigned>((i-15)/2*3+(i-15)%2)};}
 static std::u16string number(int i){auto n=std::to_string(i);return {n.begin(),n.end()};}
 static std::u16string key(int i){if(i==0)return u"DastePrimaryHotkey";if(i<3)return u"DasteNativeActivation"+number(i+1);if(i<13)return u"DasteNativePosition"+number(i-2);if(i==13)return u"DasteNativeTextOnly";if(i==14)return u"DasteNativeSaveClipboard";return u"DasteNativeBuffer"+number((i-15)/2+1)+((i-15)%2?u"Paste":u"Store");}
 static constexpr int first=0x5b10;
 static bool valid(DWORD code){return !code||(code<=0xffff&&LOBYTE(LOWORD(code))&&!(HIBYTE(LOWORD(code))&~(HOTKEYF_SHIFT|HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_EXT)));}
 bool bind(int i,DWORD code){
  auto& k=keys_[i];k.bound=false;k.error=0;
  if(!code)return true;
  if(!host_||!valid(code)){k.error=ERROR_INVALID_PARAMETER;return false;}
  auto flags=HIBYTE(LOWORD(code));UINT mods=MOD_NOREPEAT|((flags&HOTKEYF_SHIFT)?MOD_SHIFT:0)|((flags&HOTKEYF_CONTROL)?MOD_CONTROL:0)|((flags&HOTKEYF_ALT)?MOD_ALT:0)|((flags&HOTKEYF_EXT)?MOD_WIN:0);
  k.bound=RegisterHotKey(host_,first+i,mods,LOBYTE(LOWORD(code)))!=FALSE;if(!k.bound)k.error=GetLastError();return k.bound;
 }
 bool unbind(int i){auto& k=keys_[i];if(k.bound&&!UnregisterHotKey(host_,first+i)){k.error=GetLastError();return false;}k.bound=false;return true;}
 static ShortcutFailure failure(DWORD e){return e==ERROR_HOTKEY_ALREADY_REGISTERED?ShortcutFailure::conflict:e==ERROR_ACCESS_DENIED?ShortcutFailure::denied:ShortcutFailure::other;}
public:
 explicit NativeShortcutRegistry(ISettingsStore& s):settings_(s){}
 ~NativeShortcutRegistry(){stop();}
 bool start(HWND host){
  if(GetCurrentThreadId()!=owner_||host_||!IsWindow(host)||GetWindowThreadProcessId(host,nullptr)!=owner_)return false;
  host_=host;for(int i=0;i<static_cast<int>(keys_.size());++i){auto& k=keys_[i];k.code=static_cast<DWORD>(settings_.integer(key(i),0));bind(i,k.code);}return true;
 }
 bool stop()noexcept{if(GetCurrentThreadId()!=owner_)return false;if(host_){for(int i=0;i<static_cast<int>(keys_.size());++i)unbind(i);host_=nullptr;}return true;}
 bool activation(WPARAM id)const noexcept{return id>=first&&id<first+3&&keys_[static_cast<std::size_t>(id-first)].bound;}
 std::optional<ShortcutSlot> command(WPARAM id)const noexcept{if(id<first+3||id>=first+keys_.size()||!keys_[id-first].bound)return {};return slot(static_cast<int>(id-first));}
 std::u16string describe(std::uint32_t code)override{
  if(!code)return {};if(!valid(code))return u"Unsupported";
  std::u16string out;auto flags=HIBYTE(LOWORD(code));if(flags&HOTKEYF_CONTROL)out+=u"Ctrl+";if(flags&HOTKEYF_SHIFT)out+=u"Shift+";if(flags&HOTKEYF_ALT)out+=u"Alt+";if(flags&HOTKEYF_EXT)out+=u"Win+";
  const UINT vk=LOBYTE(LOWORD(code));wchar_t text[128]{};const auto scan=MapVirtualKeyW(vk,MAPVK_VK_TO_VSC);
  const int n=GetKeyNameTextW(static_cast<LONG>(scan<<16),text,128);if(n>0)out.append(text,text+n);else out+=u"Key";return out;
 }
 ShortcutBinding binding(ShortcutSlot slot)override{
  int i=index(slot);if(i<0)return {};auto& k=keys_[i];return {true,k.code,describe(k.code),shortcutReport(k.code!=0,k.bound,false,failure(k.error),k.error)};
 }
 ShortcutEditResult change(ShortcutSlot slot,std::uint32_t code)override{
  using R=ShortcutEditStatus;int i=index(slot);if(i<0||!host_||GetCurrentThreadId()!=owner_||!valid(code))return {R::unavailable};
  auto& k=keys_[i];if(code==k.code&&(!code||k.bound))return {R::unchanged};
  for(int j=0;j<static_cast<int>(keys_.size());++j)if(j!=i&&code&&keys_[j].code==code)return {R::conflict};
  const DWORD previous=k.code;if(!unbind(i))return {R::failed,k.error};
  if(bind(i,code)){
   try{if(settings_.setInteger(key(i),static_cast<std::int32_t>(code))){k.code=code;return {R::applied};}}catch(...){}
   unbind(i);bind(i,previous);return {R::failed};
  }
  const auto e=k.error;bind(i,previous);return {failure(e)==ShortcutFailure::conflict?R::conflict:R::failed,e};
 }
 std::vector<ShortcutDiagnostic> diagnostics(bool)override{
  std::vector<ShortcutDiagnostic> result;for(int i=0;i<static_cast<int>(keys_.size());++i){auto s=binding(slot(i));auto name=i==0?std::u16string(u"Daste"):i<3?u"Activation "+number(i+1):i<13?u"History position "+number(i-2):i<15?std::u16string(i==13?u"Text-only paste":u"Save clipboard"):u"Buffer "+number((i-15)/2+1)+((i-15)%2?u" / Paste":u" / Store current clipboard");result.push_back({std::move(name),s.display,s.report,!s.code});}return result;
 }
};
class NativeTray{
 HWND host_=nullptr;DWORD owner_=GetCurrentThreadId();
 NOTIFYICONDATAW data_{};
public:
 ~NativeTray(){stop();}
 bool start(HWND host,HICON icon){
  if(GetCurrentThreadId()!=owner_||host_||!IsWindow(host)||!icon)return false;
  data_={};data_.cbSize=sizeof(data_);data_.hWnd=host;data_.uID=1;data_.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;data_.uCallbackMessage=WM_APP+52;data_.hIcon=icon;
  const wchar_t name[]=L"Daste";for(unsigned i=0;i<sizeof(name)/sizeof(*name);++i)data_.szTip[i]=name[i];
  if(!Shell_NotifyIconW(NIM_ADD,&data_))return false;host_=host;return true;
 }
 bool recover()noexcept{if(GetCurrentThreadId()!=owner_||!host_)return false;return Shell_NotifyIconW(NIM_ADD,&data_)||Shell_NotifyIconW(NIM_MODIFY,&data_);}
 bool stop()noexcept{if(GetCurrentThreadId()!=owner_)return false;if(host_){Shell_NotifyIconW(NIM_DELETE,&data_);host_=nullptr;}return true;}
 bool activation(LPARAM message)const noexcept{return host_&&(message==WM_LBUTTONUP||message==WM_LBUTTONDBLCLK);}
 bool menu(LPARAM message)const noexcept{return host_&&message==WM_RBUTTONUP;}
};
class NativeShell{
 HostWindow host_;NativeShortcutRegistry keys_;NativeTray tray_;
 using Action=void(*)(void*,bool)noexcept;
 using Command=void(*)(void*,ShortcutSlot)noexcept;
 Action action_=nullptr;Command command_=nullptr;void* context_=nullptr;
 static void unused(void*,UINT)noexcept{}
 static void dispatch(void* context,UINT msg,WPARAM wp,LPARAM lp)noexcept{
  auto& self=*static_cast<NativeShell*>(context);
  if(!self.action_)return;
  if(msg==RegisterWindowMessageW(L"TaskbarCreated")){self.tray_.recover();return;}
  if((msg==WM_HOTKEY&&self.keys_.activation(wp))||(msg==WM_APP+52&&self.tray_.activation(lp)))self.action_(self.context_,false);
  else if(msg==WM_HOTKEY){auto slot=self.keys_.command(wp);if(slot&&self.command_)self.command_(self.context_,*slot);}
  else if(msg==WM_APP+52&&self.tray_.menu(lp))self.action_(self.context_,true);
 }
public:
 explicit NativeShell(ISettingsStore& settings):keys_(settings){}
 ~NativeShell(){stop();}
 IShortcutRegistry& shortcuts()noexcept{return keys_;}
 bool start(bool authorized,HICON icon,Action action,void* context,Command command=nullptr){
  if(!authorized||!action||!icon||!host_.start(unused,this,false,true))return false;
  action_=action;context_=context;command_=command;
  if(!host_.attachShell(dispatch,this)||!keys_.start(host_.window())||!tray_.start(host_.window(),icon)){stop();return false;}return true;
 }
 // Disposable installed-app smoke only: remove the real shell icon,
 // deliver the actual registered broadcast message, and require that
 // Shell_NotifyIcon accepts a modification again. No Explorer termination.
 bool trayRecoverySelfTest()noexcept{
  if(!host_.window())return false;
  NOTIFYICONDATAW probe{};probe.cbSize=sizeof(probe);probe.hWnd=host_.window();probe.uID=1;probe.uFlags=NIF_TIP;
  wcscpy_s(probe.szTip,L"Daste");
  if(!Shell_NotifyIconW(NIM_DELETE,&probe))return false;
  const auto msg=RegisterWindowMessageW(L"TaskbarCreated");if(!msg)return false;
  SendMessageW(host_.window(),msg,0,0);
  return Shell_NotifyIconW(NIM_MODIFY,&probe)!=FALSE;
 }
 bool pump()noexcept{return host_.pump();}
 bool stop()noexcept{tray_.stop();keys_.stop();action_=nullptr;command_=nullptr;context_=nullptr;return host_.stop();}
};
}
