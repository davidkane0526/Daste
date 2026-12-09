#pragma once
#include "../Core/ClipboardPayload.h"
#include "../Sync/ClipPayload.h"
#include <sqlite3.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace dk::standalone {
class DittoHistoryImport;
class StandaloneSyncHistory;
struct ClipSummary {std::int64_t id=0;std::string preview,source;bool pinned=false,favorite=false;};
struct BoardSummary {std::int64_t id=0;std::string name;};
class DasteStore {
 friend class DittoHistoryImport;
 friend class StandaloneSyncHistory;
 friend class StandaloneHistoryRepository;
 sqlite3* db_=nullptr;mutable std::mutex mutex_;
 struct Statement {sqlite3_stmt* value=nullptr;~Statement(){if(value)sqlite3_finalize(value);}};
 static std::int64_t nowMs()noexcept{return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
 static std::uint64_t fingerprint(const std::vector<std::uint8_t>& b)noexcept{std::uint64_t h=1469598103934665603ull;for(auto v:b){h^=v;h*=1099511628211ull;}return h;}
 static void appendUtf8(std::string& o,std::uint32_t c){
  if(c<0x80)o.push_back(static_cast<char>(c));
  else if(c<0x800){o.push_back(static_cast<char>(0xc0|(c>>6)));o.push_back(static_cast<char>(0x80|(c&63)));}
  else if(c<0x10000){o.push_back(static_cast<char>(0xe0|(c>>12)));o.push_back(static_cast<char>(0x80|((c>>6)&63)));o.push_back(static_cast<char>(0x80|(c&63)));}
  else{o.push_back(static_cast<char>(0xf0|(c>>18)));o.push_back(static_cast<char>(0x80|((c>>12)&63)));o.push_back(static_cast<char>(0x80|((c>>6)&63)));o.push_back(static_cast<char>(0x80|(c&63)));}
 }
 static std::string previewOf(const ClipboardPayload& p){
  if(const auto* text=p.find(ClipboardFormatId::unicodeText)){
   std::string out;out.reserve(256);const auto& b=text->bytes;
   for(std::size_t i=0;i+1<b.size()&&out.size()<320;i+=2){
    std::uint32_t c=std::uint32_t(b[i])|(std::uint32_t(b[i+1])<<8);if(!c)break;
    if(c>=0xd800&&c<=0xdbff&&i+3<b.size()){const std::uint32_t low=std::uint32_t(b[i+2])|(std::uint32_t(b[i+3])<<8);if(low>=0xdc00&&low<=0xdfff){c=0x10000+((c-0xd800)<<10)+(low-0xdc00);i+=2;}else c=0xfffd;}
    else if(c>=0xdc00&&c<=0xdfff)c=0xfffd;
    if(c=='\r'||c=='\n'||c=='\t'||c<32)c=' ';appendUtf8(out,c);
   }
   if(!out.empty())return out;
  }
  if(p.contains(ClipboardFormatId::fileDrop))return "[Files]";
  if(p.contains(ClipboardFormatId::png)||p.contains(ClipboardFormatId::dib)||p.contains(ClipboardFormatId::dibV5))return "[Image]";
  if(p.contains(ClipboardFormatId::richText)||p.contains(ClipboardFormatId::html))return "[Formatted text]";
  return "[Clipboard item]";
 }
 bool exec(const char* sql)noexcept{return db_&&sqlite3_exec(db_,sql,nullptr,nullptr,nullptr)==SQLITE_OK;}
 static bool prepare(sqlite3* db,const char* sql,Statement& s)noexcept{return sqlite3_prepare_v2(db,sql,-1,&s.value,nullptr)==SQLITE_OK;}
 // The caller owns the store lock and transaction.
 std::optional<std::int64_t> insertEncoded(std::int64_t time,std::string_view preview,
  std::string_view source,const std::vector<std::uint8_t>& encoded,bool pinned=false,bool favorite=false){
  Statement insert;
  if(!prepare(db_,"INSERT INTO clips(created_ms,last_seen_ms,preview,source,payload,fingerprint,pinned,favorite)"
     " VALUES(?1,?1,?2,?3,?4,?5,?6,?7)",insert))return {};
  auto bind=[&](int position,std::string_view value){
   return sqlite3_bind_text(insert.value,position,value.empty()?"":value.data(),static_cast<int>(value.size()),SQLITE_TRANSIENT)==SQLITE_OK;
  };
  if(sqlite3_bind_int64(insert.value,1,time)!=SQLITE_OK||!bind(2,preview)||!bind(3,source)||
     sqlite3_bind_blob(insert.value,4,encoded.data(),static_cast<int>(encoded.size()),SQLITE_TRANSIENT)!=SQLITE_OK||
     sqlite3_bind_int64(insert.value,5,static_cast<sqlite3_int64>(fingerprint(encoded)))!=SQLITE_OK||
     sqlite3_bind_int(insert.value,6,pinned)!=SQLITE_OK||sqlite3_bind_int(insert.value,7,favorite)!=SQLITE_OK||
     sqlite3_step(insert.value)!=SQLITE_DONE)return {};
  return sqlite3_last_insert_rowid(db_);
 }
 bool backupHistory(std::string_view path,std::string_view purpose){
  if(path==":memory:")return true;
  std::uint8_t suffix[16];
  sqlite3_randomness(sizeof(suffix),suffix);
  std::string backup(path);backup+=".pre-";backup+=purpose;backup+='-';
  constexpr char hex[]="0123456789abcdef";
  for(const auto byte:suffix){backup+=hex[byte>>4];backup+=hex[byte&15];}
  backup+=".db";
  {
   Statement copy;
   if(!prepare(db_,"VACUUM main INTO ?1",copy))return false;
   sqlite3_bind_text(copy.value,1,backup.c_str(),-1,SQLITE_TRANSIENT);
   if(sqlite3_step(copy.value)!=SQLITE_DONE)return false;
  }
  sqlite3* snapshot=nullptr;
  const bool opened=sqlite3_open_v2(backup.c_str(),&snapshot,SQLITE_OPEN_READWRITE,nullptr)==SQLITE_OK;
  bool verified=false;
  if(opened){
   Statement journal;
   if(prepare(snapshot,"PRAGMA journal_mode=DELETE",journal)&&sqlite3_step(journal.value)==SQLITE_ROW){
    const auto* mode=reinterpret_cast<const char*>(sqlite3_column_text(journal.value,0));
    verified=mode&&std::string_view(mode)=="delete";
   }
   if(verified){
    Statement integrity;
    verified=prepare(snapshot,"PRAGMA quick_check",integrity)&&sqlite3_step(integrity.value)==SQLITE_ROW;
    const auto* result=verified?reinterpret_cast<const char*>(sqlite3_column_text(integrity.value,0)):nullptr;
    verified=result&&std::string_view(result)=="ok"&&sqlite3_step(integrity.value)==SQLITE_DONE;
   }
  }
  if(snapshot&&sqlite3_close(snapshot)!=SQLITE_OK)return false;
  return verified;
 }
public:
 DasteStore()=default;DasteStore(const DasteStore&)=delete;DasteStore& operator=(const DasteStore&)=delete;~DasteStore(){close();}
 bool open(std::string_view path){
  std::lock_guard<std::mutex> lock(mutex_);if(path.empty()||path.size()>4096)return false;
  if(db_){sqlite3_close(db_);db_=nullptr;}std::string owned(path);
  if(sqlite3_open_v2(owned.c_str(),&db_,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_FULLMUTEX,nullptr)!=SQLITE_OK){if(db_){sqlite3_close(db_);db_=nullptr;}return false;}
  sqlite3_busy_timeout(db_,2500);
  if(!exec("PRAGMA foreign_keys=ON; PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; PRAGMA temp_store=MEMORY;"))return false;
  Statement version;if(!prepare(db_,"PRAGMA user_version",version)||sqlite3_step(version.value)!=SQLITE_ROW)return false;
  const int current=sqlite3_column_int(version.value,0);sqlite3_finalize(version.value);version.value=nullptr;if(current>4)return false;
  if(current==0&&!exec("BEGIN IMMEDIATE;"
   "CREATE TABLE IF NOT EXISTS clips(id INTEGER PRIMARY KEY AUTOINCREMENT,created_ms INTEGER NOT NULL,last_seen_ms INTEGER NOT NULL,"
   "preview TEXT NOT NULL,source TEXT NOT NULL DEFAULT '',payload BLOB NOT NULL,fingerprint INTEGER NOT NULL,"
   "copy_count INTEGER NOT NULL DEFAULT 1 CHECK(copy_count>0),pinned INTEGER NOT NULL DEFAULT 0 CHECK(pinned IN(0,1)),"
   "favorite INTEGER NOT NULL DEFAULT 0 CHECK(favorite IN(0,1)));"
   "CREATE INDEX IF NOT EXISTS clips_recent ON clips(pinned DESC,last_seen_ms DESC,id DESC);"
   "CREATE INDEX IF NOT EXISTS clips_fingerprint ON clips(fingerprint);PRAGMA user_version=1;COMMIT;")){
   exec("ROLLBACK;");return false;
  }
  if(current<2){
   if(current==1&&!backupHistory(path,"pinboards"))return false;
   if(!exec("BEGIN IMMEDIATE;"
    "CREATE TABLE IF NOT EXISTS boards(id INTEGER PRIMARY KEY AUTOINCREMENT,name TEXT NOT NULL COLLATE NOCASE UNIQUE);"
    "CREATE TABLE IF NOT EXISTS board_clips(board_id INTEGER NOT NULL REFERENCES boards(id) ON DELETE CASCADE,"
    "clip_id INTEGER NOT NULL REFERENCES clips(id) ON DELETE CASCADE,PRIMARY KEY(board_id,clip_id)) WITHOUT ROWID;"
    "CREATE INDEX IF NOT EXISTS board_clips_clip_id ON board_clips(clip_id);PRAGMA user_version=2;COMMIT;")){
    exec("ROLLBACK;");return false;
   }
  }
  return true;
 }
 void close()noexcept{std::lock_guard<std::mutex> lock(mutex_);if(db_){sqlite3_close(db_);db_=nullptr;}}
 bool ready()const noexcept{std::lock_guard<std::mutex> lock(mutex_);return db_!=nullptr;}
 std::optional<std::int64_t> save(const ClipboardPayload& payload,std::string_view source={},bool coalesce=true){
  if(!payload.valid()||payload.empty())return {};
  auto encoded=sync::encodeClip(payload);if(!encoded)return {};
  const auto hash=fingerprint(*encoded);const auto now=nowMs();const auto preview=previewOf(payload);
  std::lock_guard<std::mutex> lock(mutex_);if(!db_||!exec("BEGIN IMMEDIATE"))return {};
  auto rollback=[&]{exec("ROLLBACK;");};
  std::optional<std::int64_t> duplicate;
  if(coalesce){
   Statement find;if(!prepare(db_,"SELECT id,payload FROM clips WHERE fingerprint=?1 ORDER BY id DESC LIMIT 16",find)){rollback();return {};}
   sqlite3_bind_int64(find.value,1,static_cast<sqlite3_int64>(hash));int rc=SQLITE_ROW;
   while((rc=sqlite3_step(find.value))==SQLITE_ROW){
    const auto* blob=static_cast<const std::uint8_t*>(sqlite3_column_blob(find.value,1));const int n=sqlite3_column_bytes(find.value,1);
    if(blob&&n==static_cast<int>(encoded->size())&&std::memcmp(blob,encoded->data(),encoded->size())==0){duplicate=sqlite3_column_int64(find.value,0);break;}
   }
   if(rc!=SQLITE_DONE&&rc!=SQLITE_ROW){rollback();return {};}
  }
  if(duplicate){
   Statement update;
   if(!prepare(db_,"UPDATE clips SET last_seen_ms=?1,copy_count=copy_count+1,source=?2 WHERE id=?3",update)){rollback();return {};}
   sqlite3_bind_int64(update.value,1,now);sqlite3_bind_text(update.value,2,source.empty()?"":source.data(),static_cast<int>(source.size()),SQLITE_TRANSIENT);sqlite3_bind_int64(update.value,3,*duplicate);
   if(sqlite3_step(update.value)!=SQLITE_DONE||!exec("COMMIT;")){rollback();return {};}return duplicate;
  }
  const auto id=insertEncoded(now,preview,source,*encoded);
  if(!id||!exec("COMMIT;")){rollback();return {};}
  return id;
 }
 std::vector<ClipSummary> list(std::string_view query={},std::size_t limit=100,std::optional<bool> pinned={},bool favoritesOnly=false,std::int64_t board=0)const{
  std::vector<ClipSummary> out;std::lock_guard<std::mutex> lock(mutex_);if(!db_)return out;
  Statement q;if(!prepare(db_,"SELECT id,preview,source,pinned,favorite FROM clips WHERE (?1='' OR preview LIKE '%'||?1||'%') AND (?3 IS NULL OR pinned=?3) AND (?4=0 OR favorite=1) AND (?5=0 OR id IN(SELECT clip_id FROM board_clips WHERE board_id=?5)) ORDER BY pinned DESC,last_seen_ms DESC,id DESC LIMIT ?2",q))return out;
  sqlite3_bind_text(q.value,1,query.empty()?"":query.data(),static_cast<int>(query.size()),SQLITE_TRANSIENT);
  sqlite3_bind_int64(q.value,2,static_cast<sqlite3_int64>((std::clamp)(limit,std::size_t(1),std::size_t(500))));
  if(pinned)sqlite3_bind_int(q.value,3,*pinned);
  sqlite3_bind_int(q.value,4,favoritesOnly);
  sqlite3_bind_int64(q.value,5,board);
  while(sqlite3_step(q.value)==SQLITE_ROW){ClipSummary row;row.id=sqlite3_column_int64(q.value,0);
   const auto* preview=reinterpret_cast<const char*>(sqlite3_column_text(q.value,1));const auto* source=reinterpret_cast<const char*>(sqlite3_column_text(q.value,2));
   if(preview)row.preview=preview;if(source)row.source=source;row.pinned=sqlite3_column_int(q.value,3)!=0;row.favorite=sqlite3_column_int(q.value,4)!=0;out.push_back(std::move(row));}
  return out;
 }
 std::vector<BoardSummary> boards()const{
  std::vector<BoardSummary> out;std::lock_guard<std::mutex> lock(mutex_);if(!db_)return out;
  Statement q;if(!prepare(db_,"SELECT id,name FROM boards ORDER BY name COLLATE NOCASE,id",q))return out;
  while(sqlite3_step(q.value)==SQLITE_ROW){
   const auto* name=reinterpret_cast<const char*>(sqlite3_column_text(q.value,1));
   if(name)out.push_back({sqlite3_column_int64(q.value,0),name});
  }
  return out;
 }
 bool saveBoard(std::int64_t id,std::string_view name){
  if(id<0||name.empty()||name.size()>320||name.find_first_of("\r\n\t")!=name.npos||name.find('\0')!=name.npos||name.find_first_not_of(' ')==name.npos)return false;
  std::lock_guard<std::mutex> lock(mutex_);if(!db_)return false;
  Statement q;
  if(!prepare(db_,id?"UPDATE boards SET name=?1 WHERE id=?2":"INSERT INTO boards(name) VALUES(?1)",q))return false;
  sqlite3_bind_text(q.value,1,name.data(),static_cast<int>(name.size()),SQLITE_TRANSIENT);
  if(id)sqlite3_bind_int64(q.value,2,id);
  return sqlite3_step(q.value)==SQLITE_DONE&&sqlite3_changes(db_)==1;
 }
 bool removeBoard(std::int64_t id){
  if(id<=0)return false;
  std::lock_guard<std::mutex> lock(mutex_);if(!db_)return false;
  Statement q;
  if(!prepare(db_,"DELETE FROM boards WHERE id=?1 AND NOT EXISTS(SELECT 1 FROM board_clips WHERE board_id=?1)",q))return false;
  sqlite3_bind_int64(q.value,1,id);
  return sqlite3_step(q.value)==SQLITE_DONE&&sqlite3_changes(db_)==1;
 }
 bool setBoardMember(std::int64_t board,std::int64_t clip,bool member){
  if(board<=0||clip<=0)return false;
  std::lock_guard<std::mutex> lock(mutex_);if(!db_)return false;
  Statement q;
  if(!prepare(db_,member?"INSERT INTO board_clips VALUES(?1,?2) ON CONFLICT(board_id,clip_id) DO NOTHING"
     :"DELETE FROM board_clips WHERE board_id=?1 AND clip_id=?2",q))return false;
  sqlite3_bind_int64(q.value,1,board);sqlite3_bind_int64(q.value,2,clip);
  return sqlite3_step(q.value)==SQLITE_DONE;
 }
 std::optional<ClipboardPayload> load(std::int64_t id)const{
  if(id<=0)return {};std::lock_guard<std::mutex> lock(mutex_);if(!db_)return {};
  Statement q;if(!prepare(db_,"SELECT payload FROM clips WHERE id=?1",q))return {};sqlite3_bind_int64(q.value,1,id);
  if(sqlite3_step(q.value)!=SQLITE_ROW)return {};const auto* blob=static_cast<const std::uint8_t*>(sqlite3_column_blob(q.value,0));const int n=sqlite3_column_bytes(q.value,0);
  if(!blob||n<=0)return {};return sync::decodeClip(blob,static_cast<std::size_t>(n));
 }
 std::optional<bool> clipExists(std::int64_t id)const{
  if(id<=0)return {};
  std::lock_guard lock(mutex_);if(!db_)return {};
  Statement statement;
  if(!prepare(db_,"SELECT 1 FROM clips WHERE id=?1",statement))return {};
  sqlite3_bind_int64(statement.value,1,id);
  const auto status=sqlite3_step(statement.value);
  if(status==SQLITE_ROW)return true;
  if(status==SQLITE_DONE)return false;
  return {};
 }
 bool setPinned(std::int64_t id,bool v){return setFlag(id,"pinned",v);}
 bool setFavorite(std::int64_t id,bool v){return setFlag(id,"favorite",v);}
 bool remove(std::int64_t id){
  if(id<=0)return false;std::lock_guard<std::mutex> lock(mutex_);if(!db_)return false;Statement q;
  if(!prepare(db_,"DELETE FROM clips WHERE id=?1",q))return false;sqlite3_bind_int64(q.value,1,id);return sqlite3_step(q.value)==SQLITE_DONE&&sqlite3_changes(db_)==1;
 }
 bool integrityCheck()const{
  std::lock_guard<std::mutex> lock(mutex_);if(!db_)return false;Statement q;
  if(!prepare(db_,"PRAGMA quick_check",q)||sqlite3_step(q.value)!=SQLITE_ROW)return false;
  const auto* v=reinterpret_cast<const char*>(sqlite3_column_text(q.value,0));return v&&std::strcmp(v,"ok")==0;
 }
private:
 bool setFlag(std::int64_t id,const char* field,bool value){
  if(id<=0)return false;std::lock_guard<std::mutex> lock(mutex_);if(!db_)return false;
  const std::string sql=std::string("UPDATE clips SET ")+field+"=?1 WHERE id=?2";Statement q;
  if(!prepare(db_,sql.c_str(),q))return false;sqlite3_bind_int(q.value,1,value?1:0);sqlite3_bind_int64(q.value,2,id);
  return sqlite3_step(q.value)==SQLITE_DONE&&sqlite3_changes(db_)==1;
 }
};
}
