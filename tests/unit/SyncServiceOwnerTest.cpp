#include "SyncServiceOwner.h"
#include <cassert>
using namespace dk::sync;
using namespace std::chrono_literals;
int main(){
 SyncServiceOwner owner;SyncServiceRequest r;
 auto run=[](const SyncServiceRequest&,const std::shared_ptr<SyncServiceControl>& c){
  c->boundPort.store(42620);c->phase.store(SyncServicePhase::online);c->heartbeats.store(1);
  while(!c->stop.load())std::this_thread::sleep_for(1ms);
  return SyncServiceResult{SyncServicePhase::stopped};
 };
 assert(!owner.start(r,run));
 r.explicitlyConfirmed=true;r.historyDatabasePath=L"history";
 assert(owner.start(r,run)&&owner.active()&&!owner.start(r,run));
 const auto end=std::chrono::steady_clock::now()+2s;
 while(owner.phase()!=SyncServicePhase::online&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(1ms);
 assert(owner.phase()==SyncServicePhase::online&&owner.boundPort()==42620&&owner.heartbeats()==1);
 owner.cancel();assert(owner.phase()==SyncServicePhase::stopping);
 const auto stopped=std::chrono::steady_clock::now()+2s;
 while(!owner.poll()&&std::chrono::steady_clock::now()<stopped)std::this_thread::sleep_for(1ms);
 assert(!owner.active()&&owner.phase()==SyncServicePhase::stopped&&owner.boundPort()==0);
 assert(owner.start(r,run));owner.shutdown();assert(!owner.active());
}
