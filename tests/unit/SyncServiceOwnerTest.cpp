#include "SyncServiceFleet.h"
#include "StartupSyncConfig.h"
#include "SyncDeviceConfig.h"
#include "PairingInvite.h"
#include <cassert>
#include <chrono>
#include <thread>
using namespace dk::sync;
int main(){
 SyncServiceOwner owner;SyncServiceRequest r;
 auto run=[](const SyncServiceRequest&,const std::shared_ptr<SyncServiceControl>& c){
  c->boundPort.store(42620);c->heartbeats.store(1);c->phase.store(SyncServicePhase::online);
  while(!c->stop.load())std::this_thread::sleep_for(std::chrono::milliseconds(1));
  return SyncServiceResult{SyncServicePhase::stopped};
 };
 assert(!owner.start(r,run));
 r.explicitlyConfirmed=true;r.historyDatabasePath=L"history";
 assert(owner.start(r,run)&&owner.active()&&!owner.start(r,run));
 const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(2);
 while(owner.phase()!=SyncServicePhase::online&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 assert(owner.phase()==SyncServicePhase::online&&owner.boundPort()==42620&&owner.heartbeats()==1);
 owner.cancel();assert(owner.phase()==SyncServicePhase::stopping);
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
 assert(fleet.cancelPeer(r.peer)&&!fleet.cancelPeer({"unknown",std::string(64,'d')}));
 fleet.shutdown();assert(!fleet.active());
}
