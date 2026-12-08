#include "PayloadCaptureCoordinator.h"
#include "TestPayloadProtector.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <string>

using namespace dk;
using namespace dk::sync;
namespace {
void exec(sqlite3* db,const std::string& sql){assert(sqlite3_exec(db,sql.c_str(),nullptr,nullptr,nullptr)==SQLITE_OK);}
std::int64_t scalar(sqlite3* db,const char* sql){
 sqlite3_stmt* s=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&s,nullptr)==SQLITE_OK);
 assert(sqlite3_step(s)==SQLITE_ROW);auto n=sqlite3_column_int64(s,0);sqlite3_finalize(s);return n;
}
void migrate(sqlite3* db,const char* dir){
 for(const auto* name:{"001.sql","002_inbox.sql","003_peer.sql","004_applied.sql","005_payload_outbox.sql"}){
  std::string path=std::string(dir)+"/"+name;std::ifstream f(path);assert(f);
  std::string sql((std::istreambuf_iterator<char>(f)),{});exec(db,sql);
 }
}
}
int main(int argc,char** argv){
 assert(argc==2);sqlite3* db=nullptr;assert(sqlite3_open(":memory:",&db)==SQLITE_OK);
 exec(db,"PRAGMA foreign_keys=ON");migrate(db,argv[1]);
 const core::DeviceIdentity a{"peer-a",std::string(64,'a')},b{"peer-b",std::string(64,'b')};
 exec(db,"INSERT INTO dk_devices(device_uuid,display_name,public_key_fingerprint,trust_state) VALUES('peer-a','A','aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',1),('peer-b','B','bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb',1)");
 ClipboardPayload payload;assert(payload.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
 dk::sync::test::TestPayloadProtector protector;PayloadOutbox outbox(db,protector);PayloadCaptureCoordinator coordinator(outbox);
 PayloadCaptureRequest r;r.localClipId=17;r.event="event-17";r.origin="local";r.object="object-17";r.payload=&payload;
 r.peers={{a,true},{b,true}};r.localCommitSucceeded=false;r.syncEnabled=true;r.privacyAllowed=true;r.locallyOriginated=true;
 assert(coordinator.enqueueCommitted(r)==PayloadCaptureResult::notCommitted);
 assert(scalar(db,"SELECT count(*) FROM dk_sync_events")==0);
 r.localCommitSucceeded=true;r.syncEnabled=false;
 assert(coordinator.enqueueCommitted(r)==PayloadCaptureResult::disabled);
 r.syncEnabled=true;r.privacyAllowed=false;
 assert(coordinator.enqueueCommitted(r)==PayloadCaptureResult::denied);
 r.privacyAllowed=true;r.locallyOriginated=false;
 assert(coordinator.enqueueCommitted(r)==PayloadCaptureResult::denied);
 r.locallyOriginated=true;r.peers.clear();
 assert(coordinator.enqueueCommitted(r)==PayloadCaptureResult::noTargets);
 r.peers={{a,false},{b,true}};
 assert(coordinator.enqueueCommitted(r)==PayloadCaptureResult::denied);
 r.peers={{a,true},{b,true}};
 assert(coordinator.enqueueCommitted(r)==PayloadCaptureResult::queued);
 assert(scalar(db,"SELECT count(*) FROM dk_sync_events")==1);
 assert(scalar(db,"SELECT count(*) FROM dk_clip_metadata WHERE local_clip_id=17 AND clip_uuid='object-17' AND origin_device_id='local' AND sync_policy=1")==1);
 assert(scalar(db,"SELECT count(*) FROM dk_payload_blobs")==1);
 assert(scalar(db,"SELECT count(*) FROM dk_payload_outbox")==2);
 assert(coordinator.enqueueCommitted(r)==PayloadCaptureResult::rejected);
 auto invalid=r;invalid.localClipId=0;
 assert(coordinator.enqueueCommitted(invalid)==PayloadCaptureResult::invalid);
 auto remote=r;remote.origin="peer-a";
 assert(coordinator.enqueueCommitted(remote)==PayloadCaptureResult::invalid);
 auto empty=r;empty.payload=nullptr;
 assert(coordinator.enqueueCommitted(empty)==PayloadCaptureResult::invalid);
 sqlite3_close(db);
}
