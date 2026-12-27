#pragma once
#include "../Services/NativeCapturePipeline.h"
#include "../Services/PayloadClipboardLoader.h"
#include "../Services/ShortcutRegistry.h"
#include "../Sync/ClipPayload.h"
#include "../Adapters/SqliteWrite.h"
#include "../Core/FileDrop.h"
#include <limits>
#include <cmath>
#include <stdexcept>
#include <algorithm>
#include <ctime>
#include <cstring>
#include "HistoryUsage.h"
#include "ArchiveImageQuery.h"
#include "PartialCapture.h"
#include "../Services/LocalPasteFormats.h"
#include "../Services/ContentExclusions.h"
#include <map>
#include <set>
#include "../Core/OwnerIconPixels.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace dk {
// Independent schema, not Ditto Main/Data and not the sync sidecar.
// Connection is worker-owned. Existing non-Daste schemas are never initialized.
// Local history is unencrypted like the legacy database; not a sync outbox.
class NativeHistoryRepository;
class NativeSyncHistoryStore;
class NativeHistoryStore final:public ILocalClipboardStore,public IHistoryPayloadSource{
 friend class NativeHistoryRepository;
 friend class NativeSyncHistoryStore;
 friend class NativeSettingsStore;
 friend class NativeEngineCompatibility;
 friend class NativeTrialJournal;
 using Db=std::unique_ptr<sqlite3,decltype(&sqlite3_close)>;
 Db db_{nullptr,sqlite3_close};
 bool readOnly_=false;
 enum class NamedRead{archive,paste,container};
 static constexpr int appId=0x44415354;
 static void exec(sqlite3* db,const char* sql){sqlite_write::require(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);}
 static std::int64_t scalar(sqlite3* db,const char* sql){auto q=sqlite_write::prepare(db,sql);sqlite_write::require(sqlite3_step(q.get())==SQLITE_ROW);return sqlite3_column_int64(q.get(),0);}
 static void text(sqlite3_stmt* st,int index,std::string_view value){sqlite_write::require(sqlite3_bind_text(st,index,value.empty()?"":value.data(),static_cast<int>(value.size()),SQLITE_TRANSIENT)==SQLITE_OK);}
 static void blob(sqlite3_stmt* st,int index,const std::vector<std::uint8_t>& bytes){sqlite_write::require(sqlite3_bind_blob(st,index,bytes.data(),static_cast<int>(bytes.size()),SQLITE_TRANSIENT)==SQLITE_OK);}
 static void text16(sqlite3_stmt* st,int index,std::u16string_view value){sqlite_write::require(sqlite3_bind_text16(st,index,value.empty()?u"":value.data(),static_cast<int>(value.size()*2),SQLITE_TRANSIENT)==SQLITE_OK);}
 static std::u16string description(const ClipboardPayload& p,std::size_t limit=1024){
  if(const auto* file=p.find(ClipboardFormatId::fileDrop)){auto names=dropFiles(file->bytes.data(),file->bytes.size());if(!names.names.empty())return names.names.front().substr(0,limit);return u"[Files]";}
  const auto* t=p.find(ClipboardFormatId::unicodeText);
  if(!t)return p.contains(ClipboardFormatId::png)||p.contains(ClipboardFormatId::dib)||p.contains(ClipboardFormatId::dibV5)?u"[Image]":u"[Clipboard data]";
  std::u16string out;for(std::size_t i=0;i+1<t->bytes.size()&&out.size()<limit;i+=2){
   const auto c=static_cast<char16_t>(t->bytes[i]|(unsigned(t->bytes[i+1])<<8));if(!c)break;
   if(c>=0xd800&&c<=0xdbff){
    if(i+3>=t->bytes.size()||out.size()+2>limit)break;
    const auto low=static_cast<char16_t>(t->bytes[i+2]|(unsigned(t->bytes[i+3])<<8));
    if(low<0xdc00||low>0xdfff){out.push_back(u'\ufffd');continue;}
    out.push_back(c);out.push_back(low);i+=2;
   }else out.push_back(c>=0xdc00&&c<=0xdfff?u'\ufffd':c);
  }return out;
 }
 static int kind(const ClipboardPayload& p){
  if(p.contains(ClipboardFormatId::fileDrop))return 4;
  const bool image=p.contains(ClipboardFormatId::png)||p.contains(ClipboardFormatId::dib)||p.contains(ClipboardFormatId::dibV5);
  const bool rich=p.contains(ClipboardFormatId::richText)||p.contains(ClipboardFormatId::html);
  const auto* u=p.find(ClipboardFormatId::unicodeText);const auto* a=p.find(ClipboardFormatId::ansiText);
  const bool text=(u&&u->bytes.size()>=2&&(u->bytes[0]||u->bytes[1]))||(!u&&a&&!a->bytes.empty()&&a->bytes[0]);
  if(text){auto d=description(p);if(d.rfind(u"https://",0)==0||d.rfind(u"http://",0)==0)return 3;return rich?5:1;}
  if(image)return 2;
  if(rich)return 5;
  return u||a?1:6;
 }
 static double nextRank(sqlite3* db,const char* sql){
  auto q=sqlite_write::prepare(db,sql);sqlite_write::require(sqlite3_step(q.get())==SQLITE_ROW);
  const double top=sqlite3_column_double(q.get(),0),rank=top+1.;
  sqlite_write::require(std::isfinite(rank)&&rank>top&&std::abs(rank)<1e15);return rank;
 }
 static std::int64_t insertPayload(sqlite3* db,const ClipboardPayload& p,const std::vector<std::uint8_t>& encoded,int origin,std::string_view source,std::int64_t timestamp){
  using namespace sqlite_write;
  auto ins=prepare(db,"INSERT INTO clips(origin,source,captured_ms,title,payload,rank,kind,legacy_crc) VALUES(?,?,?,?,?,?,?,1)");
  integer(ins.get(),1,origin);text(ins.get(),2,source);integer(ins.get(),3,timestamp);text16(ins.get(),4,description(p));blob(ins.get(),5,encoded);
  require(sqlite3_bind_double(ins.get(),6,nextRank(db,"SELECT coalesce(max(rank),0) FROM clips"))==SQLITE_OK);integer(ins.get(),7,kind(p));changed(db,ins.get(),1);return sqlite3_last_insert_rowid(db);
 }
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
  if(name=="CF_HDROP")return ClipboardFormatId::fileDrop;
  return {};
 }
 static std::string columnText(sqlite3_stmt* q,int i){
  const auto* p=sqlite3_column_text(q,i);int n=sqlite3_column_bytes(q,i);
  if(!p||n<0||n>1024*1024)throw std::runtime_error("invalid legacy text");
  return {reinterpret_cast<const char*>(p),static_cast<std::size_t>(n)};
 }
 // Native preferences share this DB; absent preferences preserve existing behavior.
 static std::int64_t nativeNumber(sqlite3* db,const char* key,std::int64_t fallback){
  try{auto q=sqlite_write::prepare(db,"SELECT number FROM native_settings WHERE key=? AND kind=0");text(q.get(),1,key);return sqlite3_step(q.get())==SQLITE_ROW?sqlite3_column_int64(q.get(),0):fallback;}catch(...){return fallback;}
 }
 static std::string nativeTextSetting(sqlite3* db,const char* key){
  try{auto q=sqlite_write::prepare(db,"SELECT value FROM native_settings WHERE key=? AND kind=1");text(q.get(),1,key);return sqlite3_step(q.get())==SQLITE_ROW?columnText(q.get(),0):std::string{};}catch(...){return {};}
 }
 static bool allowedByContent(sqlite3* db,const LocalClipboardRecord& record){
  using namespace sqlite_write;
  auto q=prepare(db,"SELECT kind,value FROM native_settings WHERE key=?");
  text16(q.get(),1,rules::contentKey);
  const int rc=sqlite3_step(q.get());
  if(rc==SQLITE_DONE)return true;
  if(rc!=SQLITE_ROW||sqlite3_column_int(q.get(),0)!=1||sqlite3_column_type(q.get(),1)!=SQLITE_TEXT)return false;
  const auto* data=static_cast<const char16_t*>(sqlite3_column_text16(q.get(),1));
  const int n=sqlite3_column_bytes16(q.get(),1);
  return data&&n>=0&&n%2==0&&rules::allows({data,static_cast<std::size_t>(n/2)},record);
 }
 static bool duplicateCandidate(sqlite3* db,std::int64_t id){
  if(!nativeNumber(db,"DasteNativeAllowDuplicates",0))return true;
  if(nativeNumber(db,"DasteNativeAllowConsecutiveDuplicates",0))return false;
  return id==nativeNumber(db,"DasteNativeLastCapturedId",scalar(db,"SELECT coalesce(max(id),0) FROM clips WHERE is_group=0"));
 }
 static bool bumpCopyOrder(sqlite3* db,std::int64_t id,const LocalClipboardRecord& record){
  if(!nativeNumber(db,"DasteNativeUpdateOrderOnCopy",0))return false;
  auto q=sqlite_write::prepare(db,"UPDATE clips SET rank=CASE WHEN pin=-2147483647 THEN ? ELSE rank END,captured_ms=?,source=? WHERE id=?");
  sqlite_write::require(sqlite3_bind_double(q.get(),1,nextRank(db,"SELECT coalesce(max(rank),0) FROM clips"))==SQLITE_OK);sqlite_write::integer(q.get(),2,record.capturedAt);text(q.get(),3,record.source);sqlite_write::integer(q.get(),4,id);sqlite_write::require(sqlite3_step(q.get())==SQLITE_DONE);return sqlite3_changes(db)>0;
 }
 static void countEvent(sqlite3* db,const char* key){
  // Saturating counter; only the native settings table is affected.
  auto q=sqlite_write::prepare(db,"INSERT INTO native_settings VALUES(?,0,1,NULL) ON CONFLICT(key) DO UPDATE SET number=min(2147483647,coalesce(number,0)+1),kind=0,value=NULL");
  text(q.get(),1,key);sqlite_write::require(sqlite3_step(q.get())==SQLITE_DONE);
 }
 static void prune(sqlite3* db,std::int64_t now,std::int64_t keep){
  using namespace sqlite_write;
  // Protect favorites, both pin scopes, boards and board members. Retention
  // is local and opt-in, and always preserves the just-captured record.
  constexpr const char* safe="is_group=0 AND favorite=0 AND pin=-2147483647 AND group_pin=-2147483647 AND parent_id=0 AND NOT EXISTS(SELECT 1 FROM native_history_shortcuts s WHERE s.clip_id=clips.id) AND NOT EXISTS(SELECT 1 FROM native_copy_buffers b WHERE b.clip_id=clips.id)";
  if(nativeNumber(db,"DasteNativeExpireEnabled",0)){
   const auto days=std::clamp<std::int64_t>(nativeNumber(db,"DasteNativeRetentionDays",30),1,36500);
   auto q=prepare(db,(std::string("DELETE FROM clips WHERE ")+safe+" AND id<>? AND captured_ms>0 AND captured_ms<?2 AND NOT EXISTS(SELECT 1 FROM native_clip_usage u WHERE u.clip_id=clips.id AND u.last_paste_ms>=?2)").c_str());
   integer(q.get(),1,keep);integer(q.get(),2,now-days*86400000ll);require(sqlite3_step(q.get())==SQLITE_DONE);
  }
  if(nativeNumber(db,"DasteNativeLimitEnabled",0)){
   const auto limit=std::clamp<std::int64_t>(nativeNumber(db,"DasteNativeMaxEntries",1000),1,1000000);
   auto q=prepare(db,(std::string("DELETE FROM clips WHERE id IN (SELECT id FROM clips WHERE ")+safe+" AND id<>? ORDER BY rank DESC,id DESC LIMIT -1 OFFSET ?)").c_str());
   integer(q.get(),1,keep);integer(q.get(),2,limit-(keep>0?1:0));require(sqlite3_step(q.get())==SQLITE_DONE);
  }
 }
 static bool validSourceName(const std::string& name){
  if(name.empty()||name.size()>256)return false;
  for(unsigned char c:name)if(c<32||c==127)return false;
  return true;
 }
 static void rememberSourceIcon(sqlite3* db,const LocalClipboardRecord& record){
  if(record.source.rfind("win32:",0)==0&&validSourceName(record.sourceName))
   try{auto q=sqlite_write::prepare(db,"INSERT INTO native_app_names(source,name) VALUES(?,?) ON CONFLICT(source) DO UPDATE SET name=excluded.name");text(q.get(),1,record.source);text(q.get(),2,record.sourceName);sqlite_write::require(sqlite3_step(q.get())==SQLITE_DONE);}catch(...){}
  if(!validOwnerIconPixels(record.sourceIcon.data(),record.sourceIcon.size()))return;
  try{auto q=sqlite_write::prepare(db,"INSERT INTO native_source_icons(source,pixels) VALUES(?,?) ON CONFLICT(source) DO UPDATE SET pixels=excluded.pixels");text(q.get(),1,record.source);blob(q.get(),2,record.sourceIcon);sqlite_write::require(sqlite3_step(q.get())==SQLITE_DONE);}catch(...){}
 }
 static void captured(sqlite3* db,std::int64_t id,std::int64_t now){
  {auto q=sqlite_write::prepare(db,"INSERT INTO native_settings VALUES('DasteNativeLastCapturedId',0,?,NULL) ON CONFLICT(key) DO UPDATE SET number=excluded.number,kind=0,value=NULL");sqlite_write::integer(q.get(),1,id);sqlite_write::require(sqlite3_step(q.get())==SQLITE_DONE);}
  countEvent(db,"DasteNativeTotalCopies");countEvent(db,"DasteNativeSessionCopies");prune(db,now,id);
 }
 static std::u16string extractObjectDescriptorTitle(const std::vector<std::uint8_t>& bytes){
  if(bytes.size()<52)return {};
  std::uint32_t offset=0;
  std::memcpy(&offset,bytes.data()+44,sizeof(offset));
  if(offset<52||offset+2>bytes.size()||(offset%2)!=0)return {};
  std::u16string out;
  for(std::size_t i=offset;i+1<bytes.size()&&out.size()<128;i+=2){
   const auto c=static_cast<char16_t>(bytes[i]|(unsigned(bytes[i+1])<<8));
   if(!c)break;
   if(c>=32&&c!=127)out.push_back(c);
  }
  return out;
 }
 // Capture exclusions are an explicit data-removal policy. Recognizing an
 // extra decoder alias for presentation must not widen that policy.
 static bool ignoredCompanionBitmapName(std::string_view name)noexcept{
  return name=="PNG"||name=="JPEG XR"||name=="image/jxr"||name=="image/vnd.ms-photo"||
         name=="AVIF"||name=="image/avif"||name=="HEIF"||name=="image/heif"||name=="image/heic"||
         name=="CF_DIB"||name=="CF_DIBV5"||name=="CF_TIFF"||
         name=="Daste.Media.V1/Bitmap"||name=="Daste.Media.V1/DisplayBitmap"||
         name=="Daste.Media.V1/EnhancedMetafile"||name=="Daste.Media.V1/DisplayEnhancedMetafile"||
         name=="Daste.Media.V1/Metafile"||name=="Daste.Media.V1/DisplayMetafile"||
         name=="Daste.Media.V1/Palette";
 }
 static bool isCompanionBitmapName(std::string_view name)noexcept{
  return clipboardImageCodec(name)!=ClipboardImageCodec::none||ignoredCompanionBitmapName(name);
 }
 static bool sourceMatchesBitmapIgnore(std::string_view rawList,std::string_view source){
  if(rawList.empty()||source.rfind("win32:",0)!=0)return false;
  std::string app(source.substr(6));
  if(app.empty())return false;
  for(char& ch:app)if(ch>='A'&&ch<='Z')ch=static_cast<char>(ch+32);
  while(!rawList.empty()){
   const auto sep=rawList.find(';');
   auto token=rawList.substr(0,sep);
   while(!token.empty()&&(token.front()==' '||token.front()=='\t'))token.remove_prefix(1);
   while(!token.empty()&&(token.back()==' '||token.back()=='\t'))token.remove_suffix(1);
   if(!token.empty()){
    std::string pattern(token);
    for(char& ch:pattern)if(ch>='A'&&ch<='Z')ch=static_cast<char>(ch+32);
    if(sync::localGlob(pattern,app))return true;
   }
   if(sep==rawList.npos)break;
   rawList.remove_prefix(sep+1);
  }
  return false;
 }
 static std::string_view formatName(ClipboardFormatId f){
  switch(f){case ClipboardFormatId::unicodeText:return "CF_UNICODETEXT";case ClipboardFormatId::ansiText:return "CF_TEXT";case ClipboardFormatId::richText:return "Rich Text Format";case ClipboardFormatId::html:return "HTML Format";case ClipboardFormatId::png:return "PNG";case ClipboardFormatId::dib:return "CF_DIB";case ClipboardFormatId::dibV5:return "CF_DIBV5";case ClipboardFormatId::fileDrop:return "CF_HDROP";}return {};
 }
 // Ditto creates a distinct record for a copy explicitly addressed to a
 // group (Clip.cpp AddToDB skips duplicate detection for parent >= 0).
 // Assign the destination in the same transaction as the bytes.
 static bool validGroup(sqlite3* db,std::int64_t group){
  if(!group)return true;if(group<0)return false;
  auto q=sqlite_write::prepare(db,"SELECT 1 FROM clips WHERE id=? AND is_group=1");sqlite_write::integer(q.get(),1,group);return sqlite3_step(q.get())==SQLITE_ROW;
 }
 static void placeGroup(sqlite3* db,std::int64_t id,std::int64_t group){
  if(!group)return;
  auto q=sqlite_write::prepare(db,"UPDATE clips SET parent_id=?,group_rank=? WHERE id=? AND is_group=0");
  sqlite_write::integer(q.get(),1,group);sqlite_write::require(sqlite3_bind_double(q.get(),2,nextRank(db,"SELECT coalesce(max(group_rank),0) FROM clips"))==SQLITE_OK);sqlite_write::integer(q.get(),3,id);sqlite_write::changed(db,q.get(),1);
 }
 // Atomic local named capture. Only a fully mapped snapshot is eligible
 // for the existing narrow sync policy. The exact raw data is always local.
 LocalSaveResult saveNamed(const LocalClipboardRecord& record){
  using namespace sqlite_write;using R=LocalSaveStatus;
  if(!validLocalNamedFormats(record.named)||!record.payload.valid())return {R::rejected};
  if(std::all_of(record.named.begin(),record.named.end(),[](const auto& f){
   return f.name=="DataObject"||f.name=="Ole Private Data";
  }))return {R::rejected};
  for(std::size_t i=0;i<record.named.size();++i)for(std::size_t j=0;j<i;++j)if(record.named[i].name==record.named[j].name)return {R::rejected};
  try{
   auto* db=db_.get();Tx tx(db);
   if(!validGroup(db,record.destinationGroup))return {R::rejected};
   std::optional<std::vector<std::uint8_t>> envelope;
   if(!record.partial&&!record.localOnly&&record.namedSyncEligible&&!record.payload.empty())envelope=sync::encodeClip(record.payload);
   // Explicit group captures always insert a new entry.
   if(!record.destinationGroup){
    auto candidates=prepare(db,"SELECT c.id FROM clips c JOIN imported_formats f ON f.clip_id=c.id WHERE c.origin=? AND c.legacy_id IS NULL AND f.format_name=? AND f.bytes=? AND (SELECT count(*) FROM imported_formats WHERE clip_id=c.id)=? AND EXISTS(SELECT 1 FROM native_partial_clips pc WHERE pc.clip_id=c.id)=? ORDER BY c.id DESC");
    integer(candidates.get(),1,envelope?0:1);text(candidates.get(),2,record.named.front().name);blob(candidates.get(),3,record.named.front().bytes);integer(candidates.get(),4,record.named.size());integer(candidates.get(),5,record.partial);
    int rc=0;
    while((rc=sqlite3_step(candidates.get()))==SQLITE_ROW){
     const auto id=sqlite3_column_int64(candidates.get(),0);
     auto q=prepare(db,"SELECT format_name,bytes FROM imported_formats WHERE clip_id=? ORDER BY ordinal");integer(q.get(),1,id);
     bool same=true;std::size_t index=0;int row=0;
     while((row=sqlite3_step(q.get()))==SQLITE_ROW){
      if(index>=record.named.size()){same=false;continue;}
      ++index;const auto name=columnText(q.get(),0);const auto found=std::find_if(record.named.begin(),record.named.end(),[&](const auto& f){return f.name==name;});if(found==record.named.end()){same=false;continue;}const auto& expected=*found;
      const auto n=sqlite3_column_bytes(q.get(),1);const auto* p=static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),1));
      if(!p||n<0||static_cast<std::size_t>(n)!=expected.bytes.size()||!std::equal(expected.bytes.begin(),expected.bytes.end(),p))same=false;
     }
     require(row==SQLITE_DONE);q.reset();
     if(same&&index==record.named.size()&&duplicateCandidate(db,id)){candidates.reset();const bool moved=bumpCopyOrder(db,id,record);rememberSourceIcon(db,record);captured(db,id,record.capturedAt);tx.commit();return {R::duplicate,id,(moved||!record.sourceIcon.empty())?1:0};}
    }
    require(rc==SQLITE_DONE);candidates.reset();
   }
   auto ins=prepare(db,"INSERT INTO clips(origin,source,captured_ms,title,payload,rank,kind,legacy_crc) VALUES(?,?,?,?,?,?,?,1)");
   integer(ins.get(),1,envelope?0:1);text(ins.get(),2,record.source);integer(ins.get(),3,record.capturedAt);
   int displayKind=kind(record.payload);auto title=description(record.payload);
   // The raw named capture can retain Unicode text even when the portable
   // projection only contains a bitmap. Prefer that real text for the card.
   if(displayKind!=4){
    for(const auto& f:record.named)if(f.name=="CF_UNICODETEXT"&&f.bytes.size()>=2&&(f.bytes[0]||f.bytes[1])){
     ClipboardPayload text;
     if(text.addCopy(ClipboardFormatId::unicodeText,f.bytes.data(),(std::min)(f.bytes.size(),std::size_t{2048})&~std::size_t{1})==ClipboardPayloadStatus::ok){
      title=description(text);displayKind=kind(text);
      if(displayKind==1&&(record.payload.contains(ClipboardFormatId::richText)||record.payload.contains(ClipboardFormatId::html)||std::any_of(record.named.begin(),record.named.end(),[](const auto& item){return item.name=="Rich Text Format"||item.name=="HTML Format";})))displayKind=5;
     }
     break;
    }
   }
   std::u16string oleDescriptorTitle;
   bool hasOleStorage=false;
   for(const auto& f:record.named){
    if(f.name=="Object Descriptor"&&oleDescriptorTitle.empty())oleDescriptorTitle=extractObjectDescriptorTitle(f.bytes);
    if(f.name.rfind("Daste.Media.V1/Storage/",0)==0)hasOleStorage=true;
    if(f.name=="Daste.Media.V1/FileGroupW"||f.name=="Daste.Media.V1/FileGroupA"||f.name=="Ditto File Data"){displayKind=4;if(title==u"[Clipboard data]")title=u"[Files]";}
    else if(displayKind==6&&(f.name=="Daste.Media.V1/Bitmap"||f.name=="Daste.Media.V1/DisplayBitmap"||f.name=="Daste.Media.V1/EnhancedMetafile"||f.name=="Daste.Media.V1/Metafile"||f.name=="CF_DIB"||f.name=="CF_DIBV5"||f.name=="CF_TIFF"||clipboardImageCodec(f.name)!=ClipboardImageCodec::none)){displayKind=2;title=u"[Image]";}
   }
   if(hasOleStorage&&(title==u"[Clipboard data]"||title==u"[Image]")){
    title=!oleDescriptorTitle.empty()?oleDescriptorTitle:u"[Embedded OLE object]";
   }
   text16(ins.get(),4,title);
   if(envelope)blob(ins.get(),5,*envelope);else require(sqlite3_bind_null(ins.get(),5)==SQLITE_OK);
   require(sqlite3_bind_double(ins.get(),6,nextRank(db,"SELECT coalesce(max(rank),0) FROM clips"))==SQLITE_OK);integer(ins.get(),7,displayKind);changed(db,ins.get(),1);ins.reset();
   const auto id=sqlite3_last_insert_rowid(db);
   if(record.partial)partial_capture::mark(db,id);
   {
    auto q=prepare(db,"INSERT INTO imported_formats VALUES(?,?,?,?)");
    integer(q.get(),1,id);
    for(std::size_t i=0;i<record.named.size();++i){
     const auto& format=record.named[i];
     integer(q.get(),2,i);text(q.get(),3,format.name);
     // The immutable record outlives this statement, including on rollback.
     require(sqlite3_bind_blob(q.get(),4,format.bytes.data(),static_cast<int>(format.bytes.size()),SQLITE_STATIC)==SQLITE_OK);
     changed(db,q.get(),1);
     require(sqlite3_reset(q.get())==SQLITE_OK);
    }
   }
   placeGroup(db,id,record.destinationGroup);rememberSourceIcon(db,record);captured(db,id,record.capturedAt);tx.commit();return {R::inserted,id,1};
  }catch(...){return {R::failed};}
 }
public:
 struct ImportReport{bool committed=false;std::uint64_t records=0,formats=0,unsupported=0,pendingDeleteFormats=0;};
 explicit NativeHistoryStore(const std::string& path,bool allowCreate=true,bool readOnly=false):readOnly_(readOnly){
  if(path.empty()||path.find('\0')!=path.npos)throw std::invalid_argument("history path");
  sqlite3* raw=nullptr;int rc=sqlite3_open_v2(path.c_str(),&raw,(readOnly?SQLITE_OPEN_READONLY:(SQLITE_OPEN_READWRITE|(allowCreate?SQLITE_OPEN_CREATE:0)))|SQLITE_OPEN_NOMUTEX,nullptr);db_.reset(raw);sqlite_write::require(rc==SQLITE_OK);
  sqlite3_busy_timeout(raw,1500);
  // 512 KiB page cache per connection (SQLite default: 2 MiB). The capture
  // worker and writer connections stay open for the whole session.
  exec(raw,"PRAGMA cache_size=-512;");
  const auto id=scalar(raw,"PRAGMA application_id");
  if(readOnly){
   sqlite_write::require(id==appId&&scalar(raw,"PRAGMA user_version")==2&&sqlite3_db_readonly(raw,"main")==1);
   exec(raw,"PRAGMA query_only=ON;PRAGMA trusted_schema=OFF;");
   auto shape=sqlite_write::prepare(raw,"SELECT id,origin,payload,legacy_id,parent_id,kind FROM clips LIMIT 0");sqlite_write::require(sqlite3_step(shape.get())==SQLITE_DONE);return;
  }
  if(id==0){
   sqlite_write::require(allowCreate);
   Tx tx(raw);
   sqlite_write::require(scalar(raw,"SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'")==0);
   exec(raw,"CREATE TABLE clips(id INTEGER PRIMARY KEY AUTOINCREMENT,legacy_id INTEGER UNIQUE,origin INTEGER NOT NULL CHECK(origin IN(0,1)),source TEXT NOT NULL DEFAULT '',captured_ms INTEGER NOT NULL DEFAULT 0,title TEXT NOT NULL DEFAULT '',is_group INTEGER NOT NULL DEFAULT 0,parent_legacy INTEGER NOT NULL DEFAULT 0,favorite INTEGER NOT NULL DEFAULT 0,rank REAL NOT NULL DEFAULT 0,group_rank REAL NOT NULL DEFAULT 0,pin REAL NOT NULL DEFAULT -2147483647,group_pin REAL NOT NULL DEFAULT -2147483647,legacy_crc INTEGER NOT NULL DEFAULT 0,payload BLOB);"
    "CREATE TABLE imported_formats(clip_id INTEGER NOT NULL REFERENCES clips(id) ON DELETE CASCADE,ordinal INTEGER NOT NULL,format_name TEXT NOT NULL,bytes BLOB NOT NULL,PRIMARY KEY(clip_id,ordinal));"
    "PRAGMA application_id=1145131860;PRAGMA user_version=1;");
   tx.commit();
  }else sqlite_write::require(id==appId&&(scalar(raw,"PRAGMA user_version")==1||scalar(raw,"PRAGMA user_version")==2));
  exec(raw,"PRAGMA foreign_keys=ON;PRAGMA synchronous=FULL;PRAGMA trusted_schema=OFF;CREATE TABLE IF NOT EXISTS native_settings(key TEXT PRIMARY KEY,kind INTEGER NOT NULL CHECK(kind IN(0,1)),number INTEGER,value TEXT);CREATE TABLE IF NOT EXISTS native_source_icons(source TEXT PRIMARY KEY,pixels BLOB NOT NULL);DROP TABLE IF EXISTS native_source_names;CREATE TABLE IF NOT EXISTS native_app_names(source TEXT PRIMARY KEY,name TEXT NOT NULL CHECK(length(name) BETWEEN 1 AND 64));CREATE TABLE IF NOT EXISTS native_copy_buffers(slot INTEGER PRIMARY KEY CHECK(slot BETWEEN 0 AND 4),clip_id INTEGER NOT NULL REFERENCES clips(id) ON DELETE CASCADE);CREATE TABLE IF NOT EXISTS native_history_shortcuts(clip_id INTEGER NOT NULL REFERENCES clips(id) ON DELETE CASCADE,action INTEGER NOT NULL CHECK(action IN(0,1)),code INTEGER NOT NULL CHECK(code BETWEEN 1 AND 65535),global_scope INTEGER NOT NULL CHECK(global_scope IN(0,1)),PRIMARY KEY(clip_id,action));");
  auto journal=sqlite_write::prepare(raw,"PRAGMA journal_mode");sqlite_write::require(sqlite3_step(journal.get())==SQLITE_ROW);
  const auto mode=columnText(journal.get(),0);sqlite_write::require(mode!="off"&&mode!="memory"||path==":memory:");
  journal.reset();
  exec(raw,history_usage::schema);
  exec(raw,partial_capture::schema);
  if(scalar(raw,"PRAGMA user_version")==1){
   Tx tx(raw);
   if(scalar(raw,"PRAGMA user_version")==1){
   exec(raw,("ALTER TABLE clips ADD COLUMN parent_id INTEGER NOT NULL DEFAULT 0;"
    "ALTER TABLE clips ADD COLUMN kind INTEGER NOT NULL DEFAULT 6;"
    "UPDATE clips SET parent_id=coalesce((SELECT p.id FROM clips p WHERE p.legacy_id=clips.parent_legacy AND p.is_group=1),0);"
    "UPDATE clips SET kind=" + archive_image::importedKindSql() + ";"
    "CREATE INDEX clips_rank ON clips(is_group,rank,id);CREATE INDEX clips_parent ON clips(parent_id,group_rank,id);"
    "CREATE TABLE native_receipts(event TEXT PRIMARY KEY,origin TEXT NOT NULL,seq INTEGER NOT NULL,object TEXT NOT NULL UNIQUE,pin TEXT NOT NULL,protocol INTEGER NOT NULL,clip_id INTEGER NOT NULL,envelope BLOB NOT NULL,UNIQUE(origin,seq));"
    "PRAGMA user_version=2;").c_str());
   auto q=sqlite_write::prepare(raw,"SELECT id,payload FROM clips WHERE payload IS NOT NULL");
   int step=0;while((step=sqlite3_step(q.get()))==SQLITE_ROW){
    const auto p=sync::decodeClip(static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),1)),static_cast<std::size_t>(sqlite3_column_bytes(q.get(),1)));sqlite_write::require(p.has_value());
    auto update=sqlite_write::prepare(raw,"UPDATE clips SET title=?,kind=?,rank=CASE WHEN rank=0 THEN id ELSE rank END WHERE id=?");text16(update.get(),1,description(*p));sqlite_write::integer(update.get(),2,kind(*p));sqlite_write::integer(update.get(),3,sqlite3_column_int64(q.get(),0));sqlite_write::changed(raw,update.get(),1);
   }sqlite_write::require(step==SQLITE_DONE);q.reset();
   }
   tx.commit();
  }
  // Correct legacy image-first classification once, without modifying payloads.
  if(!nativeNumber(raw,"DasteContentKindRevision",0)){
   Tx tx(raw);
   if(!nativeNumber(raw,"DasteContentKindRevision",0)){
    // Restore a text summary only if the old projection used a placeholder.
    auto missing=sqlite_write::prepare(raw,"SELECT clips.id,substr(f.bytes,1,2048) FROM clips JOIN imported_formats f ON f.clip_id=clips.id WHERE clips.is_group=0 AND clips.kind=2 AND clips.title IN('[Image]','[Clipboard data]','') AND f.format_name='CF_UNICODETEXT' AND length(f.bytes)>=2 AND substr(f.bytes,1,2)<>x'0000'");
    int missingStep=0;while((missingStep=sqlite3_step(missing.get()))==SQLITE_ROW){
     ClipboardPayload text;const auto n=static_cast<std::size_t>(sqlite3_column_bytes(missing.get(),1));
     if(text.addCopy(ClipboardFormatId::unicodeText,static_cast<const std::uint8_t*>(sqlite3_column_blob(missing.get(),1)),n&~std::size_t{1})!=ClipboardPayloadStatus::ok)continue;
     auto update=sqlite_write::prepare(raw,"UPDATE clips SET title=? WHERE id=?");text16(update.get(),1,description(text));sqlite_write::integer(update.get(),2,sqlite3_column_int64(missing.get(),0));sqlite_write::changed(raw,update.get(),1);
    }sqlite_write::require(missingStep==SQLITE_DONE);missing.reset();
    const std::string corrected=archive_image::importedKindSql();
    exec(raw,("UPDATE clips SET kind="+corrected+" WHERE is_group=0 AND kind=2 AND EXISTS(SELECT 1 FROM imported_formats f WHERE f.clip_id=clips.id) AND ("+corrected+") IN(1,3,4,5)").c_str());
    auto rows=sqlite_write::prepare(raw,"SELECT id,payload FROM clips WHERE is_group=0 AND kind=2 AND payload IS NOT NULL AND NOT EXISTS(SELECT 1 FROM imported_formats f WHERE f.clip_id=clips.id)");
    int step=0;while((step=sqlite3_step(rows.get()))==SQLITE_ROW){
     const auto value=sync::decodeClip(static_cast<const std::uint8_t*>(sqlite3_column_blob(rows.get(),1)),static_cast<std::size_t>(sqlite3_column_bytes(rows.get(),1)));
     if(!value||kind(*value)==2||kind(*value)==6)continue;
     auto update=sqlite_write::prepare(raw,"UPDATE clips SET kind=? WHERE id=?");sqlite_write::integer(update.get(),1,kind(*value));sqlite_write::integer(update.get(),2,sqlite3_column_int64(rows.get(),0));sqlite_write::changed(raw,update.get(),1);
    }sqlite_write::require(step==SQLITE_DONE);rows.reset();
    exec(raw,"INSERT INTO native_settings(key,kind,number,value) VALUES('DasteContentKindRevision',0,1,NULL) ON CONFLICT(key) DO UPDATE SET kind=0,number=1,value=NULL");
   }tx.commit();
  }
  auto check=sqlite_write::prepare(raw,"SELECT id,origin,payload,legacy_id,parent_id,kind FROM clips LIMIT 0");sqlite_write::require(sqlite3_step(check.get())==SQLITE_DONE);
 }
 std::uint64_t count()const{return static_cast<std::uint64_t>(scalar(db_.get(),"SELECT count(*) FROM clips"));}
 bool prepareLocal(LocalClipboardRecord& record)override{
  if(readOnly_)return false;
  try{
   auto* db=db_.get();
   const auto limit=std::clamp<std::int64_t>(nativeNumber(db,"DasteNativeMaxClipBytes",localNamedByteLimit),1,localNamedByteLimit);
   std::size_t bytes=record.named.empty()?record.payload.totalBytes():0;
   for(const auto& f:record.named)bytes+=f.bytes.size();
   if(bytes>static_cast<std::size_t>(limit)||!allowedByContent(db,record))return false;
   if(record.partial){record.localOnly=true;record.namedSyncEligible=false;}
   if(record.namedSyncEligible&&!record.payload.empty()&&!sync::encodedClipSize(record.payload)){record.namedSyncEligible=false;record.localOnly=true;}
   const auto ignoreApps=nativeTextSetting(db,"DasteNativeIgnoreBitmapApps");
   if(!ignoreApps.empty()&&sourceMatchesBitmapIgnore(ignoreApps,record.source)){
    const bool hasNonBitmapPayload=std::any_of(record.payload.formats().begin(),record.payload.formats().end(),[](const auto& item){
     return item.format!=ClipboardFormatId::png&&item.format!=ClipboardFormatId::dib&&item.format!=ClipboardFormatId::dibV5;
    });
    const bool hasNonBitmapNamed=std::any_of(record.named.begin(),record.named.end(),[](const auto& f){
     return !ignoredCompanionBitmapName(f.name)&&f.name!="CF_LOCALE";
    });
    if(hasNonBitmapPayload||hasNonBitmapNamed){
     bool stripped=false;
     for(auto imgFmt:{ClipboardFormatId::png,ClipboardFormatId::dib,ClipboardFormatId::dibV5}){
      if(record.payload.contains(imgFmt)){record.payload.remove(imgFmt);stripped=true;}
     }
     const auto beforeNamed=record.named.size();
     record.named.erase(std::remove_if(record.named.begin(),record.named.end(),[](const auto& f){
      return ignoredCompanionBitmapName(f.name);
     }),record.named.end());
     if(stripped||record.named.size()!=beforeNamed){
      if(!record.named.empty()&&record.payload.empty()){record.localOnly=true;record.namedSyncEligible=false;}
     }
    }
   }
   if(nativeNumber(db,"DasteNativeCaptureAllFormats",1))return !record.payload.empty()||!record.named.empty();
   auto configured=nativeTextSetting(db,"DasteNativeCaptureFormats");
   if(configured.empty())configured="CF_UNICODETEXT\nCF_TEXT\nRich Text Format\nHTML Format\nPNG\nCF_DIB\nCF_DIBV5\nCF_HDROP\n";
   auto selected=[&](std::string_view name){std::string needle="\n"+std::string(name)+"\n";return ("\n"+configured).find(needle)!=std::string::npos;};
   bool changed=false;ClipboardPayload filtered;
   for(const auto& item:record.payload.formats()){
    if(!selected(formatName(item.format))){changed=true;continue;}
    if(filtered.addCopy(item.format,item.bytes.data(),item.bytes.size(),item.encoding,item.codePage)!=ClipboardPayloadStatus::ok)return false;
   }
   auto& named=record.named;const auto count=named.size();
   named.erase(std::remove_if(named.begin(),named.end(),[&](const auto& f){
    // Keep locale only with selected ANSI text. Virtual files are atomic,
    // and only all-formats mode retains virtual descriptor/content groups.
    if(f.name=="CF_LOCALE")return !selected("CF_TEXT");
    if(f.name.rfind("Daste.Media.V1/File",0)==0)return true;
    return !selected(f.name);
   }),named.end());
   changed=changed||count!=named.size();record.payload=std::move(filtered);
   if(changed){record.partial=true;record.localOnly=true;record.namedSyncEligible=false;}
   // Do not create a portable envelope for a filtered local-only snapshot.
   if(record.localOnly&&named.empty())for(const auto& f:record.payload.formats())named.push_back({std::string(formatName(f.format)),f.bytes});
   return !record.payload.empty()||!named.empty();
  }catch(...){return false;}
 }
 std::size_t cleanupHistory(std::int64_t now){
  if(readOnly_)return 0;auto* db=db_.get();Tx tx(db);auto before=count();prune(db,now,0);auto after=count();tx.commit();return static_cast<std::size_t>(before-after);
 }
 std::size_t deleteUnprotectedClips(){
  if(readOnly_)return 0;
  auto* db=db_.get();Tx tx(db);
  const auto before=count();
  exec(db,"DELETE FROM clips WHERE is_group=0 AND favorite=0 AND pin=-2147483647 AND group_pin=-2147483647 "
          "AND NOT EXISTS(SELECT 1 FROM native_history_shortcuts s WHERE s.clip_id=clips.id) "
          "AND NOT EXISTS(SELECT 1 FROM native_copy_buffers b WHERE b.clip_id=clips.id)");
  const auto after=count();
  tx.commit();
  return static_cast<std::size_t>(before-after);
 }
 struct StoredClipFormat{std::string name;std::size_t bytes=0;};
 std::vector<StoredClipFormat> listClipFormats(ClipId id){
  using namespace sqlite_write;
  std::vector<StoredClipFormat> result;
  if(id<=0)return result;
  try{
   auto* db=db_.get();
   auto q=prepare(db,"SELECT format_name,length(bytes) FROM imported_formats WHERE clip_id=? ORDER BY ordinal");
   integer(q.get(),1,id);int rc=0;
   while((rc=sqlite3_step(q.get()))==SQLITE_ROW){
    result.push_back({columnText(q.get(),0),static_cast<std::size_t>(std::max<std::int64_t>(0,sqlite3_column_int64(q.get(),1)))});
   }
   require(rc==SQLITE_DONE);q.reset();
   if(!result.empty())return result;
   auto loaded=readPayload(id);
   if(loaded.status==ClipboardLoadStatus::loaded){
    for(const auto& item:loaded.payload.formats())result.push_back({std::string(formatName(item.format)),item.bytes.size()});
   }
  }catch(...){result.clear();}
  return result;
 }
 bool removeClipFormat(ClipId id,std::string_view targetName){
  using namespace sqlite_write;
  if(readOnly_||id<=0||targetName.empty())return false;
  try{
   auto* db=db_.get();Tx tx(db);
   auto meta=prepare(db,"SELECT is_group,payload IS NOT NULL,EXISTS(SELECT 1 FROM imported_formats WHERE clip_id=clips.id),EXISTS(SELECT 1 FROM native_partial_clips WHERE clip_id=clips.id) FROM clips WHERE id=?");
   integer(meta.get(),1,id);
   if(sqlite3_step(meta.get())!=SQLITE_ROW||sqlite3_column_int(meta.get(),0)!=0)return false;
   const bool hasPayload=sqlite3_column_int(meta.get(),1)!=0;
   const bool hasImported=sqlite3_column_int(meta.get(),2)!=0;
   const bool alreadyPartial=sqlite3_column_int(meta.get(),3)!=0;
   meta.reset();
   if(hasImported){
    auto rows=prepare(db,"SELECT ordinal,format_name,bytes FROM imported_formats WHERE clip_id=? ORDER BY ordinal");
    integer(rows.get(),1,id);
    std::vector<std::string> remaining;
    std::optional<std::int64_t> removed;
    std::int64_t firstRemaining=0;
    ClipboardPayload preview;int rc=0;
    while((rc=sqlite3_step(rows.get()))==SQLITE_ROW){
     const auto ordinal=sqlite3_column_int64(rows.get(),0);
     auto name=columnText(rows.get(),1);
     if(!removed&&name==targetName){removed=ordinal;continue;}
     if(remaining.empty())firstRemaining=ordinal;
     if(auto f=legacyFormat(name);f&&!preview.contains(*f)){
      const auto* p=static_cast<const std::uint8_t*>(sqlite3_column_blob(rows.get(),2));
      const auto n=sqlite3_column_bytes(rows.get(),2);
      if(p&&n>0)(void)preview.addCopy(*f,p,static_cast<std::size_t>(n));
     }
     remaining.push_back(std::move(name));
    }
    require(rc==SQLITE_DONE);rows.reset();
    if(!removed||remaining.empty())return false;
    // Preserve positive Ditto Data.lID keys and avoid rewriting surviving
    // BLOBs. Only a native list whose ordinal zero was removed needs rebasing.
    auto del=prepare(db,"DELETE FROM imported_formats WHERE clip_id=? AND ordinal=?");
    integer(del.get(),1,id);integer(del.get(),2,*removed);changed(db,del.get(),1);del.reset();
    if(*removed==0){
     auto rebase=prepare(db,"UPDATE imported_formats SET ordinal=0 WHERE clip_id=? AND ordinal=?");
     integer(rebase.get(),1,id);integer(rebase.get(),2,firstRemaining);changed(db,rebase.get(),1);
    }
    int displayKind=kind(preview);auto title=description(preview);
    for(const auto& name:remaining){
     if(name=="Daste.Media.V1/FileGroupW"||name=="Daste.Media.V1/FileGroupA"||name=="Ditto File Data"){displayKind=4;if(title==u"[Clipboard data]")title=u"[Files]";}
     else if(displayKind==6&&isCompanionBitmapName(name)&&name!="Daste.Media.V1/Palette"){displayKind=2;title=u"[Image]";}
    }
    auto upd=prepare(db,"UPDATE clips SET origin=1,payload=NULL,title=?,kind=?,legacy_crc=legacy_crc+1 WHERE id=?");
    text16(upd.get(),1,title);integer(upd.get(),2,displayKind);integer(upd.get(),3,id);changed(db,upd.get(),1);upd.reset();
    if(!alreadyPartial)partial_capture::mark(db,id);
    tx.commit();return true;
   }
   if(!hasPayload)return false;
   auto current=readPayload(id);
   if(current.status!=ClipboardLoadStatus::loaded||current.payload.formatCount()<=1)return false;
   auto fmt=legacyFormat(targetName);
   if(!fmt||!current.payload.contains(*fmt))return false;
   current.payload.remove(*fmt);
   if(current.payload.empty())return false;
   auto encoded=sync::encodeClip(current.payload);
   if(!encoded)return false;
   auto upd=prepare(db,"UPDATE clips SET title=?,kind=?,payload=?,legacy_crc=legacy_crc+1 WHERE id=?");
   text16(upd.get(),1,description(current.payload));integer(upd.get(),2,kind(current.payload));blob(upd.get(),3,*encoded);integer(upd.get(),4,id);
   changed(db,upd.get(),1);upd.reset();
   tx.commit();return true;
  }catch(...){return false;}
 }
 ClipId createTextClip(std::u16string_view content,std::int64_t destinationBoard=0){
  if(readOnly_||content.empty()||content.size()>ClipboardPayload::maxBytes/2-1||content.find(u'\0')!=content.npos)return 0;
  std::vector<std::uint8_t> bytes;
  bytes.reserve((content.size()+1)*2);
  for(char16_t ch:content){bytes.push_back(static_cast<std::uint8_t>(ch));bytes.push_back(static_cast<std::uint8_t>(ch>>8));}
  bytes.insert(bytes.end(),{0,0});
  ClipboardPayload payload;
  if(payload.add(ClipboardFormatId::unicodeText,std::move(bytes))!=ClipboardPayloadStatus::ok)return 0;
  LocalClipboardRecord rec{std::move(payload),"win32:daste.exe",static_cast<std::uint64_t>(std::time(nullptr))*1000};
  rec.destinationGroup=destinationBoard>0?destinationBoard:0;
  const auto saved=saveLocal(rec);
  return (saved.status==LocalSaveStatus::inserted||saved.status==LocalSaveStatus::duplicate)?saved.id:0;
 }
 std::vector<std::uint8_t> exportClipContainer(ClipId id){
  if(id<=0)return {};
  try{
   LocalNamedFormats formats;
   if(auto named=readNamed(id,NamedRead::container);named&&!named->empty())formats=std::move(*named);
   else{
    auto loaded=readPayload(id);
    if(loaded.status!=ClipboardLoadStatus::loaded||loaded.payload.empty())return {};
    for(const auto& item:loaded.payload.formats())formats.push_back({std::string(formatName(item.format)),item.bytes});
   }
   if(formats.empty()||formats.size()>localNamedFormatLimit)return {};
   std::vector<std::uint8_t> out{'D','A','S','T','E','C','L','P'};
   auto put32=[&](std::uint32_t v){
    out.push_back(static_cast<std::uint8_t>(v&255));out.push_back(static_cast<std::uint8_t>((v>>8)&255));
    out.push_back(static_cast<std::uint8_t>((v>>16)&255));out.push_back(static_cast<std::uint8_t>((v>>24)&255));
   };
   put32(1u);
   put32(static_cast<std::uint32_t>(formats.size()));
   std::size_t total=0;
   for(const auto& f:formats){
    if(f.name.empty()||f.name.size()>1024||f.bytes.empty()||f.bytes.size()>localNamedByteLimit-total)return {};
    total+=f.bytes.size();
    put32(static_cast<std::uint32_t>(f.name.size()));
    out.insert(out.end(),f.name.begin(),f.name.end());
    put32(static_cast<std::uint32_t>(f.bytes.size()));
    out.insert(out.end(),f.bytes.begin(),f.bytes.end());
   }
   return out;
  }catch(...){return {};}
 }
 ClipId importClipContainer(const std::vector<std::uint8_t>& container,std::int64_t destinationBoard=0){
  if(readOnly_||container.size()<16||std::memcmp(container.data(),"DASTECLP",8)!=0)return 0;
  auto read32=[&](std::size_t pos){
   return static_cast<std::uint32_t>(container[pos])|(static_cast<std::uint32_t>(container[pos+1])<<8)|
          (static_cast<std::uint32_t>(container[pos+2])<<16)|(static_cast<std::uint32_t>(container[pos+3])<<24);
  };
  const auto version=read32(8),formatCount=read32(12);
  if(version!=1u||formatCount==0||formatCount>localNamedFormatLimit)return 0;
  std::size_t pos=16,total=0;
  LocalNamedFormats formats;
  ClipboardPayload preview;
  for(std::uint32_t i=0;i<formatCount;++i){
   if(pos+4>container.size())return 0;
   const auto nameLen=read32(pos);pos+=4;
   if(nameLen==0||nameLen>1024||pos+nameLen+4>container.size())return 0;
   std::string name(reinterpret_cast<const char*>(container.data()+pos),nameLen);pos+=nameLen;
   const auto dataLen=read32(pos);pos+=4;
   if(dataLen==0||dataLen>localNamedByteLimit-total||pos+dataLen>container.size())return 0;
   std::vector<std::uint8_t> bytes(container.data()+pos,container.data()+pos+dataLen);pos+=dataLen;
   total+=dataLen;
   if(auto f=legacyFormat(name);f&&!preview.contains(*f))
    (void)preview.addCopy(*f,bytes.data(),bytes.size());
   formats.push_back({std::move(name),std::move(bytes)});
  }
  if(pos!=container.size()||!validLocalNamedFormats(formats))return 0;
  LocalClipboardRecord rec{std::move(preview),"win32:daste.exe",static_cast<std::uint64_t>(std::time(nullptr))*1000,std::move(formats),false,true};
  rec.destinationGroup=destinationBoard>0?destinationBoard:0;
  const auto saved=saveLocal(rec);
  return (saved.status==LocalSaveStatus::inserted||saved.status==LocalSaveStatus::duplicate)?saved.id:0;
 }
 // Preserve local/global scope and distinct group-copy actions.
 std::vector<HistoryShortcut> historyShortcuts(){
  using namespace sqlite_write;std::vector<HistoryShortcut> result;
  auto q=prepare(db_.get(),"SELECT s.clip_id,s.action,s.code,s.global_scope,c.is_group FROM native_history_shortcuts s JOIN clips c ON c.id=s.clip_id ORDER BY s.clip_id,s.action");
  int rc=0;while((rc=sqlite3_step(q.get()))==SQLITE_ROW){
   auto code=sqlite3_column_int64(q.get(),2);auto action=sqlite3_column_int(q.get(),1);bool group=sqlite3_column_int(q.get(),4)!=0;
   if(code<=0||code>65535||!validHistoryShortcutCode(static_cast<std::uint32_t>(code))||(action!=0&&action!=1)||(action==1&&!group))continue;
   result.push_back({sqlite3_column_int64(q.get(),0),static_cast<HistoryShortcutAction>(action),static_cast<std::uint32_t>(code),sqlite3_column_int(q.get(),3)!=0,group});
  }require(rc==SQLITE_DONE);return result;
 }
 std::optional<bool> historyShortcutTarget(ClipId id){
  using namespace sqlite_write;auto q=prepare(db_.get(),"SELECT is_group FROM clips WHERE id=?");integer(q.get(),1,id);
  auto rc=sqlite3_step(q.get());if(rc==SQLITE_DONE)return {};require(rc==SQLITE_ROW);return sqlite3_column_int(q.get(),0)!=0;
 }
 bool setHistoryShortcut(ClipId id,HistoryShortcutAction action,std::uint32_t code,bool global){
  using namespace sqlite_write;
  if(readOnly_||id<=0||!validHistoryShortcutCode(code)||(action!=HistoryShortcutAction::pasteOrOpen&&action!=HistoryShortcutAction::copyToGroup))return false;
  try{
   auto* db=db_.get();Tx tx(db);auto target=historyShortcutTarget(id);
   if(!target||(action==HistoryShortcutAction::copyToGroup&&!*target))return false;
   if(code){auto q=prepare(db,"INSERT INTO native_history_shortcuts VALUES(?,?,?,?) ON CONFLICT(clip_id,action) DO UPDATE SET code=excluded.code,global_scope=excluded.global_scope");
    integer(q.get(),1,id);integer(q.get(),2,static_cast<int>(action));integer(q.get(),3,code);integer(q.get(),4,global);require(sqlite3_step(q.get())==SQLITE_DONE);}
   else{auto q=prepare(db,"DELETE FROM native_history_shortcuts WHERE clip_id=? AND action=?");integer(q.get(),1,id);integer(q.get(),2,static_cast<int>(action));require(sqlite3_step(q.get())==SQLITE_DONE);}
   tx.commit();return true;
  }catch(...){return false;}
 }
 // Five explicit local buffers hold native history IDs. Deleting a clip
 // clears its slot; retention never silently removes a buffered clip.
 bool assignCopyBuffer(unsigned slot,ClipId id){
  if(readOnly_||slot>=5||id<=0)return false;
  try{auto* db=db_.get();Tx tx(db);auto q=sqlite_write::prepare(db,"SELECT 1 FROM clips WHERE id=? AND is_group=0");sqlite_write::integer(q.get(),1,id);if(sqlite3_step(q.get())!=SQLITE_ROW)return false;q.reset();
   auto put=sqlite_write::prepare(db,"INSERT INTO native_copy_buffers VALUES(?,?) ON CONFLICT(slot) DO UPDATE SET clip_id=excluded.clip_id");sqlite_write::integer(put.get(),1,slot);sqlite_write::integer(put.get(),2,id);sqlite_write::require(sqlite3_step(put.get())==SQLITE_DONE);put.reset();tx.commit();return true;
  }catch(...){return false;}
 }
 ClipId copyBuffer(unsigned slot){
  if(slot>=5)return 0;
  try{auto q=sqlite_write::prepare(db_.get(),"SELECT b.clip_id FROM native_copy_buffers b JOIN clips c ON c.id=b.clip_id WHERE b.slot=? AND c.is_group=0");sqlite_write::integer(q.get(),1,slot);return sqlite3_step(q.get())==SQLITE_ROW?sqlite3_column_int64(q.get(),0):0;}catch(...){return 0;}
 }
 void saveCombined(const ClipboardPayload& payload)override{
  if(readOnly_||payload.empty()||!payload.valid())return;
  auto encoded=sync::encodeClip(payload);if(!encoded)return;
  auto* db=db_.get();Tx tx(db);
  insertPayload(db,payload,*encoded,1,"",static_cast<std::int64_t>(std::time(nullptr))*1000);tx.commit();
 }
 void recordPaste(const std::vector<std::int64_t>& ids,std::int64_t now=static_cast<std::int64_t>(std::time(nullptr))*1000,int updateOrderOverride=-1){
  if(readOnly_||ids.empty())return;auto* db=db_.get();Tx tx(db);
  auto usage=sqlite_write::prepare(db,
   "INSERT INTO native_clip_usage(clip_id,last_paste_ms) SELECT id,? FROM clips WHERE id=? AND is_group=0 "
   "ON CONFLICT(clip_id) DO UPDATE SET last_paste_ms=max(last_paste_ms,excluded.last_paste_ms)");
  for(auto id:ids){
   sqlite_write::integer(usage.get(),1,now);sqlite_write::integer(usage.get(),2,id);
   sqlite_write::require(sqlite3_step(usage.get())==SQLITE_DONE);
   sqlite_write::require(sqlite3_reset(usage.get())==SQLITE_OK);
  }
  countEvent(db,"DasteNativeTotalPastes");countEvent(db,"DasteNativeSessionPastes");
  const bool bump=updateOrderOverride>=0?(updateOrderOverride!=0):(nativeNumber(db,"DasteNativeUpdateOrderOnPaste",0)!=0);
  if(bump)for(auto it=ids.rbegin();it!=ids.rend();++it){
   auto q=sqlite_write::prepare(db,"UPDATE clips SET rank=? WHERE id=? AND is_group=0 AND pin=-2147483647");
   sqlite_write::require(sqlite3_bind_double(q.get(),1,nextRank(db,"SELECT coalesce(max(rank),0) FROM clips"))==SQLITE_OK);sqlite_write::integer(q.get(),2,*it);sqlite_write::require(sqlite3_step(q.get())==SQLITE_DONE);
  }
  tx.commit();
 }
 LocalSaveResult saveLocal(const LocalClipboardRecord& record)override{
  using namespace sqlite_write;using S=LocalSaveStatus;
  if(readOnly_)return {S::rejected};
  if(!sync::sourceIdValid(record.source)||record.capturedAt>static_cast<std::uint64_t>(INT64_MAX))return {S::rejected};
  if(!record.named.empty())return saveNamed(record);
  if(record.partial||record.localOnly){auto local=record;for(const auto& f:local.payload.formats())local.named.push_back({std::string(formatName(f.format)),f.bytes});local.namedSyncEligible=false;return saveNamed(local);}
  const auto& payload=record.payload;if(!payload.valid()||payload.empty())return {S::rejected};
  if(auto* file=payload.find(ClipboardFormatId::fileDrop)){auto list=dropFiles(file->bytes.data(),file->bytes.size());if(list.names.empty()||list.truncated)return {S::rejected};}
  // Canonical ordering makes equal format bytes independent of enumeration order.
  ClipboardPayload canonical;
  for(const auto& descriptor:clipboardFormatDescriptors)if(const auto* item=payload.find(descriptor.id))
   if(canonical.addCopy(item->format,item->bytes.data(),item->bytes.size(),item->encoding,item->codePage)!=ClipboardPayloadStatus::ok)return {S::rejected};
  auto encoded=sync::encodeClip(canonical);if(!encoded)return {S::rejected};
  try{
   auto* db=db_.get();Tx tx(db);
   if(!validGroup(db,record.destinationGroup))return {S::rejected};
   // Explicit group captures always insert a new entry.
   if(!record.destinationGroup){
    // Exact envelope equality, not hash/CRC. Scope only to local records;
    // imported clips never become fresh local observations.
    auto q=prepare(db,"SELECT id FROM clips WHERE origin=0 AND payload=? AND NOT EXISTS(SELECT 1 FROM imported_formats WHERE clip_id=clips.id) ORDER BY id DESC LIMIT 1");blob(q.get(),1,*encoded);
    const int rc=sqlite3_step(q.get());
    if(rc==SQLITE_ROW){auto id=sqlite3_column_int64(q.get(),0);q.reset();if(duplicateCandidate(db,id)){const bool moved=bumpCopyOrder(db,id,record);rememberSourceIcon(db,record);captured(db,id,record.capturedAt);tx.commit();return {S::duplicate,id,(moved||!record.sourceIcon.empty())?1:0};}}
    else require(rc==SQLITE_DONE);q.reset();
   }
   const auto id=insertPayload(db,canonical,*encoded,0,record.source,static_cast<std::int64_t>(record.capturedAt));placeGroup(db,id,record.destinationGroup);rememberSourceIcon(db,record);captured(db,id,record.capturedAt);tx.commit();return {S::inserted,id,1};
  }catch(...){return {S::failed};}
 }
 HistoryPayloadResult readPayload(ClipId id)override{
  using L=ClipboardLoadStatus;using namespace sqlite_write;
  if(id<=0)return {L::invalidRequest,{}};
  try{
   auto* db=db_.get();auto q=prepare(db,"SELECT origin,is_group,payload FROM clips WHERE id=?");integer(q.get(),1,id);
   const int state=sqlite3_step(q.get());if(state!=SQLITE_ROW)return {state==SQLITE_DONE?L::unavailable:L::failed,{}};
   if(sqlite3_column_int(q.get(),1))return {L::unsupported,{}};
   if(sqlite3_column_type(q.get(),2)==SQLITE_BLOB){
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
 // Display-only bounded projection. Raw formats are authoritative for
 // original paste; never use this projection for outbound sync or edits.
 HistoryPayloadResult readCompositionPayload(ClipId id)override{return readLocalPreview(id);}
 // Detail rendering has its own bounded decoder. For local named archives,
 // project only text/files here instead of materializing every image twice.
 HistoryPayloadResult readLocalPreview(ClipId id,bool fieldsOnly=false){
  using L=ClipboardLoadStatus;using namespace sqlite_write;
  if(!fieldsOnly){
   auto ordinary=readPayload(id);
   if(ordinary.status!=L::unsupported)return ordinary;
  }
  try{
   auto* db=db_.get();
   auto data=prepare(db,fieldsOnly?
    "SELECT f.format_name,length(f.bytes),f.bytes FROM imported_formats f JOIN clips c ON c.id=f.clip_id "
    "WHERE c.id=? AND c.is_group=0 AND f.format_name IN('CF_UNICODETEXT','CF_TEXT','Rich Text Format','HTML Format','CF_HDROP') "
    "AND length(f.bytes) BETWEEN 1 AND 16777216 "
    "ORDER BY CASE f.format_name WHEN 'CF_UNICODETEXT' THEN 0 WHEN 'CF_HDROP' THEN 1 ELSE 2 END,f.ordinal":
    "SELECT f.format_name,length(f.bytes),f.bytes FROM imported_formats f JOIN clips c ON c.id=f.clip_id WHERE c.id=? AND c.is_group=0 AND f.format_name IN('CF_UNICODETEXT','CF_TEXT','Rich Text Format','HTML Format','PNG','CF_DIB','CF_DIBV5','CF_HDROP','Daste.Media.V1/Bitmap','Daste.Media.V1/DisplayBitmap') ORDER BY CASE f.format_name WHEN 'CF_UNICODETEXT' THEN 0 WHEN 'CF_HDROP' THEN 1 WHEN 'PNG' THEN 2 WHEN 'CF_DIB' THEN 3 WHEN 'CF_DIBV5' THEN 4 WHEN 'Daste.Media.V1/Bitmap' THEN 5 WHEN 'Daste.Media.V1/DisplayBitmap' THEN 6 ELSE 7 END,f.ordinal");
   integer(data.get(),1,id);ClipboardPayload preview;int rc=0;
   while((rc=sqlite3_step(data.get()))==SQLITE_ROW){
    const auto name=columnText(data.get(),0);auto f=legacyFormat(name);
    if(!f&&(name=="Daste.Media.V1/Bitmap"||name=="Daste.Media.V1/DisplayBitmap"))f=ClipboardFormatId::dib;
    const auto n=sqlite3_column_int64(data.get(),1);
    if(!f||preview.contains(*f)||n<=0||n>static_cast<std::int64_t>(ClipboardPayload::maxBytes-preview.totalBytes())||sqlite3_column_type(data.get(),2)!=SQLITE_BLOB)continue;
    (void)preview.addCopy(*f,static_cast<const std::uint8_t*>(sqlite3_column_blob(data.get(),2)),static_cast<std::size_t>(n));
   }
   if(rc!=SQLITE_DONE)return {L::failed,{}};
   if(preview.empty())return {L::unsupported,{}};
   return {L::loaded,std::move(preview)};
  }catch(...){return {L::failed,{}};}
 }
 // Return exact archived format names and bytes for local inspection.
 // Do not expose these through readPayload or the network selection API.
 std::optional<LocalNamedFormats> readLocalNamed(ClipId id)override{
  return readNamed(id,NamedRead::archive);
 }
 std::optional<LocalNamedFormats> readPasteFormats(ClipId id)override{
  return readNamed(id,NamedRead::paste);
 }
private:
 std::optional<LocalNamedFormats> readNamed(ClipId id,NamedRead mode){
  const bool paste=mode==NamedRead::paste;
  using namespace sqlite_write;
  if(id<=0)return LocalNamedFormats{};
  try{
   auto* db=db_.get();Tx tx(db,"BEGIN");
   auto q=prepare(db,"SELECT is_group,payload IS NOT NULL,EXISTS(SELECT 1 FROM imported_formats WHERE clip_id=clips.id),origin,source FROM clips WHERE id=?");integer(q.get(),1,id);
   const auto rc=sqlite3_step(q.get());
   if(rc==SQLITE_DONE)return std::nullopt;
   require(rc==SQLITE_ROW);
   if(sqlite3_column_int(q.get(),0))return LocalNamedFormats{};
   if(sqlite3_column_int(q.get(),1)&&!sqlite3_column_int(q.get(),2))return std::nullopt;
   const bool imported=sqlite3_column_int(q.get(),3)==1;
   const auto source=paste?columnText(q.get(),4):std::string{};
   q.reset();
   auto data=prepare(db,"SELECT format_name,length(bytes),bytes,ordinal FROM imported_formats WHERE clip_id=? ORDER BY ordinal");integer(data.get(),1,id);
   LocalNamedFormats formats;std::size_t total=0;int step=0;
   bool dittoOrder=false;
   while((step=sqlite3_step(data.get()))==SQLITE_ROW){
    // Ditto AddToDataTable stores backwards; LoadFormats reads Data.lID DESC.
    // Merges drop legacy_id but retain the positive Data.lID ordinals.
    // Native named captures (including origin=1) always start at zero.
    if(formats.empty())dittoOrder=imported&&sqlite3_column_int64(data.get(),3)>0;
    auto name=columnText(data.get(),0);auto n=sqlite3_column_int64(data.get(),1);
    if(formats.size()>=localNamedFormatLimit||name.empty()||name.size()>1024||n<=0||n>static_cast<std::int64_t>(localNamedByteLimit-total)||sqlite3_column_type(data.get(),2)!=SQLITE_BLOB)return LocalNamedFormats{};
    const auto* p=static_cast<const std::uint8_t*>(sqlite3_column_blob(data.get(),2));if(!p||sqlite3_column_bytes(data.get(),2)!=n)return LocalNamedFormats{};
    formats.push_back({std::move(name),{p,p+static_cast<std::size_t>(n)}});total+=static_cast<std::size_t>(n);
   }
   require(step==SQLITE_DONE);data.reset();
   // A DASTECLP file encodes order but no ordinals. Preserve all of its
   // bytes; only an actual paste may apply partial/Office projections.
   if(dittoOrder&&mode!=NamedRead::archive)std::reverse(formats.begin(),formats.end());
   if(paste&&imported&&std::any_of(formats.begin(),formats.end(),[](const auto& f){return local_paste::requiresProjection(f.name);})&&partial_capture::available(db)){
    auto marked=prepare(db,"SELECT 1 FROM native_partial_clips WHERE clip_id=?");
    integer(marked.get(),1,id);
    if(sqlite3_step(marked.get())==SQLITE_ROW)local_paste::selectReplayable(formats);
   }
   tx.commit();
   if(paste)local_paste::preferRichText(source,formats);
   return validLocalNamedFormats(formats)?std::move(formats):LocalNamedFormats{};
  }catch(...){return LocalNamedFormats{};}
 }
public:
 // Explicit plain text can recover Unicode from a mixed imported record
 // without dropping formats from the archive or broadening original/sync load.
 std::optional<std::u16string> decodeAnsiFileDropName(std::string_view name)override{
#ifdef _WIN32
  if(name.empty()||name.size()>ClipboardPayload::maxBytes/2||name.find('\0')!=name.npos)return {};
  const auto count=static_cast<int>(name.size());
  const auto size=MultiByteToWideChar(CP_ACP,MB_ERR_INVALID_CHARS,name.data(),count,nullptr,0);
  if(size<=0||size>static_cast<int>(ClipboardPayload::maxBytes/2))return {};
  std::wstring decoded(static_cast<std::size_t>(size),L'\0');
  if(MultiByteToWideChar(CP_ACP,MB_ERR_INVALID_CHARS,name.data(),count,decoded.data(),size)!=size)return {};
  return std::u16string(decoded.begin(),decoded.end());
#else
  (void)name;return {};
#endif
 }
 #ifdef _WIN32
 HistoryPayloadResult ansiPlain(ClipId id,const ClipboardFormatData* item=nullptr){
  using L=ClipboardLoadStatus;using namespace sqlite_write;
  std::vector<std::uint8_t> owned;UINT cp=item&&item->codePage?item->codePage:CP_ACP;
  if(item)owned=item->bytes;
  else{
   auto q=prepare(db_.get(),"SELECT bytes FROM imported_formats WHERE clip_id=? AND format_name='CF_TEXT'");integer(q.get(),1,id);
   if(sqlite3_step(q.get())!=SQLITE_ROW)return {L::unsupported,{}};
   const auto n=sqlite3_column_bytes(q.get(),0);const auto* b=static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),0));if(!b||n<=0||n>static_cast<int>(ClipboardPayload::maxBytes/2))return {L::unsupported,{}};
   owned.assign(b,b+n);if(sqlite3_step(q.get())!=SQLITE_DONE)return {L::unsupported,{}};q.reset();
   auto locale=prepare(db_.get(),"SELECT bytes FROM imported_formats WHERE clip_id=? AND format_name='CF_LOCALE'");integer(locale.get(),1,id);
   if(sqlite3_step(locale.get())==SQLITE_ROW){if(sqlite3_column_bytes(locale.get(),0)!=sizeof(LCID))return {L::unsupported,{}};LCID value=0;std::memcpy(&value,sqlite3_column_blob(locale.get(),0),sizeof(value));if(!GetLocaleInfoW(value,LOCALE_IDEFAULTANSICODEPAGE|LOCALE_RETURN_NUMBER,reinterpret_cast<LPWSTR>(&cp),sizeof(cp)/sizeof(wchar_t))||!cp)return {L::unsupported,{}};}
  }
  auto end=std::find(owned.begin(),owned.end(),0);if(end==owned.end())return {L::unsupported,{}};
  const int count=static_cast<int>(end-owned.begin());std::wstring wide;
  if(count){const int size=MultiByteToWideChar(cp,MB_ERR_INVALID_CHARS,reinterpret_cast<const char*>(owned.data()),count,nullptr,0);if(size<=0||size>static_cast<int>(ClipboardPayload::maxBytes/2-1))return {L::unsupported,{}};wide.resize(size);if(MultiByteToWideChar(cp,MB_ERR_INVALID_CHARS,reinterpret_cast<const char*>(owned.data()),count,wide.data(),size)!=size)return {L::unsupported,{}};}
  std::vector<std::uint8_t> bytes;for(auto c:wide){bytes.push_back(static_cast<std::uint8_t>(c));bytes.push_back(static_cast<std::uint8_t>(c>>8));}bytes.insert(bytes.end(),{0,0});
  ClipboardPayload plain;if(plain.add(ClipboardFormatId::unicodeText,std::move(bytes))!=ClipboardPayloadStatus::ok)return {L::unsupported,{}};return {L::loaded,std::move(plain)};
 }
 #endif
 HistoryPayloadResult readPlainPayload(ClipId id)override{
  using L=ClipboardLoadStatus;using namespace sqlite_write;
  if(id<=0)return {L::invalidRequest,{}};
  try{
   auto* db=db_.get();auto q=prepare(db,"SELECT is_group,payload IS NOT NULL FROM clips WHERE id=?");integer(q.get(),1,id);
   const auto rc=sqlite3_step(q.get());if(rc!=SQLITE_ROW)return {rc==SQLITE_DONE?L::unavailable:L::failed,{}};
   if(sqlite3_column_int(q.get(),0))return {L::unsupported,{}};
   const bool native=sqlite3_column_int(q.get(),1)!=0;q.reset();
   if(native){auto result=readPayload(id);
#ifdef _WIN32
    if(result.status==L::loaded&&!result.payload.contains(ClipboardFormatId::unicodeText))if(const auto* ansi=result.payload.find(ClipboardFormatId::ansiText))return ansiPlain(id,ansi);
#endif
    return result;
   }
   auto raw=prepare(db,"SELECT length(bytes),bytes FROM imported_formats WHERE clip_id=? AND format_name='CF_UNICODETEXT'");integer(raw.get(),1,id);
   if(sqlite3_step(raw.get())!=SQLITE_ROW){
#ifdef _WIN32
    raw.reset();return ansiPlain(id);
#else
    return {L::unsupported,{}};
#endif
   }
   const auto n=sqlite3_column_int64(raw.get(),0);const auto* p=static_cast<const std::uint8_t*>(sqlite3_column_blob(raw.get(),1));
   if(!p||n<2||n%2||n>static_cast<std::int64_t>(ClipboardPayload::maxBytes)||p[n-2]||p[n-1])return {L::unsupported,{}};
   ClipboardPayload plain;if(plain.addCopy(ClipboardFormatId::unicodeText,p,static_cast<std::size_t>(n))!=ClipboardPayloadStatus::ok||sqlite3_step(raw.get())!=SQLITE_DONE)return {L::unsupported,{}};
   return {L::loaded,std::move(plain)};
  }catch(...){return {L::failed,{}};}
 }
 // Recover only history from a native snapshot. Never adopt its physical
 // identity, settings, credentials, receipt ledger, or sync authorization.
 ImportReport mergeNativeSnapshot(const std::string& source,std::string_view identity){
  using namespace sqlite_write;
  if(readOnly_||identity.empty()||identity.size()>512||identity.find('\0')!=identity.npos)return {};
  try{
   NativeHistoryStore input(source,false,true);auto* raw=input.db_.get();auto* dst=db_.get();
   Tx snapshot(raw,"BEGIN");Tx target(dst);
   auto integrity=prepare(raw,"PRAGMA quick_check");require(sqlite3_step(integrity.get())==SQLITE_ROW&&columnText(integrity.get(),0)=="ok"&&sqlite3_step(integrity.get())==SQLITE_DONE);integrity.reset();
   exec(dst,"CREATE TABLE IF NOT EXISTS native_import_sources(identity TEXT PRIMARY KEY,records INTEGER NOT NULL,formats INTEGER NOT NULL)");
   auto prior=prepare(dst,"SELECT 1 FROM native_import_sources WHERE identity=?");text(prior.get(),1,identity);require(sqlite3_step(prior.get())==SQLITE_DONE);prior.reset();
   ImportReport report;std::map<std::int64_t,std::int64_t> ids,parents;std::set<std::int64_t> groups;
   std::string query="SELECT id,source,captured_ms,title,is_group,parent_id,favorite,rank,group_rank,pin,group_pin,kind,legacy_crc,payload,";
   query+=history_usage::available(raw)
    ? "coalesce(u.last_paste_ms,0),coalesce(u.quick_paste,'') FROM clips LEFT JOIN native_clip_usage u ON u.clip_id=clips.id ORDER BY id"
    : "0,'' FROM clips ORDER BY id";
   auto rows=prepare(raw,query.c_str());
   int rc=0;
   while((rc=sqlite3_step(rows.get()))==SQLITE_ROW){
    auto id=sqlite3_column_int64(rows.get(),0),parent=sqlite3_column_int64(rows.get(),5);
    require(id>0&&parent>=0&&sqlite3_column_int64(rows.get(),2)>=0&&sqlite3_column_bytes(rows.get(),1)<=4096&&sqlite3_column_bytes(rows.get(),3)<=1048576);
    for(int i=7;i<=10;++i)require(std::isfinite(sqlite3_column_double(rows.get(),i))&&std::abs(sqlite3_column_double(rows.get(),i))<1e15);
    if(sqlite3_column_type(rows.get(),13)!=SQLITE_NULL){
     require(sqlite3_column_type(rows.get(),13)==SQLITE_BLOB&&sqlite3_column_bytes(rows.get(),13)>0&&sqlite3_column_bytes(rows.get(),13)<=static_cast<int>(ClipboardPayload::maxBytes+4096));
     require(sync::decodeClip(static_cast<const std::uint8_t*>(sqlite3_column_blob(rows.get(),13)),static_cast<std::size_t>(sqlite3_column_bytes(rows.get(),13))).has_value());
    }
    auto insert=prepare(dst,"INSERT INTO clips(origin,source,captured_ms,title,is_group,parent_id,favorite,rank,group_rank,pin,group_pin,kind,legacy_crc,payload) VALUES(1,?,?,?,?,0,?,?,?,?,?,?,?,?)");
    int targetColumn=1;for(int i=1;i<=13;++i){if(i==5)continue;require(sqlite3_bind_value(insert.get(),targetColumn++,sqlite3_column_value(rows.get(),i))==SQLITE_OK);}
    changed(dst,insert.get(),1);auto local=sqlite3_last_insert_rowid(dst);insert.reset();require(ids.emplace(id,local).second);parents[id]=parent;if(sqlite3_column_int(rows.get(),4))groups.insert(id);++report.records;
    history_usage::importRow(dst,local,rows.get(),14,false);
    auto data=prepare(raw,"SELECT ordinal,format_name,length(bytes),bytes FROM imported_formats WHERE clip_id=? ORDER BY ordinal");integer(data.get(),1,id);int drc=0;
    while((drc=sqlite3_step(data.get()))==SQLITE_ROW){
     auto name=columnText(data.get(),1);auto n=sqlite3_column_int64(data.get(),2);
     require(!name.empty()&&name.size()<=4096&&n>=0&&n<=static_cast<std::int64_t>(localNamedByteLimit)&&sqlite3_column_type(data.get(),3)==SQLITE_BLOB);
     auto save=prepare(dst,"INSERT INTO imported_formats VALUES(?,?,?,?)");integer(save.get(),1,local);integer(save.get(),2,sqlite3_column_int64(data.get(),0));text(save.get(),3,name);require(sqlite3_bind_value(save.get(),4,sqlite3_column_value(data.get(),3))==SQLITE_OK);changed(dst,save.get(),1);++report.formats;
    }
    require(drc==SQLITE_DONE);
   }
   require(rc==SQLITE_DONE&&report.records==static_cast<std::uint64_t>(scalar(raw,"SELECT count(*) FROM clips"))&&report.formats==static_cast<std::uint64_t>(scalar(raw,"SELECT count(*) FROM imported_formats")));rows.reset();
   if(partial_capture::available(raw)){
    auto marked=prepare(raw,"SELECT clip_id FROM native_partial_clips");
    while((rc=sqlite3_step(marked.get()))==SQLITE_ROW){
     const auto old=sqlite3_column_int64(marked.get(),0);
     require(ids.count(old)&&!groups.count(old));
     partial_capture::mark(dst,ids.at(old));
    }
    require(rc==SQLITE_DONE);
   }
   for(const auto& [oldId,newId]:ids){
    auto parent=parents.at(oldId);if(!parent)continue;require(groups.count(parent)&&ids.count(parent));
    std::set<std::int64_t> visited{oldId};auto node=parent;while(node){require(visited.insert(node).second&&groups.count(node)&&parents.count(node));node=parents.at(node);}
    auto update=prepare(dst,"UPDATE clips SET parent_id=? WHERE id=?");integer(update.get(),1,ids.at(parent));integer(update.get(),2,newId);changed(dst,update.get(),1);
   }
   auto ledger=prepare(dst,"INSERT INTO native_import_sources VALUES(?,?,?)");text(ledger.get(),1,identity);integer(ledger.get(),2,report.records);integer(ledger.get(),3,report.formats);changed(dst,ledger.get(),1);ledger.reset();
   // Older snapshots may not contain the icon cache. Keep existing icons.
   if(scalar(raw,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='native_source_icons'")==1){
    auto icons=prepare(raw,"SELECT source,pixels FROM native_source_icons WHERE typeof(pixels)='blob' AND length(pixels)=16384");
    while((rc=sqlite3_step(icons.get()))==SQLITE_ROW){auto name=columnText(icons.get(),0);auto pixels=static_cast<const std::uint8_t*>(sqlite3_column_blob(icons.get(),1));if(!sync::sourceIdValid(name)||!validOwnerIconPixels(pixels,ownerIconBytes))continue;auto ins=prepare(dst,"INSERT OR IGNORE INTO native_source_icons(source,pixels) VALUES(?,?)");text(ins.get(),1,name);require(sqlite3_bind_value(ins.get(),2,sqlite3_column_value(icons.get(),1))==SQLITE_OK);require(sqlite3_step(ins.get())==SQLITE_DONE);}
    require(rc==SQLITE_DONE);
   }
   if(scalar(raw,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='native_history_shortcuts'")==1){
    auto shortcuts=prepare(raw,"SELECT clip_id,action,code,global_scope FROM native_history_shortcuts");
    while((rc=sqlite3_step(shortcuts.get()))==SQLITE_ROW){
     auto old=sqlite3_column_int64(shortcuts.get(),0),code=sqlite3_column_int64(shortcuts.get(),2);auto action=sqlite3_column_int(shortcuts.get(),1),global=sqlite3_column_int(shortcuts.get(),3);
     if(!ids.count(old)||code<=0||code>65535||!validHistoryShortcutCode(static_cast<std::uint32_t>(code))||(action!=0&&action!=1)||(global!=0&&global!=1)||(action==1&&!groups.count(old)))continue;
     auto q=prepare(dst,"INSERT OR IGNORE INTO native_history_shortcuts VALUES(?,?,?,?)");integer(q.get(),1,ids.at(old));integer(q.get(),2,action);integer(q.get(),3,code);integer(q.get(),4,global);require(sqlite3_step(q.get())==SQLITE_DONE);
    }require(rc==SQLITE_DONE);
   }
   // Buffer slots are history references, not settings or trust. Map each
   // old ID into this recovery transaction and keep occupied local slots.
   if(scalar(raw,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='native_copy_buffers'")==1){
    auto buffers=prepare(raw,"SELECT slot,clip_id FROM native_copy_buffers WHERE typeof(slot)='integer' AND slot BETWEEN 0 AND 4 AND typeof(clip_id)='integer'");
    while((rc=sqlite3_step(buffers.get()))==SQLITE_ROW){
     const auto old=sqlite3_column_int64(buffers.get(),1);auto found=ids.find(old);
     if(found==ids.end()||groups.count(old))continue;
     auto q=prepare(dst,"INSERT OR IGNORE INTO native_copy_buffers(slot,clip_id) VALUES(?,?)");
     integer(q.get(),1,sqlite3_column_int64(buffers.get(),0));integer(q.get(),2,found->second);require(sqlite3_step(q.get())==SQLITE_DONE);
    }
    require(rc==SQLITE_DONE);
   }
   snapshot.commit();target.commit();report.committed=true;return report;
  }catch(...){return {};}
 }
 // One-time import into an EMPTY native store. Source is a read-only
 // snapshot, never attached as writable, and all raw format names/bytes
 // are retained even if the current writer cannot load them. IDs of
 // imported records remain distinct from new local history and sync events.
 // Historical metadata only: no old scripts, settings, trust or credentials.
 static std::string legacyOwnerSource(std::string name){
  if(name.size()<5||name.size()>160)return {};
  for(unsigned char c:name)if(c<32||c==127||c=='/'||c==92||c==':')return {};
  for(char& c:name)if(c>='A'&&c<='Z')c=static_cast<char>(c+32);
  if(name.substr(name.size()-4)!=".exe")return {};
  bool simple=true;for(unsigned char c:name)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-')){simple=false;break;}
  if(simple)return "win32:"+name;
  static constexpr char hex[]="0123456789abcdef";std::string id="win32:";
  for(unsigned char c:name){id.push_back('%');id.push_back(hex[c>>4]);id.push_back(hex[c&15]);}
  return id;
 }
 ImportReport importDitto(const std::string& source,std::string_view mergeIdentity={}){
  using namespace sqlite_write;
  if(readOnly_||source.empty()||source.find('\0')!=source.npos||mergeIdentity.size()>512||mergeIdentity.find('\0')!=mergeIdentity.npos)return {};
  try{
   auto* dst=db_.get();Tx target(dst);const bool merging=!mergeIdentity.empty();if(!merging&&count()!=0)return {};
   if(merging){exec(dst,"CREATE TABLE IF NOT EXISTS native_import_sources(identity TEXT PRIMARY KEY,records INTEGER NOT NULL,formats INTEGER NOT NULL)");auto prior=prepare(dst,"SELECT 1 FROM native_import_sources WHERE identity=?");text(prior.get(),1,mergeIdentity);require(sqlite3_step(prior.get())==SQLITE_DONE);}
   std::map<std::int64_t,std::int64_t> ids,parents;std::set<std::int64_t> groups;
   sqlite3* raw=nullptr;int rc=sqlite3_open_v2(source.c_str(),&raw,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);Db src(raw,sqlite3_close);require(rc==SQLITE_OK);
   sqlite3_busy_timeout(raw,1500);exec(raw,"PRAGMA query_only=ON;PRAGMA trusted_schema=OFF;");
   Tx snapshot(raw,"BEGIN");ImportReport report;
   auto column=[&](const char* name){
    auto q=prepare(raw,"SELECT count(*) FROM pragma_table_info('Main') WHERE lower(name)=lower(?)");text(q.get(),1,name);require(sqlite3_step(q.get())==SQLITE_ROW);return sqlite3_column_int(q.get(),0)==1;
   };
   std::string select="SELECT lID,coalesce(mText,''),coalesce(lDate,0),coalesce(bIsGroup,0),coalesce(lParentID,0),coalesce(lDontAutoDelete,0),coalesce(clipOrder,0),coalesce(clipGroupOrder,0),coalesce(stickyClipOrder,-2147483647),coalesce(stickyClipGroupOrder,-2147483647),coalesce(CRC,0),";
   select+=column("lastPasteDate")?"coalesce(lastPasteDate,0),":"0,";
   select+=column("QuickPasteText")?"coalesce(QuickPasteText,'')":"''";
   select+=" FROM Main ORDER BY lID";
   auto rows=prepare(raw,select.c_str());
   while((rc=sqlite3_step(rows.get()))==SQLITE_ROW){
    auto id=sqlite3_column_int64(rows.get(),0);require(id>0);
    auto ins=prepare(dst,"INSERT INTO clips(legacy_id,origin,title,captured_ms,is_group,parent_legacy,favorite,rank,group_rank,pin,group_pin,legacy_crc) VALUES(?,1,?,?,?,?,?,?,?,?,?,?)");
    if(merging)require(sqlite3_bind_null(ins.get(),1)==SQLITE_OK);else integer(ins.get(),1,id);text(ins.get(),2,columnText(rows.get(),1));auto sec=sqlite3_column_int64(rows.get(),2);
    require(sec>=0&&sec<=INT64_MAX/1000);integer(ins.get(),3,sec*1000);
    for(int i=3;i<=5;++i)integer(ins.get(),i+1,sqlite3_column_int64(rows.get(),i));
    for(int i=6;i<=9;++i)require(sqlite3_bind_double(ins.get(),i+1,sqlite3_column_double(rows.get(),i))==SQLITE_OK);
    integer(ins.get(),11,sqlite3_column_int64(rows.get(),10));changed(dst,ins.get(),1);
    auto local=sqlite3_last_insert_rowid(dst);++report.records;ins.reset();
    require(ids.emplace(id,local).second);parents[id]=sqlite3_column_int64(rows.get(),4);if(sqlite3_column_int64(rows.get(),3))groups.insert(id);
    history_usage::importRow(dst,local,rows.get(),11,true);
    bool partialReplay=false;
    auto data=prepare(raw,"SELECT lID,strClipBoardFormat,length(ooData),ooData FROM Data WHERE lParentID=? ORDER BY lID");integer(data.get(),1,id);int drc=0;
    while((drc=sqlite3_step(data.get()))==SQLITE_ROW){
     auto name=columnText(data.get(),1);auto n=sqlite3_column_int64(data.get(),2);
     require(!name.empty()&&name.size()<=4096&&n>=0&&n<=static_cast<std::int64_t>(localNamedByteLimit)&&sqlite3_column_type(data.get(),3)==SQLITE_BLOB);
     auto save=prepare(dst,"INSERT INTO imported_formats VALUES(?,?,?,?)");integer(save.get(),1,local);integer(save.get(),2,sqlite3_column_int64(data.get(),0));text(save.get(),3,name);
     if(n==0)require(sqlite3_bind_zeroblob(save.get(),4,0)==SQLITE_OK);
     else{const auto* bytes=sqlite3_column_blob(data.get(),3);require(bytes&&sqlite3_column_bytes(data.get(),3)==n);require(sqlite3_bind_blob(save.get(),4,bytes,static_cast<int>(n),SQLITE_TRANSIENT)==SQLITE_OK);}
     changed(dst,save.get(),1);++report.formats;if(!legacyFormat(name))++report.unsupported;
     partialReplay|=local_paste::requiresProjection(name);
    }
    require(drc==SQLITE_DONE);
    if(partialReplay)partial_capture::mark(dst,local);
   }
   require(rc==SQLITE_DONE);rows.reset();
   // Ditto queues removed clips in MainDeletes before purging their Data.
   // Account for each pending format once, never resurrect it or excuse an unrelated orphan.
   const auto totalFormats=static_cast<std::uint64_t>(scalar(raw,"SELECT count(*) FROM Data"));
   if(report.formats!=totalFormats&&scalar(raw,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='MainDeletes' COLLATE NOCASE")){
    report.pendingDeleteFormats=scalar(raw,
     "SELECT count(*) FROM Data d WHERE d.lParentID IN (SELECT clipID FROM MainDeletes)"
     " AND NOT EXISTS(SELECT 1 FROM Main m WHERE m.lID=d.lParentID)");
   }
   require(report.records==static_cast<std::uint64_t>(scalar(raw,"SELECT count(*) FROM Main"))&&report.formats+report.pendingDeleteFormats==totalFormats);
   if(merging){
    // Remap only the newly imported rows; existing native hierarchy is untouched.
    const auto remapSql="UPDATE clips SET parent_id=?,parent_legacy=0,kind=" + archive_image::importedKindSql() + " WHERE id=?";
    for(const auto& [sourceId,local]:ids){
     const auto parent=parents.at(sourceId);
     if(parent>0){
      require(groups.count(parent)==1&&ids.count(parent)==1);
      std::set<std::int64_t> visited{sourceId};auto node=parent;
      while(node>0){require(visited.insert(node).second&&groups.count(node)==1&&parents.count(node)==1);node=parents.at(node);}
     }
     auto q=prepare(dst,remapSql.c_str());
     integer(q.get(),1,parent>0?ids.at(parent):0);integer(q.get(),2,local);changed(dst,q.get(),1);
    }
    auto ledger=prepare(dst,"INSERT INTO native_import_sources VALUES(?,?,?)");text(ledger.get(),1,mergeIdentity);integer(ledger.get(),2,report.records);integer(ledger.get(),3,report.formats);changed(dst,ledger.get(),1);ledger.reset();
   }else{
   exec(dst,("UPDATE clips SET parent_id=coalesce((SELECT p.id FROM clips p WHERE p.legacy_id=clips.parent_legacy AND p.is_group=1),0);"
    "UPDATE clips SET kind=" + archive_image::importedKindSql() + ";").c_str());
   require(scalar(dst,"SELECT count(*) FROM clips WHERE parent_legacy>0 AND parent_id=0")==0);
   }
   // Pinned Ditto CP_Main.cpp LoadGlobalClips uses these exact columns.
   for(int action=0;action<2;++action){
    const char* key=action?"MoveToGroupShortCut":"lShortCut";const char* scope=action?"GlobalMoveToGroupShortCut":"globalShortCut";
    if(!column(key)||!column(scope))continue;
    auto query=std::string("SELECT lID,")+key+","+scope+" FROM Main WHERE "+key+">0";
    auto shortcuts=prepare(raw,query.c_str());
    while((rc=sqlite3_step(shortcuts.get()))==SQLITE_ROW){
     auto old=sqlite3_column_int64(shortcuts.get(),0),code=sqlite3_column_int64(shortcuts.get(),1);
     if(!ids.count(old)||code<=0||code>65535||!validHistoryShortcutCode(static_cast<std::uint32_t>(code))||(action&&!groups.count(old)))continue;
     auto q=prepare(dst,"INSERT OR IGNORE INTO native_history_shortcuts VALUES(?,?,?,?)");integer(q.get(),1,ids.at(old));integer(q.get(),2,action);integer(q.get(),3,code);integer(q.get(),4,sqlite3_column_int(shortcuts.get(),2)==1);require(sqlite3_step(q.get())==SQLITE_DONE);
    }require(rc==SQLITE_DONE);
   }
   // Optional integrated Daste source names and icons. Never invent
   // attribution for plain Ditto or overwrite existing destination icons.
   std::set<std::string> importedOwners;
   if(scalar(raw,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='daste_ui_source'")==1){
    auto sourceRows=prepare(raw,"SELECT clip_id,owner_exe FROM daste_ui_source WHERE typeof(owner_exe)='text' AND length(owner_exe) BETWEEN 5 AND 128");
    while((rc=sqlite3_step(sourceRows.get()))==SQLITE_ROW){
     const auto old=sqlite3_column_int64(sourceRows.get(),0);auto found=ids.find(old);
     if(found==ids.end()||groups.count(old))continue;
     auto owner=legacyOwnerSource(columnText(sourceRows.get(),1));if(!sync::sourceIdValid(owner))continue;
     auto q=prepare(dst,"UPDATE clips SET source=? WHERE id=? AND is_group=0");
     text(q.get(),1,owner);integer(q.get(),2,found->second);changed(dst,q.get(),1);importedOwners.insert(std::move(owner));
    }
    require(rc==SQLITE_DONE);
   }
   if(!importedOwners.empty()&&scalar(raw,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='daste_ui_app_icon'")==1){
    auto iconRows=prepare(raw,"SELECT owner_exe,pixels FROM daste_ui_app_icon WHERE typeof(owner_exe)='text' AND typeof(pixels)='blob' AND length(pixels)=16384");
    while((rc=sqlite3_step(iconRows.get()))==SQLITE_ROW){
     auto owner=legacyOwnerSource(columnText(iconRows.get(),0));if(!importedOwners.count(owner))continue;
     const auto* pixels=static_cast<const std::uint8_t*>(sqlite3_column_blob(iconRows.get(),1));
     if(!validOwnerIconPixels(pixels,ownerIconBytes))continue;
     auto q=prepare(dst,"INSERT OR IGNORE INTO native_source_icons(source,pixels) VALUES(?,?)");
     text(q.get(),1,owner);require(sqlite3_bind_value(q.get(),2,sqlite3_column_value(iconRows.get(),1))==SQLITE_OK);require(sqlite3_step(q.get())==SQLITE_DONE);
    }
    require(rc==SQLITE_DONE);
   }
   if(scalar(raw,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name='CopyBuffers'")==1){
    auto buffers=prepare(raw,"SELECT lCopyBuffer,lClipID FROM CopyBuffers WHERE lCopyBuffer BETWEEN 0 AND 4 ORDER BY lID DESC");
    while((rc=sqlite3_step(buffers.get()))==SQLITE_ROW){
     auto old=sqlite3_column_int64(buffers.get(),1);auto found=ids.find(old);if(found==ids.end()||groups.count(old))continue;
     auto q=prepare(dst,"INSERT OR IGNORE INTO native_copy_buffers(slot,clip_id) VALUES(?,?)");
     integer(q.get(),1,sqlite3_column_int64(buffers.get(),0));integer(q.get(),2,found->second);require(sqlite3_step(q.get())==SQLITE_DONE);
    }
    require(rc==SQLITE_DONE);
   }
   snapshot.commit();target.commit();report.committed=true;return report;
  }catch(...){return {};}
 }
};
}
