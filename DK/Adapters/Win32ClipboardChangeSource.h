#pragma once
#include "Win32ClipboardCapturePort.h"
#include "Win32ClipboardPayloadReader.h"
#include "../Services/ClipboardCaptureSource.h"
namespace dk::win32 {
// Host owns HWND and message loop. Subscribe only after old provider stops;
// two simultaneous capture listeners would duplicate history. Native
// source/policy/commit integration is deliberately outside this adapter.
class Win32ClipboardChangeSource final:public IClipboardCaptureSource{
 HWND host_=nullptr;
 DWORD owner_=GetCurrentThreadId();
 Win32ClipboardCapturePort port_;
 Win32ClipboardPayloadReader reader_{&OleGetClipboard};
public:
 Win32ClipboardChangeSource()=default;
 Win32ClipboardChangeSource(const Win32ClipboardChangeSource&)=delete;
 Win32ClipboardChangeSource& operator=(const Win32ClipboardChangeSource&)=delete;
 ~Win32ClipboardChangeSource(){stop();}
 bool start(HWND host)noexcept{
  if(GetCurrentThreadId()!=owner_||host_||!host||!IsWindow(host)||GetWindowThreadProcessId(host,nullptr)!=owner_)return false;
  if(!AddClipboardFormatListener(host))return false;host_=host;return true;
 }
 void stop()noexcept{if(host_){RemoveClipboardFormatListener(host_);host_=nullptr;}}
 bool accepts(UINT message)const noexcept{return host_&&message==WM_CLIPBOARDUPDATE;}
 ClipboardCaptureResult snapshot(const std::atomic_bool* cancellation=nullptr)noexcept override{
  if(!host_||GetCurrentThreadId()!=owner_)return {ClipboardCaptureOutcome::unavailable,{}};
  return ClipboardCaptureCoordinator::capture(port_,reader_,cancellation);
 }
};
}
