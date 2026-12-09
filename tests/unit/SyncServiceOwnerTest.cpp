#include "SyncServiceFleet.h"
#include "StartupSyncConfig.h"
#include "SyncDeviceConfig.h"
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
 auto duplicate=other;duplicate.port=r.port;
 assert(decodeStartupSync(encodeStartupSync({r,duplicate})).empty());
 SyncServiceFleet fleet;
 assert(fleet.start(r,run)&&fleet.start(other,run)&&!fleet.start(r,run)&&!fleet.start(duplicate,run));
 assert(parsePairingCode(pairingCode(r.peer))==std::optional<dk::core::DeviceIdentity>(r.peer));
 assert(!parsePairingCode(L"DASTE1:bad:short"));
 assert(privateIpv4(L"192.168.1.2")&&!privateIpv4(L"8.8.8.8")&&!privateIpv4(L"192.168.01.2"));
 assert(fleet.cancelPeer(r.peer)&&!fleet.cancelPeer({"unknown",std::string(64,'d')}));
 fleet.shutdown();assert(!fleet.active());
}
