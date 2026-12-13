#pragma once
#include "SyncWorkerPorts.h"
#include "LiveFramePort.h"
#include <chrono>

namespace dk::sync {
// Platform-neutral LIVE/2 and LIVE/3 application turns. The channel is
// already mutually pinned/authenticated; ports enforce storage durability.
template<class Channel> class AutomaticSyncEngine {
 Channel& channel_;
 SyncAuthorityPort& authority_;
 AutomaticQueuePort& queue_;
 AutomaticHistoryPort& history_;
 SyncServiceControl& control_;
 bool images_,richText_;
 using Deadline=typename Channel::Deadline;
 std::size_t maxFrame()const noexcept{return (images_?autoImageLimit+64:65536)+wire::header+wire::maxMeta+1;}
 bool ready(){return !control_.stop.load()&&authority_.authorized()&&channel_.ready();}
 bool sendFrame(const wire::Bytes& bytes,Deadline end){return ready()&&LiveFramePort<Channel>(channel_,maxFrame()).send(bytes,end);}
 std::optional<wire::Bytes> receiveFrame(Deadline end){if(!ready())return {};return LiveFramePort<Channel>(channel_,maxFrame()).receive(end);}
 bool skipped(SyncIssue issue,Deadline end){control_.issue.store(issue);control_.skippedClips.fetch_add(1);return sendFrame({},end);}
public:
 AutomaticSyncEngine(Channel& channel,SyncAuthorityPort& authority,AutomaticQueuePort& queue,AutomaticHistoryPort& history,SyncServiceControl& control,bool images,bool richText=false)
 :channel_(channel),authority_(authority),queue_(queue),history_(history),control_(control),images_(images),richText_(images&&richText){}
 bool sendTurn(Deadline end,std::int64_t now){
  try{
   if(!ready()||!queue_.recover(now))return false;
   auto item=queue_.claim(now);
   if(!item)return sendFrame({},end);
   if(item->origin!=authority_.local().id||item->sequence<=0)return false;
   auto payload=decodeClip(item->envelope);
   if(!payload)return false;
   const bool rich=autoRichTextPayload(*payload);
   // One event is shared by all peers; transmit rich companions only to an
   // explicitly authorized LIVE/4 peer. Other peers receive Unicode only.
   const auto* text=(payload->formatCount()==1||(rich&&!richText_))?payload->find(ClipboardFormatId::unicodeText):nullptr;
   const auto protocol=text?wire::Protocol::TextV1:wire::Protocol::PayloadV2;
   if(text){
    if(text->encoding!=ClipboardDataEncoding::utf16LittleEndian||text->bytes.size()>65536||!core::validText(text->bytes)||containsInvitationSecret(text->bytes))return false;
   }else if(!images_||!(autoImagePayload(*payload)||(richText_&&rich))||!history_.admitImage(*payload))
    return skipped(SyncIssue::unsupportedFormat,end);
   const auto source=history_.inspect(*item,*payload,images_||rich);
   if(source!=SourceSnapshotState::exact){
    if(source==SourceSnapshotState::missing&&ready())queue_.discardMissing(*item);
    return skipped(SyncIssue::sourceChanged,end);
   }
   wire::Message m{text?wire::Kind::Create:wire::Kind::PayloadCreate,item->event,item->origin,item->object,static_cast<std::uint64_t>(item->sequence),text?text->bytes:item->envelope};
   auto encoded=wire::encode(m,protocol);if(!encoded||!sendFrame(*encoded,end))return false;
   auto reply=receiveFrame(end);if(!reply||reply->empty()||!ready())return false;
   auto ack=wire::decode(*reply,protocol);
   if(!ack||!wire::isAck(ack->kind,protocol)||ack->event!=m.event||ack->origin!=m.origin||ack->object!=m.object||ack->seq!=m.seq)return false;
   if(ack->stage==wire::AckStage::Quarantined){control_.issue.store(SyncIssue::quarantined);control_.skippedClips.fetch_add(1);return true;}
   if(!wire::finalAck(*ack,m,protocol)||!ready()||!queue_.finish(*item))return false;
   control_.issue.store(SyncIssue::none);control_.sentClips.fetch_add(1);return true;
  }catch(...){control_.issue.store(SyncIssue::storageError);return false;}
 }
 bool receiveTurn(Deadline end){
  try{
   auto encoded=receiveFrame(end);if(!encoded||!ready())return false;
   if(encoded->empty())return true;
   if(encoded->size()<wire::header)return false;
   const bool rich=wire::get(*encoded,4,2)==2;
   if(rich&&!images_)return false;
   const auto protocol=rich?wire::Protocol::PayloadV2:wire::Protocol::TextV1;
   const auto m=wire::decode(*encoded,protocol);
   if(!m||!wire::isCreate(m->kind,protocol)||m->origin!=authority_.peer().id)return false;
   if(rich){
    auto payload=decodeClip(m->data);
    if(!payload||!(autoImagePayload(*payload)||(richText_&&autoRichTextPayload(*payload)))||!history_.admitImage(*payload))return false;
   }else if(m->data.size()>65536)return false;
   if(!ready())return false;
   const auto result=history_.receive(*m,protocol);
   if(result==ReceiveCommit::rejected)return false;
   if(result==ReceiveCommit::applied)control_.receivedClips.fetch_add(1);
   if(!ready())return false;
   const bool durable=result==ReceiveCommit::applied||result==ReceiveCommit::replay;
   wire::Message ack{rich?wire::Kind::PayloadAck:wire::Kind::Ack,m->event,m->origin,m->object,m->seq,{},durable?wire::AckStage::Applied:wire::AckStage::Quarantined};
   const auto reply=wire::encode(ack,protocol);return reply&&sendFrame(*reply,end);
  }catch(...){control_.issue.store(SyncIssue::storageError);return false;}
 }
};
}
