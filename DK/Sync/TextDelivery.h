#pragma once
#include "PeerStore.h"
#include "TextWire.h"
#include <optional>
namespace dk::sync {
// A transport must establish a mutually authenticated, pinned TLS session first.
// No socket ownership. Caller must supply ACK from the authenticated session, never arbitrary wire input.
class TextDelivery {
    sqlite3* db_;
    struct Finalize { void operator()(sqlite3_stmt* s) const { sqlite3_finalize(s); } };
    using Stmt=std::unique_ptr<sqlite3_stmt,Finalize>;
    static void check(int rc) { if(rc!=SQLITE_OK)throw std::runtime_error("Delivery SQLite error"); }
    void exec(const char* sql){check(sqlite3_exec(db_,sql,nullptr,nullptr,nullptr));}
    Stmt prepare(const char* sql){sqlite3_stmt* s=nullptr;int rc=sqlite3_prepare_v2(db_,sql,-1,&s,nullptr);Stmt q(s);check(rc);return q;}
    static void bind(Stmt& s,int i,const std::string& v){check(sqlite3_bind_text(s.get(),i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT));}
    static void bind(Stmt& s,int i,std::int64_t v){check(sqlite3_bind_int64(s.get(),i,v));}
    static bool row(Stmt& s){int rc=sqlite3_step(s.get());if(rc==SQLITE_ROW)return true;if(rc!=SQLITE_DONE)throw std::runtime_error("Delivery step failed");return false;}
    static std::string str(Stmt& s,int i){auto p=sqlite3_column_text(s.get(),i);int n=sqlite3_column_bytes(s.get(),i);if(!p||n<=0||n>128)throw std::runtime_error("Invalid event ID");return {reinterpret_cast<const char*>(p),static_cast<std::size_t>(n)};}
    struct Tx{TextDelivery& o;bool done=false;explicit Tx(TextDelivery& v):o(v){o.exec("BEGIN IMMEDIATE");}~Tx(){if(!done)sqlite3_exec(o.db_,"ROLLBACK",nullptr,nullptr,nullptr);}void commit(){o.exec("COMMIT");done=true;}};
public:
    explicit TextDelivery(sqlite3* db):db_(db){if(!db_||!sqlite3_get_autocommit(db_))throw std::invalid_argument("Expected idle DB");exec("PRAGMA foreign_keys=ON");}
    // The caller MUST recheck authenticated identity and current consent immediately before sending.
    std::optional<TextEvent> claim(const std::string& peer,const std::string& pin,std::int64_t now,bool enabled){
        if(!enabled||now<0||now>INT64_MAX-300000)return {};
        PeerStore trust(db_);Tx tx(*this);if(!trust.trusted(peer,pin))return {};
        auto q=prepare("SELECT e.event_uuid,e.origin_device_id,e.object_uuid,e.origin_seq,p.payload FROM dk_sync_outbox o JOIN dk_sync_events e USING(event_uuid) JOIN dk_text_payloads p USING(event_uuid) WHERE o.peer_id=?1 AND o.retry_at<=?2 AND e.event_type=4 ORDER BY o.retry_at,e.origin_seq LIMIT 1");bind(q,1,peer);bind(q,2,now);if(!row(q))return {};
        int n=sqlite3_column_bytes(q.get(),4);auto p=static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),4));if(!p||n<=0||static_cast<std::size_t>(n)>textLimit)return {};
        TextEvent e{str(q,0),str(q,1),str(q,2),sqlite3_column_int64(q.get(),3),{p,p+n}};q.reset();if(!core::validTextEvent(e))return {};
        auto u=prepare("UPDATE dk_sync_outbox SET retry_at=?3+min(300000,1000*(1 << min(attempts,9))),attempts=min(attempts+1,10) WHERE peer_id=?1 AND event_uuid=?2 AND retry_at<=?3");bind(u,1,peer);bind(u,2,e.id);bind(u,3,now);row(u);if(sqlite3_changes(db_)!=1)return {};tx.commit();return e;
    }
    // Recover after restart or a backward wall-clock jump. Keep normal backoff;
    // only clamp implausibly distant retry timestamps to the maximum delay.
    // No blanket reset of attempts or already scheduled retries on reconnect.
    bool recover(const core::DeviceIdentity& peer,std::int64_t now,bool enabled){
        if(!enabled||!core::validIdentity(peer)||now<0||now>INT64_MAX-300000)return false;
        PeerStore trust(db_);Tx tx(*this);if(!trust.trusted(peer.id,peer.pin))return false;
        auto u=prepare("UPDATE dk_sync_outbox SET retry_at=?2+300000 WHERE peer_id=?1 AND retry_at>?2+300000");
        bind(u,1,peer.id);bind(u,2,now);row(u);tx.commit();return true;
    }
    // Only authenticated, final application ACKs can release snapshots.
    // Match all persisted identity fields in the same transaction as deletion.
    bool finish(const core::DeviceIdentity& peer,const wire::Message& ack,bool enabled){
        if(!enabled||!core::validIdentity(peer)||ack.kind!=wire::Kind::Ack||
           ack.stage!=wire::AckStage::Applied||!ack.data.empty()||!wire::id(ack.event)||
           !wire::id(ack.origin)||!wire::id(ack.object)||!ack.seq||ack.seq>INT64_MAX||
           ack.origin==peer.id)return false;
        PeerStore trust(db_);Tx tx(*this);if(!trust.trusted(peer.id,peer.pin))return false;
        auto d=prepare("DELETE FROM dk_sync_outbox WHERE peer_id=?1 AND event_uuid=?2 AND attempts>0 AND EXISTS(SELECT 1 FROM dk_text_payloads WHERE event_uuid=?2) AND EXISTS(SELECT 1 FROM dk_sync_events WHERE event_uuid=?2 AND origin_device_id=?3 AND object_uuid=?4 AND origin_seq=?5 AND event_type=4)");
        bind(d,1,peer.id);bind(d,2,ack.event);bind(d,3,ack.origin);bind(d,4,ack.object);bind(d,5,static_cast<std::int64_t>(ack.seq));row(d);
        if(sqlite3_changes(db_)!=1)return false;
        auto p=prepare("DELETE FROM dk_text_payloads WHERE event_uuid=?1 AND NOT EXISTS(SELECT 1 FROM dk_sync_outbox WHERE event_uuid=?1)");bind(p,1,ack.event);row(p);tx.commit();return true;
    }
    // After explicit revoke: remove orphan text snapshots, preserve event history/sequence.
    void cleanup(){Tx tx(*this);exec("DELETE FROM dk_text_payloads WHERE NOT EXISTS(SELECT 1 FROM dk_sync_outbox WHERE event_uuid=dk_text_payloads.event_uuid)");tx.commit();}
};
}
