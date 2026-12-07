#include <sqlite3.h>
#include "PreviewOverwriteJob.h"
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>
static void exec(sqlite3* db,const char* sql){assert(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);}
static sqlite3* openDb(const std::string& path){sqlite3* db=nullptr;assert(sqlite3_open(path.c_str(),&db)==SQLITE_OK);return db;}
static long long scalar(sqlite3* db,const char* sql){
 sqlite3_stmt* st=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&st,nullptr)==SQLITE_OK);
 assert(sqlite3_step(st)==SQLITE_ROW);const auto v=sqlite3_column_int64(st,0);sqlite3_finalize(st);return v;
}
static std::vector<std::uint8_t> utf16(const std::u16string& s){
 std::vector<std::uint8_t> out;out.reserve((s.size()+1)*2);
 for(char16_t c:s){out.push_back(static_cast<std::uint8_t>(c&255));out.push_back(static_cast<std::uint8_t>(c>>8));}
 out.push_back(0);out.push_back(0);return out;
}
static void addBlob(sqlite3* db,std::int64_t id,const char* format,const std::vector<std::uint8_t>& bytes){
 sqlite3_stmt* st=nullptr;assert(sqlite3_prepare_v2(db,"INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(?1,?2,?3)",-1,&st,nullptr)==SQLITE_OK);
 assert(sqlite3_bind_int64(st,1,id)==SQLITE_OK);assert(sqlite3_bind_text(st,2,format,-1,SQLITE_STATIC)==SQLITE_OK);
 assert(sqlite3_bind_blob(st,3,bytes.data(),static_cast<int>(bytes.size()),SQLITE_TRANSIENT)==SQLITE_OK);
 assert(sqlite3_step(st)==SQLITE_DONE);sqlite3_finalize(st);
}
static std::vector<std::uint8_t> readBlob(sqlite3* db,std::int64_t id,const char* format){
 sqlite3_stmt* st=nullptr;assert(sqlite3_prepare_v2(db,"SELECT ooData FROM Data WHERE lParentID=?1 AND strClipBoardFormat=?2",-1,&st,nullptr)==SQLITE_OK);
 assert(sqlite3_bind_int64(st,1,id)==SQLITE_OK);assert(sqlite3_bind_text(st,2,format,-1,SQLITE_STATIC)==SQLITE_OK);
 assert(sqlite3_step(st)==SQLITE_ROW);const auto* p=static_cast<const std::uint8_t*>(sqlite3_column_blob(st,0));
 const int n=sqlite3_column_bytes(st,0);std::vector<std::uint8_t> out(p,p+n);sqlite3_finalize(st);return out;
}
int main(int argc,char** argv){
 assert(argc==2);const std::string path=argv[1];std::remove(path.c_str());
 auto db=openDb(path);
 exec(db,R"SQL(
 CREATE TABLE Main(lID INTEGER PRIMARY KEY,lDate INTEGER,mText TEXT,lShortCut INTEGER,lDontAutoDelete INTEGER,CRC INTEGER,bIsGroup INTEGER,lParentID INTEGER,QuickPasteText TEXT,clipOrder REAL,clipGroupOrder REAL,globalShortCut INTEGER,lastPasteDate INTEGER,stickyClipOrder REAL,stickyClipGroupOrder REAL,MoveToGroupShortCut INTEGER,GlobalMoveToGroupShortCut INTEGER);
 CREATE TABLE Data(lID INTEGER PRIMARY KEY,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);
 INSERT INTO Main VALUES(1,100,'original',0,0,11,0,-1,'',1,0,0,0,-2147483647,-2147483647,0,0);
 )SQL");
 const auto original=utf16(u"original");addBlob(db,1,"CF_UNICODETEXT",original);sqlite3_close(db);

 dk::PreviewOverwriteRequest overwrite;overwrite.path=path;overwrite.source=1;overwrite.revision.complete=true;overwrite.revision.crc=11;
 overwrite.revision.formats.push_back({"CF_UNICODETEXT",original});
 overwrite.description=u"replacement";overwrite.text=u"replacement";overwrite.crc=22;
 auto replaced=dk::overwritePreview(overwrite);assert(replaced.saved==1&&replaced.backup==2&&!replaced.conflict);
 db=openDb(path);assert(scalar(db,"SELECT count(*) FROM Main")==2);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE lID=2 AND lDontAutoDelete>0 AND mText LIKE '[Daste backup]%'")==1);
 assert(readBlob(db,2,"CF_UNICODETEXT")==original);assert(readBlob(db,1,"CF_UNICODETEXT")==utf16(u"replacement"));sqlite3_close(db);

 auto stale=dk::overwritePreview(overwrite);assert(stale.saved==0&&stale.conflict);
 dk::PreviewOverwriteRequest create;create.path=path;create.text=u"new clip";create.description=u"new clip";create.crc=33;
 auto added=dk::savePreviewAsNew(create);assert(added.saved==3&&added.backup==0&&!added.conflict&&added.crc==33);
 db=openDb(path);assert(scalar(db,"SELECT count(*) FROM Main")==3);
 assert(scalar(db,"SELECT count(*) FROM Main WHERE lID=3 AND mText='new clip' AND CRC=33 AND clipOrder=2")==1);
 assert(readBlob(db,3,"CF_UNICODETEXT")==utf16(u"new clip"));sqlite3_close(db);

 auto rich=create;rich.text=u"rich";rich.description=u"rich";rich.rtf="{\\rtf1 rich}";rich.crc=44;
 auto richAdded=dk::savePreviewAsNew(rich);assert(richAdded.saved==4&&richAdded.crc==44);
 db=openDb(path);assert(scalar(db,"SELECT count(*) FROM Data WHERE lParentID=4")==2);
 assert(scalar(db,"SELECT count(*) FROM Data WHERE lParentID=4 AND strClipBoardFormat='Rich Text Format'")==1);
 assert(scalar(db,"SELECT count(*) FROM Data WHERE lParentID=4 AND strClipBoardFormat='CF_UNICODETEXT'")==1);
 exec(db,"CREATE TRIGGER reject_text BEFORE INSERT ON Data WHEN NEW.strClipBoardFormat='CF_UNICODETEXT' BEGIN SELECT RAISE(ABORT,'fixture'); END;");
 sqlite3_close(db);

 auto failedNew=create;failedNew.text=u"failed";failedNew.description=u"failed";failedNew.crc=55;
 auto rejectedNew=dk::savePreviewAsNew(failedNew);assert(rejectedNew.saved==0);
 db=openDb(path);assert(scalar(db,"SELECT count(*) FROM Main")==4);
 dk::PreviewOverwriteRequest failedOverwrite;failedOverwrite.path=path;failedOverwrite.source=1;failedOverwrite.revision.complete=true;failedOverwrite.revision.crc=22;
 failedOverwrite.revision.formats.push_back({"CF_UNICODETEXT",utf16(u"replacement")});
 failedOverwrite.description=u"failed overwrite";failedOverwrite.text=u"failed overwrite";failedOverwrite.crc=56;
 sqlite3_close(db);
 auto rejectedOverwrite=dk::overwritePreview(failedOverwrite);assert(rejectedOverwrite.saved==0&&!rejectedOverwrite.conflict);
 db=openDb(path);assert(scalar(db,"SELECT count(*) FROM Main")==4);
 assert(readBlob(db,1,"CF_UNICODETEXT")==utf16(u"replacement"));sqlite3_close(db);
 std::remove(path.c_str());return 0;
}
