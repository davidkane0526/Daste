#pragma once
#include "AutoCapturePolicy.h"
#include "../Core/DeviceIdentity.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace dk::sync {
inline bool autoCaptureAllowed(std::wstring_view owner,const ClipboardPayload& p,bool excluded){
 return !excluded&&autoOwnerAllowed({},owner)&&projectAutoPayload(p,false).has_value();
}
struct AutoCaptureItem{
 std::int64_t id=0,crc=0;
 ClipboardPayload payload;
 std::vector<core::DeviceIdentity> targets;
};
// A single process mailbox, multiple explicitly approved peer leases. Each
// new observation is stamped with the membership generation. One worker
// takes a committed snapshot and atomically fans out to exactly its approved
// targets; other workers only claim their own deliveries.
class AutoCaptureMailbox{
 struct Lease{
  std::uint64_t id;
  std::shared_ptr<const std::atomic_bool> stop;
  AutoCapturePolicy policy;
  core::DeviceIdentity peer;
 };
 std::mutex mutex_;
 std::atomic<std::uint64_t> epoch_{0};
 std::uint64_t next_=0;
 std::wstring path_;
 std::string scope_;
 std::vector<Lease> leases_;
 std::deque<AutoCaptureItem> items_;
 std::size_t bytes_=0;
 bool active(const Lease& l)const noexcept{return l.stop&&!l.stop->load();}
 void membershipChanged(){
  // Do not give an old capture to a newly enrolled peer. Already durable
  // entries remain in the outbox; transient observations are discarded.
  items_.clear();bytes_=0;
  epoch_.store(leases_.empty()||next_==UINT64_MAX?0:++next_);
 }
public:
 std::uint64_t begin(std::wstring path,std::shared_ptr<const std::atomic_bool> stop,const AutoCapturePolicy& policy={},
                     core::DeviceIdentity peer={},std::string scope={}){
  std::lock_guard<std::mutex> lock(mutex_);
  const bool fixture=peer.id.empty()&&peer.pin.empty()&&scope.empty();
  if(!stop||stop->load()||path.empty()||next_>=UINT64_MAX-1||!autoPolicyValid(policy)||
     (!fixture&&(!core::validIdentity(peer)||scope.empty()))||leases_.size()>=8)return 0;
  if(!leases_.empty()){
   if(fixture||scope.empty()||path_!=path||scope_!=scope)return 0;
   for(const auto& l:leases_)if(l.peer.id==peer.id||l.peer.pin==peer.pin)return 0;
  }else{path_=std::move(path);scope_=std::move(scope);}
  const auto id=next_+1;leases_.push_back({id,std::move(stop),policy,std::move(peer)});
  membershipChanged();return id;
 }
 std::uint64_t epoch()const noexcept{return epoch_.load();}
 void end(std::uint64_t id){
  std::lock_guard<std::mutex> lock(mutex_);
  auto it=std::find_if(leases_.begin(),leases_.end(),[&](const Lease& l){return l.id==id;});
  if(it==leases_.end())return;
  leases_.erase(it);membershipChanged();
  if(leases_.empty()){path_.clear();scope_.clear();}
 }
 bool allows(std::uint64_t ticket,std::wstring_view owner,const ClipboardPayload& p,bool excluded)noexcept{
  try{
   if(excluded||!ticket)return false;
   std::lock_guard<std::mutex> lock(mutex_);
   if(ticket!=epoch_.load())return false;
   const auto projected=projectAutoPayload(p,true);if(!projected)return false;
   const bool image=autoImagePayload(*projected);
   for(const auto& l:leases_)if(active(l)&&(!image||l.policy.images)&&autoOwnerAllowed(l.policy,owner))return true;
  }catch(...){}
  return false;
 }
 bool submit(std::uint64_t ticket,std::wstring_view path,std::int64_t id,std::int64_t crc,
             std::wstring_view owner,const ClipboardPayload& payload)noexcept{
  try{
   if(!ticket||id<=0)return false;
   std::lock_guard<std::mutex> lock(mutex_);
   if(ticket!=epoch_.load()||path!=path_||items_.size()>=32)return false;
   auto projected=projectAutoPayload(payload,true);
   if(!projected||projected->totalBytes()>32u*1024u*1024u-bytes_)return false;
   const bool image=autoImagePayload(*projected);
   std::vector<core::DeviceIdentity> targets;
   bool permitted=false;
   for(const auto& l:leases_){
    if(!active(l)||(image&&!l.policy.images)||!autoOwnerAllowed(l.policy,owner))continue;
    permitted=true;if(core::validIdentity(l.peer))targets.push_back(l.peer);
   }
   if(!permitted)return false;
   const auto n=projected->totalBytes();
   items_.push_back({id,crc,std::move(*projected),std::move(targets)});bytes_+=n;return true;
  }catch(...){return false;}
 }
 std::optional<AutoCaptureItem> take(std::uint64_t lease){
  std::lock_guard<std::mutex> lock(mutex_);
  auto it=std::find_if(leases_.begin(),leases_.end(),[&](const Lease& l){return l.id==lease&&active(l);});
  if(it==leases_.end()||items_.empty())return {};
  auto item=std::move(items_.front());items_.pop_front();bytes_-=item.payload.totalBytes();
  item.targets.erase(std::remove_if(item.targets.begin(),item.targets.end(),[&](const core::DeviceIdentity& p){
   return std::none_of(leases_.begin(),leases_.end(),[&](const Lease& l){return active(l)&&l.peer==p;});
  }),item.targets.end());
  return item;
 }
};
inline AutoCaptureMailbox autoCaptureMailbox;
}
