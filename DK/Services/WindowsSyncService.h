#pragma once
#include "SyncServiceContract.h"
#include "ReconnectBackoff.h"
#include "AutoCaptureMailbox.h"
#include "WindowsPeerConnectionJob.h"
#include "AutoTextTurns.h"
#include "SyncDeviceConfig.h"
#include "PersistentSyncEngine.h"
#include "WindowsSyncConnection.h"
#include "FailoverSyncConnection.h"
#include "SyncBackupChannel.h"
#include <thread>

namespace dk::sync::win {
// Explicit LAN or Tailscale IPv4; loopback is allowed for fixtures.
// No wildcard, public endpoint, or unauthenticated fallback. A public server
// is only reached as the user's configured relay (relayEndpoint).
inline bool privateSyncAddress(const std::wstring& address){
 return privateIpv4(address);
}
class WindowsSyncAuthority final:public SyncAuthorityPort {
 sqlite3* db_;const SyncServiceRequest& request_;const SyncServiceControl& control_;
public:
 WindowsSyncAuthority(sqlite3* db,const SyncServiceRequest& request,const SyncServiceControl& control):db_(db),request_(request),control_(control){}
 const core::DeviceIdentity& local()const noexcept override{return request_.local;}
 const core::DeviceIdentity& peer()const noexcept override{return request_.peer;}
 bool authorized()override{return !control_.stop.load()&&currentProbeTrust(db_,local(),peer());}
};
inline SyncServiceResult runWindowsSyncService(const SyncServiceRequest& request,const std::shared_ptr<SyncServiceControl>& control) noexcept {
 using Phase=SyncServicePhase;
 if(!control)return {Phase::denied};
 Phase idle=Phase::idle;if(!control->phase.compare_exchange_strong(idle,Phase::starting))return {Phase::denied};
 auto finish=[&](Phase p,SyncFault problem=SyncFault::configuration){
  if(control->stop.load())p=Phase::stopped;
  control->fault.store(p==Phase::stopped?SyncFault::none:problem);
  control->boundPort.store(0);control->phase.store(p);return SyncServiceResult{p};
 };
 if(control->stop.load())return finish(Phase::stopped);
 if(!request.explicitlyConfirmed||request.historyDatabasePath.empty()||
    !core::validIdentity(request.local)||!core::validIdentity(request.peer)||
    request.local.id==request.peer.id||request.local.pin==request.peer.pin||
    (request.role!=PeerConnectionRole::connect&&request.role!=PeerConnectionRole::listen)||
    (request.role==PeerConnectionRole::connect&&!request.port))return finish(Phase::denied);
 try {
  WinsockRuntime runtime;if(!runtime.ok())return finish(Phase::failed,SyncFault::transport);
  const bool relay=relayEndpoint(request.address);
  const bool backup=!request.backupAddress.empty();
  const bool backupRelay=backup&&relayEndpoint(request.backupAddress);
  auto relayReady=[&]{return relayHostValid(request.relayHost)&&core::validPin(request.relayKey);};
  if(relay?!relayReady()||!request.port:!privateSyncAddress(request.address))return finish(Phase::denied);
  // A backup path is the other kind (direct beside relay, relay beside direct)
  // and is held to the same rules as a main path of that kind.
  if(backup&&(!backupFits(request,request.backupAddress)||!request.backupPort||
     (backupRelay?!relayReady():!privateSyncAddress(request.backupAddress))))return finish(Phase::denied);
  auto path=request.sidecarDatabasePath;
  if(request.historyBackend==HistoryBackendKind::native&&path.empty())return finish(Phase::denied);
  if(path.empty()){auto p=PayloadStore::defaultPath();if(!p)return finish(Phase::failed);path=*p;}
  if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES)return finish(Phase::denied,SyncFault::profile);
  PayloadStore store(path,request.historyDatabasePath);sqlite3_busy_timeout(store.database(),200);
  WindowsSyncAuthority authority(store.database(),request,*control);
  auto gate=[&]{return authority.authorized();};
  if(!gate())return finish(Phase::denied,SyncFault::trust);
  auto cert=findLocalCertificate(request.local.pin);if(!cert)return finish(Phase::denied,SyncFault::certificate);
  auto stop=std::shared_ptr<const std::atomic_bool>(control,&control->stop);
  // A runtime-only queue authorization is bound to one existing physical
  // history file. No history scan; only new successful local insertions.
  WindowsPayloadProtector protector;
  std::unique_ptr<WindowsHistorySelection> history;
  struct CaptureLease{std::uint64_t epoch=0;~CaptureLease(){if(epoch)autoCaptureMailbox.end(epoch);}} capture;
  if(request.queueNewNotepadText||request.automaticTextTransfer){
   history=std::make_unique<WindowsHistorySelection>(request.historyDatabasePath,path,request.historyBackend,protector);
   if(!history->bind(store.database(),request.startupRestore))return finish(Phase::denied,SyncFault::profile);
   if(!gate())return finish(Phase::denied,SyncFault::trust);
   if(request.queueNewNotepadText){
    capture.epoch=autoCaptureMailbox.begin(request.historyDatabasePath,stop,request.capturePolicy,request.peer,request.local.id+":"+request.local.pin+":"+history->scope());
    if(!capture.epoch)return finish(Phase::denied,SyncFault::capture);
   }
  }
  WindowsAutomaticPorts ports(store.database(),history?history->get():nullptr,protector,request.peer,*control);
  CaptureQueuePump pump(autoCaptureMailbox.core(),capture.epoch,ports,ports,authority,*control,request.queueNewNotepadText||request.automaticTextTransfer);
  RuntimeSyncPlan plan{{std::string(request.address.begin(),request.address.end()),request.port,request.role},liveProtocol(request)};
  std::optional<WindowsRelaySyncConnection> relayNetwork;
  if(relay||backupRelay){
   const bool listening=request.role==PeerConnectionRole::listen;
   auto room=listening?relaySyncRoom(request.local.pin,request.peer.pin):relaySyncRoom(request.peer.pin,request.local.pin);
   if(!room)return finish(Phase::failed,SyncFault::transport);
   relayNetwork.emplace(RelayTarget{request.relayHost,relay?request.port:request.backupPort,request.relayKey},*room,cert.get(),request.peer.pin,stop,gate);
  }
  WindowsSyncConnection direct(cert.get(),request.peer.pin,stop,gate);
  if(backup){
   // Both paths carry the same pinned TLS session; only the route differs.
   RuntimeEndpoint other{std::string(request.backupAddress.begin(),request.backupAddress.end()),request.backupPort,request.role};
   FailoverSyncConnection::Path main{relay?static_cast<SyncConnectionPort*>(&*relayNetwork):&direct,plan.endpoint,relay?SyncChannelKind::relay:SyncChannelKind::direct};
   FailoverSyncConnection::Path second{relay?static_cast<SyncConnectionPort*>(&direct):&*relayNetwork,other,relay?SyncChannelKind::direct:SyncChannelKind::relay};
   FailoverSyncConnection network(main,second,&control->channel);
   return runPersistentSync(plan,network,authority,ports,ports,*control,[&]{pump();});
  }
  control->channel.store(relay?SyncChannelKind::relay:SyncChannelKind::direct);
  if(relay)return runPersistentSync(plan,*relayNetwork,authority,ports,ports,*control,[&]{pump();});
  return runPersistentSync(plan,direct,authority,ports,ports,*control,[&]{pump();});
 }catch(...){return finish(Phase::failed,SyncFault::storage);}
}
}
