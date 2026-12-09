#pragma once
#include "SyncServiceContract.h"
#include "ReconnectBackoff.h"
#include "WindowsPeerConnectionJob.h"
#include <thread>

namespace dk::sync::win {
// Private IPv4 only for the initial persistent LAN service. Loopback is
// permitted for local tests. No discovery, DNS, wildcard or public endpoint.
inline bool privateSyncAddress(const std::wstring& address){
 if(address.empty()||address.size()>15||address.find(L'\0')!=std::wstring::npos)return false;
 in_addr a{};if(InetPtonW(AF_INET,address.c_str(),&a)!=1)return false;
 const auto n=ntohl(a.s_addr),first=n>>24,second=(n>>16)&255u;
 return first==10||first==127||(first==172&&second>=16&&second<=31)||(first==192&&second==168);
}
inline SyncServiceResult runWindowsSyncService(const SyncServiceRequest& request,const std::shared_ptr<SyncServiceControl>& control) noexcept {
 using Phase=SyncServicePhase;using Clock=std::chrono::steady_clock;
 if(!control)return {Phase::denied};
 Phase idle=Phase::idle;if(!control->phase.compare_exchange_strong(idle,Phase::starting))return {Phase::denied};
 auto finish=[&](Phase p){if(control->stop.load())p=Phase::stopped;control->boundPort.store(0);control->phase.store(p);return SyncServiceResult{p};};
 if(control->stop.load())return finish(Phase::stopped);
 if(!request.explicitlyConfirmed||request.historyDatabasePath.empty()||
    !core::validIdentity(request.local)||!core::validIdentity(request.peer)||
    request.local.id==request.peer.id||request.local.pin==request.peer.pin||
    (request.role!=PeerConnectionRole::connect&&request.role!=PeerConnectionRole::listen)||
    (request.role==PeerConnectionRole::connect&&!request.port))return finish(Phase::denied);
 try {
  WinsockRuntime runtime;if(!runtime.ok())return finish(Phase::failed);
  if(!privateSyncAddress(request.address))return finish(Phase::denied);
  auto path=request.sidecarDatabasePath;
  if(path.empty()){auto p=PayloadStore::defaultPath();if(!p)return finish(Phase::failed);path=*p;}
  if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES)return finish(Phase::denied);
  PayloadStore store(path,request.historyDatabasePath);sqlite3_busy_timeout(store.database(),200);
  auto gate=[&]{return !control->stop.load()&&currentProbeTrust(store.database(),request.local,request.peer);};
  if(!gate())return finish(Phase::denied);
  auto cert=findLocalCertificate(request.local.pin);if(!cert)return finish(Phase::denied);
  auto stop=std::shared_ptr<const std::atomic_bool>(control,&control->stop);
  const bool server=request.role==PeerConnectionRole::listen;
  ReconnectBackoff retry;
  auto pause=[&](std::chrono::milliseconds duration){
   const auto end=Clock::now()+duration;
   while(Clock::now()<end&&gate()){
    std::this_thread::sleep_for((std::min)(std::chrono::milliseconds(100),std::chrono::duration_cast<std::chrono::milliseconds>(end-Clock::now())));
   }
   return gate();
  };
  std::optional<TcpSocket> listener;
  // Retain the same listening socket across sessions, so a lost connection
  // does not require another approval or a new port.
  while(gate()){
   std::optional<TcpSocket> socket;
   if(server){
    if(!listener){
     listener=TcpSocket::listenNumeric(request.address,request.port,stop);
     if(!listener){control->phase.store(Phase::backoff);if(!pause(retry.failed()))break;continue;}
     const auto port=listener->localPort();if(!port)return finish(Phase::failed);
     control->boundPort.store(port);
    }
    control->phase.store(Phase::listening);
    while(gate()&&!socket)socket=listener->acceptOne(Clock::now()+std::chrono::milliseconds(200));
   }else{
    control->phase.store(Phase::connecting);
    socket=TcpSocket::connectNumeric(request.address,request.port,Clock::now()+std::chrono::seconds(5),stop);
   }
   if(!gate())break;
   bool verified=false;
   if(socket){
    control->phase.store(Phase::authenticating);
    SecureChannel<TcpSocket,SchannelHandshake> channel(std::move(*socket),
        std::make_unique<SchannelHandshake>(server,cert.get(),request.peer.pin),server,gate);
    // Distinct application context: no clipboard wire commands are accepted.
    const auto& initiator=server?request.peer:request.local;
    const auto& responder=server?request.local:request.peer;
    const auto context="DASTE-LIVE/1 "+initiator.id+" "+responder.id+" ";
    auto send=[&](const std::string& s,Clock::time_point deadline){
     return channel.send(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(s.data()),s.size()),deadline);
    };
    auto receive=[&](const std::string& s,Clock::time_point deadline){
     std::size_t p=0;
     while(p<s.size()){
      auto b=channel.receive(deadline);
      if(!b||b->empty()||b->size()>s.size()-p)return false;
      for(auto x:*b)if(x!=static_cast<std::uint8_t>(s[p++]))return false;
     }
     return true;
    };
    if(channel.start(Clock::now()+std::chrono::seconds(10))){
     for(std::uint64_t seq=1;gate()&&seq!=UINT64_MAX;++seq){
      const auto deadline=Clock::now()+std::chrono::seconds(6);
      const auto ping=context+"PING "+std::to_string(seq);
      const auto pong=context+"PONG "+std::to_string(seq);
      const auto ack=context+"ACK "+std::to_string(seq);
      const bool ok=server?(receive(ping,deadline)&&send(pong,deadline)&&receive(ack,deadline)):
                           (send(ping,deadline)&&receive(pong,deadline)&&send(ack,deadline));
      if(!ok||!channel.ready())break;
      if(!verified){verified=true;retry.verified();control->authenticatedSessions.fetch_add(1);}
      control->heartbeats.fetch_add(1);control->phase.store(Phase::online);
      // Only initiator drives heartbeat timing; responder waits for the
      // next frame. A revoked peer or stop is checked during every wait.
      if(!server&&!pause(std::chrono::seconds(2)))break;
     }
    }
    channel.close();
   }
   if(!gate())break;
   control->phase.store(Phase::backoff);
   if(!pause(retry.failed()))break;
  }
  return finish(control->stop.load()?Phase::stopped:Phase::denied);
 }catch(...){return finish(Phase::failed);}
}
}
