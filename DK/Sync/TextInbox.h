#pragma once
#include <sqlite3.h>
#include "../Core/PairingSession.h"
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
namespace dk::sync {
using core::Bytes;
using core::TextEvent;
using core::textLimit;
inline bool validUnicode(const Bytes& b) { return core::validText(b); }
enum class Receipt { Rejected, Stored, Duplicate, Conflict, Tombstoned };
// Worker-owned SQLite handle; no socket, no automatic forwarding or clipboard writes.
class TextInbox {
    sqlite3* db_;
    struct Finalize { void operator()(sqlite3_stmt* p) const { sqlite3_finalize(p); } };
    using Stmt=std::unique_ptr<sqlite3_stmt,Finalize>;
    static void check(int rc) { if(rc!=SQLITE_OK) throw std::runtime_error("Text inbox SQLite error"); }
    void exec(const char* sql) { check(sqlite3_exec(db_,sql,nullptr,nullptr,nullptr)); }
    Stmt prepare(const char* sql) {
        sqlite3_stmt* raw=nullptr; int rc=sqlite3_prepare_v2(db_,sql,-1,&raw,nullptr);
        Stmt s(raw);check(rc);return s;
    }
    static void bind(Stmt& s,int i,const std::string& v) { check(sqlite3_bind_text(s.get(),i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT)); }
    static void bind(Stmt& s,int i,std::int64_t v) { check(sqlite3_bind_int64(s.get(),i,v)); }
    static bool row(Stmt& s) { int rc=sqlite3_step(s.get());if(rc==SQLITE_ROW)return true;if(rc!=SQLITE_DONE)throw std::runtime_error("Text inbox step failed");return false; }
    static Bytes blob(Stmt& s,int i) {
        if(sqlite3_column_type(s.get(),i)!=SQLITE_BLOB) return {};
        int n=sqlite3_column_bytes(s.get(),i);if(n<=0||static_cast<std::size_t>(n)>textLimit)return {};
        auto p=static_cast<const std::uint8_t*>(sqlite3_column_blob(s.get(),i));if(!p)return {};
        return {p,p+n};
    }
public:
    explicit TextInbox(sqlite3* db):db_(db) { if(!db_||!sqlite3_get_autocommit(db_))throw std::invalid_argument("Expected idle DB"); }
    // Explicit per-item approval only. Mixed/unknown formats are rejected, not stripped.
    Bytes readApprovedText(std::int64_t clipId,bool approved) {
        if(!approved||clipId<=0)return {};
        auto q=prepare("SELECT CASE WHEN typeof(d.ooData)='blob' AND length(d.ooData)<=1048576 THEN d.ooData END FROM Data d JOIN Main m ON m.lID=d.lParentID WHERE m.lID=?1 AND m.bIsGroup=0 AND d.strClipBoardFormat='CF_UNICODETEXT' AND (SELECT count(*) FROM Data WHERE lParentID=m.lID)=1");
        bind(q,1,clipId);if(!row(q))return {};auto b=blob(q,0);return validUnicode(b)?b:Bytes{};
    }
    // verifiedPeer and fingerprint MUST come from an authenticated transport, not a wire claim.
    // No production caller exists yet. Quarantine only, never Main/Data or system clipboard.
    Receipt receive(const TextEvent& e,const std::string& verifiedPeer,const std::string& fingerprint,bool enabled) {
        if(!enabled||!core::validTextEvent(e)||!core::validIdentity({verifiedPeer,fingerprint})||e.origin!=verifiedPeer)return Receipt::Rejected;
        exec("BEGIN IMMEDIATE");
        try {
            auto trust=prepare("SELECT 1 FROM dk_devices WHERE device_uuid=?1 AND public_key_fingerprint=?2 AND trust_state=1");bind(trust,1,verifiedPeer);bind(trust,2,fingerprint);
            if(!row(trust)){exec("ROLLBACK");return Receipt::Rejected;}trust.reset();
            auto q=prepare("SELECT 1, payload FROM dk_text_inbox WHERE event_uuid=?1 AND origin_device_id=?2 AND origin_seq=?3 AND object_uuid=?4");
            bind(q,1,e.id);bind(q,2,e.origin);bind(q,3,e.seq);bind(q,4,e.object);
            // Exact previously stored event is idempotent, including after local deletion.
            if(row(q)){bool same=blob(q,1)==e.bytes;q.reset();exec("COMMIT");return same?Receipt::Duplicate:Receipt::Conflict;}q.reset();
            auto tomb=prepare("SELECT 1 FROM dk_tombstones WHERE object_uuid=?1");
            bind(tomb,1,e.object);
            if(row(tomb)){tomb.reset();exec("ROLLBACK");return Receipt::Tombstoned;}tomb.reset();
            // IDs are global across the two journals, sequences scoped by origin.
            // Never overwrite an existing object, even if the new payload is identical.
            auto conflict=prepare("SELECT 1 FROM dk_text_inbox WHERE event_uuid=?1 OR object_uuid=?3 OR (origin_device_id=?2 AND origin_seq=?4) UNION ALL SELECT 1 FROM dk_sync_events WHERE event_uuid=?1 OR object_uuid=?3 OR (origin_device_id=?2 AND origin_seq=?4) UNION ALL SELECT 1 FROM dk_clip_metadata WHERE clip_uuid=?3 UNION ALL SELECT 1 FROM dk_tombstones WHERE delete_event_uuid=?1 LIMIT 1");
            bind(conflict,1,e.id);bind(conflict,2,e.origin);bind(conflict,3,e.object);bind(conflict,4,e.seq);
            if(row(conflict)){conflict.reset();exec("ROLLBACK");return Receipt::Conflict;}conflict.reset();
            auto insert=prepare("INSERT INTO dk_text_inbox(event_uuid,origin_device_id,origin_seq,object_uuid,payload) VALUES(?1,?2,?3,?4,?5)");
            bind(insert,1,e.id);bind(insert,2,e.origin);bind(insert,3,e.seq);bind(insert,4,e.object);
            check(sqlite3_bind_blob(insert.get(),5,e.bytes.data(),static_cast<int>(e.bytes.size()),SQLITE_TRANSIENT));row(insert);
            bool stored=sqlite3_changes(db_)==1;insert.reset();exec("COMMIT");return stored?Receipt::Stored:Receipt::Rejected;
        } catch(...) {sqlite3_exec(db_,"ROLLBACK",nullptr,nullptr,nullptr);throw;}
    }
};
}
