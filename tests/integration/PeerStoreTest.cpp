#include "PeerStore.h"
#include <cassert>
#include <fstream>
#include <sstream>
#include <filesystem>
// Synthetic identity ceremony; actual local/remote screens and TLS are separate integration gates.
static bool approveFixture(dk::sync::PeerStore& store,const std::string& id,const std::string& name,const std::string& pin,bool confirmed) {
    dk::core::PairingSession session;
    dk::core::DeviceIdentity peer{id,pin};
    if(!session.begin({"local",std::string(64,'c')},{peer,name},dk::core::PairingSession::Clock::now()))return false;
    return store.approve(session,peer,confirmed);
}
int main(int argc,char** argv){
 using namespace dk::sync;
 assert(argc==5&&!std::filesystem::exists(argv[4]));sqlite3* db=nullptr;assert(sqlite3_open(argv[4],&db)==SQLITE_OK);
 auto exec=[&](const char* sql){assert(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);};
 auto count=[&](const char* sql){sqlite3_stmt* s=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&s,nullptr)==SQLITE_OK);assert(sqlite3_step(s)==SQLITE_ROW);auto n=sqlite3_column_int64(s,0);sqlite3_finalize(s);return n;};
 exec("CREATE TABLE Main(lID INTEGER PRIMARY KEY,bIsGroup INTEGER); CREATE TABLE Data(lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB); INSERT INTO Main VALUES(1,0),(2,0); INSERT INTO Data VALUES(1,'CF_UNICODETEXT',X'41000000'),(2,'CF_UNICODETEXT',X'42000000');");
 for(int i=1;i<4;++i){std::ifstream f(argv[i]);std::stringstream ss;ss<<f.rdbuf();exec(ss.str().c_str());}
 std::string pin(64,'a'),other(64,'b');
 // One-shot confirmation, no self-pairing, no candidate replacement, no mismatch/timeout replay.
 {using namespace dk::core;
  PairingSession session;const auto now=PairingSession::Clock::now();
  DeviceIdentity local{"local",std::string(64,'c')},peer{"p",pin};
  assert(!session.begin(local,{local,"Self"},now));
  assert(!session.begin(local,{{"another",local.pin},"Clone"},now));
  assert(!session.begin(local,{{"bad/id",pin},"PC"},now));
  assert(!session.begin(local,{peer,"Bad\nName"},now));
  assert(session.begin(local,{peer,"PC"},now));
  assert(!session.begin(local,{{"q",other},"Other"},now));
  assert(!session.confirm({"p",other},true,now));
  assert(!session.confirm(peer,true,now));
  assert(session.begin(local,{peer,"PC"},now));
  assert(!session.confirm(peer,true,now+PairingSession::lifetime));
  assert(session.begin(local,{peer,"PC"},now));
  assert(!session.confirm(peer,false,now));
  assert(session.begin(local,{peer,"PC"},now));session.cancel();
  assert(!session.confirm(peer,true,now));
  assert(session.begin(local,{peer,"PC"},now));
  assert(!session.confirm(peer,true,now-std::chrono::seconds(1)));
  assert(session.begin(local,{peer,"PC"},now));
  auto accepted=session.confirm(peer,true,now+std::chrono::seconds(1));
  assert(accepted&&accepted->device==peer&&!session.confirm(peer,true,now));
 }
 {PeerStore s(db);assert(!approveFixture(s,"p","PC",pin,false));assert(!approveFixture(s,"p","PC","bad",true));assert(approveFixture(s,"p","PC",pin,true));assert(approveFixture(s,"q","PC2",other,true));assert(!approveFixture(s,"p","changed",other,true));assert(!approveFixture(s,"r","duplicate pin",pin,true));assert(s.trusted("p",pin));assert(!s.trusted("p",other));
 assert(!s.queueText(1,"local","p",pin,"e1","o1",false));assert(!s.queueText(1,"local","p",other,"e1","o1",true));assert(s.queueText(1,"local","p",pin,"e1","o1",true));
 assert(!s.queueText(1,"local","p",pin,"e1","another-object",true));
 assert(!s.queueText(1,"local","p",pin,"another-event","o1",true));
 TextInbox incoming(db);assert(incoming.receive({"incoming","p","incoming-object",1,{65,0,0,0}},"p",pin,true)==Receipt::Stored);
 assert(!s.queueText(1,"local","p",pin,"incoming","new-object",true));
 assert(!s.queueText(1,"local","p",pin,"new-event","incoming-object",true));
 exec("INSERT INTO dk_clip_metadata(clip_uuid,local_clip_id,origin_device_id) VALUES('remote',2,'q')");assert(!s.queueText(2,"local","p",pin,"remote-e","remote-o",true));assert(count("SELECT count(*) FROM dk_sync_outbox WHERE peer_id='q'")==0);
 exec("CREATE TRIGGER fail_queue BEFORE INSERT ON dk_sync_outbox BEGIN SELECT RAISE(ABORT,'fixture'); END");bool failed=false;try{s.queueText(1,"local","p",pin,"e2","o2",true);}catch(const std::runtime_error&){failed=true;}assert(failed);assert(count("SELECT count(*) FROM dk_text_payloads")==1);assert(count("SELECT count(*) FROM dk_sync_events")==1);exec("DROP TRIGGER fail_queue");}
 assert(sqlite3_close(db)==SQLITE_OK);assert(sqlite3_open(argv[4],&db)==SQLITE_OK);
 {PeerStore s(db);assert(s.queueText(1,"local","p",pin,"e2","o2",true));assert(count("SELECT max(origin_seq) FROM dk_sync_events")==2);assert(count("SELECT count(*) FROM dk_text_payloads WHERE payload=X'41000000'")==2);assert(s.revoke("p"));assert(!s.trusted("p",pin));assert(!approveFixture(s,"p","PC",pin,true));assert(!s.queueText(1,"local","p",pin,"e3","o3",true));assert(count("SELECT count(*) FROM dk_sync_outbox")==0);assert(s.trusted("q",other));}
 assert(sqlite3_close(db)==SQLITE_OK);std::filesystem::remove(argv[4]);
}
