#include <sqlite3.h>
#include "ExistingDittoDb.h"
#include "DatabaseMergeJob.h"
#include "PreviewOverwriteJob.h"
#include "../../DK/Services/BackgroundTask.h"
#include <cassert>
#include <string>

static std::wstring freshPath(){
 wchar_t root[MAX_PATH]{},file[MAX_PATH]{};
 assert(GetTempPathW(MAX_PATH,root)>0);
 assert(GetTempFileNameW(root,L"dsm",0,file)!=0);
 assert(DeleteFileW(file));
 return file;
}
static void exec(sqlite3* db,const char* sql){assert(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);}
static sqlite3* open(const std::wstring& path,int flags=SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE){
 sqlite3* db=nullptr;auto utf8=dk::sqliteUtf8Path(path.c_str());
 assert(sqlite3_open_v2(utf8.c_str(),&db,flags,nullptr)==SQLITE_OK);return db;
}
static long long query(sqlite3* db,const char* sql){
 sqlite3_stmt* st=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&st,nullptr)==SQLITE_OK);
 assert(sqlite3_step(st)==SQLITE_ROW);auto value=sqlite3_column_int64(st,0);sqlite3_finalize(st);return value;
}
static void schema(sqlite3* db){
 exec(db,R"SQL(
 CREATE TABLE Main(lID INTEGER PRIMARY KEY,lDate INTEGER,mText TEXT,lShortCut INTEGER,lDontAutoDelete INTEGER,CRC INTEGER,bIsGroup INTEGER,lParentID INTEGER,QuickPasteText TEXT,clipOrder REAL,clipGroupOrder REAL,stickyClipOrder REAL,stickyClipGroupOrder REAL,globalShortCut INTEGER,lastPasteDate INTEGER DEFAULT 0);
 CREATE TABLE Data(lID INTEGER PRIMARY KEY,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);
 CREATE TABLE Types(lID INTEGER PRIMARY KEY,TypeText TEXT);
 CREATE TABLE CopyBuffers(lID INTEGER PRIMARY KEY,lClipID INTEGER,lCopyBuffer INTEGER);
 CREATE TABLE MainDeletes(clipID INTEGER,modifiedDate INTEGER);
 )SQL");
}
int wmain(int argc,wchar_t** argv){
 if(argc==3&&std::wstring(argv[1])==L"--interrupt-private"){
  dk::DatabasePublication staged(argv[2]);if(!staged.reserve())return 10;
  auto db=open(staged.path());schema(db);exec(db,"BEGIN IMMEDIATE; INSERT INTO Main(lID,mText) VALUES(1,'unfinished')");
  // Actual abnormal process exit: no SQLite close or RAII destructor.
  ExitProcess(73);
 }
 auto current=freshPath(),source=freshPath(),merged=freshPath(),bad=freshPath();
 auto db=open(current);schema(db);
 exec(db,"INSERT INTO Main VALUES(1,100,'same',0,0,42,0,-1,'',1,0,-2147483647,-2147483647,0,0); INSERT INTO Data VALUES(1,1,'CF_UNICODETEXT',X'6100'); INSERT INTO Types VALUES(1,'CF_UNICODETEXT'); INSERT INTO CopyBuffers VALUES(1,1,1); INSERT INTO MainDeletes VALUES(10,100)");
 // Keep an active WAL writer open while backing up committed data.
 exec(db,"PRAGMA journal_mode=WAL; INSERT INTO MainDeletes VALUES(11,101); BEGIN IMMEDIATE; INSERT INTO MainDeletes VALUES(12,102)");
 auto snapshot=freshPath();assert(dk::backupDittoDb(current.c_str(),snapshot.c_str()));
 auto copied=open(snapshot,SQLITE_OPEN_READONLY);assert(query(copied,"SELECT count(*) FROM MainDeletes WHERE clipID=11")==1&&query(copied,"SELECT count(*) FROM MainDeletes WHERE clipID=12")==0);sqlite3_close(copied);
 assert(dk::databaseSidecarsAbsent(snapshot));assert(!dk::backupDittoDb(current.c_str(),snapshot.c_str()));
 exec(db,"ROLLBACK; DELETE FROM MainDeletes WHERE clipID=11");sqlite3_close(db);DeleteFileW(snapshot.c_str());
 db=open(source);schema(db);
 exec(db,R"SQL(
 INSERT INTO Main VALUES(1,200,'same',0,0,42,0,-1,'',9,0,-2147483647,-2147483647,0,0);
 INSERT INTO Main VALUES(2,200,'same',0,200,42,0,-1,'',8,0,5,-2147483647,0,0);
 INSERT INTO Main VALUES(3,200,'board',0,0,0,1,-1,'',7,0,-2147483647,-2147483647,0,0);
 INSERT INTO Main VALUES(4,200,'child',0,0,43,0,3,'',6,1,-2147483647,3,0,0);
 INSERT INTO Main VALUES(5,200,'same',0,0,42,0,-1,'',5,0,-2147483647,-2147483647,0,0);
 INSERT INTO Data VALUES(1,1,'CF_UNICODETEXT',X'6100'),(2,2,'CF_UNICODETEXT',X'6100'),(3,4,'CF_DIB',X'010203'),(4,5,'CF_UNICODETEXT',X'6200');
 INSERT INTO Types VALUES(1,'CF_UNICODETEXT'),(2,'CF_DIB');
 INSERT INTO CopyBuffers VALUES(1,2,1),(2,4,2);
 )SQL");
 sqlite3_close(db);
 // Exercise the production background service against real SQLite files.
 dk::BackgroundTaskGate databaseGate;
 dk::BackgroundTaskSlot<dk::DatabaseMergeResult> task(databaseGate);
 assert(dk::launchBackgroundTask(task,[current,source]{return dk::runDatabaseMerge(current,source,true);}));
 assert(task.wait_for(std::chrono::seconds(30))==std::future_status::ready);
 auto result=task.get();
 assert(result.full&&result.current==current&&result.source==source&&result.count>=0);
 assert(!result.destination.empty()&&dk::compatibleDittoDb(result.destination.c_str()));
 merged=result.destination;
 db=open(merged,SQLITE_OPEN_READONLY);
 assert(query(db,"SELECT count(*) FROM Main")==5);
 assert(query(db,"SELECT count(*) FROM Data")==4);
 assert(query(db,"SELECT count(*) FROM Main WHERE lDontAutoDelete=200 AND stickyClipOrder=5")==1);
 assert(query(db,"SELECT count(*) FROM Main c JOIN Main p ON p.lID=c.lParentID JOIN Data d ON d.lParentID=c.lID WHERE p.bIsGroup=1 AND c.mText='child' AND c.stickyClipGroupOrder=3 AND d.ooData=X'010203'")==1);
 assert(query(db,"SELECT count(*) FROM Main WHERE lID>10")==4);
 assert(query(db,"SELECT count(*) FROM CopyBuffers WHERE lCopyBuffer=1 AND lClipID=1")==1);
 assert(query(db,"SELECT count(*) FROM CopyBuffers b JOIN Main m ON m.lID=b.lClipID WHERE b.lCopyBuffer=2 AND m.mText='child'")==1);
 assert(query(db,"SELECT count(*) FROM Types")==2);
 sqlite3_close(db);
 auto protectedOnly=freshPath();
 assert(dk::dittoClipCount(source.c_str(),true)==2);
 assert(dk::mergeDittoDb(current.c_str(),source.c_str(),protectedOnly.c_str(),true));
 db=open(protectedOnly,SQLITE_OPEN_READONLY);
 assert(query(db,"SELECT count(*) FROM Main")==3);
 assert(query(db,"SELECT count(*) FROM Data")==2);
 assert(query(db,"SELECT count(*) FROM Main WHERE lID=1 AND lDontAutoDelete=200 AND stickyClipOrder=5")==1);
 assert(query(db,"SELECT count(*) FROM Main c JOIN Main p ON p.lID=c.lParentID JOIN Data d ON d.lParentID=c.lID WHERE p.bIsGroup=1 AND c.stickyClipGroupOrder=3 AND d.ooData=X'010203'")==1);
 assert(query(db,"SELECT count(*) FROM CopyBuffers")==1);
 sqlite3_close(db);
 DeleteFileW(protectedOnly.c_str());
 assert(!dk::mergeDittoDb(current.c_str(),source.c_str(),merged.c_str()));
 db=open(current,SQLITE_OPEN_READONLY);assert(query(db,"SELECT count(*) FROM Main")==1);sqlite3_close(db);
 db=open(source);assert(query(db,"SELECT count(*) FROM Main")==5);exec(db,"UPDATE Main SET lParentID=999 WHERE lID=4");sqlite3_close(db);
 assert(!dk::mergeDittoDb(current.c_str(),source.c_str(),bad.c_str()));
 assert(!dk::existingLocalDb(bad.c_str()));
 // Race a public destination into existence after private reservation.
 auto race=freshPath();{dk::DatabasePublication staged(race.c_str());assert(staged.reserve());assert(dk::copyDittoToPrivate(current.c_str(),staged.path()));auto other=open(race);schema(other);exec(other,"INSERT INTO Main(lID,mText) VALUES(99,'keep')");sqlite3_close(other);assert(!staged.publish());}
 db=open(race,SQLITE_OPEN_READONLY);assert(query(db,"SELECT count(*) FROM Main WHERE lID=99")==1);sqlite3_close(db);DeleteFileW(race.c_str());
 // Crash a separate process while its private SQLite transaction is open.
 auto interrupted=freshPath();wchar_t executable[32768]{};assert(GetModuleFileNameW(nullptr,executable,32768)>0);
 std::wstring command=std::wstring(1,wchar_t(34))+executable+wchar_t(34)+L" --interrupt-private "+wchar_t(34)+interrupted+wchar_t(34);
 STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};assert(CreateProcessW(executable,command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi));CloseHandle(pi.hThread);
 assert(WaitForSingleObject(pi.hProcess,15000)==WAIT_OBJECT_0);DWORD code=0;assert(GetExitCodeProcess(pi.hProcess,&code)&&code==73);CloseHandle(pi.hProcess);
 assert(!dk::existingLocalDb(interrupted.c_str()));
 WIN32_FIND_DATAW item{};auto mask=interrupted+L".daste-*.partial";auto h=FindFirstFileW(mask.c_str(),&item);assert(h!=INVALID_HANDLE_VALUE);FindClose(h);
 auto partial=interrupted.substr(0,interrupted.find_last_of(L"\\\\/")+1)+item.cFileName;
 assert(dk::backupDittoDb(current.c_str(),interrupted.c_str()));assert(dk::compatibleDittoDb(interrupted.c_str()));
 DeleteFileW((partial+L"-journal").c_str());DeleteFileW(partial.c_str());DeleteFileW(interrupted.c_str());
 // Dedicated writer fixture: conflict, real write lock, atomic rollback,
 // protected recovery bytes and a successful independent-connection write.
 auto edit=freshPath();db=open(edit);schema(db);
 exec(db,"ALTER TABLE Main ADD COLUMN MoveToGroupShortCut INTEGER DEFAULT 0; ALTER TABLE Main ADD COLUMN GlobalMoveToGroupShortCut INTEGER DEFAULT 0; INSERT INTO Main(lID,lDate,mText,CRC,bIsGroup,lParentID,clipOrder,stickyClipOrder,stickyClipGroupOrder) VALUES(1,100,'a',42,0,-1,1,-2147483647,-2147483647); INSERT INTO Data VALUES(1,1,'CF_UNICODETEXT',X'61000000')");
 dk::PreviewOverwriteRequest request;request.path=dk::sqliteUtf8Path(edit.c_str());request.source=1;request.revision={true,42,{{"CF_UNICODETEXT",{0x61,0,0,0}}}};request.text=u"new";request.description=u"new";request.crc=43;
 auto stale=request;stale.revision.crc=99;assert(dk::overwritePreview(stale).conflict);
 exec(db,"BEGIN IMMEDIATE");
 dk::BackgroundTaskSlot<dk::PreviewOverwriteResult> write(databaseGate);
 assert(dk::launchBackgroundTask(write,[request]{return dk::overwritePreview(request);}));
 assert(write.wait_for(std::chrono::milliseconds(0))==std::future_status::timeout);
 assert(write.wait_for(std::chrono::seconds(8))==std::future_status::ready);
 auto locked=write.get();assert(!locked.saved&&!locked.conflict);exec(db,"ROLLBACK");
 exec(db,"CREATE TRIGGER fail_update BEFORE UPDATE ON Main BEGIN SELECT RAISE(ABORT,'fixture'); END");
 assert(!dk::overwritePreview(request).saved);
 assert(query(db,"SELECT count(*) FROM Main")==1&&query(db,"SELECT count(*) FROM Data WHERE ooData=X'61000000'")==1);
 exec(db,"DROP TRIGGER fail_update");
 assert(dk::launchBackgroundTask(write,[request]{return dk::overwritePreview(request);}));
 assert(write.wait_for(std::chrono::seconds(8))==std::future_status::ready);
 auto saved=write.get();assert(saved.saved==1&&saved.backup>1&&!saved.conflict);
 assert(query(db,"SELECT count(*) FROM Main WHERE lDontAutoDelete>0 AND CRC=42")==1);
 assert(query(db,"SELECT count(*) FROM Data WHERE lParentID=1 AND ooData=X'6E00650077000000'")==1);
 assert(query(db,"SELECT count(*) FROM Data WHERE lParentID<>1 AND ooData=X'61000000'")==1);
 auto create=request;create.source=0;create.text=u"new clip";create.description=u"new clip";create.crc=44;
 auto created=dk::savePreviewAsNew(create);
 assert(created.saved>1&&created.backup==0&&!created.conflict&&created.crc==44);
 assert(query(db,"SELECT count(*) FROM Main WHERE mText='new clip' AND CRC=44 AND clipOrder=2")==1);
 assert(query(db,"SELECT count(*) FROM Data WHERE lParentID=(SELECT lID FROM Main WHERE mText='new clip') AND strClipBoardFormat='CF_UNICODETEXT' AND ooData=X'6E0065007700200063006C00690070000000'")==1);
 assert(dk::overwritePreview(request).conflict);
 sqlite3_close(db);DeleteFileW(edit.c_str());
 DeleteFileW(current.c_str());DeleteFileW(source.c_str());DeleteFileW(merged.c_str());
}
