#pragma once
#include <windows.h>
#include <initializer_list>
#include "../Services/FocusPastePolicy.h"
namespace dk::standalone {
struct PasteTarget {
 HWND root=nullptr,focus=nullptr;
 DWORD pid=0,thread=0;
 static PasteTarget snapshot(HWND own){
  PasteTarget t;const HWND foreground=GetForegroundWindow();
  if(!foreground||foreground==own)return {};
  t.root=GetAncestor(foreground,GA_ROOT);if(!t.root)t.root=foreground;
  t.thread=GetWindowThreadProcessId(t.root,&t.pid);
  if(!t.thread||!t.pid||t.pid==GetCurrentProcessId())return {};
  GUITHREADINFO info{sizeof(info)};
  if(!GetGUIThreadInfo(t.thread,&info)||!info.hwndFocus)return {};
  t.focus=info.hwndFocus;
  return t.valid()?t:PasteTarget{};
 }
 bool valid()const noexcept{
  if(!IsWindow(root)||!IsWindow(focus)||!IsWindowVisible(root)||!IsWindowEnabled(root)||!IsWindowEnabled(focus)||IsIconic(root))return false;
  DWORD rp=0,fp=0;const DWORD rt=GetWindowThreadProcessId(root,&rp),ft=GetWindowThreadProcessId(focus,&fp);
  return rp==pid&&fp==pid&&rt==thread&&ft==thread&&(focus==root||IsChild(root,focus));
 }
 bool focused()const noexcept{
  if(!valid()||GetForegroundWindow()!=root)return false;
  GUITHREADINFO info{sizeof(info)};
  return GetGUIThreadInfo(thread,&info)&&info.hwndFocus==focus;
 }
 bool activate()const noexcept{
  if(!valid())return false;
  const auto current=GetCurrentThreadId();
  const bool attached=current!=thread&&AttachThreadInput(current,thread,TRUE);
  SetForegroundWindow(root);
  if(GetForegroundWindow()==root&&(attached||current==thread))SetFocus(focus);
  if(attached)AttachThreadInput(current,thread,FALSE);
  return GetForegroundWindow()==root;
 }
};
inline bool pasteKeysReleased()noexcept{
 for(int key:{VK_CONTROL,VK_SHIFT,VK_MENU,VK_LWIN,VK_RWIN,VK_RETURN,static_cast<int>('V'),VK_LBUTTON,VK_RBUTTON})
  if(GetAsyncKeyState(key)&0x8000)return false;
 return true;
}
inline bool injectPaste()noexcept{
 INPUT input[4]{};
 input[0].type=INPUT_KEYBOARD;input[0].ki.wVk=VK_CONTROL;
 input[1].type=INPUT_KEYBOARD;input[1].ki.wVk='V';
 input[2].type=INPUT_KEYBOARD;input[2].ki.wVk='V';input[2].ki.dwFlags=KEYEVENTF_KEYUP;
 input[3].type=INPUT_KEYBOARD;input[3].ki.wVk=VK_CONTROL;input[3].ki.dwFlags=KEYEVENTF_KEYUP;
 const auto sent=SendInput(4,input,sizeof(INPUT));
 if(sent==4)return true;
 if(sent>0){
  INPUT release[2]{};release[0].type=INPUT_KEYBOARD;release[0].ki.wVk='V';release[0].ki.dwFlags=KEYEVENTF_KEYUP;
  release[1].type=INPUT_KEYBOARD;release[1].ki.wVk=VK_CONTROL;release[1].ki.dwFlags=KEYEVENTF_KEYUP;
  SendInput(2,release,sizeof(INPUT));
 }
 return false;
}
}
