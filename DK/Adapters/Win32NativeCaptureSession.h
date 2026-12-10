#pragma once
#include "Win32HostWindow.h"
#include "Win32NativeCaptureAdmission.h"
#include "Win32ClipboardPayloadReader.h"
#include "Win32LocalNamedClipboardReader.h"
namespace dk::win32 {
// Native worker entry component, not a second app. Construct, start, pump,
// stop and destroy on one dedicated thread. Caller owns store lifetime;
// do not start until legacy listener has been stopped and parity accepted.
class NativeCaptureSession{
 Win32ClipboardCapturePort port_;
 Win32ClipboardPayloadReader reader_{&OleGetClipboard,true};
 Win32ExtendedClipboardReader extended_{&OleGetClipboard,true};
 NativeCaptureAdmission admission_;
 NativeCapturePipeline pipeline_;
 HostWindow host_;
 using Notify=void(*)(void*,std::int64_t)noexcept;
 Notify notify_=nullptr;void* context_=nullptr;const std::atomic_bool* enabled_=nullptr;
 static void handle(void* context,UINT message)noexcept{
  auto& self=*static_cast<NativeCaptureSession*>(context);
  if(message==WM_CLIPBOARDUPDATE&&(!self.enabled_||self.enabled_->load())){
   auto result=self.pipeline_.capture([&](std::int64_t id){if(self.notify_)self.notify_(self.context_,id);});
   (void)result;
  }
 }
public:
 NativeCaptureSession(ILocalClipboardStore& store,sync::CapturePolicy policy,Notify notify=nullptr,void* context=nullptr,sync::ICaptureCommitPort* commit=nullptr,std::string profile={},bool namedCapture=false,const std::atomic_bool* enabled=nullptr)
 :pipeline_(port_,namedCapture&&policy.images?static_cast<IClipboardPayloadReader&>(extended_):static_cast<IClipboardPayloadReader&>(reader_),admission_,store,std::move(policy),commit,std::move(profile)),notify_(notify),context_(context),enabled_(enabled){}
 bool start(bool explicitlyAuthorized)noexcept{return explicitlyAuthorized&&host_.start(handle,this,true);}
 void saveCurrent()noexcept{pipeline_.capture([&](std::int64_t id){if(notify_)notify_(context_,id);},nullptr,true);}
 bool pump()noexcept{return host_.pump();}
 bool stop()noexcept{return host_.stop();}
};
}
