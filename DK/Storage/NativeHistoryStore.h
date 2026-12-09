#pragma once
#include "../Services/NativeCapturePipeline.h"
#include "../Services/PayloadClipboardLoader.h"
#include "../Sync/ClipPayload.h"
#include "../Adapters/SqliteWrite.h"
#include <limits>
#include <stdexcept>
namespace dk {
// Independent schema, not Ditto Main/Data and not the sync sidecar.
// Connection is worker-owned. Existing non-Daste schemas are never initialized.
// Local history is unencrypted like the legacy database; not a sync outbox.
class NativeHistoryStore final:public ILocalClipboardStore,public IHistoryPayloadSource{
 using Db=std::unique_ptr<sqlite3,decltype(&sqlite3_close)>;
 Db db_{nullptr,sqlite3_close};
 static constexpr int appId=0x44415354;
 static void exec(sqlite3* db,const char* sql){sqlite_write::require(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);}
 static std::int64_t scalar(sqlite3* db,const char* sql){auto q=sqlite_write::prepare(db,sql);sqlite_write::require(sqlite3_step(q.get())==SQLITE_ROW);return sqlite3_column_int64(q.get(),0);}
 static void text(sqlite3_stmt* st,int index,std::string_view value){sqlite_write::require(sqlite3_bind_text(st,index,value.empty()?"":value.data(),static_cast<int>(value.size()),SQLITE_TRANSIENT)==SQLITE_OK);}
 static void blob(sqlite3_stmt* st,int index,const std::vector<std::uint8_t>& bytes){sqlite_write::require(sqlite3_bind_blob(st,index,bytes.data(),static_cast<int>(bytes.size()),SQLITE_TRANSIENT)==SQLITE_OK);}
 struct Tx{
  sqlite3* db;bool done=false;
  explicit Tx(sqlite3* d,const char* begin="BEGIN IMMEDIATE"):db(d){exec(db,begin);}
  ~Tx(){if(!done)sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);}
  void commit(){exec(db,"COMMIT");done=true;}
 };
 static std::optional<ClipboardFormatId> legacyFormat(std::string_view name){
  if(name=="CF_UNICODETEXT")return ClipboardFormatId::unicodeText;
  if(name=="CF_TEXT")return ClipboardFormatId::ansiText;
  if(name=="Rich Text Format")return ClipboardFormatId::richText;
  if(name=="HTML Format")return ClipboardFormatId::html;
  if(name=="PNG")return ClipboardFormatId::png;
  if(name=="CF_DIB")return ClipboardFormatId::dib;
  if(name=="CF_DIBV5")return ClipboardFormatId::dibV5;
  return {};
 }
 static std::string columnText(sqlite3_stmt* q,int i){
  const auto* p=sqlite3_column_text(q,i);int n=sqlite3_column_bytes(q,i);
  if(!p||n<0||n>1024*1024)throw std::runtime_error("invalid legacy text");
  return {reinterpret_cast<const char*>(p),static_cast<std::size_t>(n)};
 }
public:
 struct ImportReport{bool committed=false;std::uint64_t records=0,formats=0,unsupported=0;};
 explicit NativeHistoryStore(const std::string& path){
  if(path.empty()||path.find('\0')!=path.npos)throw std::invalid_argument("history path");
  sqlite3* raw=nullptr;int rc=sqlite3_open_v2(path.c_str(),&raw,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_NOMUTEX,nullptr);db_.reset(raw);sqlite_write::require(rc==SQLITE_OK);
  sqlite3_busy_timeout(raw,1500);
  const auto id=scalar(raw,"PRAGMA application_id");
  if(id==0){
   Tx tx(raw);
   sqlite_write::require(scalar(raw,"SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'")==0);
   exec(raw,"CREATE TABLE clips(id INTEGER PRIMARY KEY AUTOINCREMENT,legacy_id INTEGER UNIQUE,origin INTEGER NOT NULL CHECK(origin IN(0,1)),source TEXT NOT NULL DEFAULT '',captured_ms INTEGER NOT NULL DEFAULT 0,title TEXT NOT NULL DEFAULT '',is_group INTEGER NOT NULL DEFAULT 0,parent_legacy INTEGER NOT NULL DEFAULT 0,favorite INTEGER NOT NULL DEFAULT 0,rank REAL NOT NULL DEFAULT 0,group_rank REAL NOT NULL DEFAULT 0,pin REAL NOT NULL DEFAULT -2147483647,group_pin REAL NOT NULL DEFAULT -2147483647,legacy_crc INTEGER NOT NULL DEFAULT 0,payload BLOB);"
    "CREATE TABLE imported_formats(clip_id INTEGER NOT NULL REFERENCES clips(id) ON DELETE CASCADE,ordinal INTEGER NOT NULL,format_name TEXT NOT NULL,bytes BLOB NOT NULL,PRIMARY KEY(clip_id,ordinal));"
    "PRAGMA application_id=1145131860;PRAGMA user_version=1;");
   tx.commit();
  }else sqlite_write::require(id==appId&&scalar(raw,"PRAGMA user_version")==1);
  exec(raw,"PRAGMA foreign_keys=ON;PRAGMA synchronous=FULL;PRAGMA trusted_schema=OFF;");
  auto journal=sqlite_write::prepare(raw,"PRAGMA journal_mode");sqlite_write::require(sqlite3_step(journal.get())==SQLITE_ROW);
  const auto mode=columnText(journal.get(),0);sqlite_write::require(mode!="off"&&mode!="memory"||path==":memory:");
  auto check=sqlite_write::prepare(raw,"SELECT id,origin,payload,legacy_id FROM clips LIMIT 0");sqlite_write::require(sqlite3_step(check.get())==SQLITE_DONE);
 }
 std::uint64_t count()const{return static_cast<std::uint64_t>(scalar(db_.get(),"SELECT count(*) FROM clips"));}
 LocalSaveResult saveLocal(const LocalClipboardRecord& record)override{
  using namespace sqlite_write;using S=LocalSaveStatus;
  if(!sync::sourceIdValid(record.source)||record.capturedAt>static_cast<std::uint64_t>(INT64_MAX))return {S::rejected};
  const auto& payload=record.payload;if(!payload.valid()||payload.empty())return {S::rejected};
  // Canonical ordering makes equal format bytes independent of enumeration order.
  ClipboardPayload canonical;
  for(const auto& descriptor:clipboardFormatDescriptors)if(const auto* item=payload.find(descriptor.id))
   if(canonical.addCopy(item->format,item->bytes.data(),item->bytes.size(),item->encoding,item->codePage)!=ClipboardPayloadStatus::ok)return {S::rejected};
  auto encoded=sync::encodeClip(canonical);if(!encoded)return {S::rejected};
  try{
   auto* db=db_.get();Tx tx(db);
   // Exact envelope equality, not hash/CRC. Scope only to local records;
   // imported clips never become fresh local observations.
   auto q=prepare(db,"SELECT id FROM clips WHERE origin=0 AND payload=? ORDER BY id DESC LIMIT 1");blob(q.get(),1,*encoded);
   const int rc=sqlite3_step(q.get());
   if(rc==SQLITE_ROW){auto id=sqlite3_column_int64(q.get(),0);q.reset();tx.commit();return {S::duplicate,id};}
   require(rc==SQLITE_DONE);q.reset();
   auto ins=prepare(db,"INSERT INTO clips(origin,source,captured_ms,payload) VALUES(0,?,?,?)");text(ins.get(),1,record.source);integer(ins.get(),2,static_cast<std::int64_t>(record.capturedAt));blob(ins.get(),3,*encoded);changed(db,ins.get(),1);
   const auto id=sqlite3_last_insert_rowid(db);ins.reset();tx.commit();return {S::inserted,id};
  }catch(...){return {S::failed};}
 }
 HistoryPayloadResult readPayload(ClipId id)override{
  using L=ClipboardLoadStatus;using namespace sqlite_write;
  if(id<=0)return {L::invalidRequest,{}};
  try{
   auto* db=db_.get();auto q=prepare(db,"SELECT origin,is_group,payload FROM clips WHERE id=?");integer(q.get(),1,id);
   const int state=sqlite3_step(q.get());if(state!=SQLITE_ROW)return {state==SQLITE_DONE?L::unavailable:L::failed,{}};
   if(sqlite3_column_int(q.get(),1))return {L::unsupported,{}};
   if(sqlite3_column_int(q.get(),0)==0){
    auto p=sync::decodeClip(static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),2)),static_cast<std::size_t>(sqlite3_column_bytes(q.get(),2)));
    return p?HistoryPayloadResult{L::loaded,std::move(*p)}:HistoryPayloadResult{L::failed,{}};
   }
   q.reset();auto data=prepare(db,"SELECT format_name,length(bytes),bytes FROM imported_formats WHERE clip_id=? ORDER BY ordinal");integer(data.get(),1,id);
   ClipboardPayload p;int rc=0;
   while((rc=sqlite3_step(data.get()))==SQLITE_ROW){
    auto format=legacyFormat(columnText(data.get(),0));if(!format)return {L::unsupported,{}};
    const auto n=sqlite3_column_int64(data.get(),1);if(n<=0||n>static_cast<std::int64_t>(ClipboardPayload::maxBytes-p.totalBytes()))return {L::unsupported,{}};
    if(p.addCopy(*format,static_cast<const std::uint8_t*>(sqlite3_column_blob(data.get(),2)),static_cast<std::size_t>(sqlite3_column_bytes(data.get(),2)))!=ClipboardPayloadStatus::ok)return {L::unsupported,{}};
   }
   if(rc!=SQLITE_DONE||p.empty())return {L::unsupported,{}};
   return {L::loaded,std::move(p)};
  }catch(...){return {L::failed,{}};}
 }
 // One-time import into an EMPTY native store. Source is a read-only
 // snapshot, never attached as writable, and all raw format names/bytes
 // are retained even if the current writer cannot load them. IDs of
 // imported records remain distinct from new local history and sync events.
 // Scope: Main clip/group metadata + Data; not legacy scripts, copy buffers,
 // app icons, settings or trust/outbox/receipt migration. Keep source backup.
 ImportReport importDitto(const std::string& source){
  using namespace sqlite_write;
  if(source.empty()||source.find('\0')!=source.npos)return {};
  try{
   auto* dst=db_.get();Tx target(dst);if(count()!=0)return {};
   sqlite3* raw=nullptr;int rc=sqlite3_open_v2(source.c_str(),&raw,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);Db src(raw,sqlite3_close);require(rc==SQLITE_OK);
   sqlite3_busy_timeout(raw,1500);exec(raw,"PRAGMA query_only=ON;PRAGMA trusted_schema=OFF;");
   Tx snapshot(raw,"BEGIN");ImportReport report;
   auto rows=prepare(raw,"SELECT lID,coalesce(mText,''),coalesce(lDate,0),coalesce(bIsGroup,0),coalesce(lParentID,0),coalesce(lDontAutoDelete,0),coalesce(clipOrder,0),coalesce(clipGroupOrder,0),coalesce(stickyClipOrder,-2147483647),coalesce(stickyClipGroupOrder,-2147483647),coalesce(CRC,0) FROM Main ORDER BY lID");
   while((rc=sqlite3_step(rows.get()))==SQLITE_ROW){
    auto id=sqlite3_column_int64(rows.get(),0);require(id>0);
    auto ins=prepare(dst,"INSERT INTO clips(legacy_id,origin,title,captured_ms,is_group,parent_legacy,favorite,rank,group_rank,pin,group_pin,legacy_crc) VALUES(?,1,?,?,?,?,?,?,?,?,?,?)");
    integer(ins.get(),1,id);text(ins.get(),2,columnText(rows.get(),1));auto sec=sqlite3_column_int64(rows.get(),2);
    require(sec>=0&&sec<=INT64_MAX/1000);integer(ins.get(),3,sec*1000);
    for(int i=3;i<=5;++i)integer(ins.get(),i+1,sqlite3_column_int64(rows.get(),i));
    for(int i=6;i<=9;++i)require(sqlite3_bind_double(ins.get(),i+1,sqlite3_column_double(rows.get(),i))==SQLITE_OK);
    integer(ins.get(),11,sqlite3_column_int64(rows.get(),10));changed(dst,ins.get(),1);
    auto local=sqlite3_last_insert_rowid(dst);++report.records;ins.reset();
    auto data=prepare(raw,"SELECT lID,strClipBoardFormat,length(ooData),ooData FROM Data WHERE lParentID=? ORDER BY lID");integer(data.get(),1,id);int drc=0;
    while((drc=sqlite3_step(data.get()))==SQLITE_ROW){
     auto name=columnText(data.get(),1);auto n=sqlite3_column_int64(data.get(),2);
     require(!name.empty()&&name.size()<=4096&&n>=0&&n<=64*1024*1024&&sqlite3_column_type(data.get(),3)==SQLITE_BLOB);
     auto save=prepare(dst,"INSERT INTO imported_formats VALUES(?,?,?,?)");integer(save.get(),1,local);integer(save.get(),2,sqlite3_column_int64(data.get(),0));text(save.get(),3,name);
     if(n==0)require(sqlite3_bind_zeroblob(save.get(),4,0)==SQLITE_OK);
     else{const auto* bytes=sqlite3_column_blob(data.get(),3);require(bytes&&sqlite3_column_bytes(data.get(),3)==n);require(sqlite3_bind_blob(save.get(),4,bytes,static_cast<int>(n),SQLITE_TRANSIENT)==SQLITE_OK);}
     changed(dst,save.get(),1);++report.formats;if(!legacyFormat(name))++report.unsupported;
    }
    require(drc==SQLITE_DONE);
   }
   require(rc==SQLITE_DONE);rows.reset();
   require(report.records==static_cast<std::uint64_t>(scalar(raw,"SELECT count(*) FROM Main"))&&report.formats==static_cast<std::uint64_t>(scalar(raw,"SELECT count(*) FROM Data")));
   snapshot.commit();target.commit();report.committed=true;return report;
  }catch(...){return {};}
 }
};
}
