#pragma once
#include "WindowsPeerConnectionJob.h"
#include "PairingInvite.h"
#include "../Sync/DeviceTrustStore.h"
#include "../Sync/SecureChannel.h"
#include "../Sync/WindowsRelay.h"
#include <iphlpapi.h>
#include <thread>
#pragma comment(lib,"iphlpapi.lib")
namespace dk::sync::win {
inline std::optional<std::string> createInviteSecret(){
 std::array<std::uint8_t,32> bytes{};
 if(BCryptGenRandom(nullptr,bytes.data(),static_cast<ULONG>(bytes.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)return {};
 auto value=hex(bytes);SecureZeroMemory(bytes.data(),bytes.size());return value;
}
// Prefer the connected Tailscale adapter. Otherwise suggest a single private
// address; ambiguous LAN choices must be confirmed manually. Never wildcard.
inline std::wstring defaultSyncAddress(){
 WinsockRuntime runtime;if(!runtime.ok())return {};
 ULONG size=16384;
 for(int attempt=0;attempt<3&&size<=1024*1024;++attempt){
  std::vector<std::uint8_t> buffer(size);
  auto* head=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
  const auto rc=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,nullptr,head,&size);
  if(rc==ERROR_BUFFER_OVERFLOW)continue;
  if(rc!=NO_ERROR)return {};
  std::wstring tailscale,lan;bool ambiguous=false;
  for(auto* a=head;a;a=a->Next){
   if(a->OperStatus!=IfOperStatusUp||a->IfType==IF_TYPE_SOFTWARE_LOOPBACK)continue;
   std::wstring name=(a->FriendlyName?a->FriendlyName:L"");
   name+=L" ";if(a->Description)name+=a->Description;
   for(auto& c:name)c=autoLower(c);
   for(auto* u=a->FirstUnicastAddress;u;u=u->Next){
    if(!u->Address.lpSockaddr||u->Address.lpSockaddr->sa_family!=AF_INET)continue;
    auto* ipv4=reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr);
    wchar_t address[16]{};
    if(!InetNtopW(AF_INET,&ipv4->sin_addr,address,16)||!privateIpv4(address))continue;
    std::wstring value(address);
    if(value.rfind(L"127.",0)==0)continue;
    const auto host=ntohl(ipv4->sin_addr.s_addr);
    const bool cgnat=(host&0xffc00000u)==0x64400000u;
    if(cgnat){if(name.find(L"tailscale")!=std::wstring::npos)tailscale=value;continue;}
    if(lan.empty())lan=value;else if(lan!=value)ambiguous=true;
   }
  }
  return !tailscale.empty()?tailscale:ambiguous?std::wstring{}:lan;
 }
 return {};
}
inline bool inviteLocalIdentity(sqlite3* db,const core::DeviceIdentity& local){
 sqlite3_stmt* raw=nullptr;
 const auto rc=sqlite3_prepare_v2(db,"SELECT 1 FROM dk_local_identity i JOIN dk_local_certificate c ON i.singleton=c.singleton AND i.device_uuid=c.device_uuid WHERE i.singleton=1 AND i.device_uuid=?1 AND c.pin=?2",-1,&raw,nullptr);
 struct Finalize{void operator()(sqlite3_stmt* p)const noexcept{if(p)sqlite3_finalize(p);}};
 std::unique_ptr<sqlite3_stmt,Finalize> q(raw);
 return rc==SQLITE_OK&&sqlite3_bind_text(q.get(),1,local.id.c_str(),-1,SQLITE_TRANSIENT)==SQLITE_OK&&
  sqlite3_bind_text(q.get(),2,local.pin.c_str(),-1,SQLITE_TRANSIENT)==SQLITE_OK&&sqlite3_step(q.get())==SQLITE_ROW;
}
inline bool approveInvitePeer(sqlite3* db,const core::DeviceIdentity& local,const core::DeviceIdentity& peer){
 if(currentProbeTrust(db,local,peer))return true;
 core::PairingSession session;
 const auto now=core::PairingSession::Clock::now();
 if(!session.begin(local,{peer,"Paired Windows device"},now))return false;
 return DeviceTrustStore(db).approve(local,session,peer,true);
}
using InviteChannel=SecureChannel<TcpSocket,SchannelHandshake>;
inline bool writeInviteMessage(InviteChannel& channel,std::string_view msg,TcpSocket::Deadline end){
 if(msg.empty()||msg.size()>512)return false;
 std::vector<std::uint8_t> bytes{static_cast<std::uint8_t>(msg.size()>>8),static_cast<std::uint8_t>(msg.size()&255)};
 bytes.insert(bytes.end(),msg.begin(),msg.end());return channel.send(bytes,end);
}
inline std::optional<std::string> readInviteMessage(InviteChannel& channel,TcpSocket::Deadline end){
 std::vector<std::uint8_t> data;
 while(data.size()<=514){
  if(data.size()>=2){
   const auto n=(static_cast<std::size_t>(data[0])<<8)|data[1];
   if(!n||n>512||data.size()>n+2)return {};
   if(data.size()==n+2)return std::string(data.begin()+2,data.end());
  }
  auto part=channel.receive(end);if(!part||part->size()>514-data.size())return {};
  data.insert(data.end(),part->begin(),part->end());
 }
 return {};
}
inline InviteResult runWindowsPairingInvite(const InviteRequest& r,const std::shared_ptr<InviteControl>& control)noexcept{
 using P=InvitePhase;using Clock=std::chrono::steady_clock;
 if(!control)return {P::denied,{}};
 P expected=P::idle;
 const auto running=r.listen?P::starting:P::connecting;
 if(!control->phase.compare_exchange_strong(expected,running))return {P::denied,{}};
 auto finish=[&](P p,core::DeviceIdentity peer={}){
  if(control->stop.load())p=P::cancelled;
  control->boundPort.store(0);control->phase.store(p);return InviteResult{p,std::move(peer)};
 };
 auto fail=[&](P p,SyncFault f){control->fault.store(f);return finish(p);};
 const std::string invitePrefix=r.invitation.richText?"DASTE-INVITE/2|":"DASTE-INVITE/1|";
 const auto now=inviteNow();
 if(!r.confirmed||!core::validIdentity(r.local)||!inviteValid(r.invitation,now)||r.historyDatabasePath.empty()||
    (r.listen?r.local!=r.invitation.inviter:r.local.id==r.invitation.inviter.id||r.local.pin==r.invitation.inviter.pin))return finish(P::denied);
 try{
  auto path=r.sidecarDatabasePath;
  if(path.empty()){auto p=PayloadStore::defaultPath();if(!p)return finish(P::failed);path=*p;}
  if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES)return fail(P::denied,SyncFault::profile);
  PayloadStore store(path,r.historyDatabasePath);sqlite3_busy_timeout(store.database(),200);
  auto cert=findLocalCertificate(r.local.pin);if(!cert||!inviteLocalIdentity(store.database(),r.local))return fail(P::denied,SyncFault::certificate);
  WinsockRuntime runtime;if(!runtime.ok())return finish(P::failed);
  auto stop=std::shared_ptr<const std::atomic_bool>(control,&control->stop);
  const auto deadline=Clock::now()+std::chrono::seconds(r.invitation.expires-now);
  auto gate=[&]{return !control->stop.load()&&Clock::now()<deadline&&inviteNow()<r.invitation.expires&&inviteLocalIdentity(store.database(),r.local);};
  const bool relay=r.invitation.relay;
  const RelayTarget target{r.invitation.address,r.invitation.port,r.invitation.relayKey};
  const auto room=relay?relayInviteRoom(r.invitation.secret):std::optional<std::string>{};
  if(relay&&!room)return finish(P::failed);
  if(!r.listen){
   const auto end=(std::min)(deadline,Clock::now()+std::chrono::seconds(20));
   std::optional<TcpSocket> socket;
   if(relay){
    socket=relayDial(target,RelayRole::connect,*room,end,stop);
    if(socket&&relayAwait(*socket,end)!=RelayWait::paired)socket.reset();
   }else socket=TcpSocket::connectNumeric(r.invitation.address,invitePort(r.invitation),end,stop);
   if(!socket)return fail(P::failed,SyncFault::transport);
   // Never transmit the bearer until the inviter's exact certificate is proven.
   InviteChannel channel(std::move(*socket),std::make_unique<SchannelHandshake>(false,cert.get(),r.invitation.inviter.pin),false,gate);
   if(!channel.start(end))return fail(P::failed,SyncFault::handshake);
   const auto claim=invitePrefix+r.invitation.secret+"|"+r.local.id+"|"+r.local.pin;
   if(!writeInviteMessage(channel,claim,end))return finish(P::failed);
   auto reply=readInviteMessage(channel,end);
   if(!reply||*reply!=(invitePrefix+"ACCEPTED")||!gate()||!approveInvitePeer(store.database(),r.local,r.invitation.inviter))return finish(P::denied);
   if(!writeInviteMessage(channel,(invitePrefix+"COMMITTED"),end))return finish(P::failed);
   const auto ready=readInviteMessage(channel,end);
   if(!ready||*ready!=(invitePrefix+"READY")||!gate()||!currentProbeTrust(store.database(),r.local,r.invitation.inviter))return finish(P::failed);
   return finish(P::paired,r.invitation.inviter);
  }
  std::optional<TcpSocket> listener,waiting;
  auto dialRelay=[&]{waiting=relayDial(target,RelayRole::listen,*room,(std::min)(deadline,Clock::now()+std::chrono::seconds(10)),stop);return waiting.has_value();};
  if(relay){
   // The relay must be reachable before the code is shown to the user.
   if(!dialRelay())return fail(P::failed,SyncFault::transport);
  }else{
   int error=0;
   listener=TcpSocket::listenNumeric(r.invitation.address,invitePort(r.invitation),stop,&error);
   if(!listener||listener->localPort()!=invitePort(r.invitation))
    return fail(P::failed,error==WSAEADDRINUSE?SyncFault::portBusy:error==WSAEADDRNOTAVAIL?SyncFault::addressMissing:SyncFault::bindFailed);
  }
  control->boundPort.store(invitePort(r.invitation));control->phase.store(P::listening);
  std::optional<core::DeviceIdentity> claimed;
  while(gate()){
   std::optional<TcpSocket> socket;
   if(relay){
    if(!waiting&&!dialRelay()){
     // Keep the invitation alive across a relay restart or network change.
     for(int n=0;n<20&&gate();++n)std::this_thread::sleep_for(std::chrono::milliseconds(100));
     continue;
    }
    const auto state=relayAwait(*waiting,(std::min)(deadline,Clock::now()+std::chrono::milliseconds(250)));
    if(state==RelayWait::pending)continue;
    if(state!=RelayWait::paired){waiting.reset();continue;}
    socket=std::move(waiting);waiting.reset();
   }else{
    bool broken=false;
    socket=listener->acceptOne((std::min)(deadline,Clock::now()+std::chrono::milliseconds(250)),&broken);
    if(broken)return fail(P::failed,SyncFault::bindFailed);
   }
   if(!socket)continue;
   const auto end=(std::min)(deadline,Clock::now()+std::chrono::seconds(15));
   // This is a dedicated enrollment-only listener. The remote TLS certificate
   // must be present and proven; its pin is bound to the bearer claim below.
   auto tls=std::make_unique<SchannelHandshake>(SchannelHandshake::EnrollmentServerTag{},cert.get());
   auto* verified=tls.get();
   InviteChannel channel(std::move(*socket),std::move(tls),true,gate);
   if(channel.start(end)){
    auto message=readInviteMessage(channel,end);
    const std::string_view prefix=invitePrefix;
    if(message&&message->rfind(prefix,0)==0){
     std::string_view fields(*message);fields.remove_prefix(prefix.size());
     const auto first=fields.find('|');
     if(first!=fields.npos){
      const auto token=fields.substr(0,first);fields.remove_prefix(first+1);const auto split=fields.find('|');
      if(split!=fields.npos&&inviteSecretMatches(token,r.invitation.secret)){
       core::DeviceIdentity peer{std::string(fields.substr(0,split)),std::string(fields.substr(split+1))};
       if(core::validIdentity(peer)&&peer.id!=r.local.id&&peer.pin!=r.local.pin&&peer.pin==verified->enrollmentRemotePin()&&
          (!claimed||*claimed==peer)&&gate()&&approveInvitePeer(store.database(),r.local,peer)){
        // Consume for this exact authenticated identity. Retries after lost
        // receipts may only be made by the same certificate, never a new PC.
        claimed=peer;
        if(writeInviteMessage(channel,(invitePrefix+"ACCEPTED"),end)){
         const auto commit=readInviteMessage(channel,end);
         if(commit&&*commit==(invitePrefix+"COMMITTED")&&gate()&&currentProbeTrust(store.database(),r.local,peer)&&
            writeInviteMessage(channel,(invitePrefix+"READY"),end)){
          channel.close();if(listener)listener->close();return finish(P::paired,peer);
         }
        }
       }
      }
     }
    }
   }
   channel.close();
   for(int n=0;n<5&&gate();++n)std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  return finish(control->stop.load()?P::cancelled:P::expired);
 }catch(...){return finish(P::failed);}
}
}
