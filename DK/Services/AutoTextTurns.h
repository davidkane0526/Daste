#pragma once
#include "AutomaticSyncEngine.h"
#include "CaptureQueuePump.h"
#include "WindowsPeerConnectionJob.h"
#include "../Sync/ProtectedTextInbox.h"
#include "SyncHistoryStore.h"
#include "HistoryCommitted.h"
#include <ctime>

namespace dk::sync::win {
// Adapter owns no handles; lifetime is the single Windows worker.
class WindowsAutomaticPorts final:public AutomaticQueuePort,public AutomaticHistoryPort,public CaptureStoragePort {
 sqlite3* sidecar_;
 ISyncHistoryStore* history_;
 const PayloadProtector& protector_;
 const core::DeviceIdentity& peer_;
 SyncServiceControl& control_;
 static QueuedPayload stored(const AutomaticQueueItem& item){
  return {item.event,item.origin,item.object,item.sequence,{},item.localClipId};
 }
public:
 WindowsAutomaticPorts(sqlite3* sidecar,ISyncHistoryStore* history,const PayloadProtector& protector,const core::DeviceIdentity& peer,SyncServiceControl& control)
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
  return history_?history_->inspect(item.localClipId,payload,images):SourceSnapshotState::changedOrUnavailable;
 }
 std::optional<ClipboardPayload> committedSnapshot(const AutoCaptureItem& item)override{
  return history_?history_->select(item.id,item.crc,autoRichTextPayload(item.payload)?HistorySelection::automaticRich:HistorySelection::automatic,autoImagePayload(item.payload)||autoRichTextPayload(item.payload)):std::nullopt;
 }
 bool enqueueCaptured(const AutoCaptureItem& item,const ClipboardPayload& payload,const core::DeviceIdentity& local)override{
  if(control_.stop.load()||item.targets.empty())return false;
  auto targets=item.targets;
  targets.erase(std::remove_if(targets.begin(),targets.end(),[&](const core::DeviceIdentity& p){return !currentProbeTrust(sidecar_,local,p);}),targets.end());
  if(targets.empty())return false;
  const auto event=randomId(),object=randomId();if(!event||!object)return false;
  return PayloadOutbox(sidecar_,protector_).enqueueToPeers(*event,local.id,*object,item.id,targets,payload,true,true,true,PayloadQueueScope::automatic);
 }
 bool admitImage(const ClipboardPayload& p)override{return history_&&history_->admit(p);}
 ReceiveCommit receive(const wire::Message& m,wire::Protocol protocol)override{
  if(!history_||control_.stop.load())return ReceiveCommit::rejected;
  ProtectedTextInbox inbox(sidecar_,protector_,protocol);
  if(inbox.receive(m,peer_,true)==ProtectedReceipt::rejected)return ReceiveCommit::rejected;
  HistoryApplyResult result=HistoryApplyResult::rejected;
  const bool applied=inbox.applyStored(m,peer_,true,[&](const wire::Message& event,const core::DeviceIdentity& peer){
   if(control_.stop.load())return false;
   result=history_->apply(event,peer,static_cast<std::int64_t>(std::time(nullptr)),true,protocol);
   if(result==HistoryApplyResult::applied)dk::historyCommitted();
   return result!=HistoryApplyResult::rejected;
  });
  if(!applied)return ReceiveCommit::quarantined;
  return result==HistoryApplyResult::applied?ReceiveCommit::applied:ReceiveCommit::replay;
 }
};
}
