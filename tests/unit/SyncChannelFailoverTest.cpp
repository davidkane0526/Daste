// Two paths to one peer (Tailscale direct and the relay server): failover
// choice and the separate backup-path profile record. Both paths keep their
// own pinned TLS; these fakes only stand in for which path answers.
#include "FailoverSyncConnection.h"
#include "SyncBackupChannel.h"
#include "SyncServiceFleet.h"
#include "PairingInvite.h"
#include <cassert>
#include <thread>
using namespace dk::sync;
namespace {
struct FakeChannel final:AuthenticatedChannelPort{
 std::uint16_t from;explicit FakeChannel(std::uint16_t p):from(p){}
 bool start(Deadline)override{return true;}
 bool ready()override{return true;}
 bool send(std::span<const std::uint8_t>,Deadline)override{return true;}
 std::optional<wire::Bytes> receive(Deadline)override{return std::nullopt;}
 void close()noexcept override{}
};
struct FakePort final:SyncConnectionPort{
 std::uint16_t port;bool listenOk=true,connectOk=false,breakNext=false,broken=false;int ready=0;
 int ensures=0,accepts=0,connects=0,resets=0;std::string endpoint;
 explicit FakePort(std::uint16_t p):port(p){}
 SyncFault listenerFault()const noexcept override{return SyncFault::addressMissing;}
 bool lostListener()const noexcept override{return broken;}
 void resetListener()noexcept override{++resets;broken=false;}
 std::optional<std::uint16_t> ensureListener(const RuntimeEndpoint& e)override{
  ++ensures;endpoint=e.address;if(!listenOk)return std::nullopt;return port;
 }
 std::unique_ptr<AuthenticatedChannelPort> accept(Deadline)override{
  ++accepts;
  if(breakNext){breakNext=false;broken=true;return {};}
  if(ready>0){--ready;return std::make_unique<FakeChannel>(port);}
  return {};
 }
 std::unique_ptr<AuthenticatedChannelPort> connect(const RuntimeEndpoint& e,Deadline)override{
  ++connects;endpoint=e.address;
  return connectOk?std::make_unique<FakeChannel>(port):nullptr;
 }
};
using Clock=std::chrono::steady_clock;
FailoverSyncConnection::Path path(FakePort& p,const char* address,SyncChannelKind kind,PeerConnectionRole role){
 return {&p,{address,p.port,role},kind};
}
std::uint16_t from(const std::unique_ptr<AuthenticatedChannelPort>& c){return static_cast<FakeChannel&>(*c).from;}
void connectRole(){
 const auto C=PeerConnectionRole::connect;
 FakePort direct(52000),relay(7443);std::atomic<SyncChannelKind> active{SyncChannelKind::none};
 FailoverSyncConnection net(path(direct,"100.64.1.2",SyncChannelKind::direct,C),path(relay,"relay",SyncChannelKind::relay,C),&active);
 assert(net.valid());
 // Relay wins even when direct is available.
 relay.connectOk=direct.connectOk=true;
 auto c=net.connect({"ignored",1,C},Clock::now()+std::chrono::milliseconds(50));
 assert(c&&from(c)==7443&&direct.connects==0&&relay.connects==1&&relay.endpoint=="relay");
 assert(active.load()==SyncChannelKind::relay&&net.preferred()==SyncChannelKind::relay);
 // Relay retains priority.
 c=net.connect({},Clock::now()+std::chrono::milliseconds(50));
 assert(c&&relay.connects==2&&direct.connects==0);
 // Relay goes down and Tailscale is back: switch without any user action.
 relay.connectOk=false;direct.connectOk=true;
 c=net.connect({},Clock::now()+std::chrono::milliseconds(50));
 assert(c&&from(c)==52000&&relay.connects==3&&direct.connects==1&&active.load()==SyncChannelKind::direct);
 // The relay returns: the next session prefers relay even after direct worked.
 relay.connectOk=true;
 c=net.connect({},Clock::now()+std::chrono::milliseconds(50));
 assert(c&&from(c)==7443&&active.load()==SyncChannelKind::relay);
 // Neither path answers.
 relay.connectOk=direct.connectOk=false;
 assert(!net.connect({},Clock::now()+std::chrono::milliseconds(50))&&active.load()==SyncChannelKind::none);
 // A repeated transport object is refused.
 FailoverSyncConnection same(path(direct,"100.64.1.2",SyncChannelKind::direct,C),path(direct,"100.64.1.2",SyncChannelKind::direct,C));
 assert(!same.valid()&&!same.connect({},Clock::now()));
}
void listenRole(){
 const auto L=PeerConnectionRole::listen;
 FakePort direct(52000),relay(7443);std::atomic<SyncChannelKind> active{SyncChannelKind::none};
 FailoverSyncConnection net(path(direct,"100.64.1.2",SyncChannelKind::direct,L),path(relay,"relay",SyncChannelKind::relay,L),&active,std::chrono::milliseconds(1));
 // Tailscale address is missing on this computer: listen through the relay only.
 direct.listenOk=false;
 auto bound=net.ensureListener({});
 assert(bound&&*bound==7443&&!net.listening(SyncChannelKind::direct)&&net.listening(SyncChannelKind::relay));
 assert(!net.lostListener()&&direct.resets==1);
 relay.ready=1;
 auto c=net.accept(Clock::now()+std::chrono::milliseconds(20));
 assert(c&&from(c)==7443&&active.load()==SyncChannelKind::relay);
 // Tailscale comes back; after the retry wait it is listening again too.
 direct.listenOk=true;
 std::this_thread::sleep_for(std::chrono::milliseconds(5));
 assert(!net.accept(Clock::now()+std::chrono::milliseconds(5)));
 assert(net.listening(SyncChannelKind::direct)&&net.listening(SyncChannelKind::relay));
 // Relay is checked first; a direct peer can still be accepted.
 direct.ready=1;
 for(int i=0;i<4&&!c;++i)c=net.accept(Clock::now()+std::chrono::milliseconds(5));
 c.reset();
 for(int i=0;i<4&&!c;++i)c=net.accept(Clock::now()+std::chrono::milliseconds(5));
 assert(c&&from(c)==52000&&active.load()==SyncChannelKind::direct);
 // The relay drops its waiting connection: the direct path keeps listening
 // and the listener as a whole is not lost.
 relay.breakNext=true;
 for(int i=0;i<4&&relay.breakNext;++i)assert(!net.accept(Clock::now()+std::chrono::milliseconds(5))&&!net.lostListener());
 assert(!net.listening(SyncChannelKind::relay)&&net.listening(SyncChannelKind::direct));
 // Both paths gone: only now is the listener lost.
 relay.listenOk=false;direct.breakNext=true;
 for(int i=0;i<6&&!net.lostListener();++i)net.accept(Clock::now()+std::chrono::milliseconds(5));
 assert(net.lostListener());
 net.resetListener();
 assert(!net.lostListener()&&active.load()==SyncChannelKind::none&&!net.listening(SyncChannelKind::direct));
 // Nothing can listen at all: no port, and the main path's fault is reported.
 direct.listenOk=false;
 assert(!net.ensureListener({})&&net.listenerFault()==SyncFault::addressMissing);
}
void preferredRecovery(){
 const auto C=PeerConnectionRole::connect;
 FakePort direct(52000),relay(7443);direct.connectOk=true;
 std::atomic<SyncChannelKind> active{SyncChannelKind::none};
 FailoverSyncConnection net(path(relay,"relay",SyncChannelKind::relay,C),path(direct,"100.64.1.2",SyncChannelKind::direct,C),&active,std::chrono::milliseconds(1));
 auto c=net.connect({},Clock::now()+std::chrono::milliseconds(50));assert(c&&from(c)==52000);
 std::this_thread::sleep_for(std::chrono::milliseconds(5));
 assert(!net.preparePreferred(Clock::now()+std::chrono::milliseconds(50))&&active.load()==SyncChannelKind::direct);
 relay.connectOk=true;std::this_thread::sleep_for(std::chrono::milliseconds(5));
 assert(net.preparePreferred(Clock::now()+std::chrono::milliseconds(50))&&active.load()==SyncChannelKind::direct);
 const auto attempts=relay.connects;c->close();c=net.connect({},Clock::now()+std::chrono::milliseconds(50));
 assert(c&&from(c)==7443&&relay.connects==attempts&&active.load()==SyncChannelKind::relay);
}
void listenerPriority(){
 const auto L=PeerConnectionRole::listen;
 FakePort direct(52000),relay(7443);direct.ready=relay.ready=1;
 std::atomic<SyncChannelKind> active{SyncChannelKind::none};
 FailoverSyncConnection net(path(direct,"100.64.1.2",SyncChannelKind::direct,L),path(relay,"relay",SyncChannelKind::relay,L),&active);
 assert(net.ensureListener({}));auto c=net.accept(Clock::now()+std::chrono::milliseconds(50));
 assert(c&&from(c)==7443&&direct.accepts==0);
}
void backupRecord(){
 const dk::core::DeviceIdentity a{"peerA",std::string(64,'a')},b{"peerB",std::string(64,'b')};
 const std::vector<BackupChannel> entries{{a,L"relay",0},{b,L"100.64.1.2",52000}};
 const auto text=encodeBackupChannels(entries);
 assert(text==L"B1|peerA|"+std::wstring(64,L'a')+L"|relay|0|peerB|"+std::wstring(64,L'b')+L"|100.64.1.2|52000");
 const auto back=decodeBackupChannels(text);
 assert(back.size()==2&&back[0].peer==a&&back[0].address==L"relay"&&back[0].port==0&&back[1].address==L"100.64.1.2"&&back[1].port==52000);
 // Strict: any bad entry drops the whole record.
 assert(decodeBackupChannels(L"B2"+text.substr(2)).empty());
 assert(decodeBackupChannels(text+L"|x").empty());
 assert(encodeBackupChannels({{a,L"relay",7443}}).empty());
 assert(encodeBackupChannels({{a,L"8.8.8.8",52000}}).empty());
 assert(encodeBackupChannels({{a,L"100.64.1.2",0}}).empty());
 assert(encodeBackupChannels({{a,L"relay",0},{a,L"100.64.1.2",52000}}).empty());
 assert(decodeBackupChannels(L"B1|peerA|"+std::wstring(64,L'a')+L"|100.64.1.2|052000").empty());
 assert(decodeBackupChannels(L"B1|peerA|"+std::wstring(64,L'a')+L"|100.64.1.2|65536").empty());
 assert(encodeBackupChannels({}).empty()&&decodeBackupChannels(L"").empty());
 // Main and backup are always different kinds.
 SyncServiceRequest r;r.peer=a;r.address=L"100.64.1.3";r.port=42620;r.role=PeerConnectionRole::listen;
 applyBackup(r,backupFor(back,a));assert(r.backupAddress==L"relay"&&r.backupPort==0);
 auto relayMain=r;relayMain.address=L"relay";applyBackup(relayMain,backupFor(back,a));assert(relayMain.backupAddress.empty());
 relayMain.peer=b;applyBackup(relayMain,backupFor(back,b));assert(relayMain.backupAddress==L"100.64.1.2"&&relayMain.backupPort==52000);
 applyBackup(relayMain,backupFor(back,{"none",std::string(64,'c')}));assert(relayMain.backupAddress.empty()&&!relayMain.backupPort);
 // What the user types for the other computer's direct path.
 auto typed=parseDirectEndpoint(L" 100.64.1.2:52000 ");
 assert(typed&&typed->first==L"100.64.1.2"&&typed->second==52000);
 assert(!parseDirectEndpoint(L"100.64.1.2")&&!parseDirectEndpoint(L"8.8.8.8:1")&&!parseDirectEndpoint(L"100.64.1.2:0")&&!parseDirectEndpoint(L"100.64.1.2:70000")&&!parseDirectEndpoint(L"100.64.1.2:5a"));
 // A direct backup listener is reserved like a main one.
 SyncServiceRequest x;x.role=PeerConnectionRole::listen;x.address=L"relay";x.port=7443;x.backupAddress=L"100.64.1.2";x.backupPort=42620;
 assert(nextInvitationPort(42620,{x})==42622);
 auto y=x;y.backupAddress=L"relay";assert(nextInvitationPort(42620,{y})==42620);
 SyncServiceRequest z;z.role=PeerConnectionRole::listen;z.address=L"100.64.1.2";z.port=42620;
 assert(sharesDirectListener(x,z)&&!sharesDirectListener(y,z));
 auto zc=z;zc.role=PeerConnectionRole::connect;assert(!sharesDirectListener(x,zc));
}
void fleetPorts(){
 auto run=[](const SyncServiceRequest&,const std::shared_ptr<SyncServiceControl>& c){
  c->channel.store(SyncChannelKind::relay);c->phase.store(SyncServicePhase::online);
  while(!c->stop.load())std::this_thread::sleep_for(std::chrono::milliseconds(1));
  return SyncServiceResult{SyncServicePhase::stopped};
 };
 SyncServiceRequest a;a.explicitlyConfirmed=true;a.historyDatabasePath=L"h";a.local={"own",std::string(64,'a')};
 a.peer={"p1",std::string(64,'b')};a.address=L"relay";a.port=7443;a.role=PeerConnectionRole::listen;
 a.backupAddress=L"100.64.1.2";a.backupPort=42620;
 auto b=a;b.peer={"p2",std::string(64,'c')};b.address=L"100.64.1.2";b.port=42620;b.backupAddress=L"relay";b.backupPort=7443;
 auto c=b;c.peer={"p3",std::string(64,'d')};c.port=42622;
 SyncServiceFleet fleet;
 assert(fleet.start(a,run)&&!fleet.start(b,run)&&fleet.start(c,run));
 const auto end=Clock::now()+std::chrono::seconds(2);
 while(fleet.workers().front()->channel()!=SyncChannelKind::relay&&Clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 assert(fleet.workers().front()->channel()==SyncChannelKind::relay);
 fleet.shutdown();
}
}
int main(){
 connectRole();
 listenRole();
 preferredRecovery();
 listenerPriority();
 backupRecord();
 fleetPorts();
}
