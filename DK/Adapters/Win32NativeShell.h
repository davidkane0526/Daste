#pragma once
#include "Win32HostWindow.h"
#include "../Services/ShortcutRegistry.h"
#include "../Services/SettingsStore.h"
#include "../Storage/NativeHistoryStore.h"
#include <map>
#include <commctrl.h>
#include <shellapi.h>
#include <array>
#include <optional>
namespace dk::win32 {
// Native shell registers explicit logical action callbacks for activation,
// position, text-only paste, manual save and all five copy/paste/cut buffers.
// Actual clipboard actions are provided by the host/frontend. No global hook.
class NativeShortcutRegistry final:public IShortcutRegistry{
 ISettingsStore& settings_;HWND host_=nullptr;DWORD owner_=GetCurrentThreadId();
 struct Slot{DWORD code=0,error=0;bool bound=false;};
 std::array<Slot,41> keys_{};
 std::string historyPath_;
 struct HistoryKey{HistoryShortcut target;Slot binding;};
 std::map<int,HistoryKey> history_;
 std::vector<HistoryShortcut> panelKeys_;
 int nextHistoryId_=0x6000;
 static constexpr int endHistoryId=0xbfff;
 static UINT modifiers(DWORD code){auto flags=HIBYTE(LOWORD(code));return MOD_NOREPEAT|((flags&HOTKEYF_SHIFT)?MOD_SHIFT:0)|((flags&HOTKEYF_CONTROL)?MOD_CONTROL:0)|((flags&HOTKEYF_ALT)?MOD_ALT:0)|((flags&HOTKEYF_EXT)?MOD_WIN:0);}
 static bool sameTarget(const HistoryShortcut& a,const HistoryShortcut& b){return a.id==b.id&&a.action==b.action;}
 bool bindHistory(int id,HistoryKey& h){
  h.binding={h.target.code,0,false};
  if(!host_||!h.target.global||(h.target.action==HistoryShortcutAction::copyToGroup&&!h.target.group))return false;
  if(std::any_of(keys_.begin(),keys_.end(),[&](const auto& k){return k.code==h.target.code;})){h.binding.error=ERROR_HOTKEY_ALREADY_REGISTERED;return false;}
  h.binding.bound=RegisterHotKey(host_,id,modifiers(h.target.code),LOBYTE(LOWORD(h.target.code)))!=FALSE;
  if(!h.binding.bound)h.binding.error=GetLastError();return h.binding.bound;
 }
 static int index(ShortcutSlot s){if(!validShortcutSlot(s))return -1;if(s.group==ShortcutGroup::primary)return 0;if(s.group==ShortcutGroup::activation)return 1+static_cast<int>(s.index);if(s.group==ShortcutGroup::position)return 3+static_cast<int>(s.index);if(s.group==ShortcutGroup::textOnly)return 13;if(s.group==ShortcutGroup::save)return s.index==0?14:30;if(s.group==ShortcutGroup::buffer)return 15+static_cast<int>(s.index);if(s.group==ShortcutGroup::positionPlain)return 31+static_cast<int>(s.index);return -1;}
 static ShortcutSlot slot(int i){if(i==0)return {};if(i<3)return {ShortcutGroup::activation,static_cast<unsigned>(i-1)};if(i<13)return {ShortcutGroup::position,static_cast<unsigned>(i-3)};if(i==13)return {ShortcutGroup::textOnly,0};if(i==14)return {ShortcutGroup::save,0};if(i<30)return {ShortcutGroup::buffer,static_cast<unsigned>(i-15)};if(i==30)return {ShortcutGroup::save,1};return {ShortcutGroup::positionPlain,static_cast<unsigned>(i-31)};}
 static std::u16string number(int i){auto n=std::to_string(i);return {n.begin(),n.end()};}
 static std::u16string key(int i){if(i==0)return u"DastePrimaryHotkey";if(i<3)return u"DasteNativeActivation"+number(i+1);if(i<13)return u"DasteNativePosition"+number(i-2);if(i==13)return u"DasteNativeTextOnly";if(i==14)return u"DasteNativeSaveClipboard";if(i<30)return u"DasteNativeBuffer"+number((i-15)/3+1)+((i-15)%3==0?u"Store":(i-15)%3==1?u"Paste":u"Cut");if(i==30)return u"DasteNativeCopyAndSaveClipboard";return u"DasteNativePositionPlain"+number(i-30);}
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
 explicit NativeShortcutRegistry(ISettingsStore& s,std::string historyPath={}):settings_(s),historyPath_(std::move(historyPath)){}
 ~NativeShortcutRegistry(){stop();}
 bool start(HWND host){
  if(GetCurrentThreadId()!=owner_||host_||!IsWindow(host)||GetWindowThreadProcessId(host,nullptr)!=owner_)return false;
  host_=host;for(int i=0;i<static_cast<int>(keys_.size());++i){auto& k=keys_[i];k.code=static_cast<DWORD>(settings_.integer(key(i),0));bind(i,k.code);}refreshHistory();return true;
 }
 bool stop()noexcept{if(GetCurrentThreadId()!=owner_)return false;if(host_){for(auto& [id,h]:history_)if(h.binding.bound)UnregisterHotKey(host_,id);history_.clear();panelKeys_.clear();for(int i=0;i<static_cast<int>(keys_.size());++i)unbind(i);host_=nullptr;}return true;}
 bool activation(WPARAM id)const noexcept{return id>=first&&id<first+3&&keys_[static_cast<std::size_t>(id-first)].bound;}
 std::optional<ShortcutSlot> command(WPARAM id)const noexcept{if(id<first+3||id>=first+keys_.size()||!keys_[id-first].bound)return {};return slot(static_cast<int>(id-first));}
 void refreshHistory()noexcept override{
  if(historyPath_.empty()||!host_||GetCurrentThreadId()!=owner_)return;
  try{
   NativeHistoryStore store(historyPath_,false);auto wanted=store.historyShortcuts();panelKeys_=wanted;
   // Keep unchanged registrations. Never recycle IDs while this object lives.
   for(auto it=history_.begin();it!=history_.end();){
    auto& h=it->second;
    auto match=std::find_if(wanted.begin(),wanted.end(),[&](const auto& v){return sameTarget(v,h.target)&&v.code==h.target.code&&v.global;});
    if(match==wanted.end()){if(h.binding.bound)UnregisterHotKey(host_,it->first);it=history_.erase(it);}else{wanted.erase(match);++it;}
   }
   for(const auto& v:wanted)if(v.global&&nextHistoryId_<=endHistoryId){
    int id=nextHistoryId_++;auto [it,ok]=history_.emplace(id,HistoryKey{v,{}});if(ok)bindHistory(id,it->second);
   }
  }catch(...){}
 }
 std::optional<HistoryShortcut> historyCommand(WPARAM id,LPARAM lp){
  if(id<0x6000||id>endHistoryId)return {};
  auto it=history_.find(static_cast<int>(id));if(it==history_.end()||!it->second.binding.bound)return {};
  const auto& v=it->second.target;
  if(HIWORD(lp)!=LOBYTE(LOWORD(v.code))||(LOWORD(lp)&(MOD_ALT|MOD_CONTROL|MOD_SHIFT|MOD_WIN))!=(modifiers(v.code)&(MOD_ALT|MOD_CONTROL|MOD_SHIFT|MOD_WIN)))return {};
  try{NativeHistoryStore store(historyPath_,false);for(const auto& actual:store.historyShortcuts())if(sameTarget(v,actual)&&actual.code==v.code&&actual.global)return actual;}catch(...){}
  refreshHistory();return {};
 }
 // Local accelerators never register with the OS. Revalidate a matched
 // cached chord against the current record and reject ambiguous imports.
 std::optional<HistoryShortcut> panelHistoryCommand(std::uint32_t code)override{
  if(!code||!valid(code)||historyPath_.empty()||!host_)return {};
  if(std::none_of(panelKeys_.begin(),panelKeys_.end(),[&](const auto& v){return !v.global&&v.code==code;}))return {};
  try{
   NativeHistoryStore store(historyPath_,false);std::optional<HistoryShortcut> match;
   for(const auto& v:store.historyShortcuts())if(!v.global&&v.code==code){if(match)return {};match=v;}
   return match;
  }catch(...){return {};}
 }
 ShortcutBinding historyBinding(std::int64_t id,HistoryShortcutAction action)override{
  if(historyPath_.empty())return {};
  try{
   NativeHistoryStore store(historyPath_,false);auto target=store.historyShortcutTarget(id);if(!target||(action==HistoryShortcutAction::copyToGroup&&!*target))return {};
   for(const auto& [key,h]:history_)if(h.target.id==id&&h.target.action==action){auto& k=h.binding;return {true,k.code,describe(k.code),shortcutReport(k.code!=0,k.bound,false,failure(k.error),k.error)};}
   for(const auto& v:store.historyShortcuts())if(v.id==id&&v.action==action)return {true,v.code,describe(v.code),shortcutReport(true,false,!v.global,ShortcutFailure::other,0),v.global};
   return {true,0,{},shortcutReport(false,false,false,ShortcutFailure::other,0)};
  }catch(...){return {};}
 }
 ShortcutEditResult changeHistory(std::int64_t id,HistoryShortcutAction action,std::uint32_t code,bool global=true)override{
  using R=ShortcutEditStatus;
  if(historyPath_.empty()||!host_||GetCurrentThreadId()!=owner_||!valid(code))return {R::unavailable};
  try{
   NativeHistoryStore store(historyPath_,false);auto target=store.historyShortcutTarget(id);if(!target||(action==HistoryShortcutAction::copyToGroup&&!*target))return {R::unavailable};
   refreshHistory();
   auto old=std::find_if(history_.begin(),history_.end(),[&](const auto& pair){return pair.second.target.id==id&&pair.second.target.action==action;});
   if(global&&old!=history_.end()&&old->second.target.code==code&&old->second.binding.bound)return {R::unchanged};
   if(code){
    for(const auto& k:keys_)if(k.code==code)return {R::conflict};
    for(const auto& h:store.historyShortcuts())if(h.code==code&&(h.id!=id||h.action!=action))return {R::conflict};
    if(!global){
     if(!store.setHistoryShortcut(id,action,code,false))return {R::failed};
     if(old!=history_.end()){if(old->second.binding.bound)UnregisterHotKey(host_,old->first);history_.erase(old);}
     refreshHistory();return {R::applied};
    }
    if(nextHistoryId_>endHistoryId)return {R::failed};
    const auto key=nextHistoryId_++;HistoryKey proposed{{id,action,code,true,*target},{}};
    if(!bindHistory(key,proposed))return {failure(proposed.binding.error)==ShortcutFailure::conflict?R::conflict:R::failed,proposed.binding.error};
    if(!store.setHistoryShortcut(id,action,code,true)){UnregisterHotKey(host_,key);return {R::failed};}
    history_.emplace(key,std::move(proposed));
   }else if(!store.setHistoryShortcut(id,action,0,true))return {R::failed};
   if(old!=history_.end()){if(old->second.binding.bound)UnregisterHotKey(host_,old->first);history_.erase(old);}
   refreshHistory();return {R::applied};
  }catch(...){return {R::failed};}
 }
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
  for(const auto& h:panelKeys_)if(code&&h.code==code)return {R::conflict};
  const DWORD previous=k.code;if(!unbind(i))return {R::failed,k.error};
  if(bind(i,code)){
   try{if(settings_.setInteger(key(i),static_cast<std::int32_t>(code))){k.code=code;return {R::applied};}}catch(...){}
   unbind(i);bind(i,previous);return {R::failed};
  }
  const auto e=k.error;bind(i,previous);return {failure(e)==ShortcutFailure::conflict?R::conflict:R::failed,e};
 }
 bool hasRegisteredActivation()const noexcept{return keys_[0].bound||keys_[1].bound||keys_[2].bound;}
 std::vector<ShortcutDiagnostic> diagnostics(bool chinese)override{
  std::vector<ShortcutDiagnostic> result;
  for(int i=0;i<static_cast<int>(keys_.size());++i){
   auto s=binding(slot(i));
   std::u16string name;
   if(i==0)name=u"Daste";
   else if(i<3)name=(chinese?u"辅助呼出 ":u"Activation ")+number(i+1);
   else if(i<13)name=(chinese?u"历史位置 ":u"History position ")+number(i-2);
   else if(i==13)name=chinese?u"纯文本粘贴":u"Text-only paste";
   else if(i==14)name=chinese?u"保存当前剪贴板":u"Save clipboard";
   else if(i<30)name=(chinese?u"缓冲区 ":u"Buffer ")+number((i-15)/3+1)+((i-15)%3==0?(chinese?u" / 复制":u" / Copy"):(i-15)%3==1?(chinese?u" / 粘贴":u" / Paste"):(chinese?u" / 剪切":u" / Cut"));
   else if(i==30)name=chinese?u"复制并保存剪贴板":u"Copy and save clipboard";
   else name=(chinese?u"纯文本历史位置 ":u"Text-only position ")+number(i-30);
   result.push_back({std::move(name),s.display,s.report,!s.code});
  }
  if(!historyPath_.empty())try{NativeHistoryStore store(historyPath_,false);for(const auto& v:store.historyShortcuts()){
   auto name=std::u16string(v.action==HistoryShortcutAction::copyToGroup?(chinese?u"复制到分组 ":u"Copy to group "):v.group?(chinese?u"打开分组 ":u"Open group "):(chinese?u"粘贴条目 ":u"Paste clip "));
   auto n=std::to_string(v.id);name.append(n.begin(),n.end());
   if(!v.global)name+=chinese?u"（仅面板）":u" (panel only)";
   auto s=historyBinding(v.id,v.action);result.push_back({std::move(name),describe(v.code),s.available?s.report:shortcutReport(true,false,false,ShortcutFailure::other,0),false});
  }}catch(...){}
  return result;
 }
};
class NativeTray{
 HWND host_=nullptr;DWORD owner_=GetCurrentThreadId();
 NOTIFYICONDATAW data_{};
 bool visible_=true,added_=false;
 unsigned retries_=0;
 using Notify=decltype(&Shell_NotifyIconW);
 Notify notify_;
 bool restore()noexcept{
  data_.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
  return added_=notify_(NIM_ADD,&data_)||notify_(NIM_MODIFY,&data_);
 }
public:
 explicit NativeTray(Notify notify=&Shell_NotifyIconW)noexcept:notify_(notify){}
 ~NativeTray(){stop();}
 bool start(HWND host,HICON icon,bool visible=true,bool activationAvailable=false){
  if(GetCurrentThreadId()!=owner_||host_||!IsWindow(host)||!icon)return false;
  data_={};data_.cbSize=sizeof(data_);data_.hWnd=host;data_.uID=1;data_.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;data_.uCallbackMessage=WM_APP+52;data_.hIcon=icon;
  const wchar_t name[]=L"Daste";for(unsigned i=0;i<sizeof(name)/sizeof(*name);++i)data_.szTip[i]=name[i];
  visible_=visible;added_=false;retries_=0;
  if(visible_){
   added_=notify_(NIM_ADD,&data_)!=FALSE;
   // During login Explorer may not have a taskbar yet. Only defer if
   // the user still has a working activation shortcut.
   if(!added_){if(!activationAvailable)return false;retries_=6;}
  }
  host_=host;return true;
 }
 bool setVisible(bool visible)noexcept{
  if(GetCurrentThreadId()!=owner_||!host_)return false;
  if(visible==visible_&&(visible_==added_))return true;
  if(visible){
   data_.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
   if(!added_&&!notify_(NIM_ADD,&data_)&&!notify_(NIM_MODIFY,&data_))return false;
   retries_=0;visible_=added_=true;return true;
  }
  if(added_)notify_(NIM_DELETE,&data_);
  retries_=0;visible_=added_=false;return true;
 }
 bool visible()const noexcept{return visible_&&added_;}
 bool showBalloon(const wchar_t* title,const wchar_t* info)noexcept{
  if(GetCurrentThreadId()!=owner_||!host_||!added_||!title||!info)return false;
  NOTIFYICONDATAW note=data_;
  note.uFlags=NIF_INFO;
  note.dwInfoFlags=NIIF_INFO|NIIF_NOSOUND;
  wcsncpy_s(note.szInfoTitle,title,_TRUNCATE);
  wcsncpy_s(note.szInfo,info,_TRUNCATE);
  return notify_(NIM_MODIFY,&note)!=FALSE;
 }
 bool recover()noexcept{
  if(GetCurrentThreadId()!=owner_||!host_)return false;
  retries_=0;
  if(!visible_||restore())return true;
  retries_=6;return false;
 }
 // Reuse the host's existing 500 ms monitor. No shell call during normal
 // operation. Report exhaustion once; a later broadcast can retry afresh.
 bool retryRecovery()noexcept{
  if(!retries_)return true;
  if(GetCurrentThreadId()!=owner_||!host_)return false;
  --retries_;
  if(!visible_||added_||restore()){retries_=0;return true;}
  return retries_!=0;
 }
 bool stop()noexcept{if(GetCurrentThreadId()!=owner_)return false;if(host_){if(added_)notify_(NIM_DELETE,&data_);retries_=0;added_=false;host_=nullptr;}return true;}
 bool activation(LPARAM message)const noexcept{return host_&&(message==WM_LBUTTONUP||message==WM_LBUTTONDBLCLK);}
 bool menu(LPARAM message)const noexcept{return host_&&message==WM_RBUTTONUP;}
};
class NativeShell{
 ISettingsStore& settings_;
 HostWindow host_;NativeShortcutRegistry keys_;NativeTray tray_;
 using Action=void(*)(void*,bool)noexcept;
 using Command=void(*)(void*,ShortcutSlot)noexcept;
 using HistoryCommand=void(*)(void*,HistoryShortcut)noexcept;
 Action action_=nullptr;Command command_=nullptr;HistoryCommand historyCommand_=nullptr;void* context_=nullptr;
 static void unused(void*,UINT)noexcept{}
 static void dispatch(void* context,UINT msg,WPARAM wp,LPARAM lp)noexcept{
  auto& self=*static_cast<NativeShell*>(context);
  if(!self.action_)return;
  if(msg==WM_POWERBROADCAST||msg==RegisterWindowMessageW(L"TaskbarCreated")){self.tray_.recover();return;}
  if((msg==WM_HOTKEY&&self.keys_.activation(wp))||(msg==WM_APP+52&&self.tray_.activation(lp)))self.action_(self.context_,false);
  else if(msg==WM_HOTKEY){auto slot=self.keys_.command(wp);if(slot&&self.command_)self.command_(self.context_,*slot);else if(self.historyCommand_){auto history=self.keys_.historyCommand(wp,lp);if(history)self.historyCommand_(self.context_,*history);}}
  else if(msg==WM_APP+52&&self.tray_.menu(lp))self.action_(self.context_,true);
 }
public:
 explicit NativeShell(ISettingsStore& settings,std::string path={}):settings_(settings),keys_(settings,std::move(path)){}
 ~NativeShell(){stop();}
 IShortcutRegistry& shortcuts()noexcept{return keys_;}
 bool start(bool authorized,HICON icon,Action action,void* context,Command command=nullptr,HistoryCommand historyCommand=nullptr){
  if(!authorized||!action||!icon||!host_.start(unused,this,false,true))return false;
  action_=action;context_=context;command_=command;historyCommand_=historyCommand;
  if(!host_.attachShell(dispatch,this)||!keys_.start(host_.window())){stop();return false;}
  const bool wantTray=settings_.integer(u"DasteNativeShowTrayIcon",1)!=0||!keys_.hasRegisteredActivation();
  if(!tray_.start(host_.window(),icon,wantTray,keys_.hasRegisteredActivation())){stop();return false;}
  if(wantTray&&settings_.integer(u"DasteNativeStartupTooltip",0)!=0){
   const bool chinese=settings_.integer(u"DasteLanguage",1)==1;
   auto primary=keys_.binding({});
   std::wstring body=chinese?L"Daste 已在后台运行":L"Daste is running in the background";
   if(primary.code&&primary.report.bound()){
    body+=chinese?L"，按 ":L" — press ";
    body.append(primary.display.begin(),primary.display.end());
    body+=chinese?L" 打开历史面板。":L" to open clipboard history.";
   }
   tray_.showBalloon(L"Daste",body.c_str());
  }
  return true;
 }
 bool setTrayVisible(bool visible)noexcept{
  if(!visible&&!keys_.hasRegisteredActivation())return false;
  return tray_.setVisible(visible);
 }
 bool retryTrayRecovery()noexcept{return !host_.window()||tray_.retryRecovery();}
 bool trayVisible()const noexcept{return tray_.visible();}
 bool showNotification(const wchar_t* title,const wchar_t* info)noexcept{return tray_.showBalloon(title,info);}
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
 bool stop()noexcept{tray_.stop();keys_.stop();action_=nullptr;command_=nullptr;historyCommand_=nullptr;context_=nullptr;return host_.stop();}
};
}
