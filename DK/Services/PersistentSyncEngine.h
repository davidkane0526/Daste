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
 auto finish=[&](Phase p){
  if(p==Phase::denied)control.fault.store(SyncFault::trust);
  control.boundPort.store(0);control.channel.store(SyncChannelKind::none);control.phase.store(p);return SyncServiceResult{p};
 };
 ReconnectBackoff retry;
 auto pause=[&](std::chrono::milliseconds duration){
  const auto end=Clock::now()+duration;
  while(Clock::now()<end&&allowed()&&!control.reconnect.load()){
   pump();
   const auto remaining=std::chrono::duration_cast<std::chrono::milliseconds>(end-Clock::now());
   if(remaining.count()>0)std::this_thread::sleep_for((std::min)(std::chrono::milliseconds(100),remaining));
  }
  return allowed();
 };
 try{
  while(allowed()){
   if(control.reconnect.exchange(false)){
    network.resetListener();control.boundPort.store(0);
   }
   pump();
   std::unique_ptr<AuthenticatedChannelPort> channel;
   if(server){
    if(!control.boundPort.load()){
     const auto bound=network.ensureListener(plan.endpoint);
     if(!bound||!*bound){
      control.fault.store(network.listenerFault());control.phase.store(Phase::backoff);
      if(!pause(retry.failed()))break;
      continue;
     }
     control.fault.store(SyncFault::none);
     control.boundPort.store(*bound);
    }
    control.phase.store(Phase::listening);
    while(allowed()&&!channel&&!control.reconnect.load()){
     pump();channel=network.accept(Clock::now()+std::chrono::milliseconds(200));
     if(!channel&&network.lostListener()){
      control.fault.store(network.listenerFault());control.boundPort.store(0);
      network.resetListener();break;
     }
    }
   }else{
    control.phase.store(Phase::connecting);
    channel=network.connect(plan.endpoint,Clock::now()+std::chrono::seconds(5));
    if(!channel)control.fault.store(SyncFault::transport);
   }
   if(!allowed())break;
   if(control.reconnect.load()){if(channel)channel->close();continue;}
   bool switchReady=false;
   if(channel){
    control.phase.store(Phase::authenticating);
    AutomaticSyncEngine<AuthenticatedChannelPort> turns(*channel,authority,queue,history,control,plan.protocol==LiveProtocol::textAndImage||plan.protocol==LiveProtocol::textImageRich,plan.protocol==LiveProtocol::textImageRich);
    try{runLiveSession(*channel,turns,authority,control,retry,plan.protocol,server,pump,pause,[&]{
     return switchReady=network.preparePreferred(Clock::now()+std::chrono::seconds(3));
    });}
    catch(...){control.issue.store(SyncIssue::storageError);}
    channel->close();
    const auto previous=control.channel.exchange(SyncChannelKind::none);
    if(previous!=SyncChannelKind::none){
     auto& state=previous==SyncChannelKind::relay?control.relayState:control.directState;
     state.store(switchReady||control.reconnect.load()?SyncRouteState::standby:
       control.fault.load()==SyncFault::handshake?SyncRouteState::peerAuthenticationFailed:SyncRouteState::unavailable);
    }
    control.phase.store(server?Phase::listening:Phase::connecting);
   }
   if(!allowed())break;
   if(control.reconnect.load()||switchReady)continue;
   if(control.issue.load()!=SyncIssue::storageError&&control.fault.load()==SyncFault::none)
    control.fault.store(SyncFault::transport);
   control.phase.store(Phase::backoff);
   if(!pause(retry.failed()))break;
  }
  return finish(control.stop.load()?Phase::stopped:Phase::denied);
 }catch(...){return finish(control.stop.load()?Phase::stopped:Phase::failed);}
}
}
