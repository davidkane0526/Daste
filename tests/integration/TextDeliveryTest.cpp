#include "TextDelivery.h"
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
 using namespace dk::sync::wire;
 using dk::core::DeviceIdentity;
 assert(argc==5&&!std::filesystem::exists(argv[4]));sqlite3* db=nullptr;
 auto open=[&]{assert(sqlite3_open(argv[4],&db)==SQLITE_OK);};
 auto reopen=[&]{assert(sqlite3_close(db)==SQLITE_OK);db=nullptr;open();};
 open();
 auto exec=[&](const char* sql){assert(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);};
 auto count=[&](const char* sql){sqlite3_stmt* s=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&s,nullptr)==SQLITE_OK);assert(sqlite3_step(s)==SQLITE_ROW);auto n=sqlite3_column_int64(s,0);sqlite3_finalize(s);return n;};
 exec("CREATE TABLE Main(lID INTEGER PRIMARY KEY,bIsGroup INTEGER); CREATE TABLE Data(lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB); INSERT INTO Main VALUES(1,0); INSERT INTO Data VALUES(1,'CF_UNICODETEXT',X'41000000');");
 for(int i=1;i<4;++i){std::ifstream f(argv[i]);std::stringstream ss;ss<<f.rdbuf();exec(ss.str().c_str());}
 std::string pin(64,'a'),other(64,'b');DeviceIdentity P{"p",pin},Q{"q",other};
 Message ack{Kind::Ack,"e1","local","o1",1,{},AckStage::Applied};
 {PeerStore s(db);TextDelivery d(db);
  assert(approveFixture(s,"p","PC",pin,true));assert(approveFixture(s,"q","PC2",other,true));
  assert(!s.queueText(1,"local","p",pin,"bad/id","o1",true));
  assert(s.queueText(1,"local","p",pin,"e1","o1",true));
  assert(!d.finish(P,ack,true));assert(!d.claim("p",pin,0,false));assert(!d.claim("p",other,0,true));assert(!d.claim("q",other,0,true));
  exec("UPDATE Data SET ooData=X'42000000'");
  auto e=d.claim("p",pin,0,true);assert(e&&e->id=="e1"&&e->bytes==dk::core::Bytes({65,0,0,0}));
 }
 // Simulate disconnect after durable claim and before any ACK. Reopen on disk.
 reopen();
 {TextDelivery d(db);assert(count("SELECT attempts FROM dk_sync_outbox")==1);
  assert(!d.claim("p",pin,999,true));assert(d.recover(P,0,true));assert(!d.claim("p",pin,999,true));
  auto receipt=ack;receipt.stage=AckStage::Quarantined;assert(!d.finish(P,receipt,true));
  assert(!d.finish(Q,ack,true));assert(!d.finish({"p",other},ack,true));assert(!d.finish(P,ack,false));
  auto wrong=ack;wrong.origin="other";assert(!d.finish(P,wrong,true));wrong=ack;wrong.object="other";assert(!d.finish(P,wrong,true));
  wrong=ack;wrong.seq=2;assert(!d.finish(P,wrong,true));wrong=ack;wrong.data={65};assert(!d.finish(P,wrong,true));
  auto e=d.claim("p",pin,1000,true);assert(e&&e->bytes==dk::core::Bytes({65,0,0,0}));assert(!d.claim("p",pin,2999,true));
 }
 reopen();
 {TextDelivery d(db);assert(count("SELECT attempts FROM dk_sync_outbox")==2);
  // Failure between queue deletion and payload deletion rolls back both.
  exec("CREATE TRIGGER fail_cleanup BEFORE DELETE ON dk_text_payloads BEGIN SELECT RAISE(ABORT,'fixture'); END");
  bool failed=false;try{d.finish(P,ack,true);}catch(const std::runtime_error&){failed=true;}
  assert(failed&&count("SELECT count(*) FROM dk_sync_outbox")==1&&count("SELECT count(*) FROM dk_text_payloads")==1);
  exec("DROP TRIGGER fail_cleanup");
  assert(d.finish(P,ack,true));assert(!d.finish(P,ack,true));assert(count("SELECT count(*) FROM dk_text_payloads")==0);assert(count("SELECT count(*) FROM dk_sync_events")==1);
  PeerStore s(db);assert(s.queueText(1,"local","p",pin,"e2","o2",true));assert(s.queueText(1,"local","q",other,"e3","o3",true));
  // Only repair a trusted peer's excessively distant persisted retry deadline.
  assert(d.claim("q",other,900000,true));assert(d.claim("p",pin,900000,true));
  assert(!d.recover(P,0,false));assert(!d.recover({"p",other},0,true));assert(d.recover(Q,0,true));
  assert(count("SELECT retry_at FROM dk_sync_outbox WHERE peer_id='p'")==901000);
  assert(count("SELECT retry_at FROM dk_sync_outbox WHERE peer_id='q'")==300000);
  assert(!d.claim("q",other,299999,true));assert(d.claim("q",other,300000,true));
  assert(s.revoke("p"));assert(!d.recover(P,0,true));assert(!d.claim("p",pin,999999,true));d.cleanup();assert(count("SELECT count(*) FROM dk_text_payloads")==1);
  Message qack{Kind::Ack,"e3","local","o3",3,{},AckStage::Applied};assert(d.finish(Q,qack,true));
  assert(count("SELECT max(origin_seq) FROM dk_sync_events")==3);assert(count("SELECT count(*) FROM dk_text_payloads")==0);
 }
 reopen();assert(count("SELECT count(*) FROM dk_sync_outbox")==0);assert(count("SELECT count(*) FROM dk_sync_events")==3);
 assert(sqlite3_close(db)==SQLITE_OK);std::filesystem::remove(argv[4]);
}
