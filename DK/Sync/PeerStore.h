#pragma once
#include "TextInbox.h"
#include "../Core/PairingSession.h"
namespace dk::sync {
// Experimental worker-only trust registry and explicit, single-peer text queue.
class PeerStore {
    sqlite3* db_;
    struct Finalize { void operator()(sqlite3_stmt* s) const { sqlite3_finalize(s); } };
    using Stmt=std::unique_ptr<sqlite3_stmt,Finalize>;
    static void check(int rc) { if(rc!=SQLITE_OK) throw std::runtime_error("Peer store SQLite error"); }
    void exec(const char* sql) { check(sqlite3_exec(db_,sql,nullptr,nullptr,nullptr)); }
    Stmt prepare(const char* sql) { sqlite3_stmt* s=nullptr;int rc=sqlite3_prepare_v2(db_,sql,-1,&s,nullptr);Stmt q(s);check(rc);return q; }
    static void bind(Stmt& s,int i,const std::string& v) { check(sqlite3_bind_text(s.get(),i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT)); }
    static void bind(Stmt& s,int i,std::int64_t v) { check(sqlite3_bind_int64(s.get(),i,v)); }
    static bool row(Stmt& s) { int rc=sqlite3_step(s.get());if(rc==SQLITE_ROW)return true;if(rc!=SQLITE_DONE)throw std::runtime_error("Peer store step failed");return false; }
    static bool id(const std::string& v) { return !v.empty()&&v.size()<=128&&v.find('\0')==std::string::npos; }
    static bool pin(const std::string& v) { return core::validPin(v); }
    struct Tx {
        PeerStore& owner;bool committed=false;
        explicit Tx(PeerStore& o):owner(o){owner.exec("BEGIN IMMEDIATE");}
        ~Tx(){if(!committed)sqlite3_exec(owner.db_,"ROLLBACK",nullptr,nullptr,nullptr);}
        void commit(){owner.exec("COMMIT");committed=true;}
    };
public:
    explicit PeerStore(sqlite3* db):db_(db){if(!db_||!sqlite3_get_autocommit(db_))throw std::invalid_argument("Expected idle DB");exec("PRAGMA foreign_keys=ON");}
    // Only the explicit local confirmation path may register trust. Never call from a wire handler.
    bool approve(core::PairingSession& pairing,const core::DeviceIdentity& verified,bool confirmed) {
        auto candidate=pairing.confirm(verified,confirmed,core::PairingSession::Clock::now());
        if(!candidate)return false;
        auto q=prepare("INSERT INTO dk_devices(device_uuid,display_name,public_key_fingerprint,trust_state) VALUES(?1,?2,?3,1) ON CONFLICT DO NOTHING");
        bind(q,1,candidate->device.id);bind(q,2,candidate->name);bind(q,3,candidate->device.pin);row(q);return sqlite3_changes(db_)==1;
    }
    bool trusted(const std::string& peer,const std::string& fingerprint) {
        if(!id(peer)||!pin(fingerprint))return false;
        auto q=prepare("SELECT 1 FROM dk_devices WHERE device_uuid=?1 AND public_key_fingerprint=?2 AND trust_state=1");bind(q,1,peer);bind(q,2,fingerprint);return row(q);
    }
    bool revoke(const std::string& peer) {
        if(!id(peer))return false;
        Tx tx(*this);
        auto q=prepare("UPDATE dk_devices SET trust_state=2 WHERE device_uuid=?1 AND trust_state<>2");bind(q,1,peer);row(q);bool changed=sqlite3_changes(db_)==1;q.reset();
        for(auto sql:{"DELETE FROM dk_sync_outbox WHERE peer_id=?1","DELETE FROM dk_sync_cursors WHERE peer_id=?1"}){auto d=prepare(sql);bind(d,1,peer);row(d);}
        tx.commit();return changed;
    }
    // Caller supplies stable local identity, new event/object UUIDs and explicit per-peer consent.
    // Snapshot bytes, allocate sequence and enqueue atomically. No network or auto-forwarding.
    bool queueText(std::int64_t clip,const std::string& origin,const std::string& peer,const std::string& fingerprint,const std::string& event,const std::string& object,bool approved) {
        if(!approved||!core::validWireId(origin)||origin==peer||!core::validWireId(event)||!core::validWireId(object)||!core::validWireId(peer)||!pin(fingerprint))return false;
        TextInbox reader(db_);Tx tx(*this);
        if(!trusted(peer,fingerprint))return false;
        auto conflict=prepare("SELECT 1 FROM dk_text_inbox WHERE event_uuid=?1 OR object_uuid=?2 UNION ALL SELECT 1 FROM dk_sync_events WHERE event_uuid=?1 OR object_uuid=?2 UNION ALL SELECT 1 FROM dk_clip_metadata WHERE clip_uuid=?2 UNION ALL SELECT 1 FROM dk_tombstones WHERE object_uuid=?2 OR delete_event_uuid=?1 LIMIT 1");
        bind(conflict,1,event);bind(conflict,2,object);if(row(conflict))return false;conflict.reset();
        auto remote=prepare("SELECT 1 FROM dk_clip_metadata WHERE local_clip_id=?1 AND origin_device_id<>?2");bind(remote,1,clip);bind(remote,2,origin);if(row(remote))return false;remote.reset();
        auto bytes=reader.readApprovedText(clip,true);if(bytes.empty())return false;
        auto quota=prepare("SELECT coalesce(sum(length(payload)),0) FROM dk_text_payloads");if(!row(quota)||sqlite3_column_int64(quota.get(),0)>67108864-static_cast<std::int64_t>(bytes.size()))return false;quota.reset();
        auto seq=prepare("SELECT coalesce(max(origin_seq),0) FROM (SELECT origin_seq FROM dk_sync_events WHERE origin_device_id=?1 UNION ALL SELECT origin_seq FROM dk_text_inbox WHERE origin_device_id=?1)");bind(seq,1,origin);if(!row(seq))throw std::runtime_error("Missing sequence");auto last=sqlite3_column_int64(seq.get(),0);seq.reset();if(last==INT64_MAX)throw std::runtime_error("Sequence exhausted");
        auto e=prepare("INSERT INTO dk_sync_events(event_uuid,origin_device_id,origin_seq,object_uuid,event_type,logical_clock) VALUES(?1,?2,?3,?4,4,?3)");bind(e,1,event);bind(e,2,origin);bind(e,3,last+1);bind(e,4,object);row(e);
        auto b=prepare("INSERT INTO dk_text_payloads(event_uuid,payload) VALUES(?1,?2)");bind(b,1,event);check(sqlite3_bind_blob(b.get(),2,bytes.data(),static_cast<int>(bytes.size()),SQLITE_TRANSIENT));row(b);
        auto o=prepare("INSERT INTO dk_sync_outbox(peer_id,event_uuid) VALUES(?1,?2)");bind(o,1,peer);bind(o,2,event);row(o);
        tx.commit();return true;
    }
};
}
