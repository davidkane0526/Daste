#pragma once
#include "NativeBackend.h"
#include "NativeDiagnostics.h"
#include "../Storage/NativeSettingsStore.h"
#include "../Adapters/Win32NativeCaptureSession.h"
#include "../Adapters/Win32ClipboardPayloadWriter.h"
#include "../Services/IPhoneClipInbox.h"
#include <atomic>
#include <future>
#include <thread>
namespace dk::app {
// UI owns the provider and clipboard writer. A dedicated OLE worker owns
// its SQLite connection and clipboard listener for its entire lifetime.
class Win32NativeRuntime{
 std::string path_;
 win32::Win32ClipboardPayloadWriter writer_;
 BackendOwner backend_;
 sync::CapturePolicy policy_;
 using Notify=void(*)(void*,std::int64_t)noexcept;
 Notify notify_;void* context_;sync::ICaptureCommitPort* sync_;
 ILocalTextSyncSink* mobile_=nullptr;
 const std::atomic_bool* mobileIncludePrivacy_=nullptr;
 DWORD owner_=GetCurrentThreadId();
 std::thread capture_;
 // The worker publishes the reason at teardown. Read it only after join.
 bool lostListener_=false,recoveryUsed_=false;
 std::atomic_bool stop_{false},running_{false};std::atomic<std::uint64_t> saveRequested_{0};
 // UI submits one exact external clipboard observation; capture worker
 // owns its database connection and reports only committed slot assignment.
 std::atomic<int> bufferStatus_{0}; // idle, queued, running, saved, failed
 ClipboardCaptureToken bufferToken_{};unsigned bufferSlot_=0;std::int64_t selectionGroup_=0;
 std::atomic<DWORD> selectionPid_{0},selectionFocusPid_{0};
 bool namedCapture_=false;const std::atomic_bool* enabled_=nullptr;
public:
 Win32NativeRuntime(std::string path,NativeBackendPorts ports,sync::CapturePolicy policy,
                    Notify notify=nullptr,void* context=nullptr,sync::ICaptureCommitPort* sync=nullptr,bool namedCapture=false,const std::atomic_bool* enabled=nullptr,ILocalTextSyncSink* mobile=nullptr,const std::atomic_bool* mobileIncludePrivacy=nullptr)
 :path_(std::move(path)),
  backend_(std::make_unique<NativeBackend>(path_,NativeBackendPorts{ports.settings,ports.location,ports.shortcuts,ports.startup,ports.capture,ports.engine,writer_})),
  policy_(std::move(policy)),notify_(notify),context_(context),sync_(sync),mobile_(mobile),mobileIncludePrivacy_(mobileIncludePrivacy),namedCapture_(namedCapture),enabled_(enabled){}
 ~Win32NativeRuntime(){stop();}
 Win32NativeRuntime(const Win32NativeRuntime&)=delete;
 Win32NativeRuntime& operator=(const Win32NativeRuntime&)=delete;
 IApplicationBackend& backend()noexcept{return backend_.backend();}
 win32::Win32ClipboardPayloadWriter& clipboardWriter()noexcept{return writer_;}
 bool start(bool explicitlyAuthorized,bool legacyListenerStopped)noexcept{
  if(GetCurrentThreadId()!=owner_||!explicitlyAuthorized||!legacyListenerStopped||capture_.joinable()||!sync::localPolicyHasSources(policy_)||!sync::capturePolicyValid(policy_))return false;
  try{
   lostListener_=false;stop_.store(false);std::promise<bool> ready;auto result=ready.get_future();
   capture_=std::thread([this,ready=std::move(ready)]()mutable{
    ULONG guarantee=64*1024;SetThreadStackGuarantee(&guarantee);
    bool signalled=false;
    try{
     NativeHistoryStore store(path_,false);
     NativeSettingsStore workerSettings(path_);
     win32::NativeCaptureSession session(store,policy_,notify_,context_,sync_,path_,namedCapture_,enabled_,&selectionPid_,&selectionFocusPid_,&workerSettings,mobile_,mobileIncludePrivacy_);
     session.startWriter([this]{return std::make_unique<NativeHistoryStore>(path_,false);});
     const bool started=session.start(true,recoveryUsed_);diagnostics::line(started?"capture_worker_started":"capture_worker_start_failed");running_.store(started);ready.set_value(started);signalled=true;
     if(started){
      while(!stop_.load()){
       if(!session.pump()){
        lostListener_=session.idleListenerLost();
        diagnostics::line(lostListener_?"capture_listener_destroyed":"capture_pump_stopped");break;
       }
       int queued=1;
       if(bufferStatus_.compare_exchange_strong(queued,2)){
        bool saved=false;
        win32::Win32ClipboardCapturePort port;
        if(port.validate(bufferToken_)==ClipboardCaptureStatus::observed){
         auto result=selectionGroup_?session.saveGroupSelection(bufferToken_,selectionGroup_):session.saveSelection(bufferToken_);
         if((result.status==LocalSaveStatus::inserted||result.status==LocalSaveStatus::duplicate)&&(selectionGroup_||store.assignCopyBuffer(bufferSlot_,result.id))){
          saved=true;if(notify_)notify_(context_,result.id);
         }
        }
        bufferStatus_.store(saved?3:4);
       }
       const auto request=saveRequested_.exchange(0);
       if(request){const int requested=static_cast<int>(request&255)-2;auto result=session.saveCurrent(request>>8);if(requested>=0&&(result.status==LocalSaveStatus::inserted||result.status==LocalSaveStatus::duplicate)&&store.assignCopyBuffer(static_cast<unsigned>(requested),result.id)){if(notify_)notify_(context_,result.id);}}
       // Clips received from the iPhone are saved here, on the connection that owns
       // local history, with an "iphone:" source so history can be filtered by it.
       // They never enter multi-PC sync (no commit port), so the phone cannot relay
       // between computers. Paused capture and text-only policy are respected.
       // Same rules as a local copy: prepareLocal applies the size limit, content
       // exclusion rules and the selected formats; saveLocal deduplicates. Each
       // outcome is logged on its own (the clipboard write is logged by the sender).
       if(!iphoneClipInbox.empty())for(auto& item:iphoneClipInbox.drain()){
        if(!iphoneClipInbox.firstDelivery(item.remoteEvent)){diagnostics::line("iphone_history_skipped_repeat");continue;}
        if(enabled_&&!enabled_->load()){diagnostics::line("iphone_history_skipped_paused");continue;}
        const bool image=item.payload.contains(ClipboardFormatId::png)||item.payload.contains(ClipboardFormatId::dib);
        const bool file=item.payload.contains(ClipboardFormatId::fileDrop);
        if((image||file)&&!policy_.images){diagnostics::line("iphone_history_skipped_text_only");continue;}
        LocalClipboardRecord record{std::move(item.payload),std::move(item.source),item.capturedAtMs};
        try{
         if(!store.prepareLocal(record)){diagnostics::line("iphone_history_skipped_rules");continue;}
         const auto result=store.saveLocal(record);
         if(result.status==LocalSaveStatus::inserted||result.status==LocalSaveStatus::duplicate){
          diagnostics::line(result.status==LocalSaveStatus::inserted?"iphone_history_inserted":"iphone_history_duplicate");
          if(notify_)notify_(context_,result.id);
         }else diagnostics::line("iphone_history_failed",static_cast<DWORD>(result.status));
        }catch(...){diagnostics::line("iphone_history_failed",0xFFFF);}
       }
       if(MsgWaitForMultipleObjects(0,nullptr,FALSE,25,QS_ALLINPUT)==WAIT_FAILED){diagnostics::line("capture_wait_failed",GetLastError());break;}
      }
      if(!session.stop()){lostListener_=false;diagnostics::line("capture_drain_failed");}
     }
    }catch(...){lostListener_=false;diagnostics::line("capture_worker_exception");if(!signalled)try{ready.set_value(false);}catch(...){}}
    diagnostics::line(stop_.load()?"capture_worker_normal_stop":"capture_worker_unexpected_stop");running_.store(false);
   });
   if(result.get()&&running_.load())return true;
  }catch(...){}
  stop();return false;
 }
 // Only a confirmed destroyed listener may be recreated. Never replay a
 // manual save, group selection, copy or cut across worker generations.
 // Keep the original provider, settings (including paused capture) and
 // host lease; the old worker has drained its writer before this join.
 bool recoverLostListener(bool exclusive)noexcept{
  if(GetCurrentThreadId()!=owner_||!exclusive||recoveryUsed_||stop_.load()||running()||!capture_.joinable())return false;
  capture_.join();
  if(!lostListener_||saveRequested_.load()||bufferStatus_.load()||selectionPid_.load())return false;
  recoveryUsed_=true;
  diagnostics::line("capture_listener_restart");
  const bool started=start(true,true);
  diagnostics::line(started?"capture_listener_recovered":"capture_listener_restart_failed");
  return started;
 }
 bool requestSaveCurrent(int buffer=-1)noexcept{if(GetCurrentThreadId()!=owner_||!running()||buffer< -1||buffer>=5)return false;const auto generation=GetClipboardSequenceNumber();if(!generation)return false;std::uint64_t expected=0;return saveRequested_.compare_exchange_strong(expected,(std::uint64_t(generation)<<8)|static_cast<unsigned>(buffer+2));}
 bool requestBufferCapture(const ClipboardCaptureToken& token,unsigned slot)noexcept{
  if(GetCurrentThreadId()!=owner_||!running()||slot>=5||!token.valid())return false;
  const auto state=bufferStatus_.load();if(state==1||state==2)return false;
  bufferToken_=token;bufferSlot_=slot;selectionGroup_=0;bufferStatus_.store(1);return true;
 }
 // One explicit selection-to-group operation at a time, armed before
 // input dispatch. The worker does not touch unrelated clipboard owners.
 bool armGroupCapture(DWORD pid,DWORD focusPid)noexcept{
  if(GetCurrentThreadId()!=owner_||!running()||!pid||!focusPid||selectionPid_.load())return false;
  const auto state=bufferStatus_.load();if(state==1||state==2)return false;
  selectionFocusPid_.store(focusPid);selectionPid_.store(pid);return true;
 }
 void disarmGroupCapture()noexcept{if(GetCurrentThreadId()==owner_){selectionPid_.store(0);selectionFocusPid_.store(0);}}
 bool requestGroupCapture(const ClipboardCaptureToken& token,std::int64_t group)noexcept{
  if(GetCurrentThreadId()!=owner_||!running()||group<=0||!token.valid())return false;
  DWORD pid=0;GetWindowThreadProcessId(reinterpret_cast<HWND>(static_cast<UINT_PTR>(token.owner)),&pid);
  if(!pid||!selectionPid_.load()||(pid!=selectionPid_.load()&&pid!=selectionFocusPid_.load()))return false;
  const auto state=bufferStatus_.load();if(state==1||state==2)return false;
  bufferToken_=token;selectionGroup_=group;bufferStatus_.store(1);return true;
 }
 // 0=pending, 1=saved, -1=failed. Only the UI owner consumes results.
 int takeBufferCaptureResult()noexcept{
  if(GetCurrentThreadId()!=owner_||!running())return -1;
  const auto state=bufferStatus_.load();
  if(state==3||state==4){bufferStatus_.store(0);return state==3?1:-1;}
  return state==1||state==2?0:-1;
 }
 bool running()const noexcept{return running_.load();}
 bool pump()noexcept{return GetCurrentThreadId()==owner_&&running();}
 bool stop()noexcept{
  if(GetCurrentThreadId()!=owner_)return false;
  stop_.store(true);if(capture_.joinable())capture_.join();running_.store(false);return true;
 }
};
}
