#include "TextInbox.h"
#include <cassert>
#include <fstream>
#include <sstream>
#include <filesystem>
int main(int argc,char** argv) {
    using namespace dk::sync;
    assert(argc==4);assert(!std::filesystem::exists(argv[3]));
    sqlite3* db=nullptr;assert(sqlite3_open(argv[3],&db)==SQLITE_OK);
    auto sql=[&](const char* s){assert(sqlite3_exec(db,s,nullptr,nullptr,nullptr)==SQLITE_OK);};
    sql("CREATE TABLE Main(lID INTEGER PRIMARY KEY,bIsGroup INTEGER); CREATE TABLE Data(lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);  INSERT INTO Main VALUES(1,0),(2,0),(3,1); INSERT INTO Data VALUES(1,'CF_UNICODETEXT',X'41000000'),(2,'CF_UNICODETEXT',X'42000000'),(2,'CF_HDROP',X'0102'),(3,'CF_UNICODETEXT',X'43000000');");
    for(int i=1;i<=2;++i){std::ifstream f(argv[i]);assert(f);std::stringstream ss;ss<<f.rdbuf();sql(ss.str().c_str());sql(ss.str().c_str());}
    const std::string pin(64,'a'),other(64,'b');
    sql("INSERT INTO dk_devices VALUES('a','A','aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',1),('b','B','bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb',0); INSERT INTO dk_sync_events VALUES('local-event','local',1,'local-object',4,1); INSERT INTO dk_tombstones VALUES('deleted-object','delete-event',2,'local');");
    Bytes text{65,0,0,0};TextEvent e{"e","a","obj",1,text};
    assert(validUnicode(text));assert(validUnicode({0x3d,0xd8,0x00,0xde,0,0}));assert(!validUnicode({0,0,65,0,0,0}));assert(!validUnicode({0x00,0xd8,0,0}));assert(!validUnicode({65,0,0}));assert(!validUnicode(Bytes(textLimit+2,0)));
    {TextInbox q(db);assert(q.readApprovedText(1,true)==text);assert(q.readApprovedText(1,false).empty());assert(q.readApprovedText(2,true).empty());assert(q.readApprovedText(3,true).empty());assert(q.readApprovedText(99,true).empty());
    assert(q.receive(e,"a",pin,false)==Receipt::Rejected);assert(q.receive(e,"a","wrong",true)==Receipt::Rejected);assert(q.receive(e,"b",other,true)==Receipt::Rejected);auto bad=e;bad.origin="b";assert(q.receive(bad,"b",other,true)==Receipt::Rejected);
    assert(q.receive(e,"a",pin,true)==Receipt::Stored);assert(q.receive(e,"a",pin,true)==Receipt::Duplicate);bad=e;bad.bytes={66,0,0,0};assert(q.receive(bad,"a",pin,true)==Receipt::Conflict);bad=e;bad.id="other";assert(q.receive(bad,"a",pin,true)==Receipt::Conflict);bad.seq=2;assert(q.receive(bad,"a",pin,true)==Receipt::Conflict);bad.object="next";assert(q.receive(bad,"a",pin,true)==Receipt::Stored);
    bad={"local-event","a","new",9,text};assert(q.receive(bad,"a",pin,true)==Receipt::Conflict);
    bad={"new-event","a","local-object",9,text};assert(q.receive(bad,"a",pin,true)==Receipt::Conflict);
    bad={"delete-event","a","new",9,text};assert(q.receive(bad,"a",pin,true)==Receipt::Conflict);
    bad={"new-event","a","deleted-object",9,text};assert(q.receive(bad,"a",pin,true)==Receipt::Tombstoned);
    bad={"invalid/id","a","new",9,text};assert(q.receive(bad,"a",pin,true)==Receipt::Rejected);
    bad={"later","a","later-object",10,text};assert(q.receive(bad,"a",pin,true)==Receipt::Stored);
    bad={"earlier","a","earlier-object",5,text};assert(q.receive(bad,"a",pin,true)==Receipt::Stored);}
    assert(sqlite3_close(db)==SQLITE_OK);assert(sqlite3_open(argv[3],&db)==SQLITE_OK);
    {TextInbox q(db);assert(q.receive(e,"a",pin,true)==Receipt::Duplicate);sql("UPDATE dk_devices SET trust_state=2 WHERE device_uuid='a'");assert(q.receive(e,"a",pin,true)==Receipt::Rejected);}
    sqlite3_stmt* check=nullptr;assert(sqlite3_prepare_v2(db,"SELECT (SELECT count(*) FROM Main),(SELECT count(*) FROM Data),(SELECT count(*) FROM dk_text_inbox)",-1,&check,nullptr)==SQLITE_OK);assert(sqlite3_step(check)==SQLITE_ROW);assert(sqlite3_column_int(check,0)==3&&sqlite3_column_int(check,1)==4&&sqlite3_column_int(check,2)==4);sqlite3_finalize(check);
    assert(sqlite3_close(db)==SQLITE_OK);std::filesystem::remove(argv[3]);
}
