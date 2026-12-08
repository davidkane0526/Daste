#include "PayloadOutbox.h"
#include "Outbox.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace dk;
using namespace dk::sync;
namespace {
void exec(sqlite3* db,const std::string& sql) {
    assert(sqlite3_exec(db,sql.c_str(),nullptr,nullptr,nullptr)==SQLITE_OK);
}
std::int64_t scalar(sqlite3* db,const char* sql) {
    sqlite3_stmt* s=nullptr;
    assert(sqlite3_prepare_v2(db,sql,-1,&s,nullptr)==SQLITE_OK);
    assert(sqlite3_step(s)==SQLITE_ROW);
    auto v=sqlite3_column_int64(s,0);
    sqlite3_finalize(s);
    return v;
}
struct Db {
    sqlite3* p=nullptr;
    explicit Db(const char* path) {
        assert(sqlite3_open(path,&p)==SQLITE_OK);
        exec(p,"PRAGMA foreign_keys=ON");
        exec(p,"PRAGMA synchronous=FULL");
    }
    ~Db(){assert(sqlite3_close(p)==SQLITE_OK);}
    Db(const Db&)=delete;
};
void migrate(sqlite3* db,const std::filesystem::path& directory) {
    for(const auto* name:{"001.sql","002_inbox.sql","003_peer.sql","004_applied.sql","005_payload_outbox.sql"}) {
        std::ifstream file(directory/name);
        assert(file);
        std::string sql((std::istreambuf_iterator<char>(file)),{});
        exec(db,sql);
    }
}
}
int main(int argc,char** argv) {
    assert(argc==3);
    const std::filesystem::path path=argv[2];
    // CTest supplies a dedicated fixture file in its build directory.
    std::filesystem::remove(path);
    const core::DeviceIdentity peer{"peer",std::string(64,'a')};
    const core::DeviceIdentity other{"other",std::string(64,'b')};
    const core::DeviceIdentity wrong{"peer",std::string(64,'c')};
    ClipboardPayload payload;
    assert(payload.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
    assert(payload.add(ClipboardFormatId::html,{60,112,62},ClipboardDataEncoding::utf8)==ClipboardPayloadStatus::ok);
    assert(payload.add(ClipboardFormatId::png,{1,2,3,4})==ClipboardPayloadStatus::ok);
    const auto wire=encodeClip(payload);
    assert(wire);
    PayloadQueueRequest request{"event1","local","object1",peer,true,true,true};
    {
        Db db(argv[2]);
        migrate(db.p,argv[1]);
        exec(db.p,"INSERT INTO dk_devices(device_uuid,display_name,public_key_fingerprint,trust_state) VALUES('peer','Peer','aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',1),('other','Other','bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb',1)");
        PayloadOutbox q(db.p);
        auto denied=request; denied.explicitlyApproved=false; assert(!q.enqueue(denied,payload));
        denied=request; denied.privacyAllowed=false; assert(!q.enqueue(denied,payload));
        denied=request; denied.locallyOriginated=false; assert(!q.enqueue(denied,payload));
        denied=request; denied.peer=wrong; assert(!q.enqueue(denied,payload));
        denied=request; denied.origin=peer.id; assert(!q.enqueue(denied,payload));
        assert(!q.enqueue(request,ClipboardPayload{}));
        assert(scalar(db.p,"SELECT count(*) FROM dk_sync_events")==0);
        // Force the payload write to fail after event insertion, then verify rollback.
        exec(db.p,"CREATE TRIGGER reject_payload BEFORE INSERT ON dk_payload_outbox BEGIN SELECT RAISE(ABORT,'fixture'); END");
        bool failed=false;
        try { q.enqueue(request,payload); } catch(const std::runtime_error&) { failed=true; }
        assert(failed && sqlite3_get_autocommit(db.p));
        assert(scalar(db.p,"SELECT count(*) FROM dk_sync_events")==0);
        exec(db.p,"DROP TRIGGER reject_payload");
        assert(q.enqueue(request,payload));
        assert(!q.enqueue(request,payload));
        auto collision=request; collision.event="event2"; assert(!q.enqueue(collision,payload));
        assert(scalar(db.p,"SELECT count(*) FROM dk_payload_outbox")==1);
        assert(!q.claim(peer,0,false));
        assert(!q.claim(wrong,0,true));
        assert(!q.claim(other,0,true));
        assert(!q.finish(peer,{"event1","local","object1",1,true},true));
        Outbox legacy(db.p);
        assert(legacy.due(peer.id,0).empty());
        assert(!legacy.acknowledge(peer.id,"event1"));
        auto first=q.claim(peer,0,true);
        assert(first && first->sequence==1 && first->envelope==*wire);
        assert(!q.claim(peer,999,true));
    }
    // Close and reopen the on-disk database: pending data and retry survive.
    {
        Db db(argv[2]); PayloadOutbox q(db.p);
        assert(!q.recover(wrong,0,true));
        assert(q.recover(peer,0,true));
        assert(!q.claim(peer,999,true));
        auto again=q.claim(peer,1000,true);
        assert(again && again->event=="event1" && again->envelope==*wire);
        auto decoded=decodeClip(again->envelope); assert(decoded && *decoded==payload);
        assert(!q.finish(peer,{"event1","local","object1",1,false},true));
        assert(!q.finish(peer,{"event1","local","wrong",1,true},true));
        assert(!q.finish(peer,{"event1","local","object1",2,true},true));
        assert(!q.finish(other,{"event1","local","object1",1,true},true));
        assert(!q.finish(peer,{"event1","local","object1",1,true},false));
        assert(q.finish(peer,{"event1","local","object1",1,true},true));
        assert(!q.finish(peer,{"event1","local","object1",1,true},true));
        assert(!q.enqueue(request,payload)); // no resurrection after ACK
        request.event="event2"; request.object="object2";
        assert(q.enqueue(request,payload));
        auto second=q.claim(peer,1000000,true); assert(second && second->sequence==2);
        assert(q.recover(peer,0,true));
        assert(!q.claim(peer,299999,true));
        auto recovered=q.claim(peer,300000,true);
        assert(recovered && recovered->envelope==*wire);
        exec(db.p,"UPDATE dk_devices SET trust_state=2 WHERE device_uuid='peer'");
        assert(!q.claim(peer,10000,true));
        assert(!q.finish(peer,{"event2","local","object2",2,true},true));
        assert(scalar(db.p,"SELECT count(*) FROM dk_payload_outbox")==0);
        q.cleanupUntrusted();
        assert(scalar(db.p,"SELECT count(*) FROM dk_sync_events")==2);
        // Four envelopes fill the exact 64 MiB budget; a fifth must not insert an event.
        ClipboardPayload large;
        assert(large.add(ClipboardFormatId::png,std::vector<std::uint8_t>(payloadLimit-18,7))==ClipboardPayloadStatus::ok);
        request.peer=other;
        for(int i=0;i<4;++i) {
            request.event="large"+std::to_string(i); request.object="largeobj"+std::to_string(i);
            assert(q.enqueue(request,large));
        }
        assert(scalar(db.p,"SELECT sum(length(envelope)) FROM dk_payload_outbox")==PayloadOutbox::quotaBytes);
        request.event="over"; request.object="overobj";
        assert(!q.enqueue(request,payload));
        assert(scalar(db.p,"SELECT count(*) FROM dk_sync_events")==6);
        exec(db.p,"UPDATE dk_devices SET trust_state=2 WHERE device_uuid='other'");
        q.cleanupUntrusted();
        assert(scalar(db.p,"SELECT count(*) FROM dk_payload_outbox")==0);
        assert(scalar(db.p,"SELECT count(*) FROM dk_sync_events")==6);
        assert(scalar(db.p,"SELECT count(*) FROM pragma_foreign_key_check")==0);
    }
    std::filesystem::remove(path);
}
