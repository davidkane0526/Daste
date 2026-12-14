#pragma once
#include "SyncTransportPort.h"
#include <array>
#include <atomic>
#include <chrono>
#include <optional>

namespace dk::sync {
// Two network paths to the same trusted peer, used with the same role on both
// (for example a Tailscale address and the user's relay server). Each path is
// a complete SyncConnectionPort with its own pinned TLS; this class only picks
// which one to use. It never adds a path or weakens authentication.
//
// Connect role: try the path that worked last, then the other one.
// Listen role: keep every path that can listen open and accept on whichever
// the peer reaches first. A path that cannot listen is retried later without
// disturbing the one that works. The listener counts as lost only when no
// path is left.
class FailoverSyncConnection final:public SyncConnectionPort{
public:
 using Clock=std::chrono::steady_clock;
 struct Path{SyncConnectionPort* port=nullptr;RuntimeEndpoint endpoint;SyncChannelKind kind=SyncChannelKind::none;};
private:
 struct State{Path path;bool up=false;Clock::time_point retryAt{};std::uint16_t bound=0;unsigned failures=0;};
 std::array<State,2> paths_;
 std::size_t preferred_=0,turn_=0;
 bool lost_=false;
 std::chrono::milliseconds retry_;
 std::atomic<SyncChannelKind>* active_;
 void use(std::size_t i)noexcept{preferred_=i;if(active_)active_->store(paths_[i].path.kind);}
 // A path that keeps failing is retried less often (up to 8x the base wait),
 // so a dead path rarely holds up the one that works.
 void down(State& s){
  s.path.port->resetListener();s.up=false;s.bound=0;
  s.retryAt=Clock::now()+retry_*(1u<<(s.failures<3?s.failures:3u));
  if(s.failures<3)++s.failures;
 }
 bool open(State& s){
  const auto bound=s.path.port->ensureListener(s.path.endpoint);
  s.up=bound&&*bound;
  if(!s.up){down(s);return false;}
  s.bound=*bound;s.failures=0;return true;
 }
 std::optional<std::uint16_t> anyBound()const{
  for(const auto& s:paths_)if(s.up)return s.bound;
  return std::nullopt;
 }
public:
 FailoverSyncConnection(Path first,Path second,std::atomic<SyncChannelKind>* active=nullptr,
  std::chrono::milliseconds retry=std::chrono::seconds(15))
 :paths_{State{first},State{second}},retry_(retry),active_(active){}
 bool valid()const noexcept{return paths_[0].path.port&&paths_[1].path.port&&paths_[0].path.port!=paths_[1].path.port;}
 SyncChannelKind preferred()const noexcept{return paths_[preferred_].path.kind;}
 bool listening(SyncChannelKind kind)const noexcept{
  for(const auto& s:paths_)if(s.path.kind==kind)return s.up;
  return false;
 }
 // The first path's fault explains a total failure best (it is the one the
 // user paired with); the other path's own problem shows in its status.
 SyncFault listenerFault()const noexcept override{return paths_[0].path.port?paths_[0].path.port->listenerFault():SyncFault::bindFailed;}
 bool lostListener()const noexcept override{return lost_;}
 void resetListener()noexcept override{
  for(auto& s:paths_){if(s.path.port)s.path.port->resetListener();s.up=false;s.bound=0;s.retryAt={};s.failures=0;}
  lost_=false;if(active_)active_->store(SyncChannelKind::none);
 }
 std::optional<std::uint16_t> ensureListener(const RuntimeEndpoint&)override{
  if(!valid())return std::nullopt;
  lost_=false;
  for(auto& s:paths_)if(!s.up)open(s);
  return anyBound();
 }
 std::unique_ptr<AuthenticatedChannelPort> accept(Deadline end)override{
  if(!valid()){lost_=true;return {};}
  // Bring a failed path back once its wait is over. This may block for the
  // path's own dial time; the working path's socket keeps queuing meanwhile.
  for(auto& s:paths_)if(!s.up&&Clock::now()>=s.retryAt)open(s);
  std::size_t up=0;for(const auto& s:paths_)up+=s.up?1:0;
  if(!up){lost_=true;return {};}
  for(std::size_t n=0;n<paths_.size();++n){
   const std::size_t i=(turn_+n)%paths_.size();auto& s=paths_[i];
   if(!s.up)continue;
   const auto now=Clock::now();
   const auto left=end>now?end-now:Clock::duration::zero();
   const auto slice=up>1?now+left/2:end;
   auto channel=s.path.port->accept(slice<end?slice:end);
   if(channel){turn_=(i+1)%paths_.size();use(i);return channel;}
   if(s.path.port->lostListener()){down(s);--up;}
  }
  turn_=(turn_+1)%paths_.size();
  if(!up)lost_=true;
  return {};
 }
 std::unique_ptr<AuthenticatedChannelPort> connect(const RuntimeEndpoint&,Deadline end)override{
  if(!valid())return {};
  // Each path gets the full time budget, so a dead first path cannot starve
  // the second one.
  const auto now=Clock::now();
  const auto budget=end>now?end-now:Clock::duration::zero();
  for(std::size_t n=0;n<paths_.size();++n){
   const std::size_t i=(preferred_+n)%paths_.size();
   if(auto channel=paths_[i].path.port->connect(paths_[i].path.endpoint,Clock::now()+budget)){use(i);return channel;}
  }
  if(active_)active_->store(SyncChannelKind::none);
  return {};
 }
};
}
