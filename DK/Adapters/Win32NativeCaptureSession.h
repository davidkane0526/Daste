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
 ULONGLONG retryAt_=0;unsigned retries_=0;DWORD retrySequence_=0;bool active_=false,pending_=false;
 void attempt()noexcept{
  if(active_)return;
  active_=true;const auto result=pipeline_.capture([&](std::int64_t id){if(notify_)notify_(context_,id);});active_=false;
  if(pending_){pending_=false;retries_=5;retrySequence_=GetClipboardSequenceNumber();retryAt_=GetTickCount64()+20;return;}
  if(result.status==LocalSaveStatus::inserted||result.status==LocalSaveStatus::duplicate){retries_=0;retryAt_=0;return;}
  if(retries_){--retries_;retrySequence_=GetClipboardSequenceNumber();retryAt_=GetTickCount64()+60;}else retryAt_=0;
 }
 static void handle(void* context,UINT message)noexcept{
  auto& self=*static_cast<NativeCaptureSession*>(context);
  if(message==WM_CLIPBOARDUPDATE&&(!self.enabled_||self.enabled_->load())){
   if(self.active_){self.pending_=true;return;}
   self.retries_=5;self.retrySequence_=GetClipboardSequenceNumber();self.attempt();
  }
 }
public:
 NativeCaptureSession(ILocalClipboardStore& store,sync::CapturePolicy policy,Notify notify=nullptr,void* context=nullptr,sync::ICaptureCommitPort* commit=nullptr,std::string profile={},bool namedCapture=false,const std::atomic_bool* enabled=nullptr)
 :pipeline_(port_,namedCapture&&policy.images?static_cast<IClipboardPayloadReader&>(extended_):static_cast<IClipboardPayloadReader&>(reader_),admission_,store,std::move(policy),commit,std::move(profile)),notify_(notify),context_(context),enabled_(enabled){}
 bool start(bool explicitlyAuthorized)noexcept{return explicitlyAuthorized&&host_.start(handle,this,true);}
 LocalSaveResult saveCurrent(std::uint64_t generation=0)noexcept{return pipeline_.capture([&](std::int64_t id){if(notify_)notify_(context_,id);},nullptr,true,generation);}
 bool pump()noexcept{
  if(!host_.pump())return false;
  if(enabled_&&!enabled_->load()){retryAt_=0;retries_=0;return true;}
  if(retryAt_&&GetTickCount64()>=retryAt_){retryAt_=0;if(GetClipboardSequenceNumber()==retrySequence_)attempt();else retries_=0;}
  return true;
 }
 bool stop()noexcept{return host_.stop();}
};
}
