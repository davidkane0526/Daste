#pragma once
#include "SyncServiceContract.h"
#include "ReconnectBackoff.h"
#include "AutoCaptureMailbox.h"
#include "WindowsPeerConnectionJob.h"
#include "AutoTextTurns.h"
#include "SyncDeviceConfig.h"
#include "LiveSessionEngine.h"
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
  WindowsSyncAuthority authority(store.database(),request,*control);
  auto gate=[&]{return authority.authorized();};
  if(!gate())return finish(Phase::denied);
  auto cert=findLocalCertificate(request.local.pin);if(!cert)return finish(Phase::denied);
  auto stop=std::shared_ptr<const std::atomic_bool>(control,&control->stop);
  // A runtime-only queue authorization is bound to one existing physical
  // history file. No history scan; only new successful local insertions.
  std::unique_ptr<HistoryFile> captureFile;
  HistoryDb captureDb(nullptr,sqlite3_close);
  WindowsPayloadProtector protector;
  struct CaptureLease{std::uint64_t epoch=0;~CaptureLease(){if(epoch)autoCaptureMailbox.end(epoch);}} capture;
  if(request.queueNewNotepadText||request.automaticTextTransfer){
   captureFile=std::make_unique<HistoryFile>(request.historyDatabasePath);
   HistoryFile sidecar(path);
   if(!*captureFile||!sidecar||captureFile->identity()==sidecar.identity())return finish(Phase::denied);
   captureDb=openTextHistory(*captureFile);
   if(!captureDb||!(request.startupRestore?matchesTextHistoryBinding(store.database(),*captureFile):bindTextHistory(store.database(),*captureFile))||!gate())return finish(Phase::denied);
   if(request.queueNewNotepadText){
    capture.epoch=autoCaptureMailbox.begin(request.historyDatabasePath,stop,request.capturePolicy,request.peer,request.local.id+":"+request.local.pin+":"+captureFile->identity()+":"+sidecar.identity());
    if(!capture.epoch)return finish(Phase::denied);
   }
  }
  WindowsAutomaticPorts ports(store.database(),captureDb.get(),protector,request.peer,*control);
  auto lastStats=Clock::time_point{};
  auto pump=[&]{
   if(!gate())return;
   if(request.queueNewNotepadText||request.automaticTextTransfer){
    try{
     if(control->purgeAutomatic.exchange(false)){
      try{if(!autoCaptureMailbox.serializeCommit([&]{return ports.purge();}))throw std::runtime_error("Queue purge refused");}
      catch(...){control->issue.store(SyncIssue::storageError);if(gate())control->purgeAutomatic.store(true);}
      lastStats={};
     }
     if(Clock::now()-lastStats>=std::chrono::seconds(1)){control->pendingClips.store(ports.pending());lastStats=Clock::now();}
    }catch(...){control->issue.store(SyncIssue::storageError);control->skippedClips.fetch_add(1);}
   }
   if(!capture.epoch)return;
   auto item=autoCaptureMailbox.take(capture.epoch);if(!item)return;
   // Re-read the exact committed record from the pinned file, refuse remote
   // receipts, stale CRC, changed bytes and mixed or invalid formats.
   auto saved=selectedText(captureDb.get(),item->id,item->crc,false,true,autoImagePayload(item->payload));
   if(!saved||!(*saved==item->payload)||!gate()){control->issue.store(SyncIssue::sourceChanged);control->skippedClips.fetch_add(1);return;}
   auto targets=std::move(item->targets);
   targets.erase(std::remove_if(targets.begin(),targets.end(),[&](const core::DeviceIdentity& p){return !currentProbeTrust(store.database(),request.local,p);}),targets.end());
   if(targets.empty())return;
   const auto event=randomId(),object=randomId();if(!event||!object)return;
   try{
    PayloadOutbox queue(store.database(),protector);
    if(!autoCaptureMailbox.withCurrent(item->generation,[&]{return queue.enqueueToPeers(*event,request.local.id,*object,item->id,targets,*saved,true,true,true,PayloadQueueScope::automatic);})){control->issue.store(SyncIssue::queueRejected);control->skippedClips.fetch_add(1);}
   }catch(...){control->issue.store(SyncIssue::storageError);control->skippedClips.fetch_add(1);}
  };
  const bool server=request.role==PeerConnectionRole::listen;
  ReconnectBackoff retry;
  auto pause=[&](std::chrono::milliseconds duration){
   const auto end=Clock::now()+duration;
   while(Clock::now()<end&&gate()){
    pump();
    std::this_thread::sleep_for((std::min)(std::chrono::milliseconds(100),std::chrono::duration_cast<std::chrono::milliseconds>(end-Clock::now())));
   }
   return gate();
  };
  std::optional<TcpSocket> listener;
  // Retain the same listening socket across sessions, so a lost connection
  // does not require another approval or a new port.
  while(gate()){
   pump();
   std::optional<TcpSocket> socket;
   if(server){
    if(!listener){
     listener=TcpSocket::listenNumeric(request.address,request.port,stop);
     if(!listener){control->phase.store(Phase::backoff);if(!pause(retry.failed()))break;continue;}
     const auto port=listener->localPort();if(!port)return finish(Phase::failed);
     control->boundPort.store(port);
    }
    control->phase.store(Phase::listening);
    while(gate()&&!socket){pump();socket=listener->acceptOne(Clock::now()+std::chrono::milliseconds(200));}
   }else{
    control->phase.store(Phase::connecting);
    socket=TcpSocket::connectNumeric(request.address,request.port,Clock::now()+std::chrono::seconds(5),stop);
   }
   if(!gate())break;
   if(socket){
    control->phase.store(Phase::authenticating);
    SecureChannel<TcpSocket,SchannelHandshake> channel(std::move(*socket),
        std::make_unique<SchannelHandshake>(server,cert.get(),request.peer.pin),server,gate);
    AutomaticSyncEngine<decltype(channel)> turns(channel,authority,ports,ports,*control,request.capturePolicy.images);
    try{runLiveSession(channel,turns,authority,*control,retry,liveProtocol(request),server,pump,pause);}
    catch(...){control->issue.store(SyncIssue::storageError);}
    channel.close();
   }
   if(!gate())break;
   if(control->issue.load()!=SyncIssue::storageError)control->issue.store(SyncIssue::transport);
   control->phase.store(Phase::backoff);
   if(!pause(retry.failed()))break;
  }
  return finish(control->stop.load()?Phase::stopped:Phase::denied);
 }catch(...){return finish(Phase::failed);}
}
}
