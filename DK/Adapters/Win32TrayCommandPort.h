#pragma once
#include <windows.h>
#include "../Services/ApplicationHost.h"
namespace dk::win32 {
// Preserve native WM_COMMAND semantics and owner-thread lifetime.
// Menu ownership, MFC update handlers and rendering stay in the host.
class TrayCommandPort final:public ITrayCommandPort{
 HWND owner_;
 DWORD thread_=GetCurrentThreadId();
public:
 explicit TrayCommandPort(HWND owner):owner_(owner){}
 bool dispatch(std::uint32_t command)noexcept override{
  return command&&command<=0xffff&&GetCurrentThreadId()==thread_&&IsWindow(owner_)&&
   GetWindowThreadProcessId(owner_,nullptr)==thread_&&PostMessageW(owner_,WM_COMMAND,static_cast<WPARAM>(command),0)!=FALSE;
 }
};
}
