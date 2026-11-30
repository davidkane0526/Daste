#pragma once
#include <sqlite3.h>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
namespace dk::sync {
using Bytes=std::vector<std::uint8_t>;
inline constexpr std::size_t textLimit=1024*1024;
inline bool validUnicode(const Bytes& b) {
    if(b.size()<4 || b.size()>textLimit || b.size()%2 || b[b.size()-1] || b[b.size()-2]) return false;
    for(std::size_t i=0;i+2<b.size();i+=2) {
        unsigned u=b[i]|(unsigned(b[i+1])<<8);
        if(!u) return false;
        if(u>=0xd800 && u<=0xdbff) {
            if(i+4>=b.size()) return false;
            unsigned v=b[i+2]|(unsigned(b[i+3])<<8);
            if(v<0xdc00 || v>0xdfff) return false;
            i+=2;
        } else if(u>=0xdc00 && u<=0xdfff) return false;
    }
    return true;
}
struct TextEvent { std::string id, origin, object; std::int64_t seq; Bytes bytes; };
enum class Receipt { Rejected, Stored, Duplicate };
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
    static bool id(const std::string& s) { return !s.empty()&&s.size()<=128&&s.find('\0')==std::string::npos; }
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
        if(!enabled||!id(e.id)||!id(e.origin)||!id(e.object)||!id(verifiedPeer)||!id(fingerprint)||e.origin!=verifiedPeer||e.seq<=0||!validUnicode(e.bytes))return Receipt::Rejected;
        exec("BEGIN IMMEDIATE");
        try {
            auto trust=prepare("SELECT 1 FROM dk_devices WHERE device_uuid=?1 AND public_key_fingerprint=?2 AND trust_state=1");bind(trust,1,verifiedPeer);bind(trust,2,fingerprint);
            if(!row(trust)){exec("ROLLBACK");return Receipt::Rejected;}trust.reset();
            auto q=prepare("SELECT 1, payload FROM dk_text_inbox WHERE event_uuid=?1 AND origin_device_id=?2 AND origin_seq=?3 AND object_uuid=?4");
            bind(q,1,e.id);bind(q,2,e.origin);bind(q,3,e.seq);bind(q,4,e.object);
            if(row(q)){bool same=blob(q,1)==e.bytes;q.reset();exec("COMMIT");return same?Receipt::Duplicate:Receipt::Rejected;}q.reset();
            auto insert=prepare("INSERT OR IGNORE INTO dk_text_inbox(event_uuid,origin_device_id,origin_seq,object_uuid,payload) VALUES(?1,?2,?3,?4,?5)");
            bind(insert,1,e.id);bind(insert,2,e.origin);bind(insert,3,e.seq);bind(insert,4,e.object);
            check(sqlite3_bind_blob(insert.get(),5,e.bytes.data(),static_cast<int>(e.bytes.size()),SQLITE_TRANSIENT));row(insert);
            bool stored=sqlite3_changes(db_)==1;insert.reset();exec("COMMIT");return stored?Receipt::Stored:Receipt::Rejected;
        } catch(...) {sqlite3_exec(db_,"ROLLBACK",nullptr,nullptr,nullptr);throw;}
    }
};
}
