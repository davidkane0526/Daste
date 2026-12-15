#pragma once
#include "SyncServiceContract.h"
#include "BackgroundTask.h"
#include <chrono>

namespace dk::sync {
// App owner thread only. No HWND or platform UI dependency. A service
// can survive destruction of any individual view. Cancel before joining.
class SyncServiceOwner {
 BackgroundTaskGate gate_;
 BackgroundTaskSlot<SyncServiceResult> task_{gate_};
 std::shared_ptr<SyncServiceControl> control_;
 SyncServiceRequest request_;
 SyncServicePhase last_=SyncServicePhase::idle;
 bool relayEndpointForRequest()const noexcept{return request_.address==L"relay";}
public:
 SyncServiceOwner()=default;
 SyncServiceOwner(const SyncServiceOwner&)=delete;
 SyncServiceOwner& operator=(const SyncServiceOwner&)=delete;
 ~SyncServiceOwner(){shutdown();}
 bool active()const noexcept{return task_.valid();}
 SyncServicePhase phase()const noexcept{
  return control_?(control_->stop.load()?SyncServicePhase::stopping:control_->phase.load()):last_;
 }
 const SyncServiceRequest& request()const noexcept{return request_;}
 std::uint16_t boundPort()const noexcept{return control_?control_->boundPort.load():0;}
 std::uint64_t heartbeats()const noexcept{return control_?control_->heartbeats.load():0;}
 std::uint64_t pending()const noexcept{return control_?control_->pendingClips.load():0;}
 std::uint64_t sent()const noexcept{return control_?control_->sentClips.load():0;}
 std::uint64_t received()const noexcept{return control_?control_->receivedClips.load():0;}
 std::uint64_t skipped()const noexcept{return control_?control_->skippedClips.load():0;}
 SyncIssue issue()const noexcept{return control_?control_->issue.load():SyncIssue::none;}
 SyncFault fault()const noexcept{return control_?control_->fault.load():SyncFault::none;}
 SyncChannelKind channel()const noexcept{return control_?control_->channel.load():SyncChannelKind::none;}
 SyncRouteState relayState()const noexcept{return control_?control_->relayState.load():SyncRouteState::unconfigured;}
 SyncRouteState directState()const noexcept{return control_?control_->directState.load():SyncRouteState::unconfigured;}
 bool reloadRelay(const RelayRuntimeSettings& settings){
  if(!control_||control_->stop.load())return false;
  const auto currentPort=relayEndpointForRequest()?request_.port:request_.backupAddress==L"relay"?request_.backupPort:0;
  if(request_.relayHost==settings.host&&request_.relayKey==settings.key&&currentPort==settings.port)return false;
  if(!control_->publishRelay(settings))return false;
  request_.relayHost=settings.host;request_.relayKey=settings.key;
  if(relayEndpointForRequest()){if(settings.port)request_.port=settings.port;}
  else if(settings.port){request_.backupAddress=L"relay";request_.backupPort=settings.port;}
  else if(request_.backupAddress==L"relay"){request_.backupAddress.clear();request_.backupPort=0;}
  return true;
 }
 bool reconnect(bool includeOnline=false)noexcept{
  if(!control_||control_->stop.load()||!request_.explicitlyConfirmed)return false;
  const auto p=phase();
  if(p==SyncServicePhase::denied||p==SyncServicePhase::failed||p==SyncServicePhase::stopped||
     (!includeOnline&&p==SyncServicePhase::online))return false;
  control_->reconnect.store(true);return true;
 }
 void purge()noexcept{if(control_)control_->purgeAutomatic.store(true);}
 template<class Run> bool start(const SyncServiceRequest& request,Run run){
  if(active()||!request.explicitlyConfirmed)return false;
  auto c=std::make_shared<SyncServiceControl>();
  request_=request;
  last_=SyncServicePhase::starting;
  if(!task_.start([request,c,run]{return run(request,c);})){
   last_=SyncServicePhase::failed;request_={};return false;
  }
  control_=std::move(c);return true;
 }
 void cancel()noexcept{if(control_)control_->cancel();}
 template<class Done> bool poll(Done done){
  if(!active()||task_.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return false;
  try{last_=task_.get().phase;}catch(...){last_=SyncServicePhase::failed;}
  auto finished=std::move(control_);auto request=std::move(request_);
  done(request,last_,finished->fault.load());return true;
 }
 bool poll(){return poll([](const auto&,auto,auto){});}
 void shutdown()noexcept{
  cancel();task_.drain();control_.reset();request_={};last_=SyncServicePhase::stopped;
 }
};
}
