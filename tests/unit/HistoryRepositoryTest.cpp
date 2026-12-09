#include "DittoHistoryRepository.h"
#include <sqlite3.h>
#include <cassert>
#include <cstdio>
#include <string>
static void exec(sqlite3* db,const char* sql){assert(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);}
static long long scalar(sqlite3* db,const char* sql){
 sqlite3_stmt* s=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&s,nullptr)==SQLITE_OK);
 assert(sqlite3_step(s)==SQLITE_ROW);auto n=sqlite3_column_int64(s,0);sqlite3_finalize(s);return n;
}
int main(int argc,char** argv){
 assert(argc==2);const std::string path=argv[1];std::remove(path.c_str());
 sqlite3* db=nullptr;assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);
 exec(db,R"SQL(
 CREATE TABLE Main(
  lID INTEGER PRIMARY KEY,lDate INTEGER,mText TEXT,lShortCut INTEGER DEFAULT 0,
  lDontAutoDelete INTEGER DEFAULT 0,CRC INTEGER DEFAULT 0,bIsGroup INTEGER DEFAULT 0,
  lParentID INTEGER DEFAULT -1,QuickPasteText TEXT,clipOrder REAL DEFAULT 0,
  clipGroupOrder REAL DEFAULT 0,globalShortCut INTEGER,lastPasteDate INTEGER,
  stickyClipOrder REAL DEFAULT -2147483647,stickyClipGroupOrder REAL DEFAULT -2147483647,
  MoveToGroupShortCut INTEGER,GlobalMoveToGroupShortCut INTEGER);
 CREATE TABLE Data(lID INTEGER PRIMARY KEY,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);
 CREATE TABLE Types(lID INTEGER,TypeText TEXT);
 CREATE TABLE CopyBuffers(lClipID INTEGER,lCopyBuffer BLOB);
 CREATE TABLE MainDeletes(clipID INTEGER,modifiedDate);
 CREATE TRIGGER delete_queue BEFORE DELETE ON Main BEGIN INSERT INTO MainDeletes VALUES(old.lID,datetime('now')); END;
 INSERT INTO Main(lID,lDate,mText,bIsGroup,lParentID,clipOrder,clipGroupOrder) VALUES
 (1,1700000001,'alpha',0,-1,1,1),(2,1700000002,'中文 record',0,-1,2,2),(10,1700000000,'Old board',1,-1,0,0);
 INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(1,'CF_UNICODETEXT',X'61006c007000680061000000');
 )SQL");
 assert(sqlite3_close(db)==SQLITE_OK);
 {
  dk::DittoHistoryRepository repository(path);
  dk::IHistoryViewRepository& api=repository;
  assert(api.detail(1).id==1);
  assert(!api.saveEdit({},false).saved);
  auto page=api.query({{},0,1});assert(page.records.size()==1&&page.records[0].id==2&&page.hasMore);
  auto next=api.query({{},page.records.back().id,10});assert(next.records.size()==1&&next.records[0].id==1&&!next.hasMore);
  assert(api.query({"中文",0,10}).records.size()==1);
  assert(api.query({"' OR 1=1 --",0,10}).records.empty());
  assert(!dk::validHistoryQuery({{},0,201}));
  bool rejected=false;try{api.query({{},0,201});}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
  assert(api.mutate({dk::HistoryMutationKind::favorite,{1},0,true}).committed());
  auto favorites=api.queryLayers({},0,10,0,0,true);
  assert(favorites.second.rows.size()==1&&favorites.second.rows[0].id==1&&favorites.second.rows[0].favorite);
  auto created=api.mutate({dk::HistoryMutationKind::createBoard,{},0,false,u"New board"});
  assert(created.committed()&&created.createdId>10);
  dk::HistoryMutationRequest rename{dk::HistoryMutationKind::renameBoard,{created.createdId},0,false,u"Renamed"};
  assert(api.mutate(rename).committed());
  assert(api.queryLayers({},0,10,0).second.boards.size()==2);
  assert(api.mutate({dk::HistoryMutationKind::moveBoard,{2},created.createdId}).committed());
  auto board=api.queryLayers({},0,10,0,created.createdId);
  assert(board.second.rows.size()==1&&board.second.rows[0].id==2);
  assert(api.mutate({dk::HistoryMutationKind::pin,{2},created.createdId,true}).committed());
  auto pinned=api.queryLayers({},0,10,0,created.createdId);
  assert(pinned.first.rows.size()==1&&pinned.first.rows[0].id==2);
  assert(api.mutate({dk::HistoryMutationKind::removeBoard,{created.createdId}}).status==dk::RepositoryStatus::failed);
  auto empty=api.mutate({dk::HistoryMutationKind::createBoard,{},0,false,u"Disposable"});
  assert(empty.committed()&&api.mutate({dk::HistoryMutationKind::removeBoard,{empty.createdId}}).committed());
  assert(api.mutate({dk::HistoryMutationKind::remove,{1}}).committed());
  assert(api.query({{},0,10}).records.size()==1);
  dk::HistoryMutationRequest duplicate{dk::HistoryMutationKind::favorite,{2,2},0,true};
  assert(api.mutate(duplicate).status==dk::RepositoryStatus::invalidRequest);
 }
 assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);
 assert(scalar(db,"SELECT count(*) FROM Data WHERE lParentID=1")==1);
 assert(scalar(db,"SELECT count(*) FROM MainDeletes WHERE clipID=1")==1);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE lID=1")==0);
 assert(sqlite3_close(db)==SQLITE_OK);std::remove(path.c_str());
}
