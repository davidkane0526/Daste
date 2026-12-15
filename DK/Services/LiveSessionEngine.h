#pragma once
#include "SyncWorkerPorts.h"
#include "ReconnectBackoff.h"
#include <chrono>
#include <limits>
#include <functional>

namespace dk::sync {
inline std::string liveContext(LiveProtocol protocol,bool server,const core::DeviceIdentity& local,const core::DeviceIdentity& peer){
 if(!core::validIdentity(local)||!core::validIdentity(peer)||local.id==peer.id||local.pin==peer.pin)return {};
 const auto& initiator=server?peer:local;
 const auto& responder=server?local:peer;
 return std::string(protocol==LiveProtocol::connectivity?"DASTE-LIVE/1 ":protocol==LiveProtocol::text?"DASTE-LIVE/2 ":protocol==LiveProtocol::textAndImage?"DASTE-LIVE/3 ":"DASTE-LIVE/4 ")+initiator.id+" "+responder.id+" ";
}
// The three records are deliberately unchanged from Alpha 127–129.
template<class Channel> bool liveHeartbeat(Channel& channel,bool server,const std::string& context,std::uint64_t seq,typename Channel::Deadline end){
 if(context.empty()||!seq||!channel.ready())return false;
 auto send=[&](const std::string& s){return channel.send(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(s.data()),s.size()),end);};
 auto receive=[&](const std::string& s){
  std::size_t p=0;while(p<s.size()){
   auto b=channel.receive(end);if(!b||b->empty()||b->size()>s.size()-p)return false;
   for(auto x:*b)if(x!=static_cast<std::uint8_t>(s[p++]))return false;
  }return true;
 };
 const auto ping=context+"PING "+std::to_string(seq),pong=context+"PONG "+std::to_string(seq),ack=context+"ACK "+std::to_string(seq);
 return (server?(receive(ping)&&send(pong)&&receive(ack)):(send(ping)&&receive(pong)&&send(ack)))&&channel.ready();
}
// Single-owner session loop. Storage and transport failures terminate this
// session, not the service. Reset reconnect backoff only after a complete
// heartbeat AND successful turns, so repeated storage failures cannot spin.
template<class Channel,class Turns,class Pump,class Wait>
void runLiveSession(Channel& channel,Turns& turns,SyncAuthorityPort& authority,SyncServiceControl& control,ReconnectBackoff& retry,
                    LiveProtocol protocol,bool server,Pump pump,Wait wait,std::function<bool()> preferredReady={}){
 using Clock=std::chrono::steady_clock;using namespace std::chrono_literals;
 auto allowed=[&]{return !control.stop.load()&&authority.authorized();};
 const auto context=liveContext(protocol,server,authority.local(),authority.peer());
 if(context.empty()){control.fault.store(SyncFault::configuration);return;}
 if(!allowed())return;
 if(!channel.start(Clock::now()+10s)){control.fault.store(SyncFault::handshake);return;}
 bool verified=false;
 for(std::uint64_t seq=1;seq!=(std::numeric_limits<std::uint64_t>::max)()&&allowed();++seq){
  pump();
  if(!allowed()||control.reconnect.load())break;
  if(!liveHeartbeat(channel,server,context,seq,Clock::now()+6s)){
   control.fault.store(verified?SyncFault::transport:SyncFault::handshake);break;
  }
  control.fault.store(SyncFault::none);
  if(control.issue.load()==SyncIssue::transport)control.issue.store(SyncIssue::none);
  if(!verified){verified=true;control.authenticatedSessions.fetch_add(1);}
  control.heartbeats.fetch_add(1);control.phase.store(SyncServicePhase::online);
  if(protocol!=LiveProtocol::connectivity){
   const auto end=Clock::now()+((protocol==LiveProtocol::textAndImage||protocol==LiveProtocol::textImageRich)?30s:10s);
   const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
   auto send=[&]{return allowed()&&turns.sendTurn(end,now);};
   auto receive=[&]{return allowed()&&turns.receiveTurn(end);};
   if(!(server?(receive()&&send()):(send()&&receive())))break;
  }
  retry.verified();
  // Finish both application turns (including final ACKs) before replacing
  // the session. A settings update is also observed only at a turn boundary.
  if(control.reconnect.load()||(preferredReady&&preferredReady()))break;
  if(!server&&!wait(2s))break;
 }
}
}
