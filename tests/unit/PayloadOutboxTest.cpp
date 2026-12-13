#include "PayloadOutbox.h"
#include "TestPayloadProtector.h"
#include "Outbox.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace dk;
using namespace dk::sync;
namespace {
void exec(sqlite3* db,const std::string& sql){assert(sqlite3_exec(db,sql.c_str(),nullptr,nullptr,nullptr)==SQLITE_OK);}
std::int64_t scalar(sqlite3* db,const char* sql){
 sqlite3_stmt* s=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&s,nullptr)==SQLITE_OK);
 assert(sqlite3_step(s)==SQLITE_ROW);auto v=sqlite3_column_int64(s,0);sqlite3_finalize(s);return v;
}
struct Db{
 sqlite3* p=nullptr;
 explicit Db(const char* path){assert(sqlite3_open(path,&p)==SQLITE_OK);exec(p,"PRAGMA foreign_keys=ON");exec(p,"PRAGMA synchronous=FULL");}
 ~Db(){assert(sqlite3_close(p)==SQLITE_OK);}
 Db(const Db&)=delete;
};
void migrate(sqlite3* db,const std::filesystem::path& dir){
 for(const auto* name:{"001.sql","002_inbox.sql","003_peer.sql","004_applied.sql","005_payload_outbox.sql"}){
  std::ifstream f(dir/name);assert(f);std::string sql((std::istreambuf_iterator<char>(f)),{});exec(db,sql);
 }
}
}
int main(int argc,char** argv){
 assert(argc==3);const std::filesystem::path path=argv[2];std::filesystem::remove(path);
 const core::DeviceIdentity peer{"peer",std::string(64,'a')},other{"other",std::string(64,'b')},wrong{"peer",std::string(64,'c')};
 ClipboardPayload payload;
 assert(payload.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
 assert(payload.add(ClipboardFormatId::html,{60,112,62},ClipboardDataEncoding::utf8)==ClipboardPayloadStatus::ok);
 assert(payload.add(ClipboardFormatId::png,{1,2,3,4})==ClipboardPayloadStatus::ok);
 const auto wire=encodeClip(payload);assert(wire);
 PayloadQueueRequest request{"event1","local","object1",peer,true,true,true,1};
 {
  Db db(argv[2]);migrate(db.p,argv[1]);
  exec(db.p,"INSERT INTO dk_devices(device_uuid,display_name,public_key_fingerprint,trust_state) VALUES('peer','Peer','aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',1),('other','Other','bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb',1)");
  dk::sync::test::TestPayloadProtector protector;PayloadOutbox q(db.p,protector);
  auto denied=request;denied.explicitlyApproved=false;assert(!q.enqueue(denied,payload));
  denied=request;denied.privacyAllowed=false;assert(!q.enqueue(denied,payload));
  denied=request;denied.locallyOriginated=false;assert(!q.enqueue(denied,payload));
  denied=request;denied.peer=wrong;assert(!q.enqueue(denied,payload));
  denied=request;denied.origin=peer.id;assert(!q.enqueue(denied,payload));
  assert(!q.enqueue(request,ClipboardPayload{}));assert(scalar(db.p,"SELECT count(*) FROM dk_sync_events")==0);
  exec(db.p,"CREATE TRIGGER reject_payload BEFORE INSERT ON dk_payload_blobs BEGIN SELECT RAISE(ABORT,'fixture'); END");
  bool failed=false;try{q.enqueue(request,payload);}catch(const std::runtime_error&){failed=true;}
  assert(failed&&sqlite3_get_autocommit(db.p));assert(scalar(db.p,"SELECT count(*) FROM dk_sync_events")==0);
  exec(db.p,"DROP TRIGGER reject_payload");
  exec(db.p,"CREATE TRIGGER reject_second_peer BEFORE INSERT ON dk_payload_outbox WHEN NEW.peer_id='other' BEGIN SELECT RAISE(ABORT,'second peer fixture'); END");
  failed=false;
  try { q.enqueueToPeers("event1","local","object1",1,{peer,other},payload,true,true,true); } catch(const std::runtime_error&) { failed=true; }
  assert(failed&&sqlite3_get_autocommit(db.p));
  assert(scalar(db.p,"SELECT count(*) FROM dk_sync_events")==0);
  assert(scalar(db.p,"SELECT count(*) FROM dk_clip_metadata")==0);
  assert(scalar(db.p,"SELECT count(*) FROM dk_payload_blobs")==0);
  assert(scalar(db.p,"SELECT count(*) FROM dk_payload_outbox")==0);
  exec(db.p,"DROP TRIGGER reject_second_peer");
  assert(q.enqueueToPeers("event1","local","object1",1,{peer,other},payload,true,true,true));
  assert(!q.enqueue(request,payload));
  assert(scalar(db.p,"SELECT count(*) FROM dk_payload_blobs")==1);
  assert(scalar(db.p,"SELECT substr(envelope,1,1)=x'D5' FROM dk_payload_blobs")==1);
  assert(scalar(db.p,"SELECT count(*) FROM dk_payload_outbox")==2);
  assert(!q.enqueueToPeers("bad","local","badobj",3,{peer,wrong},payload,true,true,true));
  assert(!q.enqueueToPeers("bad","local","badobj",3,{peer,peer},payload,true,true,true));
  assert(!q.enqueueToPeers("bad","local","badobj",3,{},payload,true,true,true));
  assert(!q.enqueueToPeers("bad","local","badobj",3,{peer},payload,false,true,true));
  assert(!q.claim(peer,0,false));assert(!q.claim(wrong,0,true));
  assert(!q.finish(peer,{"event1","local","object1",1,true},true));
  Outbox legacy(db.p);assert(legacy.due(peer.id,0).empty());assert(!legacy.acknowledge(peer.id,"event1"));
  auto first=q.claim(peer,0,true);assert(first&&first->sequence==1&&first->envelope==*wire);
  assert(!q.claim(peer,999,true));
 }
 // Both peer deliveries and their retry clocks survive a database restart.
 {
  Db db(argv[2]);dk::sync::test::TestPayloadProtector protector;PayloadOutbox q(db.p,protector);
  assert(q.recover(peer,0,true));assert(!q.claim(peer,999,true));
  auto again=q.claim(peer,1000,true);assert(again&&again->event=="event1"&&again->envelope==*wire);
  assert(!q.finish(peer,{"event1","local","wrong",1,true},true));
  assert(!q.finish(peer,{"event1","local","object1",2,true},true));
  assert(!q.finish(peer,{"event1","local","object1",1,false},true));
  assert(!q.finish(wrong,{"event1","local","object1",1,true},true));
  assert(q.finish(peer,{"event1","local","object1",1,true},true));
  assert(scalar(db.p,"SELECT count(*) FROM dk_payload_outbox")==1);
  assert(scalar(db.p,"SELECT count(*) FROM dk_payload_blobs")==1);
  auto second=q.claim(other,0,true);assert(second&&second->event=="event1"&&second->envelope==*wire);
  assert(q.finish(other,{"event1","local","object1",1,true},true));
  assert(scalar(db.p,"SELECT count(*) FROM dk_payload_outbox")==0);
  assert(scalar(db.p,"SELECT count(*) FROM dk_payload_blobs")==0);
  assert(!q.enqueue(request,payload)); // event/object are never resurrected
  request.event="event2";request.object="object2";request.localClipId=2;
  assert(q.enqueue(request,payload));
  auto retry=q.claim(peer,1000000,true);assert(retry&&retry->sequence==2);
  assert(q.recover(peer,0,true));assert(!q.claim(peer,299999,true));
  auto recovered=q.claim(peer,300000,true);assert(recovered&&recovered->envelope==*wire);
  exec(db.p,"UPDATE dk_devices SET trust_state=2 WHERE device_uuid='peer'");
  assert(!q.claim(peer,1000000,true));
  assert(scalar(db.p,"SELECT count(*) FROM dk_payload_outbox")==0);
  assert(scalar(db.p,"SELECT count(*) FROM dk_payload_blobs")==0);
  assert(scalar(db.p,"SELECT count(*) FROM dk_sync_events")==2);
  // Four unique 16 MiB envelopes fill the 64 MiB quota, irrespective of peer fan-out.
  ClipboardPayload large;assert(large.add(ClipboardFormatId::png,std::vector<std::uint8_t>(payloadLimit-19,7))==ClipboardPayloadStatus::ok);
  for(int i=0;i<4;++i){
   auto id="large"+std::to_string(i),obj="largeobj"+std::to_string(i);
   assert(q.enqueueToPeers(id,"local",obj,100+i,{other},large,true,true,true));
  }
  assert(scalar(db.p,"SELECT sum(length(envelope)) FROM dk_payload_blobs")==PayloadOutbox::quotaBytes);
  assert(!q.enqueueToPeers("over","local","overobj",200,{other},payload,true,true,true));
  assert(scalar(db.p,"SELECT count(*) FROM dk_sync_events")==6);
  exec(db.p,"UPDATE dk_devices SET trust_state=2 WHERE device_uuid='other'");
  q.cleanupUntrusted();
  assert(scalar(db.p,"SELECT count(*) FROM dk_payload_outbox")==0);
  assert(scalar(db.p,"SELECT count(*) FROM dk_payload_blobs")==0);
  assert(scalar(db.p,"SELECT count(*) FROM dk_sync_events")==6);
  assert(scalar(db.p,"SELECT count(*) FROM pragma_foreign_key_check")==0);
 }
 // Automatic retries compete with new captures only after their deadline.
 {
  Db db(":memory:");migrate(db.p,argv[1]);
  for(const auto* name:{"008_protected_text_inbox.sql","009_rich_inbox.sql","010_auto_scope.sql"}){
   std::ifstream f(std::filesystem::path(argv[1])/name);assert(f);exec(db.p,std::string(std::istreambuf_iterator<char>(f),{}));
  }
  for(const auto& device:{peer,other})
   exec(db.p,"INSERT INTO dk_devices VALUES('"+device.id+"','Fixture','"+device.pin+"',1)");
  dk::sync::test::TestPayloadProtector protector;PayloadOutbox q(db.p,protector);
  constexpr auto automatic=PayloadQueueScope::automatic;
  ClipboardPayload image,text;
  std::vector<std::uint8_t> dib(44,0);dib[0]=40;dib[4]=1;dib[8]=1;dib[12]=1;dib[14]=24;
  assert(image.add(ClipboardFormatId::dib,std::move(dib))==ClipboardPayloadStatus::ok);
  assert(text.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
  assert(q.enqueueToPeers("manual1","local","m1",1,{peer},text,true,true,true));
  assert(q.enqueueToPeers("manual2","local","m2",2,{peer},text,true,true,true));
  assert(q.enqueueToPeers("image","local","im",3,{peer,other},image,true,true,true,automatic));
  assert(q.enqueueToPeers("text1","local","t1",4,{peer},text,true,true,true,automatic));
  assert(q.enqueueToPeers("text2","local","t2",5,{peer},text,true,true,true,automatic));
  auto manual=q.claim(peer,1000,true);assert(manual&&manual->event=="manual1");
  auto first=q.claim(peer,1000,true,{},automatic);assert(first&&first->event=="image");
  // Simulate lost ACK. The other peer has its own retry clock.
  auto independent=q.claim(other,1001,true,{},automatic);assert(independent&&independent->event=="image");
  exec(db.p,"UPDATE dk_devices SET trust_state=2 WHERE device_uuid='other'");
  assert(!q.claim(other,3000,true,{},automatic)&&q.pendingAutomatic(peer)==3);
  auto before=q.claim(peer,1999,true,{},automatic);assert(before&&before->event=="text1");
  assert(q.finish(peer,{"text1","local","t1",before->sequence,true},true,automatic));
  assert(!q.claim(peer,2000,true,"image")&&!q.claim(peer,2000,true,"manual1",automatic));
  auto due=q.claim(peer,2000,true,{},automatic);
  assert(due&&due->event=="image"&&due->sequence==first->sequence&&due->envelope==first->envelope);
  auto after=q.claim(peer,2001,true,{},automatic);assert(after&&after->event=="text2");
  auto manualNext=q.claim(peer,2001,true);assert(manualNext&&manualNext->event=="manual2");
 }
 std::filesystem::remove(path);
}
