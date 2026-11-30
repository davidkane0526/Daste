#pragma once
#include <sqlite3.h>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
namespace dk::sync {
struct Event { std::string id, origin, object; std::int64_t seq, clock; int type; };
struct PendingEvent { Event event; int attempts; };
// Single worker-owned connection, existing v1 schema. No transport or clipboard payloads.
class Outbox {
    sqlite3* db_;
    struct Finalize { void operator()(sqlite3_stmt* p) const { sqlite3_finalize(p); } };
    using Stmt=std::unique_ptr<sqlite3_stmt,Finalize>;
    void check(int rc) { if(rc!=SQLITE_OK) throw std::runtime_error("Outbox SQLite error"); }
    void exec(const char* sql) { check(sqlite3_exec(db_,sql,nullptr,nullptr,nullptr)); }
    Stmt prepare(const char* sql) {
        sqlite3_stmt* raw=nullptr; int rc=sqlite3_prepare_v2(db_,sql,-1,&raw,nullptr);
        Stmt s(raw); check(rc); return s;
    }
    void bind(Stmt& s,int i,const std::string& v) { check(sqlite3_bind_text(s.get(),i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT)); }
    void bind(Stmt& s,int i,std::int64_t v) { check(sqlite3_bind_int64(s.get(),i,v)); }
    bool row(Stmt& s) { int rc=sqlite3_step(s.get()); if(rc==SQLITE_ROW) return true; if(rc!=SQLITE_DONE) throw std::runtime_error("Outbox step failed"); return false; }
    static std::string str(Stmt& s,int i) { auto p=sqlite3_column_text(s.get(),i); if(!p) throw std::runtime_error("Missing event field"); return {reinterpret_cast<const char*>(p),static_cast<std::size_t>(sqlite3_column_bytes(s.get(),i))}; }
    static std::int64_t num(Stmt& s,int i) { return sqlite3_column_int64(s.get(),i); }
    static void id(const std::string& s) { if(s.empty()||s.size()>128||s.find('\0')!=std::string::npos) throw std::invalid_argument("Invalid ID"); }
public:
    explicit Outbox(sqlite3* db):db_(db) { if(!db_||!sqlite3_get_autocommit(db_)) throw std::invalid_argument("Expected idle database"); exec("PRAGMA foreign_keys=ON"); }
    Outbox(const Outbox&)=delete;
    // allowed must come from explicit local consent and privacy gate; false never writes.
    bool enqueue(const Event& e,bool allowed) {
        if(!allowed) return false;
        id(e.id); id(e.origin); id(e.object);
        if(e.seq<=0||e.clock<=0||e.type!=4) throw std::invalid_argument("Only create events supported");
        exec("BEGIN IMMEDIATE");
        try {
            auto s=prepare("INSERT INTO dk_sync_events(event_uuid,origin_device_id,origin_seq,object_uuid,event_type,logical_clock) VALUES(?1,?2,?3,?4,?5,?6) ON CONFLICT(event_uuid) DO NOTHING");
            bind(s,1,e.id);bind(s,2,e.origin);bind(s,3,e.seq);bind(s,4,e.object);bind(s,5,e.type);bind(s,6,e.clock);row(s);
            bool inserted=sqlite3_changes(db_)==1;
            if(!inserted) {
                auto q=prepare("SELECT origin_device_id,origin_seq,object_uuid,event_type,logical_clock FROM dk_sync_events WHERE event_uuid=?1");bind(q,1,e.id);
                if(!row(q)||str(q,0)!=e.origin||num(q,1)!=e.seq||str(q,2)!=e.object||num(q,3)!=e.type||num(q,4)!=e.clock) throw std::runtime_error("Event ID collision");
            } else {
                auto q=prepare("INSERT INTO dk_sync_outbox(peer_id,event_uuid) SELECT device_uuid,?1 FROM dk_devices WHERE trust_state=1 AND device_uuid<>?2");bind(q,1,e.id);bind(q,2,e.origin);row(q);
            }
            exec("COMMIT");return inserted;
        } catch(...) { sqlite3_exec(db_,"ROLLBACK",nullptr,nullptr,nullptr);throw; }
    }
    std::vector<PendingEvent> due(const std::string& peer,std::int64_t now,int limit=64) {
        id(peer); if(now<0||limit<1||limit>256) throw std::invalid_argument("Invalid queue query");
        auto q=prepare("SELECT e.event_uuid,e.origin_device_id,e.object_uuid,e.origin_seq,e.logical_clock,e.event_type,o.attempts FROM dk_sync_outbox o JOIN dk_sync_events e USING(event_uuid) JOIN dk_devices d ON d.device_uuid=o.peer_id WHERE o.peer_id=?1 AND d.trust_state=1 AND o.retry_at<=?2 ORDER BY o.retry_at,e.origin_device_id,e.origin_seq LIMIT ?3");
        bind(q,1,peer);bind(q,2,now);bind(q,3,limit);std::vector<PendingEvent> result;
        while(row(q)) result.push_back({{str(q,0),str(q,1),str(q,2),num(q,3),num(q,4),static_cast<int>(num(q,5))},static_cast<int>(num(q,6))});
        return result;
    }
    // Schedule before attempting transmission. Never remove without a verified ACK.
    bool retry(const std::string& peer,const std::string& event,std::int64_t now) {
        id(peer);id(event);if(now<0||now>INT64_MAX-300000) throw std::invalid_argument("Invalid retry time");
        auto q=prepare("UPDATE dk_sync_outbox SET retry_at=?3+min(300000,1000*(1 << min(attempts,9))),attempts=min(attempts+1,10) WHERE peer_id=?1 AND event_uuid=?2 AND retry_at<=?3 AND EXISTS(SELECT 1 FROM dk_devices WHERE device_uuid=?1 AND trust_state=1)");
        bind(q,1,peer);bind(q,2,event);bind(q,3,now);row(q);return sqlite3_changes(db_)==1;
    }
    // Caller MUST verify authenticated peer and remote transaction commit before calling.
    bool acknowledge(const std::string& peer,const std::string& event) {
        id(peer);id(event);auto q=prepare("DELETE FROM dk_sync_outbox WHERE peer_id=?1 AND event_uuid=?2 AND attempts>0 AND EXISTS(SELECT 1 FROM dk_devices WHERE device_uuid=?1 AND trust_state=1)");bind(q,1,peer);bind(q,2,event);row(q);return sqlite3_changes(db_)==1;
    }
};
}
