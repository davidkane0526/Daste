#pragma once
#include "SyncTransportPort.h"
#include "LiveSessionEngine.h"
#include "AutomaticSyncEngine.h"
#include <thread>
namespace dk::sync {
// Common connection/session lifecycle. The host injects native transport,
// storage, authority and capture pump; no OS-specific work occurs here.
template<class Pump>
SyncServiceResult runPersistentSync(const RuntimeSyncPlan& plan,SyncConnectionPort& network,
 SyncAuthorityPort& authority,AutomaticQueuePort& queue,AutomaticHistoryPort& history,
 SyncServiceControl& control,Pump pump){
 using Phase=SyncServicePhase;using Clock=std::chrono::steady_clock;
 const bool server=plan.endpoint.role==PeerConnectionRole::listen;
 auto allowed=[&]{return !control.stop.load()&&authority.authorized();};
 auto finish=[&](Phase p){control.boundPort.store(0);control.phase.store(p);return SyncServiceResult{p};};
 ReconnectBackoff retry;
 auto pause=[&](std::chrono::milliseconds duration){
  const auto end=Clock::now()+duration;
  while(Clock::now()<end&&allowed()){
   pump();
   const auto remaining=std::chrono::duration_cast<std::chrono::milliseconds>(end-Clock::now());
   if(remaining.count()>0)std::this_thread::sleep_for((std::min)(std::chrono::milliseconds(100),remaining));
  }
  return allowed();
 };
 try{
  while(allowed()){
   pump();
   std::unique_ptr<AuthenticatedChannelPort> channel;
   if(server){
    if(!control.boundPort.load()){
     const auto bound=network.ensureListener(plan.endpoint);
     if(!bound||!*bound){control.phase.store(Phase::backoff);if(!pause(retry.failed()))break;continue;}
     control.boundPort.store(*bound);
    }
    control.phase.store(Phase::listening);
    while(allowed()&&!channel){pump();channel=network.accept(Clock::now()+std::chrono::milliseconds(200));}
   }else{
    control.phase.store(Phase::connecting);
    channel=network.connect(plan.endpoint,Clock::now()+std::chrono::seconds(5));
   }
   if(!allowed())break;
   if(channel){
    control.phase.store(Phase::authenticating);
    AutomaticSyncEngine<AuthenticatedChannelPort> turns(*channel,authority,queue,history,control,plan.protocol==LiveProtocol::textAndImage||plan.protocol==LiveProtocol::textImageRich,plan.protocol==LiveProtocol::textImageRich);
    try{runLiveSession(*channel,turns,authority,control,retry,plan.protocol,server,pump,pause);}
    catch(...){control.issue.store(SyncIssue::storageError);}
    channel->close();
   }
   if(!allowed())break;
   if(control.issue.load()!=SyncIssue::storageError)control.issue.store(SyncIssue::transport);
   control.phase.store(Phase::backoff);
   if(!pause(retry.failed()))break;
  }
  return finish(control.stop.load()?Phase::stopped:Phase::denied);
 }catch(...){return finish(control.stop.load()?Phase::stopped:Phase::failed);}
}
}
