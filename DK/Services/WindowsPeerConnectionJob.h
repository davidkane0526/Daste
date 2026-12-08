#pragma once
#include "PeerConnectionContract.h"
#if __has_include("../../src/sqlite/sqlite3mc_amalgamation.h")
#include "../../src/sqlite/sqlite3mc_amalgamation.h"
#else
#include <sqlite3.h>
#endif
#include "../Sync/WindowsPeerProbe.h"
#include "../Sync/WindowsPayloadStore.h"
#include "../Sync/WindowsCertificateStore.h"
#include <memory>
#include <chrono>

namespace dk::sync::win {
// Query current persisted identity and exact peer trust without caching the
// enrollment decision. Each call uses a fresh statement on the owning worker.
inline bool currentProbeTrust(sqlite3* db,const core::DeviceIdentity& local,
                             const core::DeviceIdentity& peer) noexcept {
 if(!db||!sqlite3_get_autocommit(db)||!core::validIdentity(local)||
    !core::validIdentity(peer)||local.id==peer.id||local.pin==peer.pin)return false;
 sqlite3_stmt* raw=nullptr;
 const char* sql="SELECT 1 FROM dk_local_identity i JOIN dk_local_certificate c "
                 "ON c.singleton=i.singleton AND c.device_uuid=i.device_uuid "
                 "WHERE i.singleton=1 AND i.device_uuid=?1 AND c.pin=?2 "
                 "AND EXISTS(SELECT 1 FROM dk_devices WHERE device_uuid=?3 "
                 "AND public_key_fingerprint=?4 AND trust_state=1)";
 struct Finalize{void operator()(sqlite3_stmt* s)const noexcept{if(s)sqlite3_finalize(s);}};
 const int rc=sqlite3_prepare_v2(db,sql,-1,&raw,nullptr);
 std::unique_ptr<sqlite3_stmt,Finalize> q(raw);
 if(rc!=SQLITE_OK)return false;
 auto bind=[&](int i,const std::string& v){
  return sqlite3_bind_text(q.get(),i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT)==SQLITE_OK;
 };
 return bind(1,local.id)&&bind(2,local.pin)&&bind(3,peer.id)&&bind(4,peer.pin)&&
        sqlite3_step(q.get())==SQLITE_ROW;
}

// Run on an owning background task, never the UI thread. No clipboard access,
// automatic connection on startup, persistent enabled switch or firewall edits.
inline PeerConnectionResult runWindowsPeerConnectionJob(
    const PeerConnectionRequest& request,const std::shared_ptr<PeerConnectionControl>& control) noexcept {
 using Phase=PeerConnectionPhase;
 using Clock=std::chrono::steady_clock;
 if(!control)return {Phase::denied,0};
 Phase idle=Phase::idle;
 if(!control->phase.compare_exchange_strong(idle,Phase::starting))return {Phase::denied,0};
 auto finish=[&](Phase phase){
  if(control->stop.load())phase=Phase::cancelled;
  control->phase.store(phase);
  return PeerConnectionResult{phase,control->boundPort.load()};
 };
 if(control->stop.load())return finish(Phase::cancelled);
 if(!request.explicitlyConfirmed||request.historyDatabasePath.empty()||request.address.empty()||
    request.address.size()>64||request.address.find(L'\0')!=std::wstring::npos||
    (request.role!=PeerConnectionRole::connect&&request.role!=PeerConnectionRole::listen)||
    (request.role==PeerConnectionRole::connect&&!request.port)||
    !core::validIdentity(request.local)||!core::validIdentity(request.peer)||
    request.local.id==request.peer.id||request.local.pin==request.peer.pin)
  return finish(Phase::denied);
 try {
  auto path=request.sidecarDatabasePath;
  if(path.empty()){
   auto defaultPath=PayloadStore::defaultPath();if(!defaultPath)return finish(Phase::failed);
   path=*defaultPath;
  }
  // Enrollment must already exist; a connectivity probe never provisions trust.
  if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES)return finish(Phase::denied);
  PayloadStore store(path,request.historyDatabasePath);
  sqlite3_busy_timeout(store.database(),200);
  auto gate=[&](const core::DeviceIdentity& peer){
   return !control->stop.load()&&peer==request.peer&&
          currentProbeTrust(store.database(),request.local,peer);
  };
  if(!gate(request.peer))return finish(Phase::denied);
  auto certificate=findLocalCertificate(request.local.pin);
  if(!certificate)return finish(Phase::denied);
  WinsockRuntime runtime;if(!runtime.ok())return finish(Phase::failed);
  auto stop=std::shared_ptr<const std::atomic_bool>(control,&control->stop);
  const auto end=Clock::now()+std::chrono::seconds(30);
  std::optional<TcpSocket> socket;
  const bool server=request.role==PeerConnectionRole::listen;
  if(server){
   auto listener=TcpSocket::listenNumeric(request.address,request.port,stop);
   if(!listener)return finish(Phase::failed);
   const auto port=listener->localPort();if(!port)return finish(Phase::failed);
   control->boundPort.store(port);control->phase.store(Phase::listening);
   while(Clock::now()<end&&gate(request.peer)){
    socket=listener->acceptOne((std::min)(end,Clock::now()+std::chrono::milliseconds(200)));
    if(socket)break;
   }
   listener->close(); // one selected peer attempt only
  }else{
   control->phase.store(Phase::connecting);
   socket=TcpSocket::connectNumeric(request.address,request.port,
                                  (std::min)(end,Clock::now()+std::chrono::seconds(10)),stop);
  }
  if(!gate(request.peer))return finish(Phase::denied);
  if(!socket)return finish(Phase::failed);
  control->phase.store(Phase::authenticating);
  const auto result=probePeer(std::move(*socket),server,certificate.get(),
                              request.local,request.peer,gate,end);
  if(!gate(request.peer)||result==PeerProbeResult::denied)return finish(Phase::denied);
  return finish(result==PeerProbeResult::authenticated?Phase::authenticated:Phase::failed);
 }catch(...){return finish(Phase::failed);}
}
}
