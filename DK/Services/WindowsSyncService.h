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
  // Relay configuration is mutable even when initially absent. Validate the
  // fixed direct endpoint independently; invalid relay settings cannot deny
  // an otherwise trusted direct worker.
  if(!relay&&(!privateSyncAddress(request.address)||(request.role==PeerConnectionRole::connect&&!request.port)))return finish(Phase::denied);
  if(backup&&(!backupFits(request,request.backupAddress)||(!backupRelay&&(!request.backupPort||!privateSyncAddress(request.backupAddress)))))return finish(Phase::denied);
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
  const bool listening=request.role==PeerConnectionRole::listen;
  auto room=listening?relaySyncRoom(request.local.pin,request.peer.pin):relaySyncRoom(request.peer.pin,request.local.pin);
  if(!room)return finish(Phase::failed,SyncFault::transport);
  const std::uint16_t relayPort=relay?request.port:backupRelay?request.backupPort:0;
  WindowsRelaySyncConnection relayNetwork(RelayTarget{request.relayHost,relayPort,request.relayKey},*room,cert.get(),request.peer.pin,stop,gate,control.get());
  WindowsSyncConnection direct(cert.get(),request.peer.pin,stop,gate,&control->directState);
  FailoverSyncConnection::Path primary{&relayNetwork,{"relay",relayPort,request.role},SyncChannelKind::relay};
  FailoverSyncConnection::Path secondary{};
  if(!relay||(backup&&!backupRelay)){
   const auto& address=relay?request.backupAddress:request.address;
   secondary={&direct,{std::string(address.begin(),address.end()),relay?request.backupPort:request.port,request.role},SyncChannelKind::direct};
  }
  FailoverSyncConnection network(primary,secondary,&control->channel);
  return runPersistentSync(plan,network,authority,ports,ports,*control,[&]{pump();});
 }catch(...){return finish(Phase::failed,SyncFault::storage);}
}
}
