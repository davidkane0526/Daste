#pragma once
#include "SyncServiceContract.h"
#include "ReconnectBackoff.h"
#include "AutoCaptureMailbox.h"
#include "WindowsPeerConnectionJob.h"
#include "AutoTextTurns.h"
#include "SyncDeviceConfig.h"
#include "PersistentSyncEngine.h"
#include "WindowsSyncConnection.h"
#include <thread>

namespace dk::sync::win {
// Private IPv4 only for the initial persistent LAN service. Loopback is
// permitted for local tests. No discovery, DNS, wildcard or public endpoint.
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
  WindowsSyncAuthority authority(store.database(),request,*control);
  auto gate=[&]{return authority.authorized();};
  if(!gate())return finish(Phase::denied);
  auto cert=findLocalCertificate(request.local.pin);if(!cert)return finish(Phase::denied);
  auto stop=std::shared_ptr<const std::atomic_bool>(control,&control->stop);
  // A runtime-only queue authorization is bound to one existing physical
  // history file. No history scan; only new successful local insertions.
  std::unique_ptr<HistoryFile> captureFile,pinnedSidecar;
  HistoryDb captureDb(nullptr,sqlite3_close);
  WindowsPayloadProtector protector;
  struct CaptureLease{std::uint64_t epoch=0;~CaptureLease(){if(epoch)autoCaptureMailbox.end(epoch);}} capture;
  if(request.queueNewNotepadText||request.automaticTextTransfer){
   captureFile=std::make_unique<HistoryFile>(request.historyDatabasePath);
   pinnedSidecar=std::make_unique<HistoryFile>(path);
   if(!*captureFile||!*pinnedSidecar||captureFile->identity()==pinnedSidecar->identity())return finish(Phase::denied);
   captureDb=openTextHistory(*captureFile);
   if(!captureDb||!(request.startupRestore?matchesTextHistoryBinding(store.database(),*captureFile):bindTextHistory(store.database(),*captureFile))||!gate())return finish(Phase::denied);
   if(request.queueNewNotepadText){
    capture.epoch=autoCaptureMailbox.begin(request.historyDatabasePath,stop,request.capturePolicy,request.peer,request.local.id+":"+request.local.pin+":"+captureFile->identity()+":"+pinnedSidecar->identity());
    if(!capture.epoch)return finish(Phase::denied);
   }
  }
  WindowsAutomaticPorts ports(store.database(),captureDb.get(),protector,request.peer,*control);
  CaptureQueuePump pump(autoCaptureMailbox.core(),capture.epoch,ports,ports,authority,*control,request.queueNewNotepadText||request.automaticTextTransfer);
  RuntimeSyncPlan plan{{std::string(request.address.begin(),request.address.end()),request.port,request.role},liveProtocol(request)};
  WindowsSyncConnection network(cert.get(),request.peer.pin,stop,gate);
  return runPersistentSync(plan,network,authority,ports,ports,*control,[&]{pump();});
 }catch(...){return finish(Phase::failed);}
}
}
