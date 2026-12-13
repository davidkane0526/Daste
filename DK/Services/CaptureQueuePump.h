#pragma once
#include "CaptureMailbox.h"
#include "SyncWorkerPorts.h"
#include <chrono>
#include <stdexcept>
namespace dk::sync {
class CaptureStoragePort{
public:
 virtual ~CaptureStoragePort()=default;
 virtual std::optional<ClipboardPayload> committedSnapshot(const AutoCaptureItem&)=0;
 // Must revalidate exact peer trust and source, persist event/snapshot atomically.
 virtual bool enqueueCaptured(const AutoCaptureItem&,const ClipboardPayload&,const core::DeviceIdentity&)=0;
};
class CaptureQueuePump{
 CaptureMailbox& mailbox_;std::uint64_t lease_;
 AutomaticQueuePort& queue_;CaptureStoragePort& storage_;SyncAuthorityPort& authority_;
 SyncServiceControl& control_;bool enabled_;
 std::chrono::steady_clock::time_point lastStats_{};
 void fail(SyncIssue i){control_.issue.store(i);control_.skippedClips.fetch_add(1);}
public:
 CaptureQueuePump(CaptureMailbox& mailbox,std::uint64_t lease,AutomaticQueuePort& queue,CaptureStoragePort& storage,
   SyncAuthorityPort& authority,SyncServiceControl& control,bool enabled)
 :mailbox_(mailbox),lease_(lease),queue_(queue),storage_(storage),authority_(authority),control_(control),enabled_(enabled){}
 void operator()(){
  if(control_.stop.load()||!authority_.authorized()||!enabled_)return;
  using Clock=std::chrono::steady_clock;
  try{
   if(control_.purgeAutomatic.exchange(false)){
    try{if(!mailbox_.serializeCommit([&]{return queue_.purge();}))throw std::runtime_error("Queue purge refused");}
    catch(...){control_.issue.store(SyncIssue::storageError);if(!control_.stop.load()&&authority_.authorized())control_.purgeAutomatic.store(true);}
    lastStats_={};
   }
   if(Clock::now()-lastStats_>=std::chrono::seconds(1)){control_.pendingClips.store(queue_.pending());lastStats_=Clock::now();}
  }catch(...){fail(SyncIssue::storageError);}
  if(!lease_)return;
  try{
   mailbox_.tryConsumeNext(lease_,[&](const AutoCaptureItem& item){
    auto saved=storage_.committedSnapshot(item);
    if(!saved||!(*saved==item.payload)||control_.stop.load()||!authority_.authorized()){fail(SyncIssue::sourceChanged);return;}
    if(item.targets.empty())return;
    if(!mailbox_.withCurrent(item.generation,[&]{return !control_.stop.load()&&authority_.authorized()&&storage_.enqueueCaptured(item,*saved,authority_.local());}))fail(SyncIssue::queueRejected);
   });
  }catch(...){fail(SyncIssue::storageError);}
 }
};
}
