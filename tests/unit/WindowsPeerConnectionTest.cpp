#include <sqlite3.h>
#include "WindowsPeerConnectionJob.h"
#include "WindowsSyncService.h"
#include "WindowsPairingInvite.h"
#include "WindowsTextSession.h"
#include "WindowsPayloadProtector.h"
#include "ProtectedTextExchange.h"
#include "../../DK/Adapters/ReceivedTextHistory.h"
#include "WindowsSyncSettingsJob.h"
#include "BackgroundTask.h"
#include "../../DK/Services/NativeTrialArchiveContract.h"
#include "../../DK/Adapters/WindowsNativeTrialArchiveContract.h"
#include "../../DK/Services/ApplicationBackend.h"
#include <cassert>
#include <thread>
#include <cstdio>
#include <cstdlib>

using namespace dk::sync;
using namespace dk::sync::win;
using namespace std::chrono_literals;
namespace {
std::wstring tempPath(){
 wchar_t dir[MAX_PATH]{},file[MAX_PATH]{};const auto n=GetTempPathW(MAX_PATH,dir);
 assert(n&&n<MAX_PATH&&GetTempFileNameW(dir,L"dpc",0,file));
 assert(DeleteFileW(file));return std::wstring(file)+L".db";
}
void cleanup(const std::wstring& path,const dk::core::DeviceIdentity& id){
 auto cert=findLocalCertificate(id.pin);assert(cert);
 HCERTSTORE store=CertOpenStore(CERT_STORE_PROV_SYSTEM_W,0,0,
         CERT_SYSTEM_STORE_CURRENT_USER|CERT_STORE_OPEN_EXISTING_FLAG,L"MY");
 assert(store);
 PCCERT_CONTEXT match=CertFindCertificateInStore(store,X509_ASN_ENCODING,0,
         CERT_FIND_EXISTING,cert.get(),nullptr);
 assert(match&&certificatePin(match)==std::optional<std::string>(id.pin));
 cert.reset();assert(CertDeleteCertificateFromStore(match));assert(CertCloseStore(store,0));
 NCRYPT_PROV_HANDLE provider=0;NCRYPT_KEY_HANDLE key=0;
 const auto name=L"Daste-Sync-"+std::wstring(id.id.begin(),id.id.end());
 assert(NCryptOpenStorageProvider(&provider,MS_KEY_STORAGE_PROVIDER,0)==ERROR_SUCCESS);
 assert(NCryptOpenKey(provider,&key,name.c_str(),0,0)==ERROR_SUCCESS);
 assert(NCryptDeleteKey(key,0)==ERROR_SUCCESS);NCryptFreeObject(provider);
 DeleteFileW(path.c_str());DeleteFileW((path+L"-wal").c_str());DeleteFileW((path+L"-shm").c_str());
}
void approve(const std::wstring& history,const std::wstring& path,
             const dk::core::DeviceIdentity& own,const dk::core::DeviceIdentity& peer){
 WindowsSyncSettingsRequest r{history,path,"Fixture",{}};
 r.candidate=dk::core::PairCandidate{peer,"Peer"};
 r.expectedLocal=own;r.independentlyVerified=peer;
 r.pairingStarted=dk::core::PairingSession::Clock::now();r.explicitlyConfirmed=true;
 const auto s=runWindowsSyncSettingsJob(r);assert(s.ready&&s.trustChangeSucceeded&&!s.preferences.enabled);
}
// Starts the user's relay server (server/relay/daste_relay.py) on loopback.
struct RelayFixture{
 PROCESS_INFORMATION process{};std::wstring keyFile,portFile,stopFile;std::string key;std::uint16_t port=0;
 bool start(std::uint16_t fixedPort=0,std::string fixedKey={}){
  wchar_t python[1024]{},script[1024]{};
  if(!GetEnvironmentVariableW(L"DASTE_RELAY_PYTHON",python,1024)||!GetEnvironmentVariableW(L"DASTE_RELAY_SCRIPT",script,1024))return false;
  if(fixedKey.empty()){auto secret=createInviteSecret();assert(secret);key=*secret;}else key=std::move(fixedKey);
  keyFile=tempPath();portFile=tempPath();stopFile=tempPath();
  {HANDLE f=CreateFileW(keyFile.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);assert(f!=INVALID_HANDLE_VALUE);
   DWORD written=0;assert(WriteFile(f,key.data(),static_cast<DWORD>(key.size()),&written,nullptr)&&written==key.size());CloseHandle(f);}
  std::wstring command=L"\""+std::wstring(python)+L"\" -I -B \""+script+L"\" --host 127.0.0.1 --port "+std::to_wstring(fixedPort)+L" --key-file \""+keyFile+L"\" --port-file \""+portFile+L"\" --test-stop-file \""+stopFile+L"\"";
  STARTUPINFOW startup{};startup.cb=sizeof(startup);
  assert(CreateProcessW(nullptr,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process));
  const auto end=std::chrono::steady_clock::now()+30s;
  while(std::chrono::steady_clock::now()<end){
   HANDLE f=CreateFileW(portFile.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
   if(f!=INVALID_HANDLE_VALUE){char text[16]{};DWORD n=0;ReadFile(f,text,15,&n,nullptr);CloseHandle(f);const auto value=std::atoi(text);if(value>0&&value<65536){port=static_cast<std::uint16_t>(value);return true;}}
   if(WaitForSingleObject(process.hProcess,0)!=WAIT_TIMEOUT){DWORD code=0;GetExitCodeProcess(process.hProcess,&code);std::fprintf(stderr,"Relay fixture exited before ready (exit=%lu, fixed port=%u)\n",static_cast<unsigned long>(code),static_cast<unsigned>(fixedPort));assert(!"relay fixture exited before ready");}
   std::this_thread::sleep_for(50ms);
  }
  assert(!"relay server did not start");return false;
 }
 void stop(){
  if(process.hProcess){
   // Stop the real relay gracefully so the Windows listening socket is
   // released before rebinding the identical endpoint in outage tests.
   HANDLE f=CreateFileW(stopFile.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
   assert(f!=INVALID_HANDLE_VALUE);CloseHandle(f);
   if(WaitForSingleObject(process.hProcess,10000)!=WAIT_OBJECT_0){
    TerminateProcess(process.hProcess,1);WaitForSingleObject(process.hProcess,5000);
    assert(!"relay fixture did not stop gracefully");
   }
   CloseHandle(process.hProcess);CloseHandle(process.hThread);process={};
  }
  if(!keyFile.empty())DeleteFileW(keyFile.c_str());
  if(!portFile.empty())DeleteFileW(portFile.c_str());
  if(!stopFile.empty())DeleteFileW(stopFile.c_str());
  keyFile.clear();portFile.clear();stopFile.clear();port=0;
 }
 ~RelayFixture(){stop();}
};
}
int main(){
 using Phase=PeerConnectionPhase;
 const auto history=tempPath(),aPath=tempPath(),bPath=tempPath();
 const auto a=runWindowsSyncSettingsJob({history,aPath,"Fixture A",{}});
 const auto b=runWindowsSyncSettingsJob({history,bPath,"Fixture B",{}});
 assert(a.ready&&b.ready);
 const dk::core::DeviceIdentity A{a.deviceId,a.certificatePin},B{b.deviceId,b.certificatePin};
 PeerConnectionRequest server{history,bPath,L"127.0.0.1",0,PeerConnectionRole::listen,B,A,true};
 PeerConnectionRequest client{history,aPath,L"127.0.0.1",1,PeerConnectionRole::connect,A,B,true};
 auto denied=runPeerConnection(server,std::make_shared<PeerConnectionControl>());
 assert(denied.phase==Phase::denied&&denied.boundPort==0);
 // The actual two identities start untrusted. Verify wrong bearer rejection,
 // successful one-sided invitation, and the subsequent normal pinned probe.
 {
  WinsockRuntime runtime;assert(runtime.ok());auto probe=TcpSocket::listenLoopback();assert(probe&&probe->localPort());
  const auto port=probe->localPort();assert(port>1);probe->close();
  auto secret=createInviteSecret();assert(secret&&dk::core::validPin(*secret));
  PairingInvite offer{B,L"127.0.0.1",static_cast<std::uint16_t>(port-1),inviteNow()+inviteLifetime,*secret,false};
  InviteRequest listener{history,bPath,B,offer,true,true};
  InviteRequest joining{history,aPath,A,offer,false,true};
  auto lc=std::make_shared<InviteControl>();
  auto pending=std::async(std::launch::async,[&]{return runWindowsPairingInvite(listener,lc);});
  const auto readyEnd=std::chrono::steady_clock::now()+10s;
  while(lc->phase.load()!=InvitePhase::listening&&std::chrono::steady_clock::now()<readyEnd)std::this_thread::sleep_for(10ms);
  assert(lc->phase.load()==InvitePhase::listening&&lc->boundPort.load()==port);
  auto wrong=joining;wrong.invitation.secret=std::string(64,'0');
  auto bad=runWindowsPairingInvite(wrong,std::make_shared<InviteControl>());
  assert(bad.phase!=InvitePhase::paired);
  {PayloadStore as(aPath,history),bs(bPath,history);assert(!currentProbeTrust(as.database(),A,B)&&!currentProbeTrust(bs.database(),B,A));}
  auto wrongPin=joining;wrongPin.invitation.inviter.pin=std::string(64,'1');
  assert(runWindowsPairingInvite(wrongPin,std::make_shared<InviteControl>()).phase!=InvitePhase::paired);
  auto paired=runWindowsPairingInvite(joining,std::make_shared<InviteControl>());
  if(paired.phase!=InvitePhase::paired)lc->cancel();
  assert(paired.phase==InvitePhase::paired&&paired.peer==B);
  assert(pending.wait_for(10s)==std::future_status::ready);
  auto accepted=pending.get();assert(accepted.phase==InvitePhase::paired&&accepted.peer==A&&!lc->boundPort.load());
  assert(runWindowsPairingInvite(joining,std::make_shared<InviteControl>()).phase!=InvitePhase::paired);
  PayloadStore as(aPath,history),bs(bPath,history);
  assert(currentProbeTrust(as.database(),A,B)&&currentProbeTrust(bs.database(),B,A));
 }
 // Verify the actual application's generated credentials, not the separate
 // PowerShell fixture. Check key usage and the initial Schannel client token.
 {
  auto cert=findLocalCertificate(A.pin);assert(cert);
  BYTE usage=0;
  assert(CertGetIntendedKeyUsage(X509_ASN_ENCODING,cert->pCertInfo,&usage,1));
  assert((usage&(CERT_DIGITAL_SIGNATURE_KEY_USAGE|CERT_KEY_ENCIPHERMENT_KEY_USAGE))==
         (CERT_DIGITAL_SIGNATURE_KEY_USAGE|CERT_KEY_ENCIPHERMENT_KEY_USAGE));
  DWORD size=0;assert(CertGetCertificateContextProperty(cert.get(),CERT_KEY_PROV_INFO_PROP_ID,nullptr,&size));
  std::vector<BYTE> data(size);
  assert(CertGetCertificateContextProperty(cert.get(),CERT_KEY_PROV_INFO_PROP_ID,data.data(),&size));
  auto* info=reinterpret_cast<CRYPT_KEY_PROV_INFO*>(data.data());
  assert(info->dwProvType==0&&info->dwKeySpec==0);
  // Exercise the old Alpha 123 provider metadata without changing the store
  // or the certificate bytes. The detached credential must still authenticate.
  Certificate legacy(CertCreateCertificateContext(X509_ASN_ENCODING,cert->pbCertEncoded,cert->cbCertEncoded));
  assert(legacy);info->dwKeySpec=CERT_NCRYPT_KEY_SPEC;
  assert(CertSetCertificateContextProperty(legacy.get(),CERT_KEY_PROV_INFO_PROP_ID,0,info));
  auto normalized=credentialContext(legacy.get());assert(normalized&&certificatePin(normalized.get())==certificatePin(cert.get()));
  DWORD normalizedSize=0;assert(CertGetCertificateContextProperty(normalized.get(),CERT_KEY_PROV_INFO_PROP_ID,nullptr,&normalizedSize));
  std::vector<BYTE> normalizedData(normalizedSize);
  assert(CertGetCertificateContextProperty(normalized.get(),CERT_KEY_PROV_INFO_PROP_ID,normalizedData.data(),&normalizedSize));
  assert(reinterpret_cast<CRYPT_KEY_PROV_INFO*>(normalizedData.data())->dwKeySpec==0);
  SchannelHandshake legacyHello(false,legacy.get(),B.pin);
  const auto legacyFirst=legacyHello.advance({});
  assert(legacyFirst.state==SchannelHandshake::State::Continue&&!legacyFirst.token.empty());
  SchannelHandshake hello(false,cert.get(),B.pin);
  const auto first=hello.advance({});
  std::fprintf(stderr,"Production CNG ClientHello state=%d bytes=%zu\n",static_cast<int>(first.state),first.token.size());
  std::fflush(stderr);
  assert(first.state==SchannelHandshake::State::Continue&&!first.token.empty());
 }
 auto unconfirmed=server;unconfirmed.explicitlyConfirmed=false;
 assert(runPeerConnection(unconfirmed,std::make_shared<PeerConnectionControl>()).phase==Phase::denied);
 auto forged=server;forged.local.pin[0]=forged.local.pin[0]=='a'?'b':'a';
 assert(runPeerConnection(forged,std::make_shared<PeerConnectionControl>()).phase==Phase::denied);
 auto cancelled=std::make_shared<PeerConnectionControl>();cancelled->cancel();
 assert(runPeerConnection(server,cancelled).phase==Phase::cancelled);
 dk::BackgroundTaskGate taskGate;dk::BackgroundTaskSlot<PeerConnectionResult> task(taskGate);
 auto start=[&](){
  auto control=std::make_shared<PeerConnectionControl>();
  assert(task.start([server,control]{return runPeerConnection(server,control);}));
  const auto end=std::chrono::steady_clock::now()+10s;
  while(control->phase.load()!=Phase::listening&&std::chrono::steady_clock::now()<end){
   if(task.wait_for(0ms)==std::future_status::ready)break;
   std::this_thread::sleep_for(10ms);
  }
  assert(control->phase.load()==Phase::listening&&control->boundPort.load()!=0);
  return control;
 };
 {
  auto control=start();client.port=control->boundPort.load();
  auto result=runPeerConnection(client,std::make_shared<PeerConnectionControl>());
  assert(task.wait_for(35s)==std::future_status::ready);
  const auto serverResult=task.get();
  std::fprintf(stderr,"Connection result client=%d server=%d\n",static_cast<int>(result.phase),static_cast<int>(serverResult.phase));
  std::fflush(stderr);
  assert(result.phase==Phase::authenticated&&serverResult.phase==Phase::authenticated);
 }
 // Alpha 127 runtime-only persistent authenticated connection: repeated
 // heartbeats on one socket, reconnect to the same listener, cancellation.
 {
  using S=SyncServicePhase;
  SyncServiceRequest listen{history,bPath,L"127.0.0.1",0,PeerConnectionRole::listen,B,A,true};
  SyncServiceRequest connect{history,aPath,L"127.0.0.1",1,PeerConnectionRole::connect,A,B,true};
  auto unapproved=listen;unapproved.explicitlyConfirmed=false;
  auto refused=std::make_shared<SyncServiceControl>();
  assert(runSyncService(unapproved,refused).phase==S::denied&&refused->fault.load()==SyncFault::configuration);
  auto publicEndpoint=connect;publicEndpoint.address=L"8.8.8.8";
  assert(runSyncService(publicEndpoint,std::make_shared<SyncServiceControl>()).phase==S::denied);
  auto lc=std::make_shared<SyncServiceControl>();
  auto await=[&](auto pred,std::chrono::seconds limit=12s){
   const auto end=std::chrono::steady_clock::now()+limit;
   while(!pred()&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(10ms);
   assert(pred());
  };
  auto receiver=std::async(std::launch::async,[&]{return runSyncService(listen,lc);});
  await([&]{return lc->phase.load()==S::listening&&lc->boundPort.load()!=0;});
  connect.port=lc->boundPort.load();
  // A second listener cannot reuse the live socket. This is an explicit,
  // temporary loopback fixture; no interface probing or firewall changes.
  auto busy=listen;busy.port=connect.port;
  auto blocked=std::make_shared<SyncServiceControl>();
  auto collision=std::async(std::launch::async,[&]{return runSyncService(busy,blocked);});
  await([&]{return blocked->fault.load()==SyncFault::portBusy||blocked->fault.load()==SyncFault::bindFailed;});
  blocked->cancel();assert(collision.wait_for(5s)==std::future_status::ready&&collision.get().phase==S::stopped);
  assert(lc->boundPort.load()==connect.port&&!blocked->boundPort.load());
  auto cc=std::make_shared<SyncServiceControl>();
  auto sender=std::async(std::launch::async,[&]{return runSyncService(connect,cc);});
  await([&]{return lc->heartbeats.load()>=2&&cc->heartbeats.load()>=2;});
  assert(lc->authenticatedSessions.load()==1&&cc->authenticatedSessions.load()==1);
  cc->cancel();assert(sender.wait_for(5s)==std::future_status::ready&&sender.get().phase==S::stopped);
  await([&]{return lc->phase.load()==S::listening;});
  assert(lc->boundPort.load()==connect.port);
  auto again=std::make_shared<SyncServiceControl>();
  auto second=std::async(std::launch::async,[&]{return runSyncService(connect,again);});
  await([&]{return lc->authenticatedSessions.load()>=2&&again->heartbeats.load()>=1;});
  again->reconnect.store(true);
  await([&]{return lc->authenticatedSessions.load()>=3&&again->authenticatedSessions.load()>=2;},20s);
  assert(again->fault.load()==SyncFault::none&&lc->fault.load()==SyncFault::none);
  again->cancel();lc->cancel();
  assert(second.wait_for(5s)==std::future_status::ready&&second.get().phase==S::stopped);
  assert(receiver.wait_for(5s)==std::future_status::ready&&receiver.get().phase==S::stopped);
  assert(!lc->boundPort.load());
 }
  // Through the user's relay server: both devices dial out, the server only
  // forwards bytes, and the same pinned TLS session runs end to end.
  {
   RelayFixture relay;
   if(!relay.start()){std::fprintf(stderr,"Relay fixture NOT RUN: Python or relay script unavailable\n");}
   else{
    using S=SyncServicePhase;
    SyncServiceRequest listen{history,bPath,L"relay",relay.port,PeerConnectionRole::listen,B,A,true};
    SyncServiceRequest connect{history,aPath,L"relay",relay.port,PeerConnectionRole::connect,A,B,true};
    listen.relayHost=connect.relayHost=L"127.0.0.1";listen.relayKey=connect.relayKey=relay.key;
    auto waitFor=[&](auto condition,std::chrono::seconds limit=20s){auto end=std::chrono::steady_clock::now()+limit;while(!condition()&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(20ms);assert(condition());};
    // Old key at startup, no direct route: save the correct key while both
    // workers stay running. Waiting for a peer is not an online connection.
    auto wrongKey=connect;wrongKey.relayKey=std::string(64,'7');
    auto lc=std::make_shared<SyncServiceControl>(),cc=std::make_shared<SyncServiceControl>();
    auto receiver=std::async(std::launch::async,[&]{return runSyncService(listen,lc);});
    auto sender=std::async(std::launch::async,[&]{return runSyncService(wrongKey,cc);});
    waitFor([&]{return cc->relayState.load()==SyncRouteState::authenticationFailed&&lc->relayState.load()==SyncRouteState::waiting;});
    assert(!cc->authenticatedSessions.load()&&!lc->authenticatedSessions.load());
    assert(cc->channel.load()==SyncChannelKind::none&&lc->channel.load()==SyncChannelKind::none);
    assert(cc->publishRelay({connect.relayHost,relay.port,relay.key}));
    waitFor([&]{return lc->heartbeats.load()>=2&&cc->heartbeats.load()>=2;},40s);
    assert(cc->channel.load()==SyncChannelKind::relay&&lc->channel.load()==SyncChannelKind::relay);
    assert(!cc->stop.load()&&!lc->stop.load());
    assert(lc->authenticatedSessions.load()>=1&&cc->authenticatedSessions.load()>=1);
    cc->reconnect.store(true);
    waitFor([&]{return lc->authenticatedSessions.load()>=2&&cc->authenticatedSessions.load()>=2;},40s);
    cc->cancel();lc->cancel();
    assert(sender.wait_for(15s)==std::future_status::ready&&sender.get().phase==S::stopped);
    assert(receiver.wait_for(15s)==std::future_status::ready&&receiver.get().phase==S::stopped);
    // Same workers and endpoint throughout: prefer relay, fall back on an
    // actual server outage, then recover automatically when it restarts.
    {
     auto both=listen;both.address=L"127.0.0.1";both.port=0;both.backupAddress=L"relay";both.backupPort=relay.port;
     auto dialer=connect;dialer.address=L"127.0.0.1";dialer.port=1;dialer.backupAddress=L"relay";dialer.backupPort=relay.port;
     auto sameKind=dialer;sameKind.backupAddress=L"127.0.0.2";sameKind.backupPort=2;
     assert(runSyncService(sameKind,std::make_shared<SyncServiceControl>()).phase==S::denied);
     auto publicBackup=dialer;publicBackup.address=L"relay";publicBackup.port=relay.port;publicBackup.backupAddress=L"8.8.8.8";publicBackup.backupPort=52000;
     assert(runSyncService(publicBackup,std::make_shared<SyncServiceControl>()).phase==S::denied);
     auto fl=std::make_shared<SyncServiceControl>(),fc=std::make_shared<SyncServiceControl>();
     auto server=std::async(std::launch::async,[&]{return runSyncService(both,fl);});
     waitFor([&]{return fl->phase.load()==S::listening&&fl->boundPort.load()!=0;});
     dialer.port=fl->boundPort.load();assert(dialer.port!=relay.port);
     auto client=std::async(std::launch::async,[&]{return runSyncService(dialer,fc);});
     auto online=[&](SyncChannelKind k){return fl->phase.load()==S::online&&fc->phase.load()==S::online&&fl->channel.load()==k&&fc->channel.load()==k;};
     waitFor([&]{return online(SyncChannelKind::relay)&&fc->heartbeats.load()>=2;},40s);
     const auto relayPort=relay.port;const auto fixtureKey=relay.key;
     relay.stop();
     waitFor([&]{return online(SyncChannelKind::direct);},40s);
     const auto beats=fc->heartbeats.load();
     assert(relay.start(relayPort,fixtureKey));
     waitFor([&]{return online(SyncChannelKind::relay)&&fc->heartbeats.load()>beats;},70s);
     assert(!fc->stop.load()&&!fl->stop.load());
     fc->cancel();fl->cancel();
     assert(client.wait_for(15s)==std::future_status::ready&&client.get().phase==S::stopped);
     assert(server.wait_for(15s)==std::future_status::ready&&server.get().phase==S::stopped);
     // Neither route is usable: no authenticated session and no false online.
     auto dead=dialer;dead.port=1;dead.relayKey=std::string(64,'7');
     auto dc=std::make_shared<SyncServiceControl>();
     auto disconnected=std::async(std::launch::async,[&]{return runSyncService(dead,dc);});
     waitFor([&]{return dc->phase.load()==S::backoff;},20s);
     assert(dc->channel.load()==SyncChannelKind::none&&!dc->authenticatedSessions.load());
     dc->cancel();assert(disconnected.wait_for(15s)==std::future_status::ready&&disconnected.get().phase==S::stopped);
    }
    // A fresh pair of devices enrolls through the relay with a DASTE3 code.
    const auto cPath=tempPath(),dPath=tempPath();
    const auto c=runWindowsSyncSettingsJob({history,cPath,"Fixture C",{}});
    const auto d=runWindowsSyncSettingsJob({history,dPath,"Fixture D",{}});
    assert(c.ready&&d.ready);
    const dk::core::DeviceIdentity C{c.deviceId,c.certificatePin},D{d.deviceId,d.certificatePin};
    auto secret=createInviteSecret();assert(secret);
    PairingInvite offer{D,L"127.0.0.1",relay.port,inviteNow()+inviteLifetime,*secret,false,false,true,relay.key};
    const auto code=encodeInvite(offer,inviteNow());assert(code.rfind(L"DASTE3|",0)==0);
    auto decoded=decodeInvite(code,inviteNow());assert(decoded&&decoded->relay);
    InviteRequest inviter{history,dPath,D,offer,true,true};
    InviteRequest joiner{history,cPath,C,*decoded,false,true};
    auto ic=std::make_shared<InviteControl>();
    auto pending=std::async(std::launch::async,[&]{return runWindowsPairingInvite(inviter,ic);});
    waitFor([&]{return ic->phase.load()==InvitePhase::listening;});
    auto wrong=joiner;wrong.invitation.secret=std::string(64,'0');
    assert(runWindowsPairingInvite(wrong,std::make_shared<InviteControl>()).phase!=InvitePhase::paired);
    auto paired=runWindowsPairingInvite(joiner,std::make_shared<InviteControl>());
    if(paired.phase!=InvitePhase::paired)ic->cancel();
    assert(paired.phase==InvitePhase::paired&&paired.peer==D);
    assert(pending.wait_for(15s)==std::future_status::ready);
    auto accepted=pending.get();assert(accepted.phase==InvitePhase::paired&&accepted.peer==C);
    {PayloadStore cs(cPath,history),ds(dPath,history);assert(currentProbeTrust(cs.database(),C,D)&&currentProbeTrust(ds.database(),D,C));}
    cleanup(cPath,C);cleanup(dPath,D);
    std::fprintf(stderr,"Relay fixture passed on port %u\n",static_cast<unsigned>(relay.port));
   }
  }
 // Alpha 126 opt-in payload protocol over the real CNG/Schannel channel.
 // These bytes test transport only; no image decoder or history import runs.
 {
  auto ca=findLocalCertificate(A.pin),cb=findLocalCertificate(B.pin);assert(ca&&cb);
  WinsockRuntime runtime;assert(runtime.ok());
  dk::ClipboardPayload payload;
  assert(payload.add(dk::ClipboardFormatId::unicodeText,{65,0,0,0})==dk::ClipboardPayloadStatus::ok);
  assert(payload.add(dk::ClipboardFormatId::png,std::vector<std::uint8_t>(3*1024*1024,0x5a))==dk::ClipboardPayloadStatus::ok);
  const auto data=encodeClip(payload);assert(data);
  wire::Message message{wire::Kind::PayloadCreate,"rich-fixture",A.id,"rich-object",1,*data};
  auto listener=TcpSocket::listenLoopback();assert(listener&&listener->localPort());
  const auto end=std::chrono::steady_clock::now()+20s;
  std::atomic_bool senderDone=false;
  std::jthread receiver([&]{
   PayloadStore dest(bPath,history);
   auto socket=listener->acceptOne(end);assert(socket);
   WindowsTextSession session(std::move(*socket),true,cb.get(),B,A,[&](const dk::core::DeviceIdentity& peer){return peer==A&&currentProbeTrust(dest.database(),B,peer);},wire::Protocol::PayloadV2);
   assert(session.start(end));const auto received=session.receive(end);
   assert(received&&received->kind==message.kind&&received->event==message.event&&received->data==message.data);
   wire::Message ack{wire::Kind::PayloadAck,message.event,message.origin,message.object,message.seq,{},wire::AckStage::Quarantined};
   assert(session.send(ack,end));senderDone.wait(false);
  });
  PayloadStore source(aPath,history);
  auto socket=TcpSocket::connectNumeric(L"127.0.0.1",listener->localPort(),end);assert(socket);
  WindowsTextSession session(std::move(*socket),false,ca.get(),A,B,[&](const dk::core::DeviceIdentity& peer){return peer==B&&currentProbeTrust(source.database(),A,peer);},wire::Protocol::PayloadV2);
  assert(session.start(end));assert(session.send(message,end));
  const auto ack=session.receive(end);assert(ack&&ack->kind==wire::Kind::PayloadAck&&ack->stage==wire::AckStage::Quarantined&&ack->event==message.event&&ack->origin==message.origin&&ack->object==message.object&&ack->seq==message.seq);
  senderDone.store(true);senderDone.notify_one();receiver.join();
 }
 // PayloadV2 uses the same durable encrypted inbox, including exact replay
 // across both wire versions. No final ACK or rich history mutation yet.
 {
  WindowsPayloadProtector protector;
  PayloadStore source(aPath,history),dest(bPath,history);
  dk::ClipboardPayload p;
  std::vector<std::uint8_t> dib(40+1024*1024*4,0);
  dib[0]=40;dib[5]=4;dib[9]=4;dib[12]=1;dib[14]=32;
  assert(p.add(dk::ClipboardFormatId::dib,std::move(dib))==dk::ClipboardPayloadStatus::ok);
  auto envelope=encodeClip(p);assert(envelope&&admissibleRichEnvelope(*envelope));
  wire::Message m{wire::Kind::PayloadCreate,"rich-quarantine",A.id,"rich-quarantine-object",100,*envelope};
  ProtectedTextInbox inbox(dest.database(),protector,wire::Protocol::PayloadV2);
  assert(inbox.receive(m,A,false)==ProtectedReceipt::rejected);
  assert(inbox.receive(m,A,true)==ProtectedReceipt::stored);
  assert(inbox.receive(m,A,true)==ProtectedReceipt::duplicate);
  auto conflict=m;conflict.data.back()=1;assert(inbox.receive(conflict,A,true)==ProtectedReceipt::rejected);
  wire::Message text{wire::Kind::Create,m.event,m.origin,m.object,m.seq,{65,0,0,0}};
  assert(ProtectedTextInbox(dest.database(),protector).receive(text,A,true)==ProtectedReceipt::rejected);
  // Keep the existing subsequent text fixture's expected inbox counts intact.
  assert(sqlite3_exec(dest.database(),"DELETE FROM dk_protected_text_inbox WHERE event_uuid='rich-quarantine'",nullptr,nullptr,nullptr)==SQLITE_OK);
 }
 // Real TLS transfer from DPAPI outbox to separate DPAPI quarantine.
 {
  WindowsPayloadProtector protector;
  dk::ClipboardPayload payload;
  assert(payload.add(dk::ClipboardFormatId::unicodeText,{0x2d,0x4e,0x3d,0xd8,0,0xde,0,0})==dk::ClipboardPayloadStatus::ok);
  PayloadStore sender(aPath,history);
  PayloadOutbox out(sender.database(),protector);
  assert(out.enqueue({"protected-event",A.id,"protected-object",B,true,true,true,1},payload));
  auto ca=findLocalCertificate(A.pin),cb=findLocalCertificate(B.pin);assert(ca&&cb);
  WinsockRuntime runtime;assert(runtime.ok());
  {sqlite3* raw=nullptr;assert(sqlite3_open16(history.c_str(),&raw)==SQLITE_OK);
   assert(sqlite3_exec(raw,"CREATE TABLE Main(lID INTEGER PRIMARY KEY AUTOINCREMENT,lDate INTEGER,mText TEXT,lShortCut INTEGER,lDontAutoDelete INTEGER,CRC INTEGER,bIsGroup INTEGER,lParentID INTEGER,QuickPasteText TEXT,clipOrder REAL,clipGroupOrder REAL,globalShortCut INTEGER,lastPasteDate INTEGER,stickyClipOrder REAL,stickyClipGroupOrder REAL,MoveToGroupShortCut INTEGER,GlobalMoveToGroupShortCut INTEGER); CREATE TABLE Data(lID INTEGER PRIMARY KEY AUTOINCREMENT,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);",nullptr,nullptr,nullptr)==SQLITE_OK);
   assert(sqlite3_close(raw)==SQLITE_OK);}
  for(const auto now:{0LL,1000LL,3000LL}){
   auto listener=TcpSocket::listenLoopback();assert(listener&&listener->localPort());
   const auto end=std::chrono::steady_clock::now()+15s;
   ProtectedExchangeResult received=ProtectedExchangeResult::rejected;
   std::atomic_bool senderDone=false;
   std::jthread receiver([&]{
    PayloadStore dest(bPath,history);
    auto socket=listener->acceptOne(end);assert(socket);
    WindowsTextSession session(std::move(*socket),true,cb.get(),B,A,[&](const dk::core::DeviceIdentity& p){return currentProbeTrust(dest.database(),B,p)&&p==A;});
    assert(session.start(end));
    ProtectedTextExchange<WindowsTextSession> ex(dest.database(),protector,session);
    sqlite3* raw=nullptr;assert(sqlite3_open16(history.c_str(),&raw)==SQLITE_OK);
    std::unique_ptr<sqlite3,decltype(&sqlite3_close)> historyDb(raw,sqlite3_close);
    auto apply=[&](const wire::Message& m,const dk::core::DeviceIdentity& peer){
     return ReceivedTextHistory(raw,protector).apply(m,peer,100,true)!=HistoryApplyResult::rejected;
    };
    if(now==1000){
     // History commit succeeds but the sender never sees a final ACK.
     auto m=session.receive(end);assert(m&&m->kind==wire::Kind::Create);
     ProtectedTextInbox inbox(dest.database(),protector);
     assert(inbox.receive(*m,A,true)==ProtectedReceipt::duplicate);
     assert(inbox.applyStored(*m,A,true,apply));
     session.close();return;
    }
    received=now==0?ex.receiveOne(end,true):ex.receiveOne(end,true,apply);
    senderDone.wait(false);
   });
   auto socket=TcpSocket::connectNumeric(L"127.0.0.1",listener->localPort(),end);assert(socket);
   WindowsTextSession session(std::move(*socket),false,ca.get(),A,B,[&](const dk::core::DeviceIdentity& p){return currentProbeTrust(sender.database(),A,p)&&p==B;});
   assert(session.start(end));
   ProtectedTextExchange<WindowsTextSession> ex(sender.database(),protector,session);
   const auto sent=ex.sendNext(now,end,true);
   senderDone.store(true);senderDone.notify_one();receiver.join();
   if(now==0)assert(sent==ProtectedExchangeResult::quarantined&&received==ProtectedExchangeResult::quarantined);
   else if(now==1000)assert(sent==ProtectedExchangeResult::disconnected);
   else assert(sent==ProtectedExchangeResult::applied&&received==ProtectedExchangeResult::applied);
  }
  PayloadStore dest(bPath,history);
  auto scalar=[](sqlite3* db,const char* sql){
   sqlite3_stmt* q=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&q,nullptr)==SQLITE_OK);
   assert(sqlite3_step(q)==SQLITE_ROW);const auto result=sqlite3_column_int64(q,0);sqlite3_finalize(q);return result;
  };
  assert(scalar(sender.database(),"SELECT count(*) FROM dk_payload_outbox")==0);
  assert(scalar(dest.database(),"SELECT count(*) FROM dk_protected_text_inbox")==0);
  assert(scalar(dest.database(),"SELECT count(*) FROM dk_text_inbox")==0);
  wire::Message conflicting{wire::Kind::Create,"protected-event",A.id,"protected-object",1,{66,0,0,0}};
  sqlite3* raw=nullptr;assert(sqlite3_open16(history.c_str(),&raw)==SQLITE_OK);
  std::unique_ptr<sqlite3,decltype(&sqlite3_close)> historyDb(raw,sqlite3_close);
  assert(scalar(raw,"SELECT count(*) FROM Main")==1);
  assert(scalar(raw,"SELECT count(*) FROM Data WHERE ooData=X'2D4E3DD800DE0000'")==1);
  assert(scalar(raw,"SELECT count(*) FROM daste_received_text_v1")==1);
  assert(ReceivedTextHistory(raw,protector).apply(conflicting,A,100,true)==HistoryApplyResult::rejected);
 }
 // Real public host entry point, two existing history files, exact selected
 // item, receiver history commit and imported-item forwarding denial.
 {
  const auto source=tempPath(),destination=tempPath();
  auto setup=[&](const std::wstring& path,bool seed){
   sqlite3* raw=nullptr;assert(sqlite3_open16(path.c_str(),&raw)==SQLITE_OK);
   assert(sqlite3_exec(raw,"CREATE TABLE Main(lID INTEGER PRIMARY KEY AUTOINCREMENT,lDate INTEGER,mText TEXT,lShortCut INTEGER,lDontAutoDelete INTEGER,CRC INTEGER,bIsGroup INTEGER,lParentID INTEGER,QuickPasteText TEXT,clipOrder REAL,clipGroupOrder REAL,globalShortCut INTEGER,lastPasteDate INTEGER,stickyClipOrder REAL,stickyClipGroupOrder REAL,MoveToGroupShortCut INTEGER,GlobalMoveToGroupShortCut INTEGER);CREATE TABLE Data(lID INTEGER PRIMARY KEY AUTOINCREMENT,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);CREATE TABLE Types(lID INTEGER,TypeText TEXT);CREATE TABLE CopyBuffers(lID INTEGER,lClipID INTEGER,lCopyBuffer INTEGER);CREATE TABLE MainDeletes(clipID INTEGER,modifiedDate INTEGER);",nullptr,nullptr,nullptr)==SQLITE_OK);
   if(seed)assert(sqlite3_exec(raw,"INSERT INTO Main(lID,mText,bIsGroup,CRC,clipOrder) VALUES(2,'selected',0,123,1),(3,'other',0,456,2);INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(2,'CF_UNICODETEXT',X'41000000'),(3,'CF_UNICODETEXT',X'42000000');",nullptr,nullptr,nullptr)==SQLITE_OK);
   assert(sqlite3_close(raw)==SQLITE_OK);
  };
  setup(source,true);setup(destination,false);
  auto send=client;send.historyDatabasePath=source;send.mode=PeerConnectionMode::sendText;send.selectedClipId=2;send.expectedCrc=123;
  auto receive=server;receive.historyDatabasePath=destination;receive.mode=PeerConnectionMode::receiveText;
  auto stale=send;stale.expectedCrc=999;
  assert(runPeerConnection(stale,std::make_shared<PeerConnectionControl>()).phase==Phase::denied);
  auto control=std::make_shared<PeerConnectionControl>();
  assert(task.start([receive,control]{return runPeerConnection(receive,control);}));
  const auto end=std::chrono::steady_clock::now()+10s;
  while(control->phase.load()!=Phase::listening&&std::chrono::steady_clock::now()<end){
   if(task.wait_for(0ms)==std::future_status::ready)break;
   std::this_thread::sleep_for(10ms);
  }
  assert(control->phase.load()==Phase::listening&&control->boundPort.load());
  send.port=control->boundPort.load();
  const auto sent=runPeerConnection(send,std::make_shared<PeerConnectionControl>());
  assert(task.wait_for(35s)==std::future_status::ready);
  const auto received=task.get();
  assert(sent.phase==Phase::applied&&received.phase==Phase::applied);
  {
   HistoryFile file(destination);auto db=openTextHistory(file);assert(db);
   auto q=dk::sqlite_write::prepare(db.get(),"SELECT count(*) FROM Data WHERE ooData=X'41000000'");
   assert(sqlite3_step(q.get())==SQLITE_ROW&&sqlite3_column_int(q.get(),0)==1);q.reset();
   auto count=dk::sqlite_write::prepare(db.get(),"SELECT count(*) FROM Main");
   assert(sqlite3_step(count.get())==SQLITE_ROW&&sqlite3_column_int(count.get(),0)==1);count.reset();
   auto crc=dk::sqlite_write::prepare(db.get(),"SELECT CRC FROM Main WHERE lID=1");
   assert(sqlite3_step(crc.get())==SQLITE_ROW);const auto importedCrc=sqlite3_column_int64(crc.get(),0);crc.reset();
   assert(!selectedText(db.get(),1,importedCrc));
   WindowsPayloadProtector protector;
   DittoSyncHistoryStore adapter(destination,bPath,protector);assert(adapter.ready());
   ISyncHistoryStore& historyPort=adapter;
   assert(!historyPort.select(1,importedCrc,HistorySelection::text));
   dk::ClipboardPayload probe;assert(probe.add(dk::ClipboardFormatId::unicodeText,{65,0,0,0})==dk::ClipboardPayloadStatus::ok);
   assert(historyPort.inspect(1,probe,false)==SourceSnapshotState::changedOrUnavailable);
   assert(historyPort.inspect(999999,probe,false)==SourceSnapshotState::missing);
  }
  // Production host entry point for one multi-format clip. Preserve both
  // native formats and deny forwarding through either transfer mode.
  {
   HistoryFile file(source);auto db=openTextHistory(file);assert(db);
   assert(sqlite3_exec(db.get(),"INSERT INTO Main(lID,mText,bIsGroup,CRC,clipOrder) VALUES(4,'rich',0,789,3); INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(4,'CF_UNICODETEXT',X'43000000'),(4,'CF_DIB',X'2800000001000000010000000100180000000000000000000000000000000000000000000000000000000000');",nullptr,nullptr,nullptr)==SQLITE_OK);
  }
  auto richSend=send;richSend.mode=PeerConnectionMode::sendPayload;richSend.selectedClipId=4;richSend.expectedCrc=789;
  auto richReceive=receive;richReceive.mode=PeerConnectionMode::receivePayload;
  auto richControl=std::make_shared<PeerConnectionControl>();
  assert(task.start([richReceive,richControl]{return runPeerConnection(richReceive,richControl);}));
  const auto richEnd=std::chrono::steady_clock::now()+10s;
  while(richControl->phase.load()!=Phase::listening&&std::chrono::steady_clock::now()<richEnd){
   if(task.wait_for(0ms)==std::future_status::ready)break;
   std::this_thread::sleep_for(10ms);
  }
  assert(richControl->phase.load()==Phase::listening&&richControl->boundPort.load());
  richSend.port=richControl->boundPort.load();
  const auto richSent=runPeerConnection(richSend,std::make_shared<PeerConnectionControl>());
  assert(task.wait_for(35s)==std::future_status::ready);
  const auto richReceived=task.get();
  assert(richSent.phase==Phase::applied&&richReceived.phase==Phase::applied);
  {
   HistoryFile file(destination);auto db=openTextHistory(file);assert(db);
   auto q=dk::sqlite_write::prepare(db.get(),"SELECT m.lID,m.CRC FROM Main m JOIN Data d ON d.lParentID=m.lID WHERE d.strClipBoardFormat='CF_DIB' AND length(d.ooData)=44");
   assert(sqlite3_step(q.get())==SQLITE_ROW);
   const auto id=sqlite3_column_int64(q.get(),0),crc=sqlite3_column_int64(q.get(),1);q.reset();
   assert(!selectedText(db.get(),id,crc,true)&&!selectedText(db.get(),id,crc));
   auto count=dk::sqlite_write::prepare(db.get(),"SELECT count(*) FROM Data WHERE lParentID=?");
   dk::sqlite_write::integer(count.get(),1,id);assert(sqlite3_step(count.get())==SQLITE_ROW&&sqlite3_column_int(count.get(),0)==2);
  }
  auto other=send;other.historyDatabasePath=destination;
  assert(runPeerConnection(other,std::make_shared<PeerConnectionControl>()).phase==Phase::denied);
  // Actual persistent LIVE/2 automatic exchange across both physical history
  // fixtures. Keep manual events isolated, and replay a queued record after
  // the remote service disconnects. No UI or OS clipboard access is needed.
  {
   using S=SyncServicePhase;using Scope=PayloadQueueScope;
   auto seed=[&](const std::wstring& path,const std::wstring& sidecar,const dk::core::DeviceIdentity& own,const dk::core::DeviceIdentity& peer,int id,char value,bool automatic){
    HistoryFile file(path);auto db=openTextHistory(file);assert(db);
    auto m=dk::sqlite_write::prepare(db.get(),"INSERT INTO Main(lID,mText,bIsGroup,CRC,clipOrder) VALUES(?,'auto fixture',0,?,10)");
    dk::sqlite_write::integer(m.get(),1,id);dk::sqlite_write::integer(m.get(),2,id);dk::sqlite_write::changed(db.get(),m.get(),1);m.reset();
    const std::vector<std::uint8_t> bytes{static_cast<std::uint8_t>(value),0,0,0};
    auto d=dk::sqlite_write::prepare(db.get(),"INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(?,'CF_UNICODETEXT',?)");
    dk::sqlite_write::integer(d.get(),1,id);assert(sqlite3_bind_blob(d.get(),2,bytes.data(),4,SQLITE_TRANSIENT)==SQLITE_OK);dk::sqlite_write::changed(db.get(),d.get(),1);d.reset();
    dk::ClipboardPayload p;assert(p.addCopy(dk::ClipboardFormatId::unicodeText,bytes.data(),bytes.size())==dk::ClipboardPayloadStatus::ok);
    PayloadStore store(sidecar,path);WindowsPayloadProtector protector;
    const auto event="auto-event-"+std::to_string(id),object="auto-object-"+std::to_string(id);
    assert(PayloadOutbox(store.database(),protector).enqueueToPeers(event,own.id,object,id,{peer},p,true,true,true,automatic?Scope::automatic:Scope::manual));
   };
   seed(source,aPath,A,B,101,'X',true);seed(destination,bPath,B,A,201,'Y',true);
   seed(source,aPath,A,B,301,'M',false);
   SyncServiceRequest lr{destination,bPath,L"127.0.0.1",0,PeerConnectionRole::listen,B,A,true,false,true};
   SyncServiceRequest cr{source,aPath,L"127.0.0.1",1,PeerConnectionRole::connect,A,B,true,false,true};
   lr.capturePolicy.images=true;cr.capturePolicy.images=true;
   // Queue a valid 1x1 24-bit DIB through the automatic scope.
   {
    HistoryFile file(source);auto db=openTextHistory(file);assert(db);
    assert(sqlite3_exec(db.get(),"INSERT INTO Main(lID,mText,bIsGroup,CRC,clipOrder) VALUES(501,'image',0,501,11); INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(501,'CF_DIB',X'2800000001000000010000000100180000000000000000000000000000000000000000000000000000000000');",nullptr,nullptr,nullptr)==SQLITE_OK);
    WindowsPayloadProtector protector;DittoSyncHistoryStore adapter(source,aPath,protector);assert(adapter.ready());
    ISyncHistoryStore& historyPort=adapter;
    auto payload=historyPort.select(501,501,HistorySelection::automatic,true);assert(payload&&autoImagePayload(*payload));
    assert(historyPort.inspect(501,*payload,true)==SourceSnapshotState::exact);
    assert(!historyPort.select(501,999,HistorySelection::automatic,true));
    PayloadStore store(aPath,source);
    assert(PayloadOutbox(store.database(),protector).enqueueToPeers("image-auto",A.id,"image-object",501,{B},*payload,true,true,true,Scope::automatic));
   }
   auto lc=std::make_shared<SyncServiceControl>(),cc=std::make_shared<SyncServiceControl>();
   auto await=[&](auto pred){
    const auto end=std::chrono::steady_clock::now()+15s;
    while(!pred()&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(10ms);
    assert(pred());
   };
   auto listener=std::async(std::launch::async,[&]{return runSyncService(lr,lc);});
   await([&]{return lc->phase.load()==S::listening&&lc->boundPort.load();});
   cr.port=lc->boundPort.load();
   auto sender=std::async(std::launch::async,[&]{return runSyncService(cr,cc);});
   await([&]{return lc->sentClips.load()==1&&cc->sentClips.load()==2&&lc->receivedClips.load()==2&&cc->receivedClips.load()==1;});
   cc->cancel();assert(sender.wait_for(5s)==std::future_status::ready&&sender.get().phase==S::stopped);
   await([&]{return lc->phase.load()==S::listening;});
   seed(destination,bPath,B,A,401,'Z',true);
   auto again=std::make_shared<SyncServiceControl>();
   cr.startupRestore=true; // exercise prior physical binding on worker restart
   auto second=std::async(std::launch::async,[&]{return runSyncService(cr,again);});
   await([&]{return lc->sentClips.load()==2&&again->receivedClips.load()==1;});
   again->cancel();lc->cancel();
   assert(second.wait_for(5s)==std::future_status::ready&&second.get().phase==S::stopped);
   assert(listener.wait_for(5s)==std::future_status::ready&&listener.get().phase==S::stopped);
   auto count=[&](const std::wstring& path,const char* sql){HistoryFile file(path);auto db=openTextHistory(file);assert(db);auto q=dk::sqlite_write::prepare(db.get(),sql);assert(sqlite3_step(q.get())==SQLITE_ROW);return sqlite3_column_int(q.get(),0);};
   assert(count(destination,"SELECT count(*) FROM Data WHERE ooData=X'58000000'")==1);
   assert(count(source,"SELECT count(*) FROM Data WHERE ooData=X'59000000'")==1);
   assert(count(source,"SELECT count(*) FROM Data WHERE ooData=X'5A000000'")==1);
   assert(count(destination,"SELECT count(*) FROM Data WHERE ooData=X'4D000000'")==0);
   assert(count(destination,"SELECT count(*) FROM Data WHERE strClipBoardFormat='CF_DIB' AND length(ooData)=44")==2);
   PayloadStore store(aPath,source);auto q=dk::sqlite_write::prepare(store.database(),"SELECT count(*) FROM dk_payload_outbox WHERE event_uuid='auto-event-301'");
   assert(sqlite3_step(q.get())==SQLITE_ROW&&sqlite3_column_int(q.get(),0)==1);
  }
  // Three physical history files, two real independent TLS sessions.
  // Cancel one peer and verify the other still receives a subsequent event.
  {
   using S=SyncServicePhase;using Scope=PayloadQueueScope;
   const auto third=tempPath(),cPath=tempPath();setup(third,false);
   const auto c=runWindowsSyncSettingsJob({third,cPath,"Fixture C",{}});assert(c.ready);
   const dk::core::DeviceIdentity C{c.deviceId,c.certificatePin};
   approve(source,aPath,A,C);approve(third,cPath,C,A);
   SyncServiceRequest ab{source,aPath,L"127.0.0.1",0,PeerConnectionRole::listen,A,B,true,false,true};
   auto ac=ab;ac.peer=C;
   SyncServiceRequest ba{destination,bPath,L"127.0.0.1",1,PeerConnectionRole::connect,B,A,true,false,true};
   auto ca=ba;ca.historyDatabasePath=third;ca.sidecarDatabasePath=cPath;ca.local=C;
   auto x=std::make_shared<SyncServiceControl>(),y=std::make_shared<SyncServiceControl>(),z=std::make_shared<SyncServiceControl>(),w=std::make_shared<SyncServiceControl>();
   auto wait=[&](auto predicate){const auto end=std::chrono::steady_clock::now()+15s;while(!predicate()&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(10ms);assert(predicate());};
   auto f1=std::async(std::launch::async,[&]{return runSyncService(ab,x);});
   auto f2=std::async(std::launch::async,[&]{return runSyncService(ac,y);});
   wait([&]{return x->phase.load()==S::listening&&y->phase.load()==S::listening&&x->boundPort.load()&&y->boundPort.load();});
   ba.port=x->boundPort.load();ca.port=y->boundPort.load();
   auto f3=std::async(std::launch::async,[&]{return runSyncService(ba,z);});
   auto f4=std::async(std::launch::async,[&]{return runSyncService(ca,w);});
   wait([&]{return z->phase.load()==S::online&&w->phase.load()==S::online;});
   auto seed=[&](int id,const char* event,const char* object,std::vector<dk::core::DeviceIdentity> peers){
    HistoryFile file(source);auto db=openTextHistory(file);assert(db);
    auto m=dk::sqlite_write::prepare(db.get(),"INSERT INTO Main(lID,mText,bIsGroup,CRC,clipOrder) VALUES(?,'fanout',0,?,20)");
    dk::sqlite_write::integer(m.get(),1,id);dk::sqlite_write::integer(m.get(),2,id);dk::sqlite_write::changed(db.get(),m.get(),1);m.reset();
    assert(sqlite3_exec(db.get(),("INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES("+std::to_string(id)+",'CF_UNICODETEXT',X'46000000')").c_str(),nullptr,nullptr,nullptr)==SQLITE_OK);
    dk::ClipboardPayload p;assert(p.add(dk::ClipboardFormatId::unicodeText,{70,0,0,0})==dk::ClipboardPayloadStatus::ok);
    PayloadStore store(aPath,source);WindowsPayloadProtector protector;
    assert(PayloadOutbox(store.database(),protector).enqueueToPeers(event,A.id,object,id,peers,p,true,true,true,Scope::automatic));
   };
   seed(801,"fanout-one","fanout-object-one",{B,C});
   wait([&]{return z->receivedClips.load()==1&&w->receivedClips.load()==1&&x->sentClips.load()==1&&y->sentClips.load()==1;});
   z->cancel();assert(f3.wait_for(5s)==std::future_status::ready&&f3.get().phase==S::stopped);
   seed(802,"fanout-two","fanout-object-two",{B,C});
   wait([&]{return w->receivedClips.load()==2&&y->sentClips.load()==2;});
   x->cancel();y->cancel();w->cancel();
   assert(f1.wait_for(5s)==std::future_status::ready&&f1.get().phase==S::stopped);
   assert(f2.wait_for(5s)==std::future_status::ready&&f2.get().phase==S::stopped);
   assert(f4.wait_for(5s)==std::future_status::ready&&f4.get().phase==S::stopped);
   {PayloadStore store(aPath,source);WindowsPayloadProtector protector;PayloadOutbox queue(store.database(),protector);assert(queue.pendingAutomatic(B)==1&&queue.pendingAutomatic(C)==0);assert(queue.purgeAutomatic(B));}
   cleanup(cPath,C);DeleteFileW(third.c_str());
  }
  // Startup restoration must reject a replacement at the identical path,
  // even if its history schema and all copied records are valid.
  {
   const auto original=tempPath();
   assert(MoveFileW(source.c_str(),original.c_str()));
   assert(CopyFileW(original.c_str(),source.c_str(),TRUE));
   SyncServiceRequest restore{source,aPath,L"127.0.0.1",0,PeerConnectionRole::listen,A,B,true,false,true};
   restore.startupRestore=true;
   const auto control=std::make_shared<SyncServiceControl>();
   assert(runSyncService(restore,control).phase==SyncServicePhase::denied&&!control->boundPort.load());
   assert(DeleteFileW(source.c_str())&&MoveFileW(original.c_str(),source.c_str()));
  }
  {
   auto archive=dk::app::prepareNativeTrialArchive(source);
   assert(archive.status==dk::app::NativeArchiveStatus::prepared&&archive.records>0&&archive.formats>0);
   assert(dk::app::prepareNativeTrialArchive(source).status==dk::app::NativeArchiveStatus::exists);
   auto reader=dk::app::openNativeArchiveReader(source);assert(reader);std::atomic_bool cancel=false;auto rows=reader->queryLayers("",0,48,0,0,false,cancel);assert(!rows.first.rows.empty()||!rows.second.rows.empty());auto id=!rows.first.rows.empty()?rows.first.rows.front().id:rows.second.rows.front().id;assert(reader->detail(id,cancel).id==id);reader.reset();
   assert(!dk::app::openNativeTrialSession(source,L"notepad.exe",false,false));
   assert(!dk::app::openNativeTrialSession(source,L"not-an-executable",false,true));
   auto trial=dk::app::openNativeTrialSession(source,L"notepad.exe",false,true);assert(trial&&trial->valid());
   dk::app::NativeTrialController trialLifecycle;assert(!trialLifecycle.start(trial,true,false)&&!trialLifecycle.active());assert(!trialLifecycle.start(trial,false,true)&&!trialLifecycle.active());
   {auto repo=trial->repository();auto board=repo->mutate({dk::HistoryMutationKind::createBoard,{},0,false,u"Native trial board"});assert(board.committed());assert(repo->mutate({dk::HistoryMutationKind::removeBoard,{board.createdId}}).committed());auto edit=trial->prepareEdit(id,u"Trial edit","",{});assert(edit&&repo->saveEdit(*edit,false).saved>0);}
   const auto trialHistory=source+L".native-trial.db",ledger=trialHistory+L".sync.db";assert(!dk::app::prepareNativeTrialSync(trialHistory,source));
   assert(dk::app::prepareNativeTrialSync(trialHistory,ledger)&&dk::app::prepareNativeTrialSync(trialHistory,ledger));
   // Real native listener construction and deterministic shutdown; no
   // synthetic clipboard change or unrelated clipboard data needed.
   assert(trialLifecycle.start(trial,false,false)&&trialLifecycle.active()&&trial->capturing());
   auto other=dk::app::openNativeTrialSession(source,L"notepad.exe",false,true);assert(other&&!trialLifecycle.start(other,false,false));other.reset();
   assert(trialLifecycle.stop()&&!trialLifecycle.active()&&!trial->capturing());trial.reset();assert(DeleteFileW(ledger.c_str()));
   assert(dk::app::rollbackNativeTrialArchive(source).status==dk::app::NativeArchiveStatus::rolledBack);
   assert(!dk::app::openNativeArchiveReader(source));
   assert(DeleteFileW(archive.destination.c_str()));
  }
  DeleteFileW(source.c_str());DeleteFileW(destination.c_str());
 }
 {
  auto control=start();control->cancel();
  assert(task.wait_for(3s)==std::future_status::ready);
  assert(task.get().phase==Phase::cancelled);
 }
 {
  auto control=start();
  WindowsSyncSettingsRequest r{history,bPath,"Fixture",{}};
  r.revokePeer=A;r.expectedLocal=B;r.explicitlyConfirmed=true;
  const auto s=runWindowsSyncSettingsJob(r);assert(s.ready&&s.trustChangeSucceeded);
  assert(task.wait_for(5s)==std::future_status::ready);
  assert(task.get().phase==Phase::denied);
 }
 // Native history over the same production pinned TLS path, with a fresh
 // delivery ledger. Never reuse the existing Ditto sidecars.
 {
  const auto source=tempPath(),destination=tempPath(),as=tempPath(),bs=tempPath();
  struct RemoveFixtures{std::wstring a,b;~RemoveFixtures(){DeleteFileW(a.c_str());DeleteFileW(b.c_str());}} removeFixtures{source,destination};
  auto create=[&](const std::wstring& path){sqlite3* raw=nullptr;assert(sqlite3_open16(path.c_str(),&raw)==SQLITE_OK);assert(sqlite3_close(raw)==SQLITE_OK);};
  create(source);create(destination);
  HistoryFile sourceFile(source),destFile(destination);assert(sourceFile&&destFile);
  dk::NativeHistoryStore local(sourceFile.path()),remote(destFile.path());
  dk::ClipboardPayload payload;assert(payload.add(dk::ClipboardFormatId::unicodeText,{78,0,0,0})==dk::ClipboardPayloadStatus::ok);
  auto saved=local.saveLocal({payload,"win32:notepad.exe",1000});assert(saved.status==dk::LocalSaveStatus::inserted);
  auto aa=runWindowsSyncSettingsJob({source,as,"Native A",{}}),bb=runWindowsSyncSettingsJob({destination,bs,"Native B",{}});
  assert(aa.ready&&bb.ready);dk::core::DeviceIdentity na{aa.deviceId,aa.certificatePin},nb{bb.deviceId,bb.certificatePin};
  approve(source,as,na,nb);approve(destination,bs,nb,na);
  WindowsPayloadProtector protector;
  {
   PayloadStore aStore(as,source),bStore(bs,destination);
   WindowsHistorySelection aHistory(source,as,HistoryBackendKind::native,protector),bHistory(destination,bs,HistoryBackendKind::native,protector);
   assert(aHistory.ready()&&bHistory.ready()&&!aHistory.bind(aStore.database(),false));
   assert(aHistory.prepareNativeBinding(aStore.database())&&bHistory.prepareNativeBinding(bStore.database()));
   assert(aHistory.bind(aStore.database(),true)&&!aHistory.bind(bStore.database(),true));
  }
  PeerConnectionRequest send{source,as,L"127.0.0.1",1,PeerConnectionRole::connect,na,nb,true,PeerConnectionMode::sendText,saved.id,saved.revision,HistoryBackendKind::native};
  PeerConnectionRequest receive{destination,bs,L"127.0.0.1",0,PeerConnectionRole::listen,nb,na,true,PeerConnectionMode::receiveText,0,0,HistoryBackendKind::native};
  auto control=std::make_shared<PeerConnectionControl>();auto future=std::async(std::launch::async,[&]{return runPeerConnection(receive,control);});
  auto deadline=std::chrono::steady_clock::now()+10s;
  while(control->phase.load()!=Phase::listening&&std::chrono::steady_clock::now()<deadline){if(future.wait_for(0ms)==std::future_status::ready)break;std::this_thread::sleep_for(10ms);}
  assert(control->phase.load()==Phase::listening&&control->boundPort.load());send.port=control->boundPort.load();
  assert(runPeerConnection(send,std::make_shared<PeerConnectionControl>()).phase==Phase::applied);
  assert(future.wait_for(35s)==std::future_status::ready&&future.get().phase==Phase::applied);
  assert(remote.count()==1&&remote.readPayload(1).payload==payload);
  dk::NativeSyncHistoryStore receiveStore(destFile.path(),protector);assert(!receiveStore.select(1,1,HistorySelection::text));
  // Persistent automatic native-to-native transfer via real TLS and mailbox.
  using S=SyncServicePhase;
  SyncServiceRequest listen{destination,bs,L"127.0.0.1",0,PeerConnectionRole::listen,nb,na,true,false,true};
  SyncServiceRequest connect{source,as,L"127.0.0.1",1,PeerConnectionRole::connect,na,nb,true,true,true};
  listen.historyBackend=connect.historyBackend=HistoryBackendKind::native;
  listen.capturePolicy.images=listen.capturePolicy.richText=true;
  connect.capturePolicy.images=connect.capturePolicy.richText=true;
  auto x=std::make_shared<SyncServiceControl>(),y=std::make_shared<SyncServiceControl>();
  auto f1=std::async(std::launch::async,[&]{return runSyncService(listen,x);});
  auto waitFor=[&](auto condition){auto end=std::chrono::steady_clock::now()+15s;while(!condition()&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(20ms);assert(condition());};
  waitFor([&]{return x->boundPort.load()!=0;});connect.port=x->boundPort.load();
  auto f2=std::async(std::launch::async,[&]{return runSyncService(connect,y);});
  waitFor([&]{return x->phase.load()==S::online&&y->phase.load()==S::online&&autoCaptureMailbox.epoch()!=0;});
  dk::ClipboardPayload fresh;assert(fresh.add(dk::ClipboardFormatId::unicodeText,{79,0,0,0})==dk::ClipboardPayloadStatus::ok);
  const auto ticket=autoCaptureMailbox.epoch();auto next=local.saveLocal({fresh,"win32:notepad.exe",2000});assert(next.status==dk::LocalSaveStatus::inserted);
  assert(autoCaptureMailbox.submit(ticket,source,next.id,next.revision,L"notepad.exe",fresh));
  waitFor([&]{return x->receivedClips.load()==1&&y->sentClips.load()==1;});
  dk::ClipboardPayload rich;assert(rich.add(dk::ClipboardFormatId::unicodeText,{82,0,0,0})==dk::ClipboardPayloadStatus::ok);
  const std::string formatted="{\\rtf1\\ansi\\b R}";
  assert(rich.addCopy(dk::ClipboardFormatId::richText,reinterpret_cast<const std::uint8_t*>(formatted.data()),formatted.size())==dk::ClipboardPayloadStatus::ok);
  auto richSaved=local.saveLocal({rich,"win32:notepad.exe",3000});assert(richSaved.status==dk::LocalSaveStatus::inserted);
  assert(autoCaptureMailbox.submit(autoCaptureMailbox.epoch(),source,richSaved.id,richSaved.revision,L"notepad.exe",rich));
  waitFor([&]{return x->receivedClips.load()==2&&y->sentClips.load()==2;});
  x->cancel();y->cancel();assert(f1.wait_for(5s)==std::future_status::ready&&f1.get().phase==S::stopped);assert(f2.wait_for(5s)==std::future_status::ready&&f2.get().phase==S::stopped);
  assert(remote.count()==3&&remote.readPayload(2).payload==fresh&&!receiveStore.select(2,1,HistorySelection::text));
  assert(remote.readPayload(3).payload==rich&&!receiveStore.select(3,1,HistorySelection::automaticRich,true));
  {
   RelayFixture relay;
   if(relay.start()){
    auto rl=listen,rc=connect;
    rl.address=rc.address=L"relay";rl.port=rc.port=relay.port;
    rl.relayHost=rc.relayHost=L"127.0.0.1";rl.relayKey=relay.key;rc.relayKey=std::string(64,'7');
    rl.startupRestore=rc.startupRestore=true;
    auto a=std::make_shared<SyncServiceControl>(),b=std::make_shared<SyncServiceControl>();
    auto sf=std::async(std::launch::async,[&]{return runSyncService(rl,a);});
    auto cf=std::async(std::launch::async,[&]{return runSyncService(rc,b);});
    waitFor([&]{return b->relayState.load()==SyncRouteState::authenticationFailed&&autoCaptureMailbox.epoch()!=0;});
    const auto captureEpoch=autoCaptureMailbox.epoch();
    dk::ClipboardPayload item;assert(item.add(dk::ClipboardFormatId::unicodeText,{81,0,0,0})==dk::ClipboardPayloadStatus::ok);
    auto saved=local.saveLocal({item,"win32:notepad.exe",4000});assert(saved.status==dk::LocalSaveStatus::inserted);
    assert(autoCaptureMailbox.submit(captureEpoch,source,saved.id,saved.revision,L"notepad.exe",item));
    waitFor([&]{return b->pendingClips.load()==1;});
    assert(remote.count()==3);
    assert(b->publishRelay({rc.relayHost,relay.port,relay.key}));
    waitFor([&]{return b->sentClips.load()==1&&a->receivedClips.load()==1&&b->channel.load()==SyncChannelKind::relay;});
    assert(autoCaptureMailbox.epoch()==captureEpoch);
    // Reconnect on the same workers: no second history insertion.
    b->reconnect.store(true);
    waitFor([&]{return b->authenticatedSessions.load()>=2&&a->authenticatedSessions.load()>=2;});
    assert(remote.count()==4&&remote.readPayload(4).payload==item&&b->sentClips.load()==1&&a->receivedClips.load()==1);
    a->cancel();b->cancel();
    assert(sf.wait_for(5s)==std::future_status::ready&&sf.get().phase==S::stopped);
    assert(cf.wait_for(5s)==std::future_status::ready&&cf.get().phase==S::stopped);

    // Reuse both known routes and keep the actual clipboard-capture lease
    // throughout relay -> direct -> relay transitions. Queue before fallback,
    // during direct operation, and during relay recovery.
    rl.address=rc.address=L"127.0.0.1";rl.port=0;rc.port=1;
    rl.backupAddress=rc.backupAddress=L"relay";
    rl.backupPort=rc.backupPort=relay.port;
    rl.relayKey=rc.relayKey=relay.key;
    a=std::make_shared<SyncServiceControl>();b=std::make_shared<SyncServiceControl>();
    sf=std::async(std::launch::async,[&]{return runSyncService(rl,a);});
    waitFor([&]{return a->phase.load()==S::listening&&a->boundPort.load();});
    rc.port=a->boundPort.load();assert(rc.port!=relay.port);
    cf=std::async(std::launch::async,[&]{return runSyncService(rc,b);});
    auto online=[&](SyncChannelKind k){return a->phase.load()==S::online&&b->phase.load()==S::online&&a->channel.load()==k&&b->channel.load()==k;};
    auto awaitRoute=[&](auto predicate,std::chrono::seconds limit){
     const auto end=std::chrono::steady_clock::now()+limit;
     while(!predicate()&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(20ms);
     assert(predicate());
    };
    awaitRoute([&]{return online(SyncChannelKind::relay)&&autoCaptureMailbox.epoch()!=0;},40s);
    const auto routeEpoch=autoCaptureMailbox.epoch();
    auto enqueue=[&](std::uint8_t value,std::uint64_t stamp){
     dk::ClipboardPayload payload;assert(payload.add(dk::ClipboardFormatId::unicodeText,{value,0,0,0})==dk::ClipboardPayloadStatus::ok);
     auto clip=local.saveLocal({payload,"win32:notepad.exe",stamp});assert(clip.status==dk::LocalSaveStatus::inserted);
     assert(autoCaptureMailbox.submit(routeEpoch,source,clip.id,clip.revision,L"notepad.exe",payload));
     return payload;
    };
    const auto serverPort=relay.port;const auto serverKey=relay.key;
    relay.stop();
    auto duringDrop=enqueue(85,5000);
    awaitRoute([&]{return online(SyncChannelKind::direct)&&b->sentClips.load()==1&&a->receivedClips.load()==1;},40s);
    auto duringDirect=enqueue(86,6000);
    awaitRoute([&]{return b->sentClips.load()==2&&a->receivedClips.load()==2;},20s);
    assert(relay.start(serverPort,serverKey));
    auto duringRecovery=enqueue(87,7000);
    awaitRoute([&]{return online(SyncChannelKind::relay)&&b->sentClips.load()==3&&a->receivedClips.load()==3;},70s);
    assert(autoCaptureMailbox.epoch()==routeEpoch&&remote.count()==7);
    assert(remote.readPayload(5).payload==duringDrop&&remote.readPayload(6).payload==duringDirect&&remote.readPayload(7).payload==duringRecovery);
    a->cancel();b->cancel();
    assert(sf.wait_for(5s)==std::future_status::ready&&sf.get().phase==S::stopped);
    assert(cf.wait_for(5s)==std::future_status::ready&&cf.get().phase==S::stopped);
   }
  }
  cleanup(as,na);cleanup(bs,nb);
  // RemoveFixtures deletes after the file handles and stores are destroyed.
 }
 cleanup(aPath,A);cleanup(bPath,B);DeleteFileW(history.c_str());
}
