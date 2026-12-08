#pragma once
#include "ProtectedTextInbox.h"

namespace dk::sync {
// Alpha 125 text-only bridge from the protected DCP1 outbox to the existing
// bounded text wire. A quarantine ACK must never release the sender snapshot.
// Only an explicitly approved durable history commit can generate Applied.
enum class ProtectedExchangeResult { idle, quarantined, rejected, disconnected, applied };
template<class Session> class ProtectedTextExchange {
 sqlite3* db_;
 const PayloadProtector& protector_;
 Session& session_;
 using R=ProtectedExchangeResult;
 using Deadline=typename Session::Deadline;
 R stop(R result){session_.close();return result;}
public:
 ProtectedTextExchange(sqlite3* db,const PayloadProtector& p,Session& session):db_(db),protector_(p),session_(session){}
 R sendNext(std::int64_t now,Deadline deadline,bool approved,const std::string& onlyEvent={}){
  try{
   if(!approved||!session_.ready())return stop(R::rejected);
   const auto peer=session_.peerIdentity();
   PayloadOutbox queue(db_,protector_);
   if(!queue.recover(peer,now,true))return stop(R::rejected);
   auto item=queue.claim(peer,now,true,onlyEvent);if(!item)return R::idle;
   if(item->origin!=session_.localIdentity().id)return stop(R::rejected);
   auto payload=decodeClip(item->envelope);
   if(!payload||payload->formatCount()!=1)return stop(R::rejected);
   const auto* text=payload->find(ClipboardFormatId::unicodeText);
   if(!text||text->encoding!=ClipboardDataEncoding::utf16LittleEndian||!core::validText(text->bytes)||!session_.ready())return stop(R::rejected);
   wire::Message m{wire::Kind::Create,item->event,item->origin,item->object,static_cast<std::uint64_t>(item->sequence),text->bytes};
   if(!session_.send(m,deadline))return stop(R::disconnected);
   auto ack=session_.receive(deadline);if(!ack)return stop(R::disconnected);
   if(!session_.ready()||ack->kind!=wire::Kind::Ack||!ack->data.empty()||ack->event!=m.event||ack->origin!=m.origin||ack->object!=m.object||ack->seq!=m.seq )return stop(R::rejected);
   if(ack->stage==wire::AckStage::Quarantined)return R::quarantined;
   if(!wire::finalAck(*ack,m)||!queue.finish(peer,{m.event,m.origin,m.object,static_cast<std::int64_t>(m.seq),true},true))return stop(R::rejected);
   return R::applied;
  }catch(...){return stop(R::rejected);}
 }
 using Apply=std::function<bool(const wire::Message&,const core::DeviceIdentity&)>;
 R receiveOne(Deadline deadline,bool approved,const Apply& apply={}){
  try{
   if(!approved||!session_.ready())return stop(R::rejected);
   auto m=session_.receive(deadline);if(!m)return stop(R::disconnected);
   if(!session_.ready()||m->kind!=wire::Kind::Create||m->origin!=session_.peerIdentity().id)return stop(R::rejected);
   const auto receipt=ProtectedTextInbox(db_,protector_).receive(*m,session_.peerIdentity(),true);
   if(receipt==ProtectedReceipt::rejected||!session_.ready())return stop(R::rejected);
   const bool applied=apply&&ProtectedTextInbox(db_,protector_).applyStored(*m,session_.peerIdentity(),true,apply);
   if(!session_.ready())return stop(R::rejected);
   wire::Message ack{wire::Kind::Ack,m->event,m->origin,m->object,m->seq,{},applied?wire::AckStage::Applied:wire::AckStage::Quarantined};
   if(!session_.send(ack,deadline))return stop(R::disconnected);
   return applied?R::applied:R::quarantined;
  }catch(...){return stop(R::rejected);}
 }
};
}
