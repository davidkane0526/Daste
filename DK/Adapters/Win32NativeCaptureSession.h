#pragma once
#include "Win32HostWindow.h"
#include "Win32NativeCaptureAdmission.h"
#include "Win32ClipboardPayloadReader.h"
#include "Win32LocalNamedClipboardReader.h"
#include <algorithm>
#include <cstdio>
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
 const std::atomic<DWORD>* selectionPid_=nullptr;const std::atomic<DWORD>* selectionFocusPid_=nullptr;
 ISettingsStore* settings_=nullptr;
 ULONGLONG lastAutoAcceptedTick_=0;DWORD resumeAfter_=0;
public:
 // Wait this long after the last clipboard change before reading it, the
 // way Ditto does (ProcessDrawClipboardDelay, 100 ms by default). Many
 // programs write the clipboard in more than one step (Explorer and Office
 // among them): reading at once holds the clipboard while the program wants
 // it back, its next OpenClipboard fails and the copy is lost or partial.
 // An explicit setting of 0 still reads at once.
 static constexpr DWORD defaultSaveDelayMs=100;
 // First retry after a busy or failed read, doubled for each later retry
 // (60, 120, 240, 480, 960 ms): about 1.9 s in all for a busy clipboard.
 static constexpr DWORD retryBaseMs=60;
 static constexpr unsigned maxRetries=5;
 static constexpr DWORD retryDelayMs(unsigned remaining)noexcept{return remaining>=maxRetries?retryBaseMs:retryBaseMs<<(maxRetries-remaining);}
private:
 DWORD configuredSaveDelayMs()noexcept{
  if(!settings_)return defaultSaveDelayMs;
  try{const auto v=settings_->integer(u"DasteNativeClipboardSaveDelayMs",static_cast<std::int32_t>(defaultSaveDelayMs));return v<=0?0u:v>5000?5000u:static_cast<DWORD>(v);}catch(...){return defaultSaveDelayMs;}
 }
 DWORD configuredIgnoreRapidMs()noexcept{
  if(!settings_)return 0;
  try{const auto v=settings_->integer(u"DasteNativeIgnoreRapidCopiesMs",0);return v<=0?0u:v>5000?5000u:static_cast<DWORD>(v);}catch(...){return 0;}
 }
 bool selectionDeferred()noexcept{
  if(!selectionPid_||!selectionFocusPid_)return false;const auto pid=selectionPid_->load();if(!pid)return false;
  DWORD owner=0;GetWindowThreadProcessId(GetClipboardOwner(),&owner);return owner&&(owner==pid||owner==selectionFocusPid_->load());
 }
 ULONGLONG retryAt_=0;unsigned retries_=0;DWORD retrySequence_=0;bool active_=false,pending_=false;
 void attempt()noexcept{
  if(active_)return;
  active_=true;
  // A delayed renderer can advance the sequence while data is being read.
  // Try the new observable generation immediately, rather than sleeping
  // for a retry of an already obsolete observation. Never relabel a stale
  // snapshot; pipeline.capture starts a fresh admission and validation.
  // Bound the loop so a busy clipboard cannot starve the owner message pump.
  for(unsigned pass=0;pass<3;++pass){
   const DWORD before=GetClipboardSequenceNumber();
   // The UI arms the exact source process before sending Ctrl+C for a
   // group action. Defer only that owner's auto capture until the UI
   // submits the actual new token; unrelated owners continue normally.
   if(selectionDeferred()){retrySequence_=before;retryAt_=GetTickCount64()+60;break;}
   const auto result=pipeline_.capture([&](std::int64_t id){if(notify_)notify_(context_,id);});
   const DWORD after=GetClipboardSequenceNumber();
   const bool changed=before!=after||pending_;
   pending_=false;
   wchar_t trace[8]{};
   if(GetEnvironmentVariableW(L"DASTE_CI_CAPTURE_TRACE",trace,8)&&wcscmp(trace,L"1")==0)
    std::fprintf(stderr,"Capture attempt: seq=%lu->%lu status=%d id=%lld pass=%u\n",static_cast<unsigned long>(before),static_cast<unsigned long>(after),static_cast<int>(result.status),static_cast<long long>(result.id),pass);
   if(enabled_&&!enabled_->load()){retries_=0;retryAt_=0;break;}
   if(changed){
    // The owner is still writing. With a save delay, wait until it has
    // been quiet that long instead of reading again at once, which would
    // take the clipboard from it again (handle() restarts the same wait).
    retries_=maxRetries;retrySequence_=after;
    const DWORD settle=configuredSaveDelayMs();
    retryAt_=GetTickCount64()+settle;
    if(!settle&&pass+1<3)continue;
    break;
   }
   if(result.status==LocalSaveStatus::queued){lastAutoAcceptedTick_=GetTickCount64();retryAt_=0;break;}
   if(result.status==LocalSaveStatus::inserted||result.status==LocalSaveStatus::duplicate){lastAutoAcceptedTick_=GetTickCount64();retries_=0;retryAt_=0;break;}
   if(retries_){const auto wait=retryDelayMs(retries_);--retries_;retrySequence_=after;retryAt_=GetTickCount64()+wait;}else retryAt_=0;
   break;
  }
  active_=false;
 }
 static void handle(void* context,UINT message)noexcept{
  auto& self=*static_cast<NativeCaptureSession*>(context);
  if(message==WM_CLIPBOARDUPDATE&&(!self.enabled_||self.enabled_->load())){
   if(self.resumeAfter_){
    // A newly registered listener must not recapture the pre-existing
    // clipboard. A generation query does not open or read its contents.
    const auto sequence=GetClipboardSequenceNumber();
    if(!sequence||sequence==self.resumeAfter_)return;
    self.resumeAfter_=0;
   }
   if(self.active_){self.pending_=true;return;}
   const auto now=GetTickCount64();
   const DWORD rapidMs=self.configuredIgnoreRapidMs();
   if(rapidMs>0&&self.lastAutoAcceptedTick_>0&&now>=self.lastAutoAcceptedTick_&&now-self.lastAutoAcceptedTick_<rapidMs&&!self.selectionDeferred()){
    return;
   }
   self.retries_=maxRetries;self.retrySequence_=GetClipboardSequenceNumber();
   const DWORD saveDelayMs=self.configuredSaveDelayMs();
   if(saveDelayMs>0&&!self.selectionDeferred()){
    self.retryAt_=now+saveDelayMs;
    return;
   }
   self.attempt();
  }
 }
public:
 NativeCaptureSession(ILocalClipboardStore& store,sync::CapturePolicy policy,Notify notify=nullptr,void* context=nullptr,sync::ICaptureCommitPort* commit=nullptr,std::string profile={},bool namedCapture=false,const std::atomic_bool* enabled=nullptr,const std::atomic<DWORD>* selectionPid=nullptr,const std::atomic<DWORD>* selectionFocusPid=nullptr,ISettingsStore* settings=nullptr,ILocalTextSyncSink* mobile=nullptr,const std::atomic_bool* mobileIncludePrivacy=nullptr)
 :admission_(settings),pipeline_(port_,namedCapture&&policy.images?static_cast<IClipboardPayloadReader&>(extended_):static_cast<IClipboardPayloadReader&>(reader_),admission_,store,std::move(policy),commit,std::move(profile),mobile,mobileIncludePrivacy),notify_(notify),context_(context),enabled_(enabled),selectionPid_(selectionPid),selectionFocusPid_(selectionFocusPid),settings_(settings){}
 void startWriter(CaptureWriter::Factory factory){pipeline_.startWriter(std::move(factory));}
 bool flush()noexcept{
  const auto result=pipeline_.complete([this](std::int64_t id){if(notify_)notify_(context_,id);},true);
  return !result||result->status==LocalSaveStatus::inserted||result->status==LocalSaveStatus::duplicate;
 }
 ~NativeCaptureSession(){flush();}
 bool start(bool explicitlyAuthorized,bool recovering=false)noexcept{
  if(!explicitlyAuthorized||host_.window())return false;
  resumeAfter_=recovering?GetClipboardSequenceNumber():0;
  if(recovering&&!resumeAfter_&&(!enabled_||enabled_->load()))return false;
  return host_.start(handle,this,true);
 }
 LocalSaveResult saveSelection(const ClipboardCaptureToken& token)noexcept{
  flush();
  auto saved=pipeline_.committedSelection(token);
  if(saved.status==LocalSaveStatus::inserted||saved.status==LocalSaveStatus::duplicate)return saved;
  return saveCurrent(token.generation);
 }
 LocalSaveResult saveGroupSelection(const ClipboardCaptureToken& token,std::int64_t group)noexcept{
  if(group<=0||!token.valid())return {LocalSaveStatus::rejected};
  return pipeline_.capture([&](std::int64_t id){if(notify_)notify_(context_,id);},nullptr,true,token.generation,group,&token);
 }
 LocalSaveResult saveCurrent(std::uint64_t generation=0)noexcept{return pipeline_.capture([&](std::int64_t id){if(notify_)notify_(context_,id);},nullptr,true,generation);}
 bool idleListenerLost()const noexcept{return !active_&&!pending_&&!retryAt_&&host_.lostWithoutQuit();}
 bool pump()noexcept{
  if(!host_.pump())return false;
  auto completed=pipeline_.complete([this](std::int64_t id){if(notify_)notify_(context_,id);},false);
  if(completed&&completed->status==LocalSaveStatus::failed&&retries_){
   const auto wait=retryDelayMs(retries_);--retries_;retrySequence_=GetClipboardSequenceNumber();retryAt_=GetTickCount64()+wait;
  }
  if(enabled_&&!enabled_->load()){retryAt_=0;retries_=0;return true;}
  if(retryAt_&&GetTickCount64()>=retryAt_){
   retryAt_=0;const auto sequence=GetClipboardSequenceNumber();
   if(sequence==retrySequence_)attempt();
   // A delayed render can advance the sequence without a new clipboard
   // update message. Wait for that generation to settle instead of
   // dropping the copy; a real new copy has already re-armed handle().
   else if(retries_){--retries_;retrySequence_=sequence;retryAt_=GetTickCount64()+std::max<DWORD>(configuredSaveDelayMs(),retryBaseMs);}
   else retries_=0;
  }
  return true;
 }
 bool stop()noexcept{const bool flushed=flush();return host_.stop()&&flushed;}
};
}
