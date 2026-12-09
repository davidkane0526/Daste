#include <sqlite3.h>
#include "ClipMutationJob.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <future>
#include <chrono>
static void exec(sqlite3* db,const char* sql){assert(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);}
static long long scalar(sqlite3* db,const char* sql){
 sqlite3_stmt* s=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&s,nullptr)==SQLITE_OK);
 assert(sqlite3_step(s)==SQLITE_ROW);auto n=sqlite3_column_int64(s,0);sqlite3_finalize(s);return n;
}
int main(int argc,char** argv){
 assert(argc==2);std::string path=argv[1];std::remove(path.c_str());sqlite3* db=nullptr;assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);
 exec(db,R"SQL(
 CREATE TABLE Main(lID INTEGER PRIMARY KEY,bIsGroup INTEGER,lParentID INTEGER,lDontAutoDelete INTEGER,stickyClipOrder REAL,stickyClipGroupOrder REAL,CRC INTEGER);
 CREATE TABLE MainDeletes(clipID INTEGER,modifiedDate);
 CREATE TABLE Data(lParentID INTEGER,ooData BLOB);
 CREATE TABLE CopyBuffers(lClipID INTEGER);
 CREATE TRIGGER delete_data_trigger BEFORE DELETE ON Main BEGIN INSERT INTO MainDeletes VALUES(old.lID,datetime('now')); END;
 CREATE TRIGGER MainDeletes_delete_data_trigger BEFORE DELETE ON MainDeletes BEGIN DELETE FROM Data WHERE lParentID=old.clipID; DELETE FROM CopyBuffers WHERE lClipID=old.clipID; END;
 INSERT INTO Main VALUES(1,0,-1,0,-2147483647,-2147483647,11),(2,0,10,0,-2147483647,-2147483647,22),(3,0,10,0,5,8,33),(10,1,-1,0,-2147483647,-2147483647,0);
 INSERT INTO Data VALUES(1,X'0102'); INSERT INTO CopyBuffers VALUES(1);
 ALTER TABLE Main ADD COLUMN lDate INTEGER;
 ALTER TABLE Main ADD COLUMN mText TEXT;
 ALTER TABLE Main ADD COLUMN clipOrder REAL;
 ALTER TABLE Main ADD COLUMN clipGroupOrder REAL;
 UPDATE Main SET clipOrder=lID,clipGroupOrder=lID;
 )SQL");
 using K=dk::ClipMutationKind;
 auto run=[&](K k,std::vector<std::int64_t> ids,bool on=false,std::int64_t group=0){return dk::mutateClips({path,k,std::move(ids),group,on});};
 assert(run(K::favorite,{1,2},true).count==2);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE lDontAutoDelete>0")==2);
 assert(!run(K::favorite,{1,99},false).committed);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE lDontAutoDelete>0")==2);
 exec(db,"CREATE TRIGGER fail_second BEFORE UPDATE OF lDontAutoDelete ON Main WHEN old.lID=2 BEGIN SELECT RAISE(ABORT,'fixture'); END;");
 assert(!run(K::favorite,{1,2},false).committed);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE lDontAutoDelete>0")==2);
 exec(db,"DROP TRIGGER fail_second");
 assert(run(K::favorite,{1,2},false).committed);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE lDontAutoDelete>0")==0);
 assert(run(K::pin,{1},true).committed);assert(scalar(db,"SELECT stickyClipOrder FROM Main WHERE lID=1")==6);
 assert(run(K::pin,{2},true,10).committed);assert(scalar(db,"SELECT stickyClipGroupOrder FROM Main WHERE lID=2")==9);
 assert(scalar(db,"SELECT stickyClipOrder FROM Main WHERE lID=2")==-2147483647);
 assert(!run(K::pin,{1},true,10).committed);
 assert(run(K::pin,{2},false,10).committed);assert(scalar(db,"SELECT stickyClipGroupOrder FROM Main WHERE lID=2")==-2147483647);
 assert(scalar(db,"SELECT CRC FROM Main WHERE lID=2")==22);
 // Global pinned order is independent of normal and group order.
 dk::ClipMutationRequest pinned{path,K::insertPinnedOrder,{3,1},0,true,{},5.,6.};
 assert(dk::mutateClips(pinned).committed);
 assert(scalar(db,"SELECT stickyClipOrder FROM Main WHERE lID=3")==2&&scalar(db,"SELECT stickyClipOrder FROM Main WHERE lID=1")==1);
 assert(scalar(db,"SELECT clipOrder FROM Main WHERE lID=3")==3&&scalar(db,"SELECT stickyClipGroupOrder FROM Main WHERE lID=3")==8);
 assert(!dk::mutateClips(pinned).committed); // stale rank
 assert(!dk::mutateClips({path,K::insertPinnedOrder,{2,3},0,true,{},-2147483647.,2.}).committed);
 assert(run(K::pin,{2},true,10).committed);
 assert(dk::mutateClips({path,K::insertPinnedOrder,{3,2},10,true,{},8.,9.}).committed);
 assert(scalar(db,"SELECT stickyClipGroupOrder FROM Main WHERE lID=3")==2&&scalar(db,"SELECT stickyClipOrder FROM Main WHERE lID=3")==2);
 assert(run(K::pin,{2},false,10).committed);
 assert(!run(K::remove,{10}).committed);
 dk::ClipMutationRequest create{path,K::createBoard,{},0,false,u"Board 'quoted'"};
 auto board=dk::mutateClips(create);assert(board.committed&&board.createdId>10);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE bIsGroup=1 AND mText='Board ''quoted''' AND lDontAutoDelete>0")==1);
 dk::ClipMutationRequest rename{path,K::renameBoard,{board.createdId},0,false,u"Renamed"};
 assert(dk::mutateClips(rename).committed);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE mText='Renamed' AND bIsGroup=1")==1);
 rename.ids={2};assert(!dk::mutateClips(rename).committed);
 assert(!run(K::moveBoard,{1,2},false,99).committed);
 exec(db,"CREATE TRIGGER fail_move BEFORE UPDATE OF lParentID ON Main WHEN old.lID=2 BEGIN SELECT RAISE(ABORT,'fixture'); END;");
 assert(!run(K::moveBoard,{1,2},false,board.createdId).committed);
 assert(scalar(db,"SELECT lParentID FROM Main WHERE lID=1")==-1);
 exec(db,"DROP TRIGGER fail_move");
 assert(run(K::moveBoard,{1,2},false,board.createdId).count==2);
 assert(scalar(db,"SELECT clipGroupOrder FROM Main WHERE lID=1")==0);
 assert(scalar(db,"SELECT clipGroupOrder FROM Main WHERE lID=2")==1);
 assert(scalar(db,"SELECT clipOrder FROM Main WHERE lID=1")==1);
 // Unpin the globally pinned first clip; group order remains independent.
 assert(run(K::pin,{1},false).committed);
 dk::ClipMutationRequest reorder{path,K::insertOrder,{1,2},board.createdId,true,{},0.,1.};
 assert(dk::mutateClips(reorder).committed);
 assert(scalar(db,"SELECT clipGroupOrder FROM Main WHERE lID=1")==2);
 assert(!dk::mutateClips(reorder).committed); // stale observed source rank
 dk::ClipMutationRequest swap{path,K::swapOrder,{1,2},board.createdId,false,{},2.,1.};
 assert(dk::mutateClips(swap).committed);
 assert(scalar(db,"SELECT clipGroupOrder FROM Main WHERE lID=1")==1);
 assert(scalar(db,"SELECT clipGroupOrder FROM Main WHERE lID=2")==2);
 assert(run(K::moveBoard,{1},false,-1).committed);
 assert(scalar(db,"SELECT lParentID FROM Main WHERE lID=1")==-1);
 assert(scalar(db,"SELECT clipGroupOrder FROM Main WHERE lID=1")==1);
 exec(db,"BEGIN IMMEDIATE");
 auto locked=std::async(std::launch::async,[&]{return run(K::favorite,{2},true);});
 assert(locked.wait_for(std::chrono::seconds(6))==std::future_status::ready);assert(!locked.get().committed);exec(db,"ROLLBACK");
 exec(db,"DROP TRIGGER delete_data_trigger");
 assert(!run(K::remove,{1}).committed);assert(scalar(db,"SELECT count(*) FROM Main WHERE lID=1")==1);
 exec(db,"CREATE TRIGGER delete_data_trigger BEFORE DELETE ON Main BEGIN INSERT INTO MainDeletes VALUES(old.lID,datetime('now')); END;");
 assert(run(K::remove,{1}).committed);assert(scalar(db,"SELECT count(*) FROM Main WHERE lID=1")==0);
 assert(scalar(db,"SELECT count(*) FROM MainDeletes WHERE clipID=1")==1);assert(scalar(db,"SELECT count(*) FROM Data WHERE lParentID=1")==1);
 exec(db,"DELETE FROM MainDeletes WHERE clipID=1");assert(scalar(db,"SELECT count(*) FROM Data")==0);assert(scalar(db,"SELECT count(*) FROM CopyBuffers")==0);
 sqlite3_close(db);std::remove(path.c_str());return 0;
}
