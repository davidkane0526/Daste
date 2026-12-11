#pragma once
// Native Windows focus/input adapter, independent of Ditto and MFC.
#include <windows.h>
#include <cwchar>
#include "../Services/PasteTargetPort.h"
namespace dk::win32 {
inline bool modifiersDown(){return (GetAsyncKeyState(VK_CONTROL)&0x8000)||(GetAsyncKeyState(VK_SHIFT)&0x8000)||(GetAsyncKeyState(VK_MENU)&0x8000)||(GetAsyncKeyState(VK_LWIN)&0x8000)||(GetAsyncKeyState(VK_RWIN)&0x8000);}
struct PasteTarget final:public dk::IPasteTargetPort {
 HWND hwnd=nullptr,focus=nullptr;
 DWORD pid=0,tid=0,focusProcess=0,focusThread=0;
 DWORD selectionStart=0,selectionEnd=0;
 bool hasSelection=false;
 void bind(HWND root,HWND child){
   *this={};
   hwnd=root;focus=child;
   tid=GetWindowThreadProcessId(hwnd,&pid);
   focusThread=GetWindowThreadProcessId(focus,&focusProcess);
   if(!focusThread||focusProcess==GetCurrentProcessId()||!validTarget()){*this={};return;}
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
bool sendBoundCopy(std::uint64_t sequence,bool cut){
 if(modifiersDown()||GetClipboardSequenceNumber()!=sequence||!focusedTarget())return false;
 // Respect the current selection; do not move the caret or select text.
 INPUT keys[4]{};for(auto& k:keys)k.type=INPUT_KEYBOARD;
 keys[0].ki.wVk=VK_CONTROL;keys[1].ki.wVk=cut?'X':'C';keys[2].ki.wVk=keys[1].ki.wVk;keys[2].ki.dwFlags=KEYEVENTF_KEYUP;keys[3].ki.wVk=VK_CONTROL;keys[3].ki.dwFlags=KEYEVENTF_KEYUP;
 return SendInput(4,keys,sizeof(INPUT))==4;
}
bool sendBoundPaste(std::uint64_t sequence) override{
 if(hasSelection && focusedTarget()){
   DWORD_PTR result=0;
   if(!SendMessageTimeoutW(focus,EM_SETSEL,selectionStart,selectionEnd,SMTO_ABORTIFHUNG|SMTO_BLOCK,100,&result))return false;
 }
 if(modifiersDown()||GetClipboardSequenceNumber()!=sequence||!focusedTarget())return false;
 // One input batch; do not use stale tracker state or release user modifiers.
 INPUT keys[4]{};for(auto& k:keys)k.type=INPUT_KEYBOARD;
 keys[0].ki.wVk=VK_CONTROL;keys[1].ki.wVk='V';keys[2].ki.wVk='V';keys[2].ki.dwFlags=KEYEVENTF_KEYUP;keys[3].ki.wVk=VK_CONTROL;keys[3].ki.dwFlags=KEYEVENTF_KEYUP;
 return SendInput(4,keys,sizeof(INPUT))==4;
}
};
}
