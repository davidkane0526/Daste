#pragma once
#include "../Sync/ProtectedTextInbox.h"
#include "../Adapters/WindowsTextHistory.h"
#include "HistoryCommitted.h"

namespace dk::sync::win {
// LIVE/2 uses a fixed four-byte big-endian length followed by exactly one
// TextV1 frame. Zero length marks an empty sending turn, never an ACK.
// Each turn is sequential and bounded; no concurrent socket writers.
template<class Channel> class AutoTextTurns {
 Channel& channel_;
 sqlite3* sidecar_;
 sqlite3* history_;
 const PayloadProtector& protector_;
 const core::DeviceIdentity& local_;
 const core::DeviceIdentity& peer_;
 const std::shared_ptr<SyncServiceControl>& control_;
 using Deadline=typename Channel::Deadline;
 bool images_;
 std::size_t maxFrame()const noexcept{return (images_?autoImageLimit+64:65536)+wire::header+wire::maxMeta+1;}
 bool readExact(wire::Bytes& dst,std::size_t n,Deadline end){
  dst.clear();dst.reserve(n);
  while(dst.size()<n){
   auto part=channel_.receive(end);
   if(!part||part->empty()||part->size()>n-dst.size())return false;
   dst.insert(dst.end(),part->begin(),part->end());
  }
  return true;
 }
 bool sendFrame(const wire::Bytes& bytes,Deadline end){
  if(bytes.size()>maxFrame()||!channel_.ready())return false;
  wire::Bytes len;wire::put(len,bytes.size(),4);
  if(!channel_.send(len,end))return false;
  auto rest=std::span<const std::uint8_t>(bytes);
  while(!rest.empty()){
   const auto n=(std::min)(rest.size(),std::size_t(1024*1024));
   if(!channel_.send(rest.first(n),end))return false;rest=rest.subspan(n);
  }
  return true;
 }
 std::optional<wire::Bytes> receiveFrame(Deadline end){
  wire::Bytes len,data;
  if(!readExact(len,4,end))return {};
  const auto n=wire::get(len,0,4);if(n>maxFrame())return {};
  if(!readExact(data,static_cast<std::size_t>(n),end))return {};
  return data;
 }
 bool currentSnapshot(const QueuedPayload& item,const ClipboardPayload& payload){
  // Refuse a deleted/edited source record even if an old encrypted queue
  // entry remains. Never use a CRC alone as proof of identical content.
  if(item.localClipId<=0)return false;
  auto q=dk::sqlite_write::prepare(history_,"SELECT CRC FROM Main WHERE lID=? AND bIsGroup=0");
  dk::sqlite_write::integer(q.get(),1,item.localClipId);
  if(sqlite3_step(q.get())!=SQLITE_ROW)return false;
  const auto crc=sqlite3_column_int64(q.get(),0);q.reset();
  const auto current=selectedText(history_,item.localClipId,crc,false,true,images_);
  return current&&*current==payload;
 }
public:
 AutoTextTurns(Channel& channel,sqlite3* sidecar,sqlite3* history,const PayloadProtector& protector,
  const core::DeviceIdentity& local,const core::DeviceIdentity& peer,const std::shared_ptr<SyncServiceControl>& control,bool images=false)
 :channel_(channel),sidecar_(sidecar),history_(history),protector_(protector),local_(local),peer_(peer),control_(control),images_(images){}
 bool sendTurn(Deadline end){
  if(!channel_.ready())return false;
  PayloadOutbox out(sidecar_,protector_);
  const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  constexpr auto scope=PayloadQueueScope::automatic;
  if(!out.recover(peer_,now,true,scope))return false;
  auto item=out.claim(peer_,now,true,{},scope);
  if(!item)return sendFrame({},end);
  if(item->origin!=local_.id)return false;
  auto payload=decodeClip(item->envelope);
  if(!payload||payload->formatCount()!=1)return false;
  const auto* text=payload->find(ClipboardFormatId::unicodeText);
  const auto protocol=text?wire::Protocol::TextV1:wire::Protocol::PayloadV2;
  if(text){
   if(text->encoding!=ClipboardDataEncoding::utf16LittleEndian||text->bytes.size()>65536||!core::validText(text->bytes))return false;
  }else if(!images_||!autoImagePayload(*payload)||!safeHistoryPayload(*payload,decodeHistoryPng)){
   control_->issue.store(SyncIssue::unsupportedFormat);control_->skippedClips.fetch_add(1);return sendFrame({},end);
  }
  if(!currentSnapshot(*item,*payload)){
   control_->issue.store(SyncIssue::sourceChanged);control_->skippedClips.fetch_add(1);return sendFrame({},end);
  }
  wire::Message m{text?wire::Kind::Create:wire::Kind::PayloadCreate,item->event,item->origin,item->object,static_cast<std::uint64_t>(item->sequence),text?text->bytes:item->envelope};
  auto encoded=wire::encode(m,protocol);if(!encoded||!sendFrame(*encoded,end))return false;
  auto reply=receiveFrame(end);if(!reply||reply->empty()||!channel_.ready())return false;
  auto ack=wire::decode(*reply,protocol);if(!ack||!wire::isAck(ack->kind,protocol)||ack->event!=m.event||
      ack->origin!=m.origin||ack->object!=m.object||ack->seq!=m.seq)return false;
  if(ack->stage==wire::AckStage::Quarantined){control_->issue.store(SyncIssue::quarantined);control_->skippedClips.fetch_add(1);return true;}
  if(!wire::finalAck(*ack,m,protocol)||!out.finish(peer_,{m.event,m.origin,m.object,static_cast<std::int64_t>(m.seq),true},true,scope))return false;
  control_->issue.store(SyncIssue::none);control_->sentClips.fetch_add(1);return true;
 }
 bool receiveTurn(Deadline end){
  auto encoded=receiveFrame(end);if(!encoded||!channel_.ready())return false;
  if(encoded->empty())return true;
  if(encoded->size()<wire::header)return false;
  const bool rich=wire::get(*encoded,4,2)==2;
  if(rich&&!images_)return false;
  const auto protocol=rich?wire::Protocol::PayloadV2:wire::Protocol::TextV1;
  const auto m=wire::decode(*encoded,protocol);
  if(!m||!wire::isCreate(m->kind,protocol)||m->origin!=peer_.id)return false;
  if(rich){
   auto payload=decodeClip(m->data);
   if(!payload||!autoImagePayload(*payload)||!safeHistoryPayload(*payload,decodeHistoryPng))return false;
  }else if(m->data.size()>65536)return false;
  ProtectedTextInbox inbox(sidecar_,protector_,protocol);
  if(inbox.receive(*m,peer_,true)==ProtectedReceipt::rejected||!channel_.ready())return false;
  const bool applied=inbox.applyStored(*m,peer_,true,[&](const wire::Message& event,const core::DeviceIdentity& peer){
   if(control_->stop.load())return false;
   const auto result=ReceivedTextHistory(history_,protector_).apply(event,peer,static_cast<std::int64_t>(std::time(nullptr)),true,protocol,decodeHistoryPng);
   if(result==HistoryApplyResult::applied){
    control_->receivedClips.fetch_add(1);dk::historyCommitted();
   }
   return result!=HistoryApplyResult::rejected;
  });
  if(!channel_.ready())return false;
  wire::Message ack{rich?wire::Kind::PayloadAck:wire::Kind::Ack,m->event,m->origin,m->object,m->seq,{},applied?wire::AckStage::Applied:wire::AckStage::Quarantined};
  const auto reply=wire::encode(ack,protocol);return reply&&sendFrame(*reply,end);
 }
};
}
