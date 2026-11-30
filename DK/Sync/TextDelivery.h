#pragma once
#include "PeerStore.h"
#include <optional>
namespace dk::sync {
// A transport must establish a mutually authenticated, pinned TLS session first.
// This module does not create a session, send packets or validate an ACK on the wire.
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
        TextEvent e{str(q,0),str(q,1),str(q,2),sqlite3_column_int64(q.get(),3),{p,p+n}};q.reset();if(!validUnicode(e.bytes))return {};
        auto u=prepare("UPDATE dk_sync_outbox SET retry_at=?3+min(300000,1000*(1 << min(attempts,9))),attempts=min(attempts+1,10) WHERE peer_id=?1 AND event_uuid=?2 AND retry_at<=?3");bind(u,1,peer);bind(u,2,e.id);bind(u,3,now);row(u);if(sqlite3_changes(db_)!=1)return {};tx.commit();return e;
    }
    // Only invoke after a verified final-application ACK, not an inbox receipt.
    bool finish(const std::string& peer,const std::string& pin,const std::string& event,bool applied){
        if(!applied||event.empty()||event.size()>128||event.find('\0')!=std::string::npos)return false;
        PeerStore trust(db_);Tx tx(*this);if(!trust.trusted(peer,pin))return false;
        auto d=prepare("DELETE FROM dk_sync_outbox WHERE peer_id=?1 AND event_uuid=?2 AND attempts>0 AND EXISTS(SELECT 1 FROM dk_text_payloads WHERE event_uuid=?2)");bind(d,1,peer);bind(d,2,event);row(d);if(sqlite3_changes(db_)!=1)return false;
        auto p=prepare("DELETE FROM dk_text_payloads WHERE event_uuid=?1 AND NOT EXISTS(SELECT 1 FROM dk_sync_outbox WHERE event_uuid=?1)");bind(p,1,event);row(p);tx.commit();return true;
    }
    // After explicit revoke: remove orphan text snapshots, preserve event history/sequence.
    void cleanup(){Tx tx(*this);exec("DELETE FROM dk_text_payloads WHERE NOT EXISTS(SELECT 1 FROM dk_sync_outbox WHERE event_uuid=dk_text_payloads.event_uuid)");tx.commit();}
};
}
