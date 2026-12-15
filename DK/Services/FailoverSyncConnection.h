#pragma once
#include "SyncTransportPort.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <optional>
#include <utility>

namespace dk::sync {
// One trusted peer, one live session, two optional network routes. Relay
// always has priority; neither route bypasses the pinned peer TLS session.
class FailoverSyncConnection final:public SyncConnectionPort{
public:
 using Clock=std::chrono::steady_clock;
 struct Path{SyncConnectionPort* port=nullptr;RuntimeEndpoint endpoint;SyncChannelKind kind=SyncChannelKind::none;};
private:
 struct State{Path path;bool up=false;Clock::time_point retryAt{};std::uint16_t bound=0;unsigned failures=0;};
 std::array<State,2> paths_;
 std::size_t selected_=0;
 bool lost_=false;
 std::chrono::milliseconds retry_;
 Clock::time_point nextProbe_{};
 std::atomic<SyncChannelKind>* active_;
 std::unique_ptr<AuthenticatedChannelPort> candidate_;
 void use(std::size_t i)noexcept{selected_=i;nextProbe_=Clock::now()+retry_;if(active_)active_->store(paths_[i].path.kind);}
 void down(State& s){
  s.path.port->resetListener();s.up=false;s.bound=0;
  s.retryAt=Clock::now()+retry_*(1u<<(s.failures<3?s.failures:3u));
  if(s.failures<3)++s.failures;
 }
 bool open(State& s){
  if(!s.path.port)return false;
  const auto bound=s.path.port->ensureListener(s.path.endpoint);
  s.up=bound&&*bound;
  if(!s.up){down(s);return false;}
  s.bound=*bound;s.failures=0;return true;
 }
 std::optional<std::uint16_t> anyBound()const{
  // Preserve the actual bound direct port for callers using an ephemeral
  // listener. This is independent of live route selection priority.
  for(const auto& s:paths_)if(s.up&&s.path.kind==SyncChannelKind::direct)return s.bound;
  for(const auto& s:paths_)if(s.up)return s.bound;
  return std::nullopt;
 }
 std::unique_ptr<AuthenticatedChannelPort> takeCandidate(){
  if(!candidate_)return {};
  use(0);return std::move(candidate_);
 }
public:
 FailoverSyncConnection(Path first,Path second,std::atomic<SyncChannelKind>* active=nullptr,
  std::chrono::milliseconds retry=std::chrono::seconds(15))
 :paths_{State{first},State{second}},retry_(retry),active_(active){
  if(second.kind==SyncChannelKind::relay&&second.port)std::swap(paths_[0],paths_[1]);
  if(!paths_[0].path.port&&paths_[1].path.port)std::swap(paths_[0],paths_[1]);
 }
 bool valid()const noexcept{return paths_[0].path.port&&paths_[0].path.port!=paths_[1].path.port;}
 SyncChannelKind preferred()const noexcept{return paths_[0].path.kind;}
 bool listening(SyncChannelKind kind)const noexcept{
  for(const auto& s:paths_)if(s.path.kind==kind)return s.up;
  return false;
 }
 SyncFault listenerFault()const noexcept override{
  for(const auto& s:paths_)if(s.path.port&&s.path.kind==SyncChannelKind::direct)return s.path.port->listenerFault();
  return paths_[0].path.port?paths_[0].path.port->listenerFault():SyncFault::bindFailed;
 }
 bool lostListener()const noexcept override{return lost_;}
 void resetListener()noexcept override{
  if(candidate_)candidate_->close();candidate_.reset();
  for(auto& s:paths_){if(s.path.port)s.path.port->resetListener();s.up=false;s.bound=0;s.retryAt={};s.failures=0;}
  lost_=false;nextProbe_={};if(active_)active_->store(SyncChannelKind::none);
 }
 std::optional<std::uint16_t> ensureListener(const RuntimeEndpoint&)override{
  if(!valid())return std::nullopt;
  lost_=false;
  for(auto& s:paths_)if(!s.up&&s.path.port)open(s);
  return anyBound();
 }
 std::unique_ptr<AuthenticatedChannelPort> accept(Deadline end)override{
  if(!valid()){lost_=true;return {};}
  if(candidate_)return takeCandidate();
  for(auto& s:paths_)if(s.path.port&&!s.up&&Clock::now()>=s.retryAt)open(s);
  std::size_t up=0;for(const auto& s:paths_)up+=s.up?1:0;
  if(!up){lost_=true;return {};}
  for(std::size_t i=0;i<paths_.size();++i){
   auto& s=paths_[i];if(!s.up)continue;
   const auto now=Clock::now(),slice=up>1?now+(end>now?end-now:Clock::duration::zero())/2:end;
   auto channel=s.path.port->accept(slice<end?slice:end);
   if(channel){use(i);return channel;}
   if(s.path.port->lostListener()){down(s);--up;}
  }
  if(!up)lost_=true;
  return {};
 }
 std::unique_ptr<AuthenticatedChannelPort> connect(const RuntimeEndpoint&,Deadline end)override{
  if(!valid())return {};
  if(candidate_)return takeCandidate();
  const auto now=Clock::now();
  const auto budget=end>now?end-now:Clock::duration::zero();
  for(std::size_t i=0;i<paths_.size();++i){
   auto& s=paths_[i];if(!s.path.port)continue;
   if(auto channel=s.path.port->connect(s.path.endpoint,Clock::now()+budget)){use(i);return channel;}
  }
  if(active_)active_->store(SyncChannelKind::none);
  return {};
 }
 // During a direct session keep the relay listener available, and let the
 // connector periodically try to reserve a relay stream. Only a successful
 // reservation requests a switch. No data is sent on the candidate yet.
 bool preparePreferred(Deadline end)override{
  if(!valid()||selected_!=1||paths_[0].path.kind!=SyncChannelKind::relay)return false;
  if(candidate_)return true;
  auto& s=paths_[0];
  if(s.path.endpoint.role==PeerConnectionRole::listen){
   if(!s.up&&Clock::now()>=s.retryAt)open(s);
   if(s.up){
    candidate_=s.path.port->accept((std::min)(end,Clock::now()+std::chrono::milliseconds(50)));
    if(!candidate_&&s.path.port->lostListener())down(s);
   }
  }else if(Clock::now()>=nextProbe_){
   nextProbe_=Clock::now()+retry_;
   candidate_=s.path.port->connect(s.path.endpoint,end);
  }
  return bool(candidate_);
 }
};
}
