#pragma once
// Native Windows focus/input adapter, independent of Ditto and MFC.
#include <windows.h>
#include <cwchar>
#include "../Services/ApplicationRules.h"
#include "../Services/PasteTargetPort.h"
namespace dk::win32 {
inline bool modifiersDown(){return (GetAsyncKeyState(VK_CONTROL)&0x8000)||(GetAsyncKeyState(VK_SHIFT)&0x8000)||(GetAsyncKeyState(VK_MENU)&0x8000)||(GetAsyncKeyState(VK_LWIN)&0x8000)||(GetAsyncKeyState(VK_RWIN)&0x8000);}
struct PasteTarget final:public dk::IPasteTargetPort {
 HWND hwnd=nullptr,focus=nullptr;
 DWORD pid=0,tid=0,focusProcess=0,focusThread=0;
 DWORD selectionStart=0,selectionEnd=0;
 bool hasSelection=false;
 rules::Chord copy=rules::Chord::standard,cutKey=rules::Chord::standard,paste=rules::Chord::standard;
 rules::Chord defaultCopy=rules::Chord::standard,defaultCut=rules::Chord::standard,defaultPaste=rules::Chord::standard;
 DWORD sendPasteKeyDelayMs=0;
 bool keysValid=true;
 void configureDefaults(ISettingsStore* settings)noexcept{
  defaultCopy=defaultCut=defaultPaste=rules::Chord::standard;
  sendPasteKeyDelayMs=0;
  if(!settings)return;
  try{
   defaultCopy=rules::parseActionChord(rules::Action::copy,settings->text(u"DasteNativeDefaultCopyKeys",u"")).value_or(rules::Chord::standard);
   defaultCut=rules::parseActionChord(rules::Action::cut,settings->text(u"DasteNativeDefaultCutKeys",u"")).value_or(rules::Chord::standard);
   defaultPaste=rules::parseActionChord(rules::Action::paste,settings->text(u"DasteNativeDefaultPasteKeys",u"")).value_or(rules::Chord::standard);
   const auto delay=settings->integer(u"DasteNativeSendPasteKeyDelay",0);
   sendPasteKeyDelayMs=delay<=0?0u:delay>5000?5000u:static_cast<DWORD>(delay);
  }catch(...){}
 }
 void configure(const rules::Book* book){
  copy=defaultCopy;cutKey=defaultCut;paste=defaultPaste;
  if(!book)return;
  const auto& lines=book->lines(rules::List::keys);
  if(!lines){keysValid=false;return;}
  if(std::all_of(lines->begin(),lines->end(),[](const auto& line){return line.empty();}))return;
  HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
  if(!process){keysValid=false;return;}
  wchar_t path[32768]{};DWORD size=32768;
  const auto ok=QueryFullProcessImageNameW(process,0,path,&size);
  CloseHandle(process);
  const auto* name=ok?wcsrchr(path,L'\\'):nullptr;
  if(!name||!name[1]){keysValid=false;return;}
  std::string app;
  for(++name;*name;++name){
   const auto c=*name;
   app.push_back(c>127?'_':static_cast<char>(c>=L'A'&&c<=L'Z'?c+32:c));
  }
  const auto c=rules::resolve(*lines,app,rules::Action::copy,defaultCopy);
  const auto x=rules::resolve(*lines,app,rules::Action::cut,defaultCut);
  const auto v=rules::resolve(*lines,app,rules::Action::paste,defaultPaste);
  keysValid=c&&x&&v;
  if(keysValid){copy=*c;cutKey=*x;paste=*v;}
 }
 void bind(HWND root,HWND child,const rules::Book* book=nullptr,ISettingsStore* settings=nullptr){
   *this={};
   configureDefaults(settings);
   hwnd=root;focus=child;
   tid=GetWindowThreadProcessId(hwnd,&pid);
   focusThread=GetWindowThreadProcessId(focus,&focusProcess);
   if(!focusThread||focusProcess==GetCurrentProcessId()||!validTarget()){*this={};return;}
   configure(book);
   wchar_t cls[128]{};
   GetClassNameW(focus,cls,128);
   if(!_wcsicmp(cls,L"Edit")||!_wcsnicmp(cls,L"WindowsForms10.EDIT.",20)||!_wcsnicmp(cls,L"RichEdit",8)){
     DWORD_PTR result=0;
     hasSelection=SendMessageTimeoutW(focus,EM_GETSEL,reinterpret_cast<WPARAM>(&selectionStart),
       reinterpret_cast<LPARAM>(&selectionEnd),SMTO_ABORTIFHUNG|SMTO_BLOCK,100,&result)!=0;
   }
 }
bool validTarget() override {
    DWORD actual=0;
    return hwnd && focus && pid && tid && pid!=GetCurrentProcessId() &&
        IsWindow(hwnd) && IsWindow(focus) && GetAncestor(focus,GA_ROOT)==hwnd &&
        GetWindowThreadProcessId(hwnd,&actual)==tid && actual==pid &&
        GetWindowThreadProcessId(focus,&actual)==focusThread && actual==focusProcess;
}
bool focusedTarget() override {
    GUITHREADINFO info{}; info.cbSize=sizeof(info);
    return validTarget() && GetForegroundWindow()==hwnd &&
        GetGUIThreadInfo(GetWindowThreadProcessId(focus,nullptr),&info) && info.hwndFocus==focus;
}
bool restoreFocus() override{
    if(!validTarget()||GetForegroundWindow()!=hwnd)return false;
    if(focusedTarget())return true;
    DWORD focusPid=0;auto focusTid=GetWindowThreadProcessId(focus,&focusPid);
    if(focusPid!=focusProcess||focusTid!=focusThread)return false;
    auto own=GetCurrentThreadId();bool attached=focusTid!=own;
    if(attached&&!AttachThreadInput(own,focusTid,TRUE))return false;
    if(validTarget()&&GetForegroundWindow()==hwnd)SetFocus(focus);
    if(attached)AttachThreadInput(own,focusTid,FALSE);
    return focusedTarget();
}
bool activateBoundTarget() override{
 if(!validTarget())return false;
 if(IsIconic(hwnd))ShowWindowAsync(hwnd,SW_RESTORE);
 SetForegroundWindow(hwnd);
 if(GetForegroundWindow()==hwnd){restoreFocus();return true;}
 auto own=GetCurrentThreadId();bool attached=own!=tid&&AttachThreadInput(own,tid,TRUE)!=FALSE;
 SetForegroundWindow(hwnd);if(attached)AttachThreadInput(own,tid,FALSE);
 if(GetForegroundWindow()==hwnd){restoreFocus();return true;}return false;
}
bool dispatch(std::uint64_t sequence,rules::Chord chord,WORD letter,DWORD keyHoldMs=0){
 if(!keysValid||modifiersDown()||GetClipboardSequenceNumber()!=sequence||!focusedTarget())return false;
 INPUT keys[6]{};UINT count=0;
 auto add=[&](WORD vk,DWORD flags=0){
  auto& event=keys[count++];event.type=INPUT_KEYBOARD;
  event.ki.wVk=vk;event.ki.dwFlags=flags;
 };
 if(chord==rules::Chord::insertKey){
  add(letter=='C'?VK_CONTROL:VK_SHIFT);
  add(letter=='X'?VK_DELETE:VK_INSERT,KEYEVENTF_EXTENDEDKEY);
 }else{
  add(VK_CONTROL);
  if(chord==rules::Chord::ctrlShift)add(VK_SHIFT);
  add(letter);
 }
 if(keyHoldMs>0){
  const UINT downCount=count;
  if(SendInput(downCount,keys,sizeof(INPUT))!=downCount)return false;
  Sleep(keyHoldMs>5000?5000:keyHoldMs);
  INPUT up[3]{};
  for(UINT i=0;i<downCount;++i){
   up[i].type=INPUT_KEYBOARD;
   up[i].ki.wVk=keys[downCount-1-i].ki.wVk;
   up[i].ki.dwFlags=keys[downCount-1-i].ki.dwFlags|KEYEVENTF_KEYUP;
  }
  return SendInput(downCount,up,sizeof(INPUT))==downCount;
 }
 for(UINT i=count;i>0;--i)add(keys[i-1].ki.wVk,keys[i-1].ki.dwFlags|KEYEVENTF_KEYUP);
 return SendInput(count,keys,sizeof(INPUT))==count;
}
bool sendBoundCopy(std::uint64_t sequence,bool cut){
 return dispatch(sequence,cut?cutKey:copy,cut?'X':'C');
}
bool sendBoundPaste(std::uint64_t sequence) override{
 if(hasSelection && focusedTarget()){
   DWORD_PTR result=0;
   if(!SendMessageTimeoutW(focus,EM_SETSEL,selectionStart,selectionEnd,SMTO_ABORTIFHUNG|SMTO_BLOCK,100,&result))return false;
 }
 return dispatch(sequence,paste,'V',sendPasteKeyDelayMs);
}
};
}
