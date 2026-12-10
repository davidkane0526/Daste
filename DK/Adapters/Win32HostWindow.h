#pragma once
#include <windows.h>
#include <ole2.h>
#include "../Services/ApplicationHost.h"
namespace dk::win32 {
// Reusable owner-thread message-only host, no MFC or executable entry point.
// A future native shell supplies its own UI and uses this host on a
// dedicated OLE-initialized worker for capture. Do not start it alongside Ditto.
class HostWindow{
public:
 using Handler=void(*)(void*,UINT)noexcept;
 using ShellHandler=void(*)(void*,UINT,WPARAM,LPARAM)noexcept;
private:
 HWND hwnd_=nullptr;DWORD owner_=GetCurrentThreadId();
 Handler handler_=nullptr;ShellHandler shell_=nullptr;void* shellContext_=nullptr;void* context_=nullptr;bool listening_=false,ole_=false;UINT taskbarCreated_=0;
 static constexpr const wchar_t* className=L"Daste.NativeHost.Message.1";
 static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
  if(msg==WM_NCCREATE){auto* cs=reinterpret_cast<CREATESTRUCTW*>(lp);SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(cs->lpCreateParams));}
  auto* self=reinterpret_cast<HostWindow*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
  if(self&&(msg==WM_CLIPBOARDUPDATE||msg==WM_APP+51)){if(self->handler_)self->handler_(self->context_,msg);return 0;}
  if(self&&self->shell_&&(msg==WM_HOTKEY||msg==WM_APP+52||msg==WM_COMMAND||(self->taskbarCreated_&&msg==self->taskbarCreated_))){self->shell_(self->shellContext_,msg,wp,lp);return 0;}
  if(msg==WM_NCDESTROY)SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);
  return DefWindowProcW(hwnd,msg,wp,lp);
 }
public:
 HostWindow()=default;HostWindow(const HostWindow&)=delete;HostWindow& operator=(const HostWindow&)=delete;
 ~HostWindow(){stop();}
 bool start(Handler handler,void* context,bool capture=false,bool broadcast=false)noexcept{
  if(GetCurrentThreadId()!=owner_||hwnd_||!handler)return false;
  if(FAILED(OleInitialize(nullptr)))return false;ole_=true;
  WNDCLASSW cls{};cls.lpfnWndProc=proc;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=className;
  if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){stop();return false;}
  handler_=handler;context_=context;
  taskbarCreated_=broadcast?RegisterWindowMessageW(L"TaskbarCreated"):0;
  hwnd_=CreateWindowExW(broadcast?WS_EX_TOOLWINDOW:0,className,L"",broadcast?WS_POPUP:0,0,0,0,0,broadcast?nullptr:HWND_MESSAGE,nullptr,cls.hInstance,this);
  if(!hwnd_){stop();return false;}
  if(capture){if(!AddClipboardFormatListener(hwnd_)){stop();return false;}listening_=true;}
  return true;
 }
 // Pump on the owning worker; no application-wide quit messages are posted.
 bool pump()noexcept{
  if(GetCurrentThreadId()!=owner_||!hwnd_)return false;
  MSG message{};while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
  return true;
 }
 bool wake()noexcept{return GetCurrentThreadId()==owner_&&hwnd_&&PostMessageW(hwnd_,WM_APP+51,0,0)!=FALSE;}
 HWND window()const noexcept{return hwnd_;}
 bool attachShell(ShellHandler handler,void* context)noexcept{if(GetCurrentThreadId()!=owner_||!hwnd_)return false;shell_=handler;shellContext_=context;return true;}
 bool stop()noexcept{
  if(GetCurrentThreadId()!=owner_)return false;
  if(hwnd_){if(listening_)RemoveClipboardFormatListener(hwnd_);DestroyWindow(hwnd_);}
  hwnd_=nullptr;listening_=false;taskbarCreated_=0;handler_=nullptr;shell_=nullptr;shellContext_=nullptr;context_=nullptr;
  if(ole_){OleUninitialize();ole_=false;}return true;
 }
};
}
