#pragma once
#include "TextDelivery.h"
#include "OfflineTextImport.h"
#include <functional>

namespace dk::sync {
// Experimental worker-owned adapter for a backed-up OFFLINE copy only.
// Session contract: pinned mutually authenticated transport, ready() checks
// authentication and live consent/trust, identities are bound to that session.
// Each exchange has exactly one sender and receiver; no simultaneous sends,
// background scheduler, auto-forwarding, or live clipboard access.
enum class ExchangeResult { Idle, Deferred, Applied, Rejected, Disconnected };
template<class Session> class OfflineSyncExchange {
    sqlite3* db_;
    Session& session_;
    using Deadline=typename Session::Deadline;
    bool allowed(){
        return session_.ready()&&PeerStore(db_).trusted(session_.peerIdentity().id,session_.peerIdentity().pin);
    }
    ExchangeResult stop(ExchangeResult result){session_.close();return result;}
public:
    using Approve=std::function<bool(const core::TextEvent&)>;
    OfflineSyncExchange(sqlite3* offlineDb,Session& session):db_(offlineDb),session_(session){
        if(!db_||!sqlite3_get_autocommit(db_))throw std::invalid_argument("Expected idle offline DB");
    }
    ExchangeResult sendNext(std::int64_t retryEpochMs,Deadline deadline){
        try{
            if(!allowed())return stop(ExchangeResult::Rejected);
            const auto peer=session_.peerIdentity();
            TextDelivery delivery(db_);
            if(!delivery.recover(peer,retryEpochMs,true))return stop(ExchangeResult::Rejected);
            auto event=delivery.claim(peer.id,peer.pin,retryEpochMs,true);
            if(!event)return ExchangeResult::Idle;
            if(event->origin!=session_.localIdentity().id||!allowed())return stop(ExchangeResult::Rejected);
            wire::Message message{wire::Kind::Create,event->id,event->origin,event->object,static_cast<std::uint64_t>(event->seq),std::move(event->bytes)};
            if(!session_.send(message,deadline))return stop(ExchangeResult::Disconnected);
            auto ack=session_.receive(deadline);
            if(!ack)return stop(ExchangeResult::Disconnected);
            if(!allowed()||ack->kind!=wire::Kind::Ack||!ack->data.empty()||
               ack->event!=message.event||ack->origin!=message.origin||
               ack->object!=message.object||ack->seq!=message.seq)return stop(ExchangeResult::Rejected);
            if(ack->stage==wire::AckStage::Quarantined)return ExchangeResult::Deferred;
            if(!wire::finalAck(*ack,message)||!delivery.finish(peer,*ack,true))return stop(ExchangeResult::Rejected);
            return ExchangeResult::Applied;
        }catch(...){return stop(ExchangeResult::Rejected);}
    }
    ExchangeResult receiveOne(std::int64_t clipEpochSeconds,Deadline deadline,const Approve& approve){
        try{
            if(clipEpochSeconds<=0||!allowed())return stop(ExchangeResult::Rejected);
            auto message=session_.receive(deadline);
            if(!message)return stop(ExchangeResult::Disconnected);
            const auto peer=session_.peerIdentity();
            if(!allowed()||message->kind!=wire::Kind::Create||message->origin!=peer.id||
               !message->seq||message->seq>INT64_MAX)return stop(ExchangeResult::Rejected);
            TextEvent event{message->event,message->origin,message->object,static_cast<std::int64_t>(message->seq),std::move(message->data)};
            auto receipt=TextInbox(db_).receive(event,peer.id,peer.pin,true);
            if(receipt!=Receipt::Stored&&receipt!=Receipt::Duplicate)return stop(ExchangeResult::Rejected);
            OfflineTextImport importer(db_);
            bool applied=importer.alreadyApplied(event,peer,allowed());
            if(!applied&&allowed()&&approve&&approve(event)){
                if(!allowed())return stop(ExchangeResult::Rejected);
                auto result=importer.apply(event,peer.id,peer.pin,clipEpochSeconds,true);
                if(result==ApplyResult::Rejected)return stop(ExchangeResult::Rejected);
                applied=true;
            }
            if(!allowed())return stop(ExchangeResult::Rejected);
            wire::Message ack{wire::Kind::Ack,event.id,event.origin,event.object,static_cast<std::uint64_t>(event.seq),{},applied?wire::AckStage::Applied:wire::AckStage::Quarantined};
            if(!session_.send(ack,deadline))return stop(ExchangeResult::Disconnected);
            return applied?ExchangeResult::Applied:ExchangeResult::Deferred;
        }catch(...){return stop(ExchangeResult::Rejected);}
    }
};
}
