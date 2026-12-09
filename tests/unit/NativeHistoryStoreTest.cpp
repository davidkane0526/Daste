#include "../../DK/Storage/NativeHistoryStore.h"
#include <cassert>
#include <filesystem>
#include <fstream>
using namespace dk;
namespace {
struct Port final:IClipboardCapturePort{
 ClipboardCaptureToken token{1,2};
 ClipboardCaptureObservation observe()noexcept override{return {ClipboardCaptureStatus::observed,token,100};}
 ClipboardCaptureStatus validate(const ClipboardCaptureToken& t)noexcept override{return token.matches(t)?ClipboardCaptureStatus::observed:ClipboardCaptureStatus::stale;}
};
struct Reader final:IClipboardPayloadReader{
 ClipboardPayload data;Port* mutate=nullptr;int calls=0;
 ClipboardPayloadReadResult read(IClipboardCapturePort&,const ClipboardCaptureToken&,const std::atomic_bool*)noexcept override{
  ++calls;if(mutate)++mutate->token.generation;
  return {ClipboardPayloadReadStatus::ok,data};
 }
};
struct Admission final:ICaptureAdmission{
 sync::CaptureSource value{"win32:notepad.exe",false,true};
 sync::CaptureSource source(const ClipboardCaptureToken&)override{return value;}
};
using Db=std::unique_ptr<sqlite3,decltype(&sqlite3_close)>;
Db open(const std::string& path,int flags=SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE){
 sqlite3* raw=nullptr;const int rc=sqlite3_open_v2(path.c_str(),&raw,flags,nullptr);Db db(raw,sqlite3_close);assert(rc==SQLITE_OK);return db;
}
void exec(sqlite3* db,const char* sql){assert(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);}
std::int64_t scalar(sqlite3* db,const char* sql){auto q=sqlite_write::prepare(db,sql);assert(sqlite3_step(q.get())==SQLITE_ROW);return sqlite3_column_int64(q.get(),0);}
std::string bytes(const std::string& path){std::ifstream f(path,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
}
int main(int argc,char** argv){
 assert(argc==2);const std::string base=argv[1],local=base+"-local.db",legacy=base+"-legacy.db",imported=base+"-import.db",bad=base+"-bad.db";
 for(const auto& path:{local,legacy,imported,bad})std::filesystem::remove(path);
 ClipboardPayload text;assert(text.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
 {
  NativeHistoryStore store(local);Port port;Reader reader;reader.data=text;Admission admission;
  NativeCapturePipeline pipeline(port,reader,admission,store,{{"win32:notepad.exe"},{},false});
  int notices=0;auto notify=[&](std::int64_t id){assert(id==1);++notices;};
  admission.value.privacyExcluded=true;assert(pipeline.capture(notify).status==LocalSaveStatus::rejected&&reader.calls==0);
  admission.value.privacyExcluded=false;admission.value.nativeFormatsKnown=false;assert(pipeline.capture(notify).status==LocalSaveStatus::rejected);
  admission.value.nativeFormatsKnown=true;reader.mutate=&port;assert(pipeline.capture(notify).status==LocalSaveStatus::rejected&&store.count()==0);reader.mutate=nullptr;
  auto result=pipeline.capture(notify);assert(result.status==LocalSaveStatus::inserted&&result.id==1&&notices==1);
  assert(pipeline.capture(notify).status==LocalSaveStatus::rejected);++port.token.generation;
  assert(pipeline.capture(notify).status==LocalSaveStatus::duplicate&&store.count()==1&&notices==1);
  assert(store.readPayload(1).payload==text&&store.readPayload(999).status==ClipboardLoadStatus::unavailable);
  ClipboardPayload first,second;assert(first.add(ClipboardFormatId::unicodeText,{66,0,0,0})==ClipboardPayloadStatus::ok);assert(first.add(ClipboardFormatId::richText,{123,125,0})==ClipboardPayloadStatus::ok);
  assert(second.add(ClipboardFormatId::richText,{123,125,0})==ClipboardPayloadStatus::ok);assert(second.add(ClipboardFormatId::unicodeText,{66,0,0,0})==ClipboardPayloadStatus::ok);
  assert(store.saveLocal({first,"win32:notepad.exe",200}).status==LocalSaveStatus::inserted);
  assert(store.saveLocal({second,"win32:notepad.exe",300}).status==LocalSaveStatus::duplicate&&store.count()==2);
 }
 {NativeHistoryStore reopened(local);assert(reopened.count()==2&&reopened.readPayload(1).payload==text);assert(reopened.saveLocal({text,"win32:notepad.exe",500}).status==LocalSaveStatus::duplicate);}
 {
  auto src=open(legacy);
  exec(src.get(),"CREATE TABLE Main(lID INTEGER PRIMARY KEY,mText TEXT,lDate INTEGER,bIsGroup INTEGER,lParentID INTEGER,lDontAutoDelete INTEGER,clipOrder REAL,clipGroupOrder REAL,stickyClipOrder REAL,stickyClipGroupOrder REAL,CRC INTEGER);"
   "CREATE TABLE Data(lID INTEGER PRIMARY KEY,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);"
   "INSERT INTO Main VALUES(7,'Group',100,1,0,0,1,1,-2147483647,-2147483647,0),(8,'Text',101,0,7,123,2,3,4,5,456),(9,'Unknown',102,0,7,0,6,7,-2147483647,-2147483647,789);"
   "INSERT INTO Data VALUES(1,8,'CF_UNICODETEXT',X'41000000'),(2,9,'CustomVendorFormat',X'00FF0102');");
 }
 const auto original=bytes(legacy);
 bool refused=false;try{NativeHistoryStore foreign(legacy);}catch(...){refused=true;}assert(refused&&bytes(legacy)==original);
 {
  NativeHistoryStore store(imported);auto report=store.importDitto(legacy);
  assert(report.committed&&report.records==3&&report.formats==2&&report.unsupported==1&&store.count()==3);
  assert(store.readPayload(1).status==ClipboardLoadStatus::unsupported);
  assert(store.readPayload(2).status==ClipboardLoadStatus::loaded);
  assert(store.readPayload(2).payload==text&&store.readPayload(3).status==ClipboardLoadStatus::unsupported);
  assert(!store.importDitto(legacy).committed&&store.count()==3);
  auto raw=open(imported,SQLITE_OPEN_READONLY);
  assert(scalar(raw.get(),"SELECT count(*) FROM clips WHERE legacy_id=8 AND parent_legacy=7 AND favorite=123 AND pin=4 AND group_pin=5 AND origin=1")==1);
  assert(scalar(raw.get(),"SELECT count(*) FROM imported_formats WHERE format_name='CustomVendorFormat' AND bytes=X'00FF0102'")==1);
 }
 assert(bytes(legacy)==original);
 // Orphan formats must roll the entire destination transaction back.
 {auto src=open(legacy);exec(src.get(),"INSERT INTO Data VALUES(3,999,'CF_UNICODETEXT',X'41000000');");}
 const auto malformed=bytes(legacy);
 {NativeHistoryStore store(bad);assert(!store.importDitto(legacy).committed&&store.count()==0);}
 assert(bytes(legacy)==malformed);
 for(const auto& path:{local,legacy,imported,bad})std::filesystem::remove(path);
}
