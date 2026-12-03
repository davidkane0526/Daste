#include <sqlite3.h>
#include "ExistingDittoDb.h"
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
int main(){
 auto current=freshPath(),source=freshPath(),merged=freshPath(),bad=freshPath();
 auto db=open(current);schema(db);
 exec(db,"INSERT INTO Main VALUES(1,100,'same',0,0,42,0,-1,'',1,0,-2147483647,-2147483647,0,0); INSERT INTO Data VALUES(1,1,'CF_UNICODETEXT',X'6100'); INSERT INTO Types VALUES(1,'CF_UNICODETEXT'); INSERT INTO CopyBuffers VALUES(1,1,1); INSERT INTO MainDeletes VALUES(10,100)");
 sqlite3_close(db);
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
 assert(dk::mergeDittoDb(current.c_str(),source.c_str(),merged.c_str()));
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
 DeleteFileW(current.c_str());DeleteFileW(source.c_str());DeleteFileW(merged.c_str());
}
