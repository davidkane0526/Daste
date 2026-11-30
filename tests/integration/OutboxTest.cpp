#include "Outbox.h"
#include <cassert>
#include <fstream>
#include <sstream>
#include <filesystem>
int main(int argc,char** argv){
 assert(argc==3); assert(!std::filesystem::exists(argv[2]));
 sqlite3* db=nullptr; assert(sqlite3_open(argv[2],&db)==SQLITE_OK);
 std::ifstream f(argv[1]); std::stringstream ss;ss<<f.rdbuf();
 assert(sqlite3_exec(db,ss.str().c_str(),nullptr,nullptr,nullptr)==SQLITE_OK);
 assert(sqlite3_exec(db,"INSERT INTO dk_devices VALUES('a','A','fp1',1),('b','B','fp2',1),('c','C','fp3',0),('d','D','fp4',2)",nullptr,nullptr,nullptr)==SQLITE_OK);
 dk::sync::Event e{"e1","a","obj",1,1,4};
 {dk::sync::Outbox q(db); assert(!q.enqueue(e,false));assert(q.due("b",0).empty());assert(q.enqueue(e,true));assert(!q.enqueue(e,true));assert(q.due("a",0).empty());assert(q.due("c",0).empty());assert(q.due("d",0).empty());assert(q.due("b",0).size()==1);assert(!q.acknowledge("b","e1"));assert(q.retry("b","e1",0));assert(!q.retry("b","e1",0));assert(q.due("b",999).empty());assert(q.due("b",1000).size()==1);assert(!q.acknowledge("a","e1"));
 bool rejected=false;auto bad=e;bad.object="different";try{q.enqueue(bad,true);}catch(const std::runtime_error&){rejected=true;}assert(rejected);
 rejected=false;bad=e;bad.id="collision";try{q.enqueue(bad,true);}catch(const std::runtime_error&){rejected=true;}assert(rejected);
 assert(sqlite3_exec(db,"CREATE TRIGGER reject_outbox BEFORE INSERT ON dk_sync_outbox BEGIN SELECT RAISE(ABORT,'fixture'); END",nullptr,nullptr,nullptr)==SQLITE_OK);
 rejected=false;bad=e;bad.id="e2";bad.seq=2;try{q.enqueue(bad,true);}catch(const std::runtime_error&){rejected=true;}assert(rejected);
 assert(sqlite3_exec(db,"DROP TRIGGER reject_outbox",nullptr,nullptr,nullptr)==SQLITE_OK);assert(q.enqueue(bad,true));assert(q.retry("b","e2",0));}
 assert(sqlite3_close(db)==SQLITE_OK);assert(sqlite3_open(argv[2],&db)==SQLITE_OK);
 {dk::sync::Outbox q(db);assert(q.due("b",1000).size()==2);assert(q.acknowledge("b","e1"));assert(!q.acknowledge("b","e1"));assert(!q.enqueue(e,true));assert(q.due("b",1000).size()==1);assert(sqlite3_exec(db,"UPDATE dk_devices SET trust_state=2 WHERE device_uuid='b'",nullptr,nullptr,nullptr)==SQLITE_OK);assert(q.due("b",1000).empty());assert(!q.retry("b","e2",1000));assert(!q.acknowledge("b","e2"));}
 assert(sqlite3_close(db)==SQLITE_OK);std::filesystem::remove(argv[2]);
}
