#pragma once
#include "NativeBackend.h"
#include "../Adapters/Win32NativeCaptureSession.h"
#include "../Adapters/Win32ClipboardPayloadWriter.h"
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
 DWORD owner_=GetCurrentThreadId();
 std::thread capture_;
 std::atomic_bool stop_{false},running_{false};std::atomic<std::uint64_t> saveRequested_{0};
 bool namedCapture_=false;const std::atomic_bool* enabled_=nullptr;
public:
 Win32NativeRuntime(std::string path,NativeBackendPorts ports,sync::CapturePolicy policy,
                    Notify notify=nullptr,void* context=nullptr,sync::ICaptureCommitPort* sync=nullptr,bool namedCapture=false,const std::atomic_bool* enabled=nullptr)
 :path_(std::move(path)),
  backend_(std::make_unique<NativeBackend>(path_,NativeBackendPorts{ports.settings,ports.location,ports.shortcuts,ports.startup,ports.capture,ports.engine,writer_})),
  policy_(std::move(policy)),notify_(notify),context_(context),sync_(sync),namedCapture_(namedCapture),enabled_(enabled){}
 ~Win32NativeRuntime(){stop();}
 Win32NativeRuntime(const Win32NativeRuntime&)=delete;
 Win32NativeRuntime& operator=(const Win32NativeRuntime&)=delete;
 IApplicationBackend& backend()noexcept{return backend_.backend();}
 win32::Win32ClipboardPayloadWriter& clipboardWriter()noexcept{return writer_;}
 bool start(bool explicitlyAuthorized,bool legacyListenerStopped)noexcept{
  if(GetCurrentThreadId()!=owner_||!explicitlyAuthorized||!legacyListenerStopped||capture_.joinable()||!sync::localPolicyHasSources(policy_)||!sync::capturePolicyValid(policy_))return false;
  try{
   stop_.store(false);std::promise<bool> ready;auto result=ready.get_future();
   capture_=std::thread([this,ready=std::move(ready)]()mutable{
    bool signalled=false;
    try{
     NativeHistoryStore store(path_,false);
     win32::NativeCaptureSession session(store,policy_,notify_,context_,sync_,path_,namedCapture_,enabled_);
     const bool started=session.start(true);running_.store(started);ready.set_value(started);signalled=true;
     if(started){
      while(!stop_.load()){
       if(!session.pump())break;
       const auto request=saveRequested_.exchange(0);
       if(request){const int requested=static_cast<int>(request&255)-2;auto result=session.saveCurrent(request>>8);if(requested>=0&&(result.status==LocalSaveStatus::inserted||result.status==LocalSaveStatus::duplicate)&&store.assignCopyBuffer(static_cast<unsigned>(requested),result.id)){if(notify_)notify_(context_,result.id);}}
       if(MsgWaitForMultipleObjects(0,nullptr,FALSE,25,QS_ALLINPUT)==WAIT_FAILED)break;
      }
      session.stop();
     }
    }catch(...){if(!signalled)try{ready.set_value(false);}catch(...){}}
    running_.store(false);
   });
   if(result.get()&&running_.load())return true;
  }catch(...){}
  stop();return false;
 }
 bool requestSaveCurrent(int buffer=-1)noexcept{if(!running()||buffer< -1||buffer>=5)return false;const auto generation=GetClipboardSequenceNumber();if(!generation)return false;std::uint64_t expected=0;return saveRequested_.compare_exchange_strong(expected,(std::uint64_t(generation)<<8)|static_cast<unsigned>(buffer+2));}
 bool running()const noexcept{return running_.load();}
 bool pump()noexcept{return GetCurrentThreadId()==owner_&&running();}
 bool stop()noexcept{
  if(GetCurrentThreadId()!=owner_)return false;
  stop_.store(true);if(capture_.joinable())capture_.join();running_.store(false);return true;
 }
};
}
