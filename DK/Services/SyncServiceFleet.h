#pragma once
#include "SyncServiceOwner.h"
#include "SyncDeviceConfig.h"
#include <algorithm>
#include <vector>

namespace dk::sync {
// One application owner manages up to eight independent, pinned peer
// workers. A listener port belongs to one peer; no ambiguous pre-TLS routing.
class SyncServiceFleet {
 std::vector<std::unique_ptr<SyncServiceOwner>> workers_;
 SyncServicePhase last_=SyncServicePhase::idle;
public:
 ~SyncServiceFleet(){shutdown();}
 bool active()const noexcept{return !workers_.empty();}
 const auto& workers()const noexcept{return workers_;}
 std::size_t online()const noexcept{
  return static_cast<std::size_t>(std::count_if(workers_.begin(),workers_.end(),[](const auto& w){return w->phase()==SyncServicePhase::online;}));
 }
 SyncServicePhase phase()const noexcept{
  if(workers_.empty())return last_;
  if(online())return SyncServicePhase::online;
  return workers_.front()->phase();
 }
 template<class Run> bool start(const SyncServiceRequest& r,Run run){
  if(workers_.size()>=8||!r.explicitlyConfirmed||!r.port)return false;
  for(const auto& w:workers_){
   const auto& x=w->request();
   if(x.local!=r.local||x.historyDatabasePath!=r.historyDatabasePath||x.sidecarDatabasePath!=r.sidecarDatabasePath||x.historyBackend!=r.historyBackend||
      x.peer.id==r.peer.id||x.peer.pin==r.peer.pin)return false;
   // Relay peers each use their own room on the server, so they never share a port.
   if(x.role==PeerConnectionRole::listen&&r.role==PeerConnectionRole::listen&&x.address==r.address&&x.port==r.port&&!relayEndpoint(r.address))return false;
  }
  auto w=std::make_unique<SyncServiceOwner>();
  // Reserve before starting a thread; never leave a started unowned worker.
  workers_.reserve(workers_.size()+1);
  if(!w->start(r,run))return false;
  workers_.push_back(std::move(w));last_=SyncServicePhase::starting;return true;
 }
 bool cancelPeer(const core::DeviceIdentity& peer)noexcept{for(const auto& w:workers_)if(w->request().peer==peer){w->cancel();return true;}return false;}
 bool purgePeer(const core::DeviceIdentity& peer)noexcept{for(const auto& w:workers_)if(w->request().peer==peer&&(w->request().queueNewNotepadText||w->request().automaticTextTransfer)){w->purge();return true;}return false;}
 void cancel()noexcept{for(const auto& w:workers_)w->cancel();}
 void purge()noexcept{for(const auto& w:workers_)if(w->request().queueNewNotepadText||w->request().automaticTextTransfer)w->purge();}
 bool reconnect(bool includeOnline=false)noexcept{
  bool requested=false;
  for(const auto& w:workers_)if(w->reconnect(includeOnline))requested=true;
  return requested;
 }
 template<class Done> bool poll(Done done){
  for(auto it=workers_.begin();it!=workers_.end();){
   if((*it)->poll(done)){last_=(*it)->phase();it=workers_.erase(it);}else ++it;
  }
  return workers_.empty();
 }
 bool poll(){return poll([](const auto&,auto,auto){});}
 void shutdown()noexcept{
  cancel();for(const auto& w:workers_)w->shutdown();workers_.clear();last_=SyncServicePhase::stopped;
 }
};
}
