#include "AutomaticSyncEngine.h"
#include "LiveSessionEngine.h"
#include <cassert>
#include <deque>
#include <stdexcept>
using namespace dk;
using namespace dk::sync;
using namespace std::chrono_literals;
struct Authority:SyncAuthorityPort{
 core::DeviceIdentity a{"A",std::string(64,'a')},b{"B",std::string(64,'b')};
 bool allow=true;
 const core::DeviceIdentity& local()const noexcept override{return a;}
 const core::DeviceIdentity& peer()const noexcept override{return b;}
 bool authorized()override{return allow;}
};
struct Channel{
 using Deadline=std::chrono::steady_clock::time_point;
 std::deque<wire::Bytes> incoming;
 std::vector<wire::Bytes> outgoing;
 bool available=true,failSend=false;
 bool ready(){return available;}
 bool start(Deadline){return available;}
 bool send(std::span<const std::uint8_t> b,Deadline){if(!available||failSend)return false;outgoing.emplace_back(b.begin(),b.end());return true;}
 std::optional<wire::Bytes> receive(Deadline){if(!available||incoming.empty())return {};auto b=std::move(incoming.front());incoming.pop_front();return b;}
 void frame(const wire::Bytes& b){wire::Bytes len;wire::put(len,b.size(),4);incoming.push_back(len);if(!b.empty())incoming.push_back(b);}
 void raw(const std::string& s){incoming.emplace_back(s.begin(),s.end());}
};
struct Queue:AutomaticQueuePort{
 std::optional<AutomaticQueueItem> item;
 int finished=0,discarded=0;
 bool fail=false,finishFail=false;
 bool recover(std::int64_t)override{if(fail)throw std::runtime_error("busy");return true;}
 std::optional<AutomaticQueueItem> claim(std::int64_t)override{return item;}
 bool finish(const AutomaticQueueItem& i)override{if(finishFail)return false;assert(item&&i.event==item->event);++finished;item.reset();return true;}
 bool discardMissing(const AutomaticQueueItem&)override{++discarded;item.reset();return true;}
 std::uint64_t pending()override{return item?1:0;}
 bool purge()override{item.reset();return true;}
};
struct History:AutomaticHistoryPort{
 SourceSnapshotState state=SourceSnapshotState::exact;
 ReceiveCommit result=ReceiveCommit::applied;
 bool fail=false,admit=false;int writes=0;
 SourceSnapshotState inspect(const AutomaticQueueItem&,const ClipboardPayload&,bool)override{return state;}
 bool admitImage(const ClipboardPayload&)override{return admit;}
 ReceiveCommit receive(const wire::Message&,wire::Protocol)override{
  if(fail)throw std::runtime_error("disk full");
  if(result==ReceiveCommit::applied)++writes;return result;
 }
};
int main(){
 Authority auth;Queue queue;History history;SyncServiceControl control;
 ClipboardPayload p;assert(p.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
 AutomaticQueueItem item{"event","A","object",1,7,*encodeClip(p)};
 auto end=Channel::Deadline{};
 wire::Message ack{wire::Kind::Ack,"event","A","object",1,{},wire::AckStage::Applied};
 // Lost ACK, quarantined ACK, wrong ACK, local finish failure, then restart.
 queue.item=item;
 {Channel c;AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(!e.sendTurn(end,0)&&queue.pending()==1);}
 {Channel c;auto a=ack;a.stage=wire::AckStage::Quarantined;c.frame(*wire::encode(a));AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(e.sendTurn(end,1)&&queue.pending()==1);}
 {Channel c;auto a=ack;a.object="wrong";c.frame(*wire::encode(a));AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(!e.sendTurn(end,2)&&queue.pending()==1);}
 {Channel c;c.frame(*wire::encode(ack));queue.finishFail=true;AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(!e.sendTurn(end,3)&&queue.pending()==1);queue.finishFail=false;}
 {Channel c;c.frame(*wire::encode(ack));AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(e.sendTurn(end,4)&&queue.pending()==0&&queue.finished==1);}
 queue.item=item;history.state=SourceSnapshotState::changedOrUnavailable;
 {Channel c;AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(e.sendTurn(end,5)&&queue.pending()==1&&queue.discarded==0);}
 history.state=SourceSnapshotState::missing;
 {Channel c;AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(e.sendTurn(end,6)&&queue.pending()==0&&queue.discarded==1);}
 queue.item=item;queue.fail=true;
 {Channel c;AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(!e.sendTurn(end,7)&&queue.pending()==1&&control.issue.load()==SyncIssue::storageError);}
 queue.fail=false;history.state=SourceSnapshotState::exact;
 // A stopped/revoked authority never sends even an idle frame.
 {Channel c;auth.allow=false;AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(!e.sendTurn(end,8)&&c.outgoing.empty());auth.allow=true;}
 {Channel c;control.cancel();AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(!e.sendTurn(end,8)&&c.outgoing.empty());control.stop.store(false);}
 wire::Message inbound{wire::Kind::Create,"incoming","B","remote-object",2,{66,0,0,0}};
 // Database failure sends no ACK; quarantine is non-final; committed replay
 // returns final ACK without duplicating history after an ACK loss.
 {Channel c;c.frame(*wire::encode(inbound));history.fail=true;AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(!e.receiveTurn(end)&&c.outgoing.empty());history.fail=false;}
 {Channel c;c.frame(*wire::encode(inbound));history.result=ReceiveCommit::quarantined;AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(e.receiveTurn(end)&&!wire::finalAck(*wire::decode(c.outgoing.back()),inbound));}
 {Channel c;c.frame(*wire::encode(inbound));c.failSend=true;history.result=ReceiveCommit::applied;AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(!e.receiveTurn(end)&&history.writes==1);}
 {Channel c;c.frame(*wire::encode(inbound));history.result=ReceiveCommit::replay;AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(e.receiveTurn(end)&&wire::finalAck(*wire::decode(c.outgoing.back()),inbound)&&history.writes==1);}
 ClipboardPayload rich=p;std::string rtf="{\\rtf1\\ansi\\b A}";
 assert(rich.addCopy(ClipboardFormatId::richText,reinterpret_cast<const std::uint8_t*>(rtf.data()),rtf.size())==ClipboardPayloadStatus::ok);
 auto envelope=*encodeClip(rich);
 auto richInbound=wire::Message{wire::Kind::PayloadCreate,"rich","B","obj",3,envelope};
 history.admit=true;history.result=ReceiveCommit::applied;
 {Channel c;c.frame(*wire::encode(richInbound,wire::Protocol::PayloadV2));AutomaticSyncEngine e(c,auth,queue,history,control,true);assert(!e.receiveTurn(end));}
 {Channel c;c.frame(*wire::encode(richInbound,wire::Protocol::PayloadV2));AutomaticSyncEngine e(c,auth,queue,history,control,true,true);assert(e.receiveTurn(end)&&wire::finalAck(*wire::decode(c.outgoing.back(),wire::Protocol::PayloadV2),richInbound,wire::Protocol::PayloadV2));}
 auto richItem=item;richItem.envelope=envelope;queue.item=richItem;
 {Channel c;c.frame(*wire::encode(ack));AutomaticSyncEngine e(c,auth,queue,history,control,false);assert(e.sendTurn(end,9)&&queue.pending()==0);auto sent=wire::decode(c.outgoing.back());assert(sent&&sent->kind==wire::Kind::Create&&sent->data==p.find(ClipboardFormatId::unicodeText)->bytes);}
 queue.item=richItem;
 {Channel c;auto a=ack;a.kind=wire::Kind::PayloadAck;c.frame(*wire::encode(a,wire::Protocol::PayloadV2));AutomaticSyncEngine e(c,auth,queue,history,control,true,true);assert(e.sendTurn(end,10)&&queue.pending()==0);auto sent=wire::decode(c.outgoing.back(),wire::Protocol::PayloadV2);assert(sent&&sent->data==envelope);}
 assert(liveContext(LiveProtocol::textImageRich,false,auth.a,auth.b)=="DASTE-LIVE/4 A B ");
 // A failed handshake is not a delivered clip or a transport interruption
 // after verification. One fresh heartbeat clears the previous link fault.
 {Channel c;SyncServiceControl x;AutomaticSyncEngine e(c,auth,queue,history,x,false);ReconnectBackoff backoff;
  auto run=[&](bool keepGoing){runLiveSession(c,e,auth,x,backoff,LiveProtocol::connectivity,false,[]{},[&](auto){return keepGoing;});};
  c.available=false;run(false);assert(x.fault.load()==SyncFault::handshake&&!x.heartbeats.load());
  c.available=true;const auto live=liveContext(LiveProtocol::connectivity,false,auth.a,auth.b);
  c.raw(live+"PONG 1");run(true);assert(x.fault.load()==SyncFault::transport&&x.heartbeats.load()==1);
  c.raw(live+"PONG 1");run(false);assert(x.fault.load()==SyncFault::none&&x.heartbeats.load()==2);
  x.reconnect.store(true);run(true);assert(x.heartbeats.load()==2&&!x.sentClips.load()&&!x.receivedClips.load());
 }
 const auto ctx=liveContext(LiveProtocol::text,false,auth.a,auth.b);
 assert(ctx=="DASTE-LIVE/2 A B "&&ctx==liveContext(LiveProtocol::text,true,auth.b,auth.a));
 {Channel c;c.raw(ctx+"PONG 1");assert(liveHeartbeat(c,false,ctx,1,end)&&c.outgoing.size()==2);}
 {Channel c;c.raw("DASTE-LIVE/3 A B PONG 1");assert(!liveHeartbeat(c,false,ctx,1,end));}
 {Channel c;c.raw(ctx+"PONG 1");queue.fail=true;AutomaticSyncEngine e(c,auth,queue,history,control,false);ReconnectBackoff backoff;assert(backoff.failed()==500ms);
  runLiveSession(c,e,auth,control,backoff,LiveProtocol::text,false,[]{},[](auto){return false;});
  assert(backoff.failed()==1000ms); // failed storage turn did not reset backoff
 }
}
