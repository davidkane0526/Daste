#pragma once
#include "AutomaticSyncEngine.h"
#include "CaptureQueuePump.h"
#include "WindowsPeerConnectionJob.h"
#include "../Sync/ProtectedTextInbox.h"
#include "../Adapters/WindowsTextHistory.h"
#include "HistoryCommitted.h"
#include <ctime>

namespace dk::sync::win {
// Adapter owns no handles; lifetime is the single Windows worker.
class WindowsAutomaticPorts final:public AutomaticQueuePort,public AutomaticHistoryPort,public CaptureStoragePort {
 sqlite3* sidecar_;
 sqlite3* history_;
 const PayloadProtector& protector_;
 const core::DeviceIdentity& peer_;
 SyncServiceControl& control_;
 static QueuedPayload stored(const AutomaticQueueItem& item){
  return {item.event,item.origin,item.object,item.sequence,{},item.localClipId};
 }
public:
 WindowsAutomaticPorts(sqlite3* sidecar,sqlite3* history,const PayloadProtector& protector,const core::DeviceIdentity& peer,SyncServiceControl& control)
 :sidecar_(sidecar),history_(history),protector_(protector),peer_(peer),control_(control){}
 bool recover(std::int64_t now)override{return PayloadOutbox(sidecar_,protector_).recover(peer_,now,true,PayloadQueueScope::automatic);}
 std::optional<AutomaticQueueItem> claim(std::int64_t now)override{
  auto item=PayloadOutbox(sidecar_,protector_).claim(peer_,now,true,{},PayloadQueueScope::automatic);
  if(!item)return {};
  return AutomaticQueueItem{item->event,item->origin,item->object,item->sequence,item->localClipId,std::move(item->envelope)};
 }
 bool finish(const AutomaticQueueItem& item)override{
  return PayloadOutbox(sidecar_,protector_).finish(peer_,{item.event,item.origin,item.object,item.sequence,true},true,PayloadQueueScope::automatic);
 }
 bool discardMissing(const AutomaticQueueItem& item)override{return PayloadOutbox(sidecar_,protector_).discardAutomatic(peer_,stored(item));}
 std::uint64_t pending()override{return static_cast<std::uint64_t>(PayloadOutbox(sidecar_,protector_).pendingAutomatic(peer_));}
 bool purge()override{return PayloadOutbox(sidecar_,protector_).purgeAutomatic(peer_);}
 SourceSnapshotState inspect(const AutomaticQueueItem& item,const ClipboardPayload& payload,bool images)override{
  using S=SourceSnapshotState;
  if(!history_||item.localClipId<=0)return S::changedOrUnavailable;
  auto q=dk::sqlite_write::prepare(history_,"SELECT CRC,bIsGroup FROM Main WHERE lID=?");
  dk::sqlite_write::integer(q.get(),1,item.localClipId);
  const auto rc=sqlite3_step(q.get());
  if(rc==SQLITE_DONE)return S::missing;
  if(rc!=SQLITE_ROW||sqlite3_column_int(q.get(),1)!=0)return S::changedOrUnavailable;
  const auto crc=sqlite3_column_int64(q.get(),0);q.reset();
  const auto current=selectedText(history_,item.localClipId,crc,false,true,images);
  return current&&*current==payload?S::exact:S::changedOrUnavailable;
 }
 std::optional<ClipboardPayload> committedSnapshot(const AutoCaptureItem& item)override{
  if(!history_)return {};
  return selectedText(history_,item.id,item.crc,false,true,autoImagePayload(item.payload));
 }
 bool enqueueCaptured(const AutoCaptureItem& item,const ClipboardPayload& payload,const core::DeviceIdentity& local)override{
  if(control_.stop.load()||item.targets.empty())return false;
  auto targets=item.targets;
  targets.erase(std::remove_if(targets.begin(),targets.end(),[&](const core::DeviceIdentity& p){return !currentProbeTrust(sidecar_,local,p);}),targets.end());
  if(targets.empty())return false;
  const auto event=randomId(),object=randomId();if(!event||!object)return false;
  return PayloadOutbox(sidecar_,protector_).enqueueToPeers(*event,local.id,*object,item.id,targets,payload,true,true,true,PayloadQueueScope::automatic);
 }
 bool admitImage(const ClipboardPayload& p)override{return safeHistoryPayload(p,decodeHistoryPng);}
 ReceiveCommit receive(const wire::Message& m,wire::Protocol protocol)override{
  if(!history_||control_.stop.load())return ReceiveCommit::rejected;
  ProtectedTextInbox inbox(sidecar_,protector_,protocol);
  if(inbox.receive(m,peer_,true)==ProtectedReceipt::rejected)return ReceiveCommit::rejected;
  HistoryApplyResult result=HistoryApplyResult::rejected;
  const bool applied=inbox.applyStored(m,peer_,true,[&](const wire::Message& event,const core::DeviceIdentity& peer){
   if(control_.stop.load())return false;
   result=ReceivedTextHistory(history_,protector_).apply(event,peer,static_cast<std::int64_t>(std::time(nullptr)),true,protocol,decodeHistoryPng);
   if(result==HistoryApplyResult::applied)dk::historyCommitted();
   return result!=HistoryApplyResult::rejected;
  });
  if(!applied)return ReceiveCommit::quarantined;
  return result==HistoryApplyResult::applied?ReceiveCommit::applied:ReceiveCommit::replay;
 }
};
}
