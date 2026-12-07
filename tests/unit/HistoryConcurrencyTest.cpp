#include <sqlite3.h>
#include "ClipMutationJob.h"
#include "PreviewOverwriteJob.h"
#include "HistoryReader.h"
#include "BackgroundTask.h"
#include "LatestQuery.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <future>
#include <iostream>
#include <set>
#include <string>
#include <thread>
using namespace std::chrono_literals;
static void exec(sqlite3* db,const char* sql){assert(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);}
static sqlite3* openDb(const std::string& path){
 sqlite3* db=nullptr;assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);assert(sqlite3_busy_timeout(db,5000)==SQLITE_OK);return db;
}
static long long scalar(sqlite3* db,const char* sql){
 sqlite3_stmt* st=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&st,nullptr)==SQLITE_OK);
 assert(sqlite3_step(st)==SQLITE_ROW);const auto value=sqlite3_column_int64(st,0);sqlite3_finalize(st);return value;
}
int main(int argc,char** argv){
 assert(argc==2);const std::string path=argv[1];std::remove(path.c_str());
 auto db=openDb(path);
 exec(db,R"SQL(
 PRAGMA journal_mode=WAL;
 CREATE TABLE Main(lID INTEGER PRIMARY KEY AUTOINCREMENT,lDate INTEGER,mText TEXT,lShortCut INTEGER,lDontAutoDelete INTEGER,CRC INTEGER,bIsGroup INTEGER,lParentID INTEGER,QuickPasteText TEXT,clipOrder REAL,clipGroupOrder REAL,globalShortCut INTEGER,lastPasteDate INTEGER,stickyClipOrder REAL,stickyClipGroupOrder REAL,MoveToGroupShortCut INTEGER,GlobalMoveToGroupShortCut INTEGER);
 CREATE TABLE Data(lID INTEGER PRIMARY KEY AUTOINCREMENT,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);
 CREATE INDEX Data_ParentId_Format ON Data(lParentID,strClipBoardFormat);
 CREATE TABLE MainDeletes(clipID INTEGER,modifiedDate);
 CREATE TRIGGER delete_data_trigger BEFORE DELETE ON Main BEGIN INSERT INTO MainDeletes VALUES(old.lID,datetime('now')); END;
 INSERT INTO Main VALUES(1,100,'anchor',0,0,11,0,-1,'',1,0,0,0,-2147483647,-2147483647,0,0);
 INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(1,'CF_UNICODETEXT',X'61000000');
 )SQL");
 sqlite3_close(db);
 // A second connection simulates native capture commits. This is not the
 // Windows clipboard capture implementation; the fixture tests SQLite isolation.
 constexpr int rounds=64;
 std::promise<void> go;auto gate=go.get_future().share();
 std::atomic<int> captured{0},reads{0};
 std::thread capture([&]{
  auto c=openDb(path);gate.wait();
  for(int i=0;i<rounds;++i){
   exec(c,"BEGIN IMMEDIATE; INSERT INTO Main(lDate,mText,lDontAutoDelete,CRC,bIsGroup,lParentID,clipOrder,clipGroupOrder,stickyClipOrder,stickyClipGroupOrder) SELECT 200,'capture',0,99,0,-1,coalesce(max(clipOrder),0)+1,0,-2147483647,-2147483647 FROM Main; INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(last_insert_rowid(),'CF_UNICODETEXT',X'63000000'); COMMIT;");
   ++captured;
   std::this_thread::yield();
  }
  assert(sqlite3_close(c)==SQLITE_OK);
 });
 using Page=std::pair<dk::PanelPage,dk::PanelPage>;
 std::atomic<unsigned> notifications{0};
 dk::LatestQuery<int,Page> reader([&](const int&,const std::atomic<bool>& cancelled){
  dk::HistoryReader r(path,&cancelled);auto p=r.queryLayers({},0,48,0);
  std::set<std::int64_t> ids;
  for(const auto& row:p.first.rows){assert(row.stickyOrder!=-2147483647.);assert(ids.insert(row.id).second);}
  for(const auto& row:p.second.rows){assert(row.stickyOrder==-2147483647.);assert(ids.insert(row.id).second);}
  ++reads;return p;
 },[&]{++notifications;});
 dk::BackgroundTaskGate writes;
 dk::BackgroundTaskSlot<dk::ClipMutationResult> mutation(writes);
 dk::BackgroundTaskSlot<dk::PreviewOverwriteResult> save(writes);
 const auto started=std::chrono::steady_clock::now();
 go.set_value();
 for(int i=0;i<rounds;++i){
  const auto generation=reader.submit(i);
  dk::ClipMutationRequest request{path,dk::ClipMutationKind::pin,{1},0,(i%2)==0};
  assert(mutation.start([request]{return dk::mutateClips(request);}));
  assert(!save.start([]{return dk::PreviewOverwriteResult{};}));
  assert(mutation.wait_for(8s)==std::future_status::ready);
  assert(mutation.get().committed);
  dk::PreviewOverwriteRequest create;create.path=path;create.description=u"save";create.text=u"save";create.crc=22;
  assert(save.start([create]{return dk::savePreviewAsNew(create);}));
  assert(save.wait_for(8s)==std::future_status::ready);assert(save.get().saved>1);
  // Keep exercising supersession without assuming when the worker is scheduled.
  if(auto done=reader.take()){assert(done->generation==generation);if(done->value)assert(!done->value->second.rows.empty()||!done->value->first.rows.empty());}
 }
 capture.join();assert(captured==rounds);
 auto finalGeneration=reader.submit(rounds);
 auto deadline=std::chrono::steady_clock::now()+8s;
 bool finalSeen=false;
 while(std::chrono::steady_clock::now()<deadline){
  if(auto done=reader.take()){assert(done->generation==finalGeneration&&done->value);finalSeen=true;break;}
  std::this_thread::sleep_for(1ms);
 }
 assert(finalSeen&&reads>0&&notifications>0);reader.stop();
 // Destruction/drain must finish a real database write, not just a promise.
 dk::PreviewOverwriteRequest last;last.path=path;last.text=u"drained";last.description=u"drained";last.crc=33;
 assert(save.start([last]{return dk::savePreviewAsNew(last);}));
 save.drain();assert(!writes.occupied()&&!save.valid());
 db=openDb(path);
 assert(scalar(db,"SELECT count(*) FROM Main")==2*rounds+2);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE mText='capture'")==rounds);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE mText='save'")==rounds);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE mText='drained'")==1);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE lID=1 AND stickyClipOrder=-2147483647")==1);
 assert(scalar(db,"SELECT count(*) FROM Data")==2*rounds+2);
 assert(scalar(db,"SELECT count(*) FROM Data d LEFT JOIN Main m ON m.lID=d.lParentID WHERE m.lID IS NULL")==0);
 assert(scalar(db,"SELECT count(*) FROM Main m WHERE NOT EXISTS(SELECT 1 FROM Data d WHERE d.lParentID=m.lID)")==0);
 assert(scalar(db,"SELECT count(DISTINCT clipOrder) FROM Main")==2*rounds+2);
 assert(scalar(db,"SELECT count(*) FROM pragma_integrity_check WHERE integrity_check='ok'")==1);
 assert(sqlite3_close(db)==SQLITE_OK);
 std::cout<<"Concurrent fixture: "<<rounds<<" captures, "<<rounds<<" mutations, "<<rounds+1<<" saves, "<<reads<<" completed reads; wall time "<<std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count()<<" ms\n";
 std::remove(path.c_str());return 0;
}
