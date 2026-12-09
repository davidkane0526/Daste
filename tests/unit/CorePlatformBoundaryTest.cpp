#include "CaptureMailbox.h"
#include "CaptureQueuePump.h"
#include "PersistentSyncEngine.h"
#include <cassert>
using namespace dk;using namespace dk::sync;
struct Authority:SyncAuthorityPort{
 core::DeviceIdentity a{"A",std::string(64,'a')},b{"B",std::string(64,'b')};
 bool allowed=true;
 const core::DeviceIdentity& local()const noexcept override{return a;}
 const core::DeviceIdentity& peer()const noexcept override{return b;}
 bool authorized()override{return allowed;}
};
struct Store:AutomaticQueuePort,AutomaticHistoryPort,CaptureStoragePort{
 int enqueued=0,purged=0;bool refuse=false;
 bool recover(std::int64_t)override{return true;}
 std::optional<AutomaticQueueItem> claim(std::int64_t)override{return {};}
 bool finish(const AutomaticQueueItem&)override{return false;}
 bool discardMissing(const AutomaticQueueItem&)override{return false;}
 std::uint64_t pending()override{return enqueued;}
 bool purge()override{++purged;enqueued=0;return true;}
 SourceSnapshotState inspect(const AutomaticQueueItem&,const ClipboardPayload&,bool)override{return SourceSnapshotState::changedOrUnavailable;}
 bool admitImage(const ClipboardPayload&)override{return false;}
 ReceiveCommit receive(const wire::Message&,wire::Protocol)override{return ReceiveCommit::rejected;}
 std::optional<ClipboardPayload> committedSnapshot(const AutoCaptureItem& item)override{if(refuse)return {};return item.payload;}
 bool enqueueCaptured(const AutoCaptureItem& item,const ClipboardPayload&,const core::DeviceIdentity&)override{assert(!item.targets.empty());++enqueued;return true;}
};
struct Network:SyncConnectionPort{
 SyncServiceControl& control;int connects=0,accepts=0,listens=0;
 explicit Network(SyncServiceControl& c):control(c){}
 std::optional<std::uint16_t> ensureListener(const RuntimeEndpoint&)override{++listens;return 42620;}
 std::unique_ptr<AuthenticatedChannelPort> accept(Deadline)override{++accepts;control.cancel();return {};}
 std::unique_ptr<AuthenticatedChannelPort> connect(const RuntimeEndpoint&,Deadline)override{++connects;control.cancel();return {};}
};
int main(){
 CaptureMailbox mailbox;Authority auth;Store store;SyncServiceControl control;
 CapturePolicy policy{{"app:editor","app:notes"},{"app:notes"},false};
 auto stop=std::make_shared<std::atomic_bool>(false);
 auto lease=mailbox.begin("opaque-profile",stop,policy,auth.b,"physical-scope");assert(lease);
 ClipboardPayload p;assert(p.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
 auto ticket=mailbox.epoch();CaptureSource editor{"app:editor"};
 assert(mailbox.allows(ticket,editor,p));
 assert(!mailbox.allows(ticket,{"app:notes"},p)&&!mailbox.allows(ticket,{"app:editor",true,true},p));
 assert(!mailbox.allows(ticket,{"",false,true},p)&&!mailbox.allows(ticket,{"app:editor",false,false},p));
 assert(!mailbox.submit(ticket,"another-profile",1,2,editor,p));
 assert(mailbox.submit(ticket,"opaque-profile",1,2,editor,p));
 CaptureQueuePump pump(mailbox,lease,store,store,auth,control,true);pump();assert(store.enqueued==1);
 assert(mailbox.submit(ticket,"opaque-profile",2,3,editor,p));store.refuse=true;pump();assert(store.enqueued==1);store.refuse=false;
 assert(mailbox.submit(ticket,"opaque-profile",3,4,editor,p));mailbox.invalidatePending();control.purgeAutomatic.store(true);pump();assert(store.purged==1&&store.enqueued==0);
 assert(!mailbox.submit(ticket,"opaque-profile",4,5,editor,p));
 Network network(control);RuntimeSyncPlan plan{{"127.0.0.1",42620,PeerConnectionRole::connect},LiveProtocol::text};
 assert(runPersistentSync(plan,network,auth,store,store,control,[]{ }).phase==SyncServicePhase::stopped&&network.connects==1);
 control.stop.store(false);plan.endpoint.role=PeerConnectionRole::listen;
 assert(runPersistentSync(plan,network,auth,store,store,control,[]{ }).phase==SyncServicePhase::stopped&&network.listens==1&&network.accepts==1&&control.boundPort.load()==0);
 control.stop.store(false);auth.allowed=false;
 assert(runPersistentSync(plan,network,auth,store,store,control,[]{ }).phase==SyncServicePhase::denied&&network.listens==1);
 mailbox.end(lease);
}
