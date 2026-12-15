#include "SyncServiceFleet.h"
#include "StartupSyncConfig.h"
#include "SyncDeviceConfig.h"
#include "PairingInvite.h"
#include "../../DK/UI/SyncStatusText.h"
#include <cwchar>
#include <cassert>
#include <chrono>
#include <thread>
using namespace dk::sync;
void checkProgress(){
 using P=SyncServicePhase;using S=SyncState;using F=SyncFault;
 SyncSample s;s.queue=s.automatic=true;s.phase=P::listening;
 SyncProgress ui(100);assert(ui.observe(s,8099)==S::off&&ui.observe(s,8100)==S::listening);
 s.phase=P::backoff;s.fault=F::transport;
 assert(syncState(s)==S::unreachable&&ui.observe(s,18000)==S::off);
 s.phase=P::online;s.fault=F::none;
 assert(ui.observe(s,20000)==S::off&&ui.observe(s,22999)==S::off&&ui.observe(s,23000)==S::waitingForCopy);
 // A later rejected capture needs guidance even after the idle advice.
 s.filtered=true;assert(ui.observe(s,24000)==S::filtered&&ui.observe(s,24100)==S::off);s.filtered=false;
 s.captureEnabled=false;assert(syncState(s)==S::capturePaused);s.captureEnabled=true;
 s.pending=1;assert(syncState(s)==S::pending);
 s.issue=SyncIssue::quarantined;assert(syncState(s)==S::quarantined&&ui.observe(s,26000)==S::off);
 s.issue=SyncIssue::none;s.pending=0;s.sent=1;
 assert(ui.observe(s,27000)==S::firstSent&&ui.observe(s,27250)==S::off);
 s.sent=2;assert(syncState(s)==S::transferred&&ui.observe(s,30000)==S::off);
 SyncProgress receive;s.sent=0;s.received=1;
 assert(receive.observe(s,1)==S::firstReceived&&receive.observe(s,2)==S::off);
 SyncProgress both;s.sent=1;assert(both.observe(s,2)==S::firstBoth);
 SyncProgress background(0,false);assert(background.observe(s,0)==S::off);
 s.phase=P::connecting;s.fault=F::handshake;
 assert(background.observe(s,10)==S::off&&background.observe(s,30009)==S::off&&background.observe(s,30010)==S::handshake);
 assert(background.observe(s,90000)==S::off);
 s.phase=P::denied;s.fault=F::trust;assert(syncState(s)==S::trust);
 s.fault=F::configuration;assert(syncState(s)==S::configuration);
 s.fault=F::profile;assert(syncState(s)==S::profile);
 s.phase=P::backoff;s.fault=F::addressMissing;assert(syncState(s)==S::addressMissing);
 s.fault=F::portBusy;assert(syncState(s)==S::portBusy);
 s.fault=F::none;s.issue=SyncIssue::storageError;assert(syncState(s)==S::storage);
 s.phase=P::online;s.automatic=false;assert(syncState(s)==S::queueOnly);
 s.queue=false;assert(syncState(s)==S::connectedOnly);
 for(int i=0;i<=static_cast<int>(S::inviteFailed);++i)for(bool zh:{true,false}){
  const auto c=syncCopy(static_cast<S>(i),zh);
  assert(c.title[0]&&c.help[0]&&std::wcslen(c.title)<64&&std::wcslen(c.help)<256);
 }
}
int main(){
 checkProgress();
 SyncServiceOwner owner;SyncServiceRequest r;
 std::atomic_bool sawNewKey=false;
 auto run=[&](const SyncServiceRequest&,const std::shared_ptr<SyncServiceControl>& c){
  c->boundPort.store(42620);c->heartbeats.store(1);c->phase.store(SyncServicePhase::online);
  while(!c->stop.load()){
   if(c->reconnect.exchange(false)){
    const auto live=c->relaySettings({});
    if(live.host==L"relay.example.com"&&live.port==7443&&live.key==std::string(64,'b'))sawNewKey.store(true);
   }
   std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return SyncServiceResult{SyncServicePhase::stopped};
 };
 assert(!owner.start(r,run));
 r.explicitlyConfirmed=true;r.historyDatabasePath=L"history";
 assert(owner.start(r,run)&&owner.active()&&!owner.start(r,run));
 const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(2);
 while(owner.phase()!=SyncServicePhase::online&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 assert(owner.phase()==SyncServicePhase::online&&owner.boundPort()==42620&&owner.heartbeats()==1);
 assert(!owner.reconnect()&&owner.reconnect(true));
 // Settings are published to the SAME running worker, not a new task.
 assert(owner.reloadRelay({L"relay.example.com",7443,std::string(64,'a')}));
 assert(owner.reloadRelay({L"relay.example.com",7443,std::string(64,'b')}));
 assert(!owner.reloadRelay({L"relay.example.com",7443,std::string(64,'b')}));
 const auto reloadEnd=std::chrono::steady_clock::now()+std::chrono::seconds(2);
 while(!sawNewKey.load()&&std::chrono::steady_clock::now()<reloadEnd)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 assert(sawNewKey.load()&&owner.active()&&owner.heartbeats()==1&&owner.request().relayKey==std::string(64,'b'));
 owner.cancel();assert(owner.phase()==SyncServicePhase::stopping&&!owner.reconnect(true));
 const auto stopped=std::chrono::steady_clock::now()+std::chrono::seconds(2);
 while(!owner.poll()&&std::chrono::steady_clock::now()<stopped)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 assert(!owner.active()&&owner.phase()==SyncServicePhase::stopped&&owner.boundPort()==0);
 assert(owner.start(r,run));owner.shutdown();assert(!owner.active());
 r.local={"own",std::string(64,'a')};r.peer={"peer1",std::string(64,'b')};r.address=L"127.0.0.1";r.port=42620;r.role=PeerConnectionRole::listen;
 r.queueNewNotepadText=r.automaticTextTransfer=true;
 auto other=r;other.peer={"peer2",std::string(64,'c')};other.port=42621;other.capturePolicy.images=true;
 const auto data=encodeStartupSync({r,other});auto restored=decodeStartupSync(data);
 assert(restored.size()==2&&restored[0].peer==r.peer&&restored[1].capturePolicy.images&&restored[1].startupRestore);
 assert(decodeStartupSync(L"1|broken").empty());
 auto native=r;native.historyBackend=HistoryBackendKind::native;native.sidecarDatabasePath=native.historyDatabasePath+L".sync.db";
 const auto nativeData=encodeStartupSync({native});
 assert(!nativeData.empty()&&decodeStartupSync(nativeData).empty());
 auto nativeRestored=decodeStartupSync(nativeData,false,HistoryBackendKind::native);
 assert(nativeRestored.size()==1&&nativeRestored[0].startupRestore&&nativeRestored[0].historyBackend==HistoryBackendKind::native&&nativeRestored[0].sidecarDatabasePath==native.sidecarDatabasePath&&nativeRestored[0].peer==native.peer);
 assert(decodeStartupSync(data,false,HistoryBackendKind::native).empty());
 assert(encodeStartupSync({r,native}).empty());
 auto wrongSidecar=native;wrongSidecar.sidecarDatabasePath=L"legacy.sync.db";assert(!startupValid(wrongSidecar)&&encodeStartupSync({wrongSidecar}).empty());
 auto nativeOther=native;nativeOther.peer=other.peer;
 assert(decodeStartupSync(encodeStartupSync({native,nativeOther}),false,HistoryBackendKind::native).empty());

 auto duplicate=other;duplicate.port=r.port;
 assert(decodeStartupSync(encodeStartupSync({r,duplicate})).empty());
 SyncServiceFleet fleet;
 assert(fleet.start(r,run)&&fleet.start(other,run)&&!fleet.start(r,run)&&!fleet.start(duplicate,run));
 assert(parsePairingCode(pairingCode(r.peer))==std::optional<dk::core::DeviceIdentity>(r.peer));
 assert(!parsePairingCode(L"DASTE1:bad:short"));
 assert(privateIpv4(L"192.168.1.2")&&!privateIpv4(L"8.8.8.8")&&!privateIpv4(L"192.168.01.2"));
 assert(privateIpv4(L"100.64.0.1")&&privateIpv4(L"100.127.255.254")&&!privateIpv4(L"100.63.255.255")&&!privateIpv4(L"100.128.0.1")&&!privateIpv4(L"0.0.0.0"));
 constexpr std::int64_t now=1800000000;
 PairingInvite invite{r.local,L"100.64.1.2",42620,now+inviteLifetime,std::string(64,'f'),true};
 const auto code=encodeInvite(invite,now);const auto parsed=decodeInvite(code,now+2*24*60*60);
 assert(parsed&&parsed->inviter==invite.inviter&&parsed->address==invite.address&&parsed->secret==invite.secret&&parsed->images&&invitePort(*parsed)==42621);
 auto richInvite=invite;richInvite.richText=true;auto richCode=encodeInvite(richInvite,now);assert(decodeInvite(richCode,now)->richText);
 auto richPeer=r;richPeer.capturePolicy.images=richPeer.capturePolicy.richText=true;auto richRestore=decodeStartupSync(encodeStartupSync({richPeer}));assert(richRestore.size()==1&&richRestore[0].capturePolicy.richText&&liveProtocol(richRestore[0])==LiveProtocol::textImageRich);
 auto invalidPort=invite;invalidPort.port=65535;assert(encodeInvite(invalidPort,now).empty());
 assert(nextInvitationPort(42620,{})==42620);
 assert(nextInvitationPort(42620,{r})==42622);
 assert(nextInvitationPort(42620,{r,other})==42623);
 auto connecting=r;connecting.role=PeerConnectionRole::connect;assert(nextInvitationPort(42620,{connecting})==42620);
 auto edge=r;edge.port=65534;assert(nextInvitationPort(65534,{edge})==1);
 assert(!nextInvitationPort(0,{r})&&!nextInvitationPort(65535,{r}));
 assert(!decodeInvite(code,now+inviteLifetime)&&!decodeInvite(code+L"|extra",now)&&!decodeInvite(L"DASTE2|bad",now));
 assert(!inviteSecretMatches(invite.secret,std::string(64,'e'))&&inviteSecretMatches(invite.secret,invite.secret));
 // Relay invitations carry the relay host, its port and access key; no +1 invite port.
 PairingInvite relayInvite{r.local,L"relay.example.com",7443,now+inviteLifetime,std::string(64,'f'),true,false,true,std::string(64,'9')};
 const auto relayCode=encodeInvite(relayInvite,now);const auto relayParsed=decodeInvite(relayCode,now);
 assert(relayCode.rfind(L"DASTE3|",0)==0&&relayParsed&&relayParsed->relay&&relayParsed->relayKey==relayInvite.relayKey&&relayParsed->address==relayInvite.address&&invitePort(*relayParsed)==7443);
 assert(!decodeInvite(relayCode+L"|extra",now)&&!decodeInvite(relayCode.substr(0,relayCode.rfind(L'|')),now));
 auto relayWrongKey=relayInvite;relayWrongKey.relayKey=relayInvite.secret;assert(encodeInvite(relayWrongKey,now).empty());
 auto relayNoKey=relayInvite;relayNoKey.relayKey.clear();assert(encodeInvite(relayNoKey,now).empty());
 auto relayName=relayInvite;relayName.address=L"relay";assert(encodeInvite(relayName,now).empty());
 auto directKey=invite;directKey.relayKey=std::string(64,'9');assert(encodeInvite(directKey,now).empty());
 assert(relayHostValid(L"20.205.120.210")&&relayHostValid(L"a.b")&&!relayHostValid(L"localhost")&&!relayHostValid(L"Upper.Case")&&!relayHostValid(L"0.1.2.3")&&!relayHostValid(L"224.0.0.1")&&!relayHostValid(L"a..b"));
 // Several devices can listen through the same relay; each uses its own room.
 auto relayA=r;relayA.address=L"relay";relayA.port=7443;auto relayB=other;relayB.address=L"relay";relayB.port=7443;
 assert(decodeStartupSync(encodeStartupSync({relayA,relayB})).size()==2);
 {SyncServiceFleet relayFleet;assert(relayFleet.start(relayA,run)&&relayFleet.start(relayB,run));relayFleet.shutdown();}
 assert(fleet.cancelPeer(r.peer)&&!fleet.cancelPeer({"unknown",std::string(64,'d')}));
 fleet.shutdown();assert(!fleet.active());
 int failures=0;
 assert(fleet.start(r,[](const auto&,const auto& c){
  c->fault.store(SyncFault::profile);c->phase.store(SyncServicePhase::denied);
  return SyncServiceResult{SyncServicePhase::denied};
 }));
 auto done=[&](const auto& request,auto phase,auto fault){
  assert(request.peer==r.peer&&phase==SyncServicePhase::denied&&fault==SyncFault::profile);++failures;
 };
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
 while(!fleet.poll(done)&&std::chrono::steady_clock::now()<deadline)std::this_thread::yield();
 assert(fleet.poll(done)&&failures==1&&!fleet.reconnect(true));
}
