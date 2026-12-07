#include "TextDelivery.h"
#include <cassert>
#include <fstream>
#include <sstream>
// Synthetic identity ceremony; actual local/remote screens and TLS are separate integration gates.
static bool approveFixture(dk::sync::PeerStore& store,const std::string& id,const std::string& name,const std::string& pin,bool confirmed) {
    dk::core::PairingSession session;
    dk::core::DeviceIdentity peer{id,pin};
    if(!session.begin({"local",std::string(64,'c')},{peer,name},dk::core::PairingSession::Clock::now()))return false;
    return store.approve(session,peer,confirmed);
}
int main(int argc,char** argv){
 using namespace dk::sync;
 assert(argc==4);sqlite3* db=nullptr;assert(sqlite3_open(":memory:",&db)==SQLITE_OK);
 auto exec=[&](const char* sql){assert(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);};
 auto count=[&](const char* sql){sqlite3_stmt* s=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&s,nullptr)==SQLITE_OK);assert(sqlite3_step(s)==SQLITE_ROW);auto n=sqlite3_column_int64(s,0);sqlite3_finalize(s);return n;};
 exec("CREATE TABLE Main(lID INTEGER PRIMARY KEY,bIsGroup INTEGER); CREATE TABLE Data(lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB); INSERT INTO Main VALUES(1,0); INSERT INTO Data VALUES(1,'CF_UNICODETEXT',X'41000000');");
 for(int i=1;i<4;++i){std::ifstream f(argv[i]);std::stringstream ss;ss<<f.rdbuf();exec(ss.str().c_str());}
 std::string pin(64,'a'),other(64,'b');PeerStore s(db);TextDelivery d(db);assert(approveFixture(s,"p","PC",pin,true));assert(approveFixture(s,"q","PC2",other,true));assert(s.queueText(1,"local","p",pin,"e1","o1",true));
 assert(!d.finish("p",pin,"e1",true));assert(!d.claim("p",pin,0,false));assert(!d.claim("p",other,0,true));assert(!d.claim("q",other,0,true));
 exec("UPDATE Data SET ooData=X'42000000'");auto e=d.claim("p",pin,0,true);assert(e&&e->id=="e1"&&e->bytes==Bytes({65,0,0,0}));assert(!d.claim("p",pin,999,true));assert(!d.finish("p",pin,"e1",false));assert(!d.finish("q",other,"e1",true));assert(d.claim("p",pin,1000,true));assert(!d.claim("p",pin,2999,true));assert(d.finish("p",pin,"e1",true));assert(!d.finish("p",pin,"e1",true));assert(count("SELECT count(*) FROM dk_text_payloads")==0);assert(count("SELECT count(*) FROM dk_sync_events")==1);
 assert(s.queueText(1,"local","p",pin,"e2","o2",true));assert(s.queueText(1,"local","q",other,"e3","o3",true));assert(s.revoke("p"));assert(!d.claim("p",pin,5000,true));d.cleanup();assert(count("SELECT count(*) FROM dk_text_payloads")==1);assert(d.claim("q",other,0,true));assert(d.finish("q",other,"e3",true));assert(count("SELECT max(origin_seq) FROM dk_sync_events")==3);assert(count("SELECT count(*) FROM dk_text_payloads")==0);
 assert(sqlite3_close(db)==SQLITE_OK);
}
