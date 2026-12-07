#include "OfflineTextImport.h"
#include <cassert>
#include <fstream>
#include <sstream>
int main(int argc,char** argv){
 using namespace dk::sync;
 assert(argc==5);sqlite3* db=nullptr;assert(sqlite3_open(":memory:",&db)==SQLITE_OK);
 auto exec=[&](const char* sql){assert(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);};
 auto count=[&](const char* sql){sqlite3_stmt* s=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&s,nullptr)==SQLITE_OK);assert(sqlite3_step(s)==SQLITE_ROW);auto n=sqlite3_column_int64(s,0);sqlite3_finalize(s);return n;};
 exec("CREATE TABLE Main(lID INTEGER PRIMARY KEY AUTOINCREMENT,lDate INTEGER,mText TEXT,lShortCut INTEGER,lDontAutoDelete INTEGER,CRC INTEGER,bIsGroup INTEGER,lParentID INTEGER,QuickPasteText TEXT,clipOrder REAL,clipGroupOrder REAL,globalShortCut INTEGER,lastPasteDate INTEGER,stickyClipOrder REAL,stickyClipGroupOrder REAL,MoveToGroupShortCut INTEGER,GlobalMoveToGroupShortCut INTEGER); CREATE TABLE Data(lID INTEGER PRIMARY KEY AUTOINCREMENT,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB); INSERT INTO Main(lID,mText,clipOrder) VALUES(1,'existing',8);");
 for(int i=1;i<5;++i){std::ifstream f(argv[i]);assert(f);std::stringstream ss;ss<<f.rdbuf();exec(ss.str().c_str());}
 exec("INSERT INTO dk_devices VALUES('peer','PC','aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',1)");
 OfflineTextImport a(db);TextInbox inbox(db);std::string pin(64,'a');TextEvent e{"e","peer","obj",1,{0x2d,0x4e,0x3d,0xd8,0,0xde,0,0}},e2{"e2","peer","obj2",2,{65,0,0,0}};
 assert(inbox.receive(e,"peer",pin,true)==Receipt::Stored);assert(inbox.receive(e2,"peer",pin,true)==Receipt::Stored);
 assert(a.apply(e,"peer",pin,100,false)==ApplyResult::Rejected);assert(a.apply(e,"peer",std::string(64,'b'),100,true)==ApplyResult::Rejected);
 auto wrong=e;wrong.bytes={65,0,0,0};assert(a.apply(wrong,"peer",pin,100,true)==ApplyResult::Rejected);
 exec("CREATE TRIGGER fail_meta BEFORE INSERT ON dk_clip_metadata BEGIN SELECT RAISE(ABORT,'fixture'); END");bool failed=false;try{a.apply(e,"peer",pin,100,true);}catch(const std::runtime_error&){failed=true;}assert(failed&&count("SELECT count(*) FROM Main")==1&&count("SELECT count(*) FROM Data")==0);exec("DROP TRIGGER fail_meta");
 assert(a.apply(e,"peer",pin,100,true)==ApplyResult::Applied);assert(a.apply(e,"peer",pin,100,true)==ApplyResult::Duplicate);
 assert(count("SELECT count(*) FROM Main WHERE mText=CAST(X'E4B8ADF09F9880' AS TEXT) AND clipOrder=9 AND bIsGroup=0 AND lParentID=-1")==1);assert(count("SELECT count(*) FROM Data WHERE ooData=X'2D4E3DD800DE0000' AND strClipBoardFormat='CF_UNICODETEXT'")==1);assert(count("SELECT count(*) FROM dk_clip_metadata WHERE origin_device_id='peer' AND sync_policy=0")==1);assert(count("SELECT count(*) FROM dk_text_applied")==1);
 assert(!a.recordLocalDeletion("obj","local-delete","local",3,true));
 exec("DELETE FROM Main WHERE lID=2");
 assert(!a.recordLocalDeletion("obj","local-delete","local",3,true)); // payload still exists
 exec("DELETE FROM Data WHERE lParentID=2; INSERT INTO dk_tombstones VALUES('obj2','delete',3,'peer')");
 assert(!a.recordLocalDeletion("obj","local-delete","local",3,false));
 assert(!a.recordLocalDeletion("obj","e","local",3,true));
 assert(a.recordLocalDeletion("obj","local-delete","local",3,true));
 assert(a.recordLocalDeletion("obj","local-delete","local",3,true));
 assert(!a.recordLocalDeletion("obj","changed-delete","local",4,true));
 assert(count("SELECT count(*) FROM dk_tombstones")==2);
 assert(inbox.receive(e,"peer",pin,true)==Receipt::Duplicate);
 TextEvent resurrection{"resurrect","peer","obj",9,e.bytes};
 assert(inbox.receive(resurrection,"peer",pin,true)==Receipt::Tombstoned);
 assert(a.apply(e,"peer",pin,100,true)==ApplyResult::Duplicate);assert(count("SELECT count(*) FROM Main")==1);
 assert(a.apply(e2,"peer",pin,100,true)==ApplyResult::Rejected);exec("UPDATE dk_devices SET trust_state=2");assert(a.apply(e,"peer",pin,100,true)==ApplyResult::Rejected);
 assert(sqlite3_close(db)==SQLITE_OK);
}
