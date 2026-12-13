#pragma once
#include "CaptureSourcePolicy.h"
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
enum class CaptureIssue { none, privacyMarker, unknownFormat, unknownOwner, appExcluded, formatOrSize, staleObservation, mailboxFull, queued, storageRejected };
struct CaptureDiagnostic { CaptureIssue issue=CaptureIssue::none; std::uint64_t accepted=0,rejected=0; };
struct AutoCaptureItem{
 std::int64_t id=0,crc=0;
 ClipboardPayload payload;
 std::vector<core::DeviceIdentity> targets;
 std::uint64_t generation=0;
};
// A single process mailbox, multiple explicitly approved peer leases. Each
// new observation is stamped with the membership generation. One worker
// takes a committed snapshot and atomically fans out to exactly its approved
// targets; other workers only claim their own deliveries.
class CaptureMailbox{
 struct Lease{
  std::uint64_t id;
  std::shared_ptr<const std::atomic_bool> stop;
  CapturePolicy policy;
  core::DeviceIdentity peer;
 };
 std::mutex mutex_;
 // Only background workers acquire this lock. UI/capture invalidation
 // never waits for a DPAPI or SQLite transaction.
 std::mutex commitMutex_;
 // Serialize the FIFO consumer, not capture submissions or queue clears.
 std::mutex consumerMutex_;
 std::atomic<std::uint64_t> epoch_{0};
 std::uint64_t next_=0;
 std::string profile_;
 std::string scope_;
 std::vector<Lease> leases_;
 std::deque<AutoCaptureItem> items_;
 std::size_t bytes_=0;
 std::atomic<CaptureIssue> issue_{CaptureIssue::none};
 std::atomic<std::uint64_t> accepted_{0},rejected_{0};
 bool reject(CaptureIssue issue)noexcept{issue_.store(issue);rejected_.fetch_add(1);return false;}
 bool active(const Lease& l)const noexcept{return l.stop&&!l.stop->load();}
 void membershipChanged(){
  // Do not give an old capture to a newly enrolled peer. Already durable
  // entries remain in the outbox; transient observations are discarded.
  items_.clear();bytes_=0;
  epoch_.store(leases_.empty()||next_==UINT64_MAX?0:++next_);
 }
public:
 std::uint64_t begin(std::string profile,std::shared_ptr<const std::atomic_bool> stop,const CapturePolicy& policy,
                     core::DeviceIdentity peer={},std::string scope={}){
  std::lock_guard<std::mutex> lock(mutex_);
  const bool fixture=peer.id.empty()&&peer.pin.empty()&&scope.empty();
  if(!stop||stop->load()||profile.empty()||next_>=UINT64_MAX-1||!capturePolicyValid(policy)||
     (!fixture&&(!core::validIdentity(peer)||scope.empty()))||leases_.size()>=8)return 0;
  if(!leases_.empty()){
   if(fixture||scope.empty()||profile_!=profile||scope_!=scope)return 0;
   for(const auto& l:leases_)if(l.peer.id==peer.id||l.peer.pin==peer.pin)return 0;
  }else{profile_=std::move(profile);scope_=std::move(scope);}
  const auto id=next_+1;leases_.push_back({id,std::move(stop),policy,std::move(peer)});
  membershipChanged();return id;
 }
 std::uint64_t epoch()const noexcept{return epoch_.load();}
 CaptureDiagnostic diagnostic()const noexcept{return {issue_.load(),accepted_.load(),rejected_.load()};}
 void record(CaptureIssue issue)noexcept{reject(issue);}
 // Invalidate all in-flight observation tickets on a confirmed queue clear.
 // Already committed durable deliveries are removed by their own worker.
 void invalidatePending(){std::lock_guard<std::mutex> lock(mutex_);membershipChanged();}
 bool current(std::uint64_t generation)const noexcept{return generation&&generation==epoch_.load();}
 template<class Commit> bool withCurrent(std::uint64_t generation,Commit commit){
  std::lock_guard<std::mutex> lock(commitMutex_);
  if(!current(generation))return false;
  return commit();
 }
 template<class Commit> bool serializeCommit(Commit commit){
  std::lock_guard<std::mutex> lock(commitMutex_);return commit();
 }
 void end(std::uint64_t id){
  std::lock_guard<std::mutex> lock(mutex_);
  auto it=std::find_if(leases_.begin(),leases_.end(),[&](const Lease& l){return l.id==id;});
  if(it==leases_.end())return;
  leases_.erase(it);membershipChanged();
  if(leases_.empty()){profile_.clear();scope_.clear();}
 }
 bool allows(std::uint64_t ticket,const CaptureSource& source,const ClipboardPayload& p)noexcept{
  try{
   if(!ticket)return false;
   if(source.privacyExcluded)return reject(CaptureIssue::privacyMarker);
   if(!source.nativeFormatsKnown)return reject(CaptureIssue::unknownFormat);
   if(!sourceIdValid(source.id))return reject(CaptureIssue::unknownOwner);
   std::lock_guard<std::mutex> lock(mutex_);
   if(ticket!=epoch_.load())return reject(CaptureIssue::staleObservation);
   const auto projected=projectAutoPayload(p,true);if(!projected)return reject(CaptureIssue::formatOrSize);
   const bool image=autoImagePayload(*projected);
   for(const auto& l:leases_)if(active(l)&&(!image||l.policy.images)&&sourceAllowed(l.policy,source))return true;
   return reject(CaptureIssue::appExcluded);
  }catch(...){return reject(CaptureIssue::storageRejected);}
 }
 bool submit(std::uint64_t ticket,std::string_view profile,std::int64_t id,std::int64_t crc,
             const CaptureSource& source,const ClipboardPayload& payload)noexcept{
  try{
   if(!ticket||id<=0)return false;
   std::lock_guard<std::mutex> lock(mutex_);
   if(ticket!=epoch_.load()||profile!=profile_)return reject(CaptureIssue::staleObservation);
   if(items_.size()>=32)return reject(CaptureIssue::mailboxFull);
   auto projected=projectAutoPayload(payload,true);
   if(!projected)return reject(CaptureIssue::formatOrSize);
   const bool image=autoImagePayload(*projected);
   std::vector<core::DeviceIdentity> targets;
   bool permitted=false,richPermitted=false;
   for(const auto& l:leases_){
    if(!active(l)||(image&&!l.policy.images)||!sourceAllowed(l.policy,source))continue;
    permitted=true;richPermitted=richPermitted||(!image&&l.policy.richText&&core::validIdentity(l.peer));
    if(core::validIdentity(l.peer))targets.push_back(l.peer);
   }
   if(!permitted)return reject(CaptureIssue::appExcluded);
   // Outbox maps one local clip to one event, regardless of peer count.
   // Keep one envelope and project it per recipient at send time.
   if(richPermitted){auto rich=projectAutoPayload(payload,true,true);if(rich&&autoRichTextPayload(*rich))projected=std::move(rich);}
   const auto n=projected->totalBytes();
   if(n>32u*1024u*1024u-bytes_)return reject(CaptureIssue::mailboxFull);
   items_.push_back({id,crc,std::move(*projected),std::move(targets),ticket});
   bytes_+=n;accepted_.fetch_add(1);issue_.store(CaptureIssue::queued);return true;
  }catch(...){return false;}
 }
 // A second worker must not commit a later capture while the first is
 // reading its source snapshot. Busy peers can still run their network turn.
 template<class Consume> void tryConsumeNext(std::uint64_t lease,Consume consume){
  std::unique_lock<std::mutex> turn(consumerMutex_,std::try_to_lock);
  if(!turn)return;
  if(auto item=take(lease))consume(*item);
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
}
