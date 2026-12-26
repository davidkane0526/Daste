#include "../../DK/Storage/NativeHistoryStore.h"
#include "../../DK/Storage/NativeHistoryRepository.h"
#include "../../DK/Storage/NativeSyncHistoryStore.h"
#include "../../DK/Storage/NativeSettingsStore.h"
#include "../../DK/Storage/NativeTrialJournal.h"
#include "../../DK/Services/AutoCapturePolicy.h"
#include "../../DK/Services/IPhoneClipInbox.h"
#include "ArchiveImageFixtures.h"
#include <algorithm>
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
 ClipboardPayload data;Port* mutate=nullptr;int calls=0;std::promise<void>* secondRead=nullptr;
 ClipboardPayloadReadResult read(IClipboardCapturePort&,const ClipboardCaptureToken&,const std::atomic_bool*)noexcept override{
  ++calls;if(calls==2&&secondRead)secondRead->set_value();if(mutate)++mutate->token.generation;
  return {ClipboardPayloadReadStatus::ok,data};
 }
};
struct Admission final:ICaptureAdmission{
 sync::CaptureSource value{"win32:notepad.exe",false,true};Port* duringIcon=nullptr;
 std::vector<std::uint8_t> icon(const ClipboardCaptureToken&)override{if(duringIcon)++duringIcon->token.generation;return {};}
 sync::CaptureSource source(const ClipboardCaptureToken&)override{return value;}
};
struct Protector final:sync::PayloadProtector{
 bool fail=false;
 std::optional<std::vector<std::uint8_t>> protect(const std::vector<std::uint8_t>& p)const override{
  if(fail)return {};auto out=p;for(auto& b:out)b^=0x5a;return out;
 }
 std::optional<std::vector<std::uint8_t>> unprotect(const std::vector<std::uint8_t>& p)const override{return protect(p);}
};
using Db=std::unique_ptr<sqlite3,decltype(&sqlite3_close)>;
Db open(const std::string& path,int flags=SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE){
 sqlite3* raw=nullptr;const int rc=sqlite3_open_v2(path.c_str(),&raw,flags,nullptr);Db db(raw,sqlite3_close);assert(rc==SQLITE_OK);return db;
}
void exec(sqlite3* db,const char* sql){assert(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK);}
std::int64_t scalar(sqlite3* db,const char* sql){auto q=sqlite_write::prepare(db,sql);assert(sqlite3_step(q.get())==SQLITE_ROW);return sqlite3_column_int64(q.get(),0);}
std::string bytes(const std::string& path){std::ifstream f(path,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
void archiveImagePreview(const std::string& path){
 std::filesystem::remove(path);
 {
  NativeHistoryStore store(path);
  NativeHistoryRepository repo(path,true);
  const std::vector<std::uint8_t> jxr(test_image::jxr,test_image::jxr+sizeof(test_image::jxr));
  const std::vector<std::uint8_t> png(test_image::png,test_image::png+sizeof(test_image::png));
  const std::vector<std::uint8_t> pq(test_image::pq,test_image::pq+sizeof(test_image::pq));
  std::vector<std::uint8_t> dib(44);
  dib[0]=40;dib[4]=dib[8]=dib[12]=1;dib[14]=32;dib[40]=72;
  const auto saved=store.saveLocal({{},"win32:test.exe",1000,{{"Image/JXR",jxr}}});
  assert(saved.status==LocalSaveStatus::inserted);
  const auto images=repo.queryLayers("",0,10,2).second;
  assert(images.rows.size()==1&&images.rows.front().id==saved.id);
  assert(extendedHdrName("HEIC")&&extendedHdrName("ImAge/AvIf")&&extendedHdrName("jpeg xr"));
  assert(!extendedHdrName("a.jxr")&&!extendedHdrName("image/jxr;path=x")&&!extendedHdrName("image/png"));
  assert(!extendedHdrName(std::string_view("image/jxr\0x",11)));
  const auto raw=open(path);
  auto candidates=[&](ClipId id){
   auto query=archive_image::candidates(raw.get(),id);std::vector<std::string> names;int rc;
   while((rc=sqlite3_step(query.get()))==SQLITE_ROW)
    names.emplace_back(reinterpret_cast<const char*>(sqlite3_column_text(query.get(),0)));
   assert(rc==SQLITE_DONE);return names;
  };
  ClipboardPayload portable;assert(portable.addCopy(ClipboardFormatId::dib,dib.data(),dib.size())==ClipboardPayloadStatus::ok);
  const auto mixed=store.saveLocal({portable,"win32:test.exe",1001,{{"CF_DIB",dib},{"PNG",png},{"Image/JXR",jxr}}});
  assert(mixed.status==LocalSaveStatus::inserted);
  assert(candidates(mixed.id)==(std::vector<std::string>{"Image/JXR","PNG","CF_DIB"}));
  const auto card=repo.queryLayers("",0,10,2).second.rows.at(0);
  const auto full=repo.detail(mixed.id);
  assert(card.id==mixed.id&&!full.revision.complete);
#ifdef _WIN32
  for(const auto* image:{&card.preview,&full.image}){
   assert(image->hdrEncoding==Thumbnail::HdrEncoding::scRgb&&image->hdrPixels);
   assert(image->hdrWidth==2&&image->hdrHeight==1);
   assert(*image->hdrPixels==(std::vector<std::uint16_t>{0x4400,0x3c00,0x3400,0x3c00,0x3000,0x3800,0x4000,0x3c00}));
  }
#else
  assert(card.preview.width==1&&full.image.width==1&&!full.image.hdrPixels&&full.image.bgra.at(0)==72);
#endif
  const auto archive=store.readLocalNamed(mixed.id);
  assert(archive&&archive->size()==3&&archive->back().name=="Image/JXR"&&archive->back().bytes==jxr);
  assert(store.readPayload(mixed.id).status==ClipboardLoadStatus::unsupported);
  // A non-image under a registered name cannot mask the real image. An
  // earlier 8-bit PNG must not hide the 16-bit PQ alias either.
  const auto alias=store.saveLocal({portable,"win32:test.exe",1002,{{"CF_DIB",dib},{"PNG",png},{"image/png",pq},{"HEIC",dib}}});
  assert(alias.status==LocalSaveStatus::inserted);
  assert(candidates(alias.id)==(std::vector<std::string>{"HEIC","PNG","image/png","CF_DIB"}));
  const auto preview=repo.detail(alias.id);
  const auto tile=repo.queryLayers("",0,10,2).second.rows.at(0);
  assert(tile.id==alias.id);
#ifdef _WIN32
  assert(preview.image.hdrPixels&&preview.image.hdrEncoding==Thumbnail::HdrEncoding::pq);
  assert(tile.preview.hdrPixels&&*tile.preview.hdrPixels==*preview.image.hdrPixels);
#else
  assert(preview.image.width==1&&tile.preview.width==1);
#endif
  const auto broken=store.saveLocal({portable,"win32:test.exe",1003,{{"JPEG XR",dib},{"CF_DIB",dib},{"CF_UNICODETEXT",{65,0,0,0}}}});
  assert(broken.status==LocalSaveStatus::inserted);
  // Exercise the real SQL limit without creating an over-limit clipboard or
  // asking WIC to parse a large unsupported stream.
  auto grow=sqlite_write::prepare(raw.get(),"UPDATE imported_formats SET bytes=zeroblob(8388609) WHERE clip_id=? AND ordinal=0");
  sqlite_write::integer(grow.get(),1,broken.id);sqlite_write::changed(raw.get(),grow.get(),1);grow.reset();
  const auto limit=sqlite3_limit(raw.get(),SQLITE_LIMIT_LENGTH,1024*1024);
  assert(candidates(broken.id)==(std::vector<std::string>{"CF_DIB"}));
  sqlite3_limit(raw.get(),SQLITE_LIMIT_LENGTH,limit);
  const auto fallback=repo.detail(broken.id);
  assert(fallback.text==u"A"&&fallback.image.width==1&&fallback.image.bgra.at(0)==72&&!fallback.image.hdrPixels);
  assert(!fallback.revision.complete);
  const auto ordinary=store.saveLocal({portable,"win32:test.exe",1004});
  assert(ordinary.status==LocalSaveStatus::inserted&&repo.detail(ordinary.id).image.width==1);
  const auto ordinaryCard=repo.queryLayers("",0,10,2).second.rows.at(0);
  assert(ordinaryCard.id==ordinary.id&&ordinaryCard.preview.bgra.at(0)==72);
 }
 std::filesystem::remove(path);
}
}
static void approvedTextOnly(const std::string& file){
  std::filesystem::remove(file);
  {
   NativeHistoryStore store(file);
   ClipboardPayload plain;assert(plain.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
   auto id=store.saveLocal({plain,"win32:test.exe",1000}).id;assert(id>0);
   NativeHistoryRepository verify(file,true);
   assert(verify.matchesLocalPlainText(id,1,u"A"));
   assert(!verify.matchesLocalPlainText(id,2,u"A")&&!verify.matchesLocalPlainText(id,1,u"B"));
   assert(!verify.matchesLocalPlainText(id,1,{})&&!verify.matchesLocalPlainText(id+1,1,u"A"));
   auto rich=plain;assert(rich.add(ClipboardFormatId::richText,{'r',0})==ClipboardPayloadStatus::ok);
   auto mixed=store.saveLocal({rich,"win32:test.exe",2000}).id;
   assert(mixed>0&&!verify.matchesLocalPlainText(mixed,1,u"A"));
   auto unknown=store.saveLocal({plain,"win32:test.exe",3000,{{"Extra",{42}}},true,false}).id;
   assert(unknown>0&&!verify.matchesLocalPlainText(unknown,1,u"A"));
   auto localOnly=store.saveLocal({plain,"win32:test.exe",4000,{{"CF_UNICODETEXT",{65,0,0,0}}},false,true}).id;
   assert(localOnly>0&&!verify.matchesLocalPlainText(localOnly,1,u"A"));
   sqlite3* raw=nullptr;assert(sqlite3_open(file.c_str(),&raw)==SQLITE_OK);
   auto change=[&](const char* sql){assert(sqlite3_exec(raw,sql,nullptr,nullptr,nullptr)==SQLITE_OK);};
   change("UPDATE clips SET origin=1 WHERE id=1");assert(!verify.matchesLocalPlainText(id,1,u"A"));
   change("UPDATE clips SET origin=0,title='B' WHERE id=1");assert(!verify.matchesLocalPlainText(id,1,u"B"));
   change("UPDATE clips SET title='A',legacy_id=500 WHERE id=1");assert(!verify.matchesLocalPlainText(id,1,u"A"));
   change("UPDATE clips SET legacy_id=NULL WHERE id=1;INSERT INTO native_partial_clips(clip_id) VALUES(1)");
   assert(!verify.matchesLocalPlainText(id,1,u"A"));
   std::vector<std::uint8_t> dib(44);
   dib[0]=40;dib[4]=dib[8]=dib[12]=1;dib[14]=32;dib[40]=72;
   ClipboardPayload raster;
   assert(raster.addCopy(ClipboardFormatId::dib,dib.data(),dib.size())==ClipboardPayloadStatus::ok);
   auto image=store.saveLocal({raster,"win32:test.exe",5000,{{"CF_DIB",dib}},true,false}).id;
   assert(image>0&&verify.matchesLocalRaster(image,1)&&!verify.matchesLocalRaster(image,2));
   assert(!verify.matchesLocalRaster(id,1)&&!verify.matchesLocalPlainText(image,1,u"A"));
   auto extra=store.saveLocal({raster,"win32:test.exe",6000,{{"CF_DIB",dib},{"Extra",{99}}},true,false}).id;
   assert(extra>0&&!verify.matchesLocalRaster(extra,1));
   auto veto=store.saveLocal({raster,"win32:test.exe",7000,{{"CF_DIB",dib}},false,true}).id;
   assert(veto>0&&!verify.matchesLocalRaster(veto,1));
   auto reset=[&](const char* change){
    const auto sql="UPDATE clips SET "+std::string(change)+" WHERE id="+std::to_string(image);
    return sqlite3_exec(raw,sql.c_str(),nullptr,nullptr,nullptr)==SQLITE_OK;
   };
   assert(reset("origin=1")&&!verify.matchesLocalRaster(image,1));
   assert(reset("origin=0,legacy_id=508")&&!verify.matchesLocalRaster(image,1));
   assert(reset("legacy_id=NULL")&&verify.matchesLocalRaster(image,1));
   change("INSERT INTO native_partial_clips(clip_id) SELECT id FROM clips WHERE kind=2");
   assert(!verify.matchesLocalRaster(image,1));
   sqlite3_close(raw);
  }
  std::filesystem::remove(file);
}
static void mixedCardClassification(const std::string& file){
 std::filesystem::remove(file);
 ClipId richId=0,plainId=0,imageId=0;
 std::vector<std::uint8_t> dib(44);dib[0]=40;dib[4]=dib[8]=dib[12]=1;dib[14]=32;dib[40]=72;
 const std::vector<std::uint8_t> text{65,0,0,0};
 {
  NativeHistoryStore store(file);
  ClipboardPayload image;assert(image.addCopy(ClipboardFormatId::dib,dib.data(),dib.size())==ClipboardPayloadStatus::ok);
  // Office can supply a picture, an editable text format and Unicode.
  richId=store.saveLocal({image,"win32:powerpnt.exe",1000,{{"CF_DIB",dib},{"CF_UNICODETEXT",text},{"Rich Text Format",{'{','r','}',0}}}}).id;
  plainId=store.saveLocal({image,"win32:powerpnt.exe",1001,{{"CF_DIB",dib},{"CF_UNICODETEXT",text}}}).id;
  imageId=store.saveLocal({image,"win32:powerpnt.exe",1002,{{"CF_DIB",dib}}}).id;
  assert(richId>0&&plainId>0&&imageId>0);
  NativeHistoryRepository repo(file,true);
  auto rich=repo.queryLayers("",0,10,5).second;auto plain=repo.queryLayers("",0,10,1).second;auto images=repo.queryLayers("",0,10,2).second;
  assert(rich.rows.size()==1&&rich.rows[0].id==richId&&rich.rows[0].summary=="A");
  assert(plain.rows.size()==1&&plain.rows[0].id==plainId&&plain.rows[0].summary=="A");
  assert(images.rows.size()==1&&images.rows[0].id==imageId);
  const auto bytes=store.readLocalNamed(richId);assert(bytes&&bytes->size()==3&&(*bytes)[0].bytes==dib);
 }
 // Simulate an older DB that labeled every mixed record as an image.
 {auto raw=open(file);exec(raw.get(),"UPDATE clips SET kind=2,title='[Image]';DELETE FROM native_settings WHERE key='DasteContentKindRevision'");}
 {NativeHistoryStore upgrade(file);NativeHistoryRepository repo(file,true);
  auto rich=repo.queryLayers("? type:rich",0,10,0).second;auto plain=repo.queryLayers("",0,10,1).second;auto images=repo.queryLayers("",0,10,2).second;
  assert(rich.rows.size()==1&&rich.rows[0].id==richId&&rich.rows[0].summary=="A");
  assert(plain.rows.size()==1&&plain.rows[0].id==plainId&&plain.rows[0].summary=="A");
  assert(images.rows.size()==1&&images.rows[0].id==imageId);
  const auto bytes=upgrade.readLocalNamed(richId);assert(bytes&&bytes->size()==3&&(*bytes)[0].bytes==dib);
 }
 std::filesystem::remove(file);
}

// History can be narrowed to where a clip came from: this PC, the iPhone, any
// paired PC (by its "sync:" source or by a receipt), or one paired PC.
static void syncSourceFilter(const std::string& file){
  std::filesystem::remove(file);
  auto text=[](char16_t c){ClipboardPayload p;assert(p.add(ClipboardFormatId::unicodeText,{static_cast<std::uint8_t>(c),0,0,0})==ClipboardPayloadStatus::ok);return p;};
  std::int64_t local=0,phone=0,named=0,receipted=0;
  {
   NativeHistoryStore store(file);
   local=store.saveLocal({text(u'L'),"win32:notepad.exe",1000}).id;
   phone=store.saveLocal({text(u'P'),"iphone:%44%61%76%65",1001}).id;
   named=store.saveLocal({text(u'S'),"sync:abcd1234",1002}).id;
   receipted=store.saveLocal({text(u'R'),"win32:placeholder.exe",1003}).id;
   assert(local>0&&phone>0&&named>0&&receipted>0);
  }
  {
   // A clip received while "append sender" was off keeps only its receipt.
   sqlite3* raw=nullptr;assert(sqlite3_open(file.c_str(),&raw)==SQLITE_OK);
   exec(raw,("UPDATE clips SET source='' WHERE id="+std::to_string(receipted)).c_str());
   exec(raw,("INSERT INTO native_receipts(event,origin,seq,object,pin,protocol,clip_id,envelope) VALUES('e1','EF015678-aaaa',1,'o1','p',2,"+std::to_string(receipted)+",x'00')").c_str());
   sqlite3_close(raw);
  }
  NativeHistoryRepository repo(file,true);
  auto ids=[&](const char* query){std::vector<std::int64_t> out;for(const auto& r:repo.queryLayers(query,0,20,0).second.rows)out.push_back(r.id);std::sort(out.begin(),out.end());return out;};
  using V=std::vector<std::int64_t>;
  assert(ids("? from:local")==V{local});
  assert(ids("? from:iphone")==V{phone});
  assert((ids("? from:sync")==V{named,receipted}));
  assert(ids("? from:sync:abcd1234")==V{named});
  assert(ids("? from:sync:ef015678")==V{receipted});
  assert(ids("? from:sync:00000000").empty());
  assert(ids("").size()==4);
  // The iPhone's name is shown on its cards.
  for(const auto& r:repo.queryLayers("? from:iphone",0,20,0).second.rows)assert(r.ownerExe=="iPhone \u00b7 Dave");
}

// A clip received from the iPhone is saved the way the capture worker does it
// (saveIPhoneInboxItem): prepareLocal (limits, rules, formats), then saveLocal
// (dedupe); a retried delivery of the same phone change is dropped before it
// reaches the store, and a failed write is tried again.
static void iphoneInboxSave(const std::string& file){
  std::filesystem::remove(file);
  NativeHistoryStore store(file);
  ClipboardPayload p;assert(p.add(ClipboardFormatId::unicodeText,{'D',0,'-',0,'4',0,0,0})==ClipboardPayloadStatus::ok);
  IPhoneClipInbox inbox;
  IPhoneInboxItem first;first.payload=p;first.source="iphone:%44%61%76%65";first.capturedAtMs=1000;first.remoteEvent="s:n:7";
  IPhoneInboxItem again=first;again.capturedAtMs=1001;
  inbox.push(std::move(first));inbox.push(std::move(again));
  std::vector<IPhoneHistoryOutcome> results;
  for(auto& item:inbox.drain())results.push_back(saveIPhoneInboxItem(store,inbox,std::move(item),true,true).outcome);
  assert(results.size()==2&&results[0]==IPhoneHistoryOutcome::inserted&&results[1]==IPhoneHistoryOutcome::repeat&&inbox.empty());
  NativeHistoryRepository repo(file,true);
  const auto rows=repo.queryLayers("? from:iphone",0,10,0).second.rows;
  assert(rows.size()==1&&rows[0].summary=="D-4");
  // A clip from an Android phone has its own source: found by it, not local.
  IPhoneInboxItem android;assert(android.payload.add(ClipboardFormatId::unicodeText,{'A',0,'-',0,'1',0,0,0})==ClipboardPayloadStatus::ok);
  android.source="android:%50%69%78%65%6c";android.capturedAtMs=1002;
  assert(saveIPhoneInboxItem(store,inbox,std::move(android),true,true).outcome==IPhoneHistoryOutcome::inserted);
  const auto fromAndroid=repo.queryLayers("? from:android",0,10,0).second.rows;
  assert(fromAndroid.size()==1&&fromAndroid[0].summary=="A-1"&&fromAndroid[0].ownerExe=="Android · Pixel");
  assert(repo.queryLayers("? from:local",0,10,0).second.rows.empty()&&repo.queryLayers("? from:iphone",0,10,0).second.rows.size()==1);
  // Paused capture and a text-only policy keep the clip out, as for a local copy.
  IPhoneInboxItem paused;paused.payload=p;paused.source="iphone:%44";paused.remoteEvent="s:n:8";
  assert(saveIPhoneInboxItem(store,inbox,paused,false,true).outcome==IPhoneHistoryOutcome::paused);

  // A camera photo is over the 16 MiB portable limit as PNG. It is kept as one
  // local-only "PNG" format instead of being left out of history.
  std::vector<std::uint8_t> png{137,80,78,71,13,10,26,10};png.resize(ClipboardPayload::maxBytes+4096,7);
  IPhoneInboxItem photo;photo.named.push_back({"PNG",png});photo.source="iphone:%44%61%76%65";photo.capturedAtMs=2000;photo.remoteEvent="s:n:9";
  IPhoneInboxItem textOnly=photo;textOnly.remoteEvent="s:n:10";
  assert(saveIPhoneInboxItem(store,inbox,std::move(textOnly),true,false).outcome==IPhoneHistoryOutcome::textOnly);
  const auto saved=saveIPhoneInboxItem(store,inbox,std::move(photo),true,true);
  assert(saved.outcome==IPhoneHistoryOutcome::inserted&&saved.id>0);
  auto named=store.readLocalNamed(saved.id);
  assert(named&&named->size()==1&&named->front().name=="PNG"&&named->front().bytes==png);

  // A write that fails (a database busy with another write) goes back to the
  // inbox, keeps its bytes and is not mistaken for a repeated delivery.
  struct Flaky final:ILocalClipboardStore{
   unsigned calls=0,failures=0;std::size_t lastBytes=0;
   LocalSaveResult saveLocal(const LocalClipboardRecord& r)override{++calls;lastBytes=r.payload.totalBytes();if(calls<=failures)return {LocalSaveStatus::failed};return {LocalSaveStatus::inserted,41};}
  } flaky;flaky.failures=1;
  IPhoneClipInbox retries;
  IPhoneInboxItem busy;busy.payload=p;busy.source="iphone:%44";busy.remoteEvent="s:n:11";
  assert(saveIPhoneInboxItem(flaky,retries,std::move(busy),true,true).outcome==IPhoneHistoryOutcome::retrying);
  auto queued=retries.drain();assert(queued.size()==1&&queued[0].attempts==1&&queued[0].payload.totalBytes()==p.totalBytes());
  const auto second=saveIPhoneInboxItem(flaky,retries,std::move(queued[0]),true,true);
  assert(second.outcome==IPhoneHistoryOutcome::inserted&&second.id==41&&flaky.calls==2&&flaky.lastBytes==p.totalBytes());
  // Three failed writes in all, then it is given up and logged as failed.
  flaky.calls=0;flaky.failures=9;
  IPhoneInboxItem stuck;stuck.payload=p;stuck.source="iphone:%44";stuck.remoteEvent="s:n:12";
  auto outcome=saveIPhoneInboxItem(flaky,retries,std::move(stuck),true,true).outcome;
  for(int turn=0;turn<5&&outcome==IPhoneHistoryOutcome::retrying;++turn){auto again=retries.drain();assert(again.size()==1);outcome=saveIPhoneInboxItem(flaky,retries,std::move(again[0]),true,true).outcome;}
  assert(outcome==IPhoneHistoryOutcome::failed&&flaky.calls==3&&retries.empty());
  // A rejected record is not retried.
  struct Rejects final:ILocalClipboardStore{unsigned calls=0;LocalSaveResult saveLocal(const LocalClipboardRecord&)override{++calls;return {LocalSaveStatus::rejected};}} rejects;
  IPhoneInboxItem bad;bad.payload=p;bad.source="iphone:%44";bad.remoteEvent="s:n:13";
  assert(saveIPhoneInboxItem(rejects,retries,std::move(bad),true,true).outcome==IPhoneHistoryOutcome::failed&&rejects.calls==1&&retries.empty());
}

void cardPreviewTiers(){
 constexpr std::size_t MiB=1024*1024;
 cardPreviewEdge.store(512);
 assert(cardPreviewTier(8*MiB)==512&&cardPreviewTier(3*MiB)==320&&cardPreviewTier(MiB)==160);
 cardPreviewEdge.store(275); // 220 DIP card at 100% scaling, with headroom
 assert(cardPreviewTier(8*MiB)==275&&cardPreviewTier(3*MiB)==275&&cardPreviewTier(MiB)==160);
 cardPreviewEdge.store(9000); // never above the earlier first tier
 assert(cardPreviewTier(8*MiB)==512&&cardPreviewTier(3*MiB)==320);
 cardPreviewEdge.store(40);   // never below the earlier last tier
 assert(cardPreviewTier(8*MiB)==160&&cardPreviewTier(MiB)==160);
 cardPreviewEdge.store(512);
}
int main(int argc,char** argv){
 assert(argc==2);cardPreviewTiers();const std::string base=argv[1],local=base+"-local.db",legacy=base+"-legacy.db",imported=base+"-import.db",bad=base+"-bad.db";
 approvedTextOnly(base+"-one-card.db");
 syncSourceFilter(base+"-sources.db");
 iphoneInboxSave(base+"-iphone.db");
 mixedCardClassification(base+"-mixed-card.db");
 archiveImagePreview(base+"-hdr.db");
 for(const auto& path:{local,legacy,imported,bad})std::filesystem::remove(path);
 ClipboardPayload text;assert(text.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
 {
  // A slow first commit may only finish after the second snapshot is owned.
  struct SlowStore final:ILocalClipboardStore{
   std::future<void> second;
   std::thread::id owner=std::this_thread::get_id();
   int written=0;
   LocalSaveResult saveLocal(const LocalClipboardRecord& record)override{
    assert(std::this_thread::get_id()==owner);
    if(!written)assert(second.wait_for(std::chrono::seconds(3))==std::future_status::ready);
    assert(record.payload.find(ClipboardFormatId::unicodeText)->bytes[0]==65+written);
    return {LocalSaveStatus::inserted,++written};
   }
  } localOnly;
  Port port;Reader reader;Admission admission;
  reader.data=text;std::promise<void> second;reader.secondRead=&second;
  NativeCapturePipeline pipeline(port,reader,admission,localOnly,{{"win32:notepad.exe"},{},true});
  const auto mainThread=std::this_thread::get_id();
  pipeline.startWriter([&]{
   assert(std::this_thread::get_id()!=mainThread);
   auto store=std::make_unique<SlowStore>();store->second=second.get_future();return store;
  });
  std::int64_t notices=0;
  auto notify=[&](auto id){assert(mainThread==std::this_thread::get_id()&&id==++notices);};
  assert(pipeline.capture(notify).status==LocalSaveStatus::queued);
  assert(pipeline.capture(notify).status==LocalSaveStatus::queued&&reader.calls==1&&notices==0);
  assert(!pipeline.complete(notify,false));
  ++port.token.generation;
  reader.data={};assert(reader.data.add(ClipboardFormatId::unicodeText,{66,0,0,0})==ClipboardPayloadStatus::ok);
  assert(pipeline.capture(notify).status==LocalSaveStatus::queued&&notices==1);
  assert(pipeline.complete(notify,true)->id==2&&notices==2);
  assert(pipeline.committedSelection(port.token).id==2&&localOnly.written==0);
  assert(pipeline.capture(notify).status==LocalSaveStatus::rejected);
 }
 {
  const auto path=base+"-search.db";std::filesystem::remove(path);
  {
   NativeHistoryStore store(path);
   NativeHistoryRepository repo(path,true);
   std::u16string plain(1300,u'a');plain+=u" \u4e2d\u6587 Needle42";
   std::vector<std::uint8_t> bytes;
   for(auto c:plain){bytes.push_back(c&255);bytes.push_back(c>>8);}
   bytes.push_back(0);bytes.push_back(0);
   ClipboardPayload data;assert(data.addCopy(ClipboardFormatId::unicodeText,bytes.data(),bytes.size())==ClipboardPayloadStatus::ok);
   const auto encoded=store.saveLocal({data,"win32:one.exe",1000});
   const auto raw=store.saveLocal({data,"win32:two.exe",2000,{{"CF_UNICODETEXT",bytes}},false,true});
   assert(encoded.status==LocalSaveStatus::inserted&&raw.status==LocalSaveStatus::inserted);
   assert(repo.query({"Needle42",0,10}).records.empty());
   auto hit=repo.query({":body needle42",0,1});
   assert(hit.hasMore&&hit.records.front().id==raw.id);
   assert(repo.query({":body \xe4\xb8\xad\xe6\x96\x87",raw.id,1}).records.front().id==encoded.id);
   assert(repo.queryLayers(":body :re Needle\\d{2}$",0,10,0).second.rows.size()==2);
   assert(repo.queryLayers(":body :glob *NEEDLE??",0,10,0).second.rows.size()==2);
   assert(repo.query({":body :re ^Needle",0,10}).records.empty());
   assert(repo.query({":body %",0,10}).records.empty());
   assert(repo.query({":text :body needle42",0,10}).records.empty());
   assert(repo.query({":body x' OR 1=1 --",0,10}).records.empty());
   assert(repo.query({"? app:ONE type:text",0,10}).records.size()==1);
   assert(repo.query({":body ? app:two \"Needle42\" aaa",0,10}).records.at(0).id==raw.id);
   assert(repo.queryLayers("? app:two aaa aaa",0,10,0).second.rows.at(0).id==raw.id);
   assert(repo.query({":text ? app:two",0,10}).records.empty());
   assert(SearchSyntax(":body :re x").toggle(SearchToggle::glob)==":body :glob x");
   assert(SearchSyntax(":body :glob x").toggle(SearchToggle::body)==":glob x");
   assert(SearchSyntax(":glob x").toggle(SearchToggle::glob)=="x");
   assert(SearchSyntax(":body :re x").toggle(SearchToggle::reset)=="x");
   std::string filtered;
   assert(nativeVisualSearch(":body :re Needle",1,"",filtered)&&filtered==":body :re ? \"Needle\" is:favorite");
   assert(repo.query({filtered,0,10}).records.empty());
   exec(open(path).get(),"UPDATE clips SET favorite=1,pin=1 WHERE source='win32:two.exe'");
   auto pins=repo.queryLayers(":body ? is:favorite is:pinned Needle42",0,10,0);
   assert(pins.first.rows.size()==1&&pins.second.rows.empty());
   assert(repo.query({filtered,0,10}).records.size()==1);
   bool invalid=false;try{repo.query({":re [",0,10});}catch(const std::exception&){invalid=true;}
   assert(invalid&&repo.query({":re ^a+",0,10}).records.size()==2);
  }
  std::filesystem::remove(path);
 }
 {
  const auto path=base+"-partial.db",copy=base+"-partial-copy.db";
  std::filesystem::remove(path);std::filesystem::remove(copy);
  {
   NativeHistoryStore store(path);
   LocalClipboardRecord rec{text,"win32:notepad.exe",1000,{{"CF_UNICODETEXT",{65,0,0,0}}}};
   rec.localOnly=true;
   auto intact=store.saveLocal(rec);assert(intact.status==LocalSaveStatus::inserted);
   rec.partial=true;rec.namedSyncEligible=true;rec.localOnly=false;
   assert(store.prepareLocal(rec)&&!rec.namedSyncEligible&&rec.localOnly);
   auto partial=store.saveLocal(rec);assert(partial.status==LocalSaveStatus::inserted&&partial.id!=intact.id);
   assert(store.saveLocal(rec).status==LocalSaveStatus::duplicate);
   NativeHistoryRepository repo(path,true);auto rows=repo.queryLayers("",0,10,0).second.rows;
   assert(rows.size()==2&&rows.front().partial&&!rows.back().partial);
   assert(rows.front().savedFormats=="CF_UNICODETEXT"&&rows.front().bytes==4);
   Protector protector;NativeSyncHistoryStore syncStore(path,protector);
   assert(!syncStore.select(partial.id,1,sync::HistorySelection::automatic));
   assert(!syncStore.select(partial.id,1,sync::HistorySelection::text));
  }
  {
   NativeHistoryStore target(copy);
   assert(target.saveLocal({text,"win32:other.exe",2000}).id==1);
   assert(target.mergeNativeSnapshot(path,"some-formats").committed);
   NativeHistoryRepository repo(copy,true);auto rows=repo.queryLayers("",0,10,0).second.rows;
   assert(rows.size()==3);
   for(const auto& row:rows)assert(row.partial==(row.id==3));
  }
  std::filesystem::remove(path);std::filesystem::remove(copy);
 }
 {
  const auto fixture=base+"-usage.db";std::filesystem::remove(fixture);
  {
   NativeHistoryStore store(fixture);NativeSettingsStore prefs(fixture);
   assert(prefs.setInteger(u"DasteNativeAllowDuplicates",1)&&prefs.setInteger(u"DasteNativeAllowConsecutiveDuplicates",1));
   assert(prefs.setInteger(u"DasteNativeExpireEnabled",1)&&prefs.setInteger(u"DasteNativeRetentionDays",1));
   const auto pasted=store.saveLocal({text,"win32:test.exe",1000}).id;
   const auto bound=store.saveLocal({text,"win32:test.exe",2000}).id;
   assert(pasted>0&&bound>pasted&&store.setHistoryShortcut(bound,HistoryShortcutAction::pasteOrOpen,581,true));
   constexpr std::int64_t day=86400000;
   store.recordPaste({pasted},day);
   store.recordPaste({pasted},day-1);
   assert(store.cleanupHistory(2*day)==0&&store.count()==2);
   assert(store.cleanupHistory(2*day+1)==1&&store.historyShortcuts().size()==1);
   assert(prefs.setInteger(u"DasteNativeLimitEnabled",1)&&prefs.setInteger(u"DasteNativeMaxEntries",1));
   assert(store.saveLocal({text,"win32:test.exe",3*day}).status==LocalSaveStatus::inserted);
   assert(store.count()==2&&store.historyShortcuts().front().id==bound);
   assert(store.setHistoryShortcut(bound,HistoryShortcutAction::pasteOrOpen,0,true));
   assert(store.cleanupHistory(3*day)==1&&store.count()==1);
  }
  {auto old=open(fixture);exec(old.get(),"DROP TABLE native_clip_usage;DROP TABLE native_partial_clips");}
  {NativeHistoryRepository ro(fixture,true);assert(ro.query({"A",0,10}).records.size()==1);}
  {NativeHistoryStore target(bad);assert(target.mergeNativeSnapshot(fixture,"v2-before-usage").committed&&target.count()==1);}
  std::filesystem::remove(bad);
  {NativeHistoryStore upgraded(fixture,false);assert(upgraded.count()==1);}
  std::filesystem::remove(fixture);
 }
 {
  auto fixture=base+"-prefs.db";std::filesystem::remove(fixture);
  {NativeHistoryStore store(fixture);NativeSettingsStore prefs(fixture);
   assert(prefs.setInteger(u"DasteNativeAllowDuplicates",1));
   auto first=store.saveLocal({text,"win32:chrome.exe",1000});assert(first.status==LocalSaveStatus::inserted);
   assert(store.saveLocal({text,"win32:chrome.exe",1001}).status==LocalSaveStatus::duplicate);
   assert(prefs.setInteger(u"DasteNativeAllowConsecutiveDuplicates",1));
   auto second=store.saveLocal({text,"win32:chrome.exe",1002});assert(second.status==LocalSaveStatus::inserted);
   assert(prefs.integer(u"DasteNativeTotalCopies",0)==3);
   assert(prefs.setInteger(u"DasteNativeCaptureAllFormats",0)&&prefs.setText(u"DasteNativeCaptureFormats",u"CF_UNICODETEXT\n"));
   LocalClipboardRecord mixed{text,"win32:chrome.exe",1003,{{"CF_UNICODETEXT",{65,0,0,0}},{"Vendor.Custom",{1,2}}}};
   assert(store.prepareLocal(mixed)&&mixed.named.size()==1&&mixed.localOnly&&!mixed.namedSyncEligible);
   assert(prefs.setInteger(u"DasteNativeMaxClipBytes",1)&&!store.prepareLocal(mixed));
   NativeHistoryRepository repo(fixture);assert(repo.mutate({HistoryMutationKind::favorite,{first.id},0,true}).committed());
   assert(prefs.setInteger(u"DasteNativeLimitEnabled",1)&&prefs.setInteger(u"DasteNativeMaxEntries",1));
   auto third=store.saveLocal({text,"win32:chrome.exe",1004});assert(third.status==LocalSaveStatus::inserted);
   assert(store.count()==2&&store.readPayload(first.id).status==ClipboardLoadStatus::loaded&&store.readPayload(second.id).status==ClipboardLoadStatus::unavailable);
   assert(store.assignCopyBuffer(0,third.id)&&store.copyBuffer(0)==third.id&&!store.assignCopyBuffer(5,third.id));
   assert(store.assignCopyBuffer(0,first.id)&&store.copyBuffer(0)==first.id);
   store.recordPaste({third.id},2000);assert(prefs.integer(u"DasteNativeTotalPastes",0)==1);
   assert(prefs.setInteger(u"DasteNativeLimitEnabled",0)&&prefs.setInteger(u"DasteNativeExpireEnabled",1)&&prefs.setInteger(u"DasteNativeRetentionDays",1));
   assert(store.cleanupHistory(172800000)==1&&store.count()==1&&store.readPayload(first.id).status==ClipboardLoadStatus::loaded);
  }std::filesystem::remove(fixture);
 }
 {
  const auto fixture=base+"-parity.db";std::filesystem::remove(fixture);
  {NativeHistoryStore store(fixture);NativeSettingsStore prefs(fixture);Port port;Reader reader;reader.data=text;Admission admission;
   NativeCapturePipeline pipeline(port,reader,admission,store,{{"win32:notepad.exe"},{},true});
   admission.duringIcon=&port;assert(pipeline.capture([](auto){}).status==LocalSaveStatus::inserted&&store.count()==1);
   admission.duringIcon=nullptr;
   LocalClipboardRecord a{text,"win32:chrome.exe",1000,{{"CF_UNICODETEXT",{65,0,0,0}},{"Vendor.Custom",{1,2,3}}}};
   auto first=store.saveLocal(a);assert(first.status==LocalSaveStatus::inserted);
   std::reverse(a.named.begin(),a.named.end());assert(store.saveLocal(a).id==first.id&&store.count()==2);
   assert(prefs.setInteger(u"DasteNativeUpdateOrderOnCopy",1));
   assert(store.saveLocal(a).status==LocalSaveStatus::duplicate);
   assert(store.readLocalNamed(first.id)->front().name=="CF_UNICODETEXT");
   auto uncertain=admission.value;uncertain.uncertainOwner=true;
   assert(!sync::sourceAllowed({{"win32:notepad.exe"},{},true},uncertain));
   sync::CapturePolicy localAll{{},{},true,true};assert(sync::sourceAllowed(localAll,uncertain));
   sync::AutoCapturePolicy patterns{L"chrome*.exe;word?.exe",L"chromehelper.exe",true};
   assert(sync::standalonePolicyValid(patterns)&&!sync::autoPolicyValid(patterns));
   auto local=sync::windowsStandaloneCapturePolicy(patterns);
   assert(sync::sourceAllowed(local,sync::windowsCaptureSource(L"chrome.exe")));
   assert(!sync::sourceAllowed(local,sync::windowsCaptureSource(L"chromehelper.exe")));
   assert(sync::sourceAllowed(local,sync::windowsCaptureSource(L"word1.exe")));
   assert(!sync::sourceAllowed(local,sync::windowsCaptureSource(L"word12.exe")));
   assert(!sync::sourceAllowed(sync::windowsCapturePolicy(patterns),sync::windowsCaptureSource(L"chrome.exe")));
  }std::filesystem::remove(fixture);
 }
 {
  NativeHistoryStore store(local);Port port;Reader reader;reader.data=text;Admission admission;
  sync::CaptureMailbox mailbox;sync::MailboxCaptureCommitPort commit(mailbox);
  auto lease=mailbox.begin(local,std::make_shared<std::atomic_bool>(false),{{"win32:notepad.exe"},{},false});assert(lease);
  NativeCapturePipeline pipeline(port,reader,admission,store,{{"win32:notepad.exe"},{},false},&commit,local);
  int notices=0;auto notify=[&](std::int64_t id){assert(id==1);++notices;};
  admission.value.privacyExcluded=true;assert(pipeline.capture(notify).status==LocalSaveStatus::rejected&&reader.calls==0);
  admission.value.privacyExcluded=false;admission.value.nativeFormatsKnown=false;assert(pipeline.capture(notify).status==LocalSaveStatus::rejected);
  admission.value.nativeFormatsKnown=true;reader.mutate=&port;assert(pipeline.capture(notify).status==LocalSaveStatus::rejected&&store.count()==0);reader.mutate=nullptr;
  NativeSettingsStore prefs(local);rules::Book book(prefs);
  using List=rules::List;using Update=rules::Update;
  assert(book.replace(List::exclusions,2,u"Note*.exe=^A$")==Update::saved);
  assert(book.replace(List::exclusions,2,u"*=([a-z]+)+$")==Update::invalid);
  assert(pipeline.capture(notify).status==LocalSaveStatus::rejected);
  assert(pipeline.capture(notify,nullptr,true).status==LocalSaveStatus::rejected);
  assert(store.count()==0&&!notices&&!mailbox.take(lease));
  assert(prefs.integer(u"DasteNativeTotalCopies",0)==0);
  assert(book.replace(List::exclusions,2,u"")==Update::saved);
  assert(prefs.setText(rules::contentKey,u"bad-rule"));
  assert(pipeline.capture(notify).status==LocalSaveStatus::rejected);
  assert(!mailbox.take(lease)&&store.count()==0);
  assert(book.replace(List::exclusions,0,u"other.exe=A")==Update::saved);
  auto result=pipeline.capture(notify);assert(result.status==LocalSaveStatus::inserted&&result.id==1&&notices==1);
  assert(pipeline.capture(notify).status==LocalSaveStatus::rejected);++port.token.generation;
  assert(pipeline.capture(notify).status==LocalSaveStatus::duplicate&&store.count()==1&&notices==1);
  auto queued=mailbox.take(lease);assert(queued&&queued->id==1&&queued->crc==1&&queued->payload==text&&!mailbox.take(lease));
  ++port.token.generation;assert(pipeline.capture(notify,nullptr,true).status==LocalSaveStatus::duplicate&&!mailbox.take(lease));
  assert(pipeline.committedSelection(port.token).id==1);auto different=port.token;++different.generation;assert(pipeline.committedSelection(different).status==LocalSaveStatus::rejected);
  assert(store.readPayload(1).payload==text&&store.readPayload(999).status==ClipboardLoadStatus::unavailable);
  ClipboardPayload first,second;assert(first.add(ClipboardFormatId::unicodeText,{66,0,0,0})==ClipboardPayloadStatus::ok);assert(first.add(ClipboardFormatId::richText,{123,125,0})==ClipboardPayloadStatus::ok);
  assert(second.add(ClipboardFormatId::richText,{123,125,0})==ClipboardPayloadStatus::ok);assert(second.add(ClipboardFormatId::unicodeText,{66,0,0,0})==ClipboardPayloadStatus::ok);
  assert(store.saveLocal({first,"win32:notepad.exe",200}).status==LocalSaveStatus::inserted);
  assert(store.saveLocal({second,"win32:notepad.exe",300}).status==LocalSaveStatus::duplicate&&store.count()==2);
 }
 {
  const auto fixture=local+".group-capture";std::filesystem::remove(fixture);
  {NativeHistoryStore store(fixture);NativeHistoryRepository repo(fixture);
   HistoryMutationRequest board;board.kind=HistoryMutationKind::createBoard;board.name=u"Group capture";auto group=repo.mutate(board);assert(group.committed());
   auto original=store.saveLocal({text,"win32:notepad.exe",100});assert(original.status==LocalSaveStatus::inserted);
   LocalClipboardRecord record{text,"win32:notepad.exe",200};record.destinationGroup=group.createdId;
   auto first=store.saveLocal(record),second=store.saveLocal(record);assert(first.status==LocalSaveStatus::inserted&&second.status==LocalSaveStatus::inserted&&first.id!=second.id&&first.id!=original.id);
   auto rows=repo.queryLayers("",0,48,0,group.createdId).second.rows;assert(rows.size()==2&&rows[0].id==second.id&&rows[1].id==first.id);
   assert(store.readPayload(original.id).payload==text&&store.readPayload(first.id).payload==text);
   record.named={{"CF_UNICODETEXT",{65,0,0,0}},{"Daste.Test.Group",{0,255,1}}};record.localOnly=true;
   auto named=store.saveLocal(record);assert(named.status==LocalSaveStatus::inserted&&store.count()==5);
   auto again=store.saveLocal(record);
   assert(again.status==LocalSaveStatus::inserted&&again.id!=named.id);
   assert(repo.queryLayers("",0,48,0,group.createdId).second.rows.size()==4);
   for(auto id:{named.id,again.id}){
    auto formats=store.readLocalNamed(id);
    assert(formats&&formats->size()==record.named.size());
    for(std::size_t i=0;i<formats->size();++i)
     assert((*formats)[i].name==record.named[i].name&&(*formats)[i].bytes==record.named[i].bytes);
   }
   record.destinationGroup=original.id;assert(store.saveLocal(record).status==LocalSaveStatus::rejected&&store.count()==6);
   record.destinationGroup=999;assert(store.saveLocal(record).status==LocalSaveStatus::rejected&&store.count()==6);
  }std::filesystem::remove(fixture);
 }
 {NativeHistoryStore reopened(local);assert(reopened.count()==2&&reopened.readPayload(1).payload==text);assert(reopened.saveLocal({text,"win32:notepad.exe",500}).status==LocalSaveStatus::duplicate);}
 {
  auto src=open(legacy);
  exec(src.get(),"CREATE TABLE Main(lID INTEGER PRIMARY KEY,mText TEXT,lDate INTEGER,bIsGroup INTEGER,lParentID INTEGER,lDontAutoDelete INTEGER,clipOrder REAL,clipGroupOrder REAL,stickyClipOrder REAL,stickyClipGroupOrder REAL,CRC INTEGER);"
   "CREATE TABLE Data(lID INTEGER PRIMARY KEY,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);"
   "INSERT INTO Main VALUES(7,'Group',100,1,0,0,1,1,-2147483647,-2147483647,0),(8,'Text',101,0,7,123,2,3,4,5,456),(9,'Unknown',102,0,7,0,6,7,-2147483647,-2147483647,789);"
   "INSERT INTO Data VALUES(1,8,'CF_UNICODETEXT',X'41000000'),(2,9,'CustomVendorFormat',X'00FF0102'),(4,9,'CF_UNICODETEXT',X'41000000');"
   "ALTER TABLE Main ADD COLUMN lShortCut INTEGER NOT NULL DEFAULT 0;ALTER TABLE Main ADD COLUMN globalShortCut INTEGER NOT NULL DEFAULT 0;ALTER TABLE Main ADD COLUMN MoveToGroupShortCut INTEGER NOT NULL DEFAULT 0;ALTER TABLE Main ADD COLUMN GlobalMoveToGroupShortCut INTEGER NOT NULL DEFAULT 0;"
   "ALTER TABLE Main ADD COLUMN lastPasteDate INTEGER;ALTER TABLE Main ADD COLUMN QuickPasteText TEXT;"
   "UPDATE Main SET lastPasteDate=123456,QuickPasteText='Alias42' WHERE lID=8;"
   "UPDATE Main SET lShortCut=577,globalShortCut=1,MoveToGroupShortCut=578,GlobalMoveToGroupShortCut=1 WHERE lID=7;"
   "UPDATE Main SET lShortCut=579,globalShortCut=1 WHERE lID=8;UPDATE Main SET lShortCut=580,globalShortCut=0 WHERE lID=9;"
   "CREATE TABLE daste_ui_source(clip_id INTEGER PRIMARY KEY,owner_exe TEXT NOT NULL);"
   "INSERT INTO daste_ui_source VALUES(7,'group.exe'),(8,'WORD.EXE'),(9,'My Editor.exe'),(999,'orphan.exe');"
   "CREATE TABLE daste_ui_app_icon(owner_exe TEXT COLLATE NOCASE PRIMARY KEY,pixels BLOB NOT NULL);"
   "INSERT INTO daste_ui_app_icon VALUES('Word.exe',zeroblob(16384)),('orphan.exe',zeroblob(16384));"
   "CREATE TABLE CopyBuffers(lID INTEGER PRIMARY KEY,lClipID INTEGER,lCopyBuffer INTEGER);"
   "INSERT INTO CopyBuffers VALUES(1,8,0),(2,9,1),(3,8,2),(4,9,3),(5,8,4),(6,7,4),(7,999,3),(8,9,5);");
 }
 {
  NativeHistoryRepository repo(local);using K=HistoryMutationKind;
  assert(repo.query({"A",0,48}).records.size()==1);
  assert(repo.queryLayers("",0,1,0).second.more);
  assert(repo.mutate({K::favorite,{1},0,true}).committed());
  assert(repo.mutate({K::pin,{1},0,true}).committed());
  assert(repo.queryLayers("",0,48,0,0,true).first.rows.front().id==1);
  assert(repo.mutate({K::pin,{2},0,true}).committed());
  auto pins=repo.queryLayers("",0,48,0).first;assert(pins.rows.size()==2&&pins.rows[0].id==2);
  HistoryMutationRequest pinned{K::insertPinnedOrder,{1,2},0,true,{},pins.rows[1].stickyOrder,pins.rows[0].stickyOrder};
  assert(repo.mutate(pinned).committed()&&repo.queryLayers("",0,48,0).first.rows[0].id==1);
  assert(!repo.mutate(pinned).committed());
  assert(repo.mutate({K::pin,{2},0,false}).committed());
  HistoryMutationRequest board;board.kind=K::createBoard;board.name=u"Research";auto created=repo.mutate(board);assert(created.committed()&&created.createdId>2);
  assert(repo.mutate({K::moveBoard,{1},created.createdId}).committed());
  assert(repo.queryLayers("",0,48,0,created.createdId).second.rows.front().id==1);
  assert(!repo.mutate({K::removeBoard,{created.createdId}}).committed());
  auto detail=repo.detail(1);assert(detail.text==u"A"&&detail.revision.complete);
  HistoryEditRequest edit;edit.source=1;edit.text=u"Edited";edit.revision=detail.revision;
  auto saved=repo.saveEdit(edit,true);assert(saved.saved==1&&saved.backup>0&&repo.detail(1).text==u"Edited"&&repo.detail(saved.backup).text==u"A");
  assert(repo.saveEdit(edit,true).conflict);assert(repo.saveEdit(edit,false).saved>0);
  assert(repo.mutate({K::moveBoard,{1},-1}).committed()&&repo.mutate({K::removeBoard,{created.createdId}}).committed());
 }
 {
  using R=sync::HistoryApplyResult;using Mode=sync::HistorySelection;using Wire=sync::wire::Protocol;
  Protector protector;NativeSyncHistoryStore history(local,protector);NativeHistoryStore store(local);NativeHistoryRepository repo(local);
  ClipboardPayload fresh;assert(fresh.add(ClipboardFormatId::unicodeText,{88,0,0,0})==ClipboardPayloadStatus::ok);
  auto localSaved=store.saveLocal({fresh,"win32:notepad.exe",1000});assert(localSaved.status==LocalSaveStatus::inserted);
  assert(history.select(localSaved.id,localSaved.revision,Mode::text)==std::optional<ClipboardPayload>(fresh));
  assert(!history.select(localSaved.id,999,Mode::text)&&history.inspect(localSaved.id,fresh,false)==sync::SourceSnapshotState::exact);
  assert(history.inspect(1,text,false)==sync::SourceSnapshotState::changedOrUnavailable);
  core::DeviceIdentity peer{"peer",std::string(64,'a')};sync::wire::Message message{sync::wire::Kind::Create,"event","peer","object",1,{90,0,0,0}};
  auto before=store.count();assert(history.apply(message,peer,10,false,Wire::TextV1)==R::rejected);
  protector.fail=true;assert(history.apply(message,peer,10,true,Wire::TextV1)==R::rejected&&store.count()==before);protector.fail=false;
  assert(history.apply(message,peer,10,true,Wire::TextV1)==R::applied&&store.count()==before+1);
  assert(history.apply(message,peer,10,true,Wire::TextV1)==R::duplicate&&store.count()==before+1);
  auto incoming=repo.query({"Z",0,48});assert(incoming.records.size()==1);auto id=incoming.records.front().id;
  assert(!history.select(id,1,Mode::text));auto conflict=message;conflict.data={91,0,0,0};
  assert(history.apply(conflict,peer,10,true,Wire::TextV1)==R::rejected);
  assert(repo.mutate({HistoryMutationKind::remove,{id}}).committed());
  assert(history.apply(message,peer,10,true,Wire::TextV1)==R::duplicate&&store.count()==before);
 }
 {
  NativeSettingsStore settings(local);assert(settings.integer(u"DasteLanguage",-1)==-1);
  assert(settings.setInteger(u"DasteLanguage",1)&&settings.integer(u"DasteLanguage",0)==1);
  assert(settings.setText(u"DasteDisplayName",u"\u4e2d\u6587")&&settings.text(u"DasteDisplayName",u"")==u"\u4e2d\u6587");
  assert(!settings.setInteger(u"LegacyOption",3)&&settings.integer(u"DasteDisplayName",7)==7);
  NativeSettingsStore reopened(local);assert(reopened.text(u"DasteDisplayName",u"")==u"\u4e2d\u6587");
  using P=BackendTrialPhase;using E=BackendTrialEvent;
  NativeTrialJournal journal(local,"legacy-source");BackendTrialGates gates{true,true,true,true,true,true,true};
  assert(journal.phase()==P::legacy&&!journal.change(E::arm,gates));
  assert(journal.change(E::prepare,gates));auto incomplete=gates;incomplete.formatParity=false;
  assert(!journal.change(E::arm,incomplete)&&!selectNativeAtStartup(journal.phase(),gates));
  assert(journal.change(E::arm,gates)&&selectNativeAtStartup(journal.phase(),gates)&&journal.change(E::begin,gates));
  NativeTrialJournal afterCrash(local,"legacy-source");assert(afterCrash.phase()==P::running&&!selectNativeAtStartup(afterCrash.phase(),gates));
  assert(afterCrash.recoverInterrupted()&&afterCrash.phase()==P::rolledBack);
  assert(afterCrash.change(E::prepare,gates)&&afterCrash.change(E::arm,gates)&&afterCrash.change(E::begin,gates)&&afterCrash.change(E::accept,gates));
  assert(selectNativeAtStartup(afterCrash.phase(),gates)&&!selectNativeAtStartup(afterCrash.phase(),incomplete));
  bool mismatch=false;try{NativeTrialJournal wrong(local,"other-source");}catch(...){mismatch=true;}assert(mismatch);
 }
 {
  NativeHistoryStore store(local);NativeHistoryRepository repo(local);
  std::vector<std::uint8_t> drop(20,0);drop[0]=20;drop[16]=1;
  for(char16_t c:std::u16string(u"C:\\sample.txt")){drop.push_back(static_cast<std::uint8_t>(c));drop.push_back(static_cast<std::uint8_t>(c>>8));}drop.insert(drop.end(),{0,0,0,0});
  LocalNamedFormats legacyFiles{{"FileGroupDescriptorW",{1}},{"CF_HDROP",drop},{"FileContents",{2}}};
  local_paste::selectReplayable(legacyFiles);assert(legacyFiles.size()==3);
  legacyFiles.pop_back();
  auto malformedDrop=legacyFiles;malformedDrop.back().bytes.resize(20);
  local_paste::selectReplayable(malformedDrop);assert(malformedDrop.size()==2);
  local_paste::selectReplayable(legacyFiles);
  assert(legacyFiles.size()==1&&legacyFiles.front().name=="CF_HDROP"&&legacyFiles.front().bytes==drop);
  ClipboardPayload files;assert(files.add(ClipboardFormatId::fileDrop,std::move(drop))==ClipboardPayloadStatus::ok);
  auto saved=store.saveLocal({files,"win32:explorer.exe",2000});assert(saved.status==LocalSaveStatus::inserted);
  assert(repo.detail(saved.id).files.names==std::vector<std::u16string>{u"C:\\sample.txt"});
  assert(store.readPayload(saved.id).payload==files&&!sync::projectAutoPayload(files,true));
  auto encoded=sync::encodeClip(files);assert(encoded&&!sync::wire::validPayload(*encoded));
  ClipboardPayload malformed;assert(malformed.add(ClipboardFormatId::fileDrop,{1,2,3})==ClipboardPayloadStatus::ok);
  assert(store.saveLocal({malformed,"win32:explorer.exe",2000}).status==LocalSaveStatus::rejected);
  HistoryEditRequest rich;rich.source=1;rich.text=u"Bold";rich.rtf="{\\rtf1\\b Bold}";
  auto newRich=repo.saveEdit(rich,false);assert(newRich.saved>0);
  auto detail=repo.detail(newRich.saved);assert(detail.text==u"Bold"&&detail.revision.complete);
  rich.source=newRich.saved;rich.revision=detail.revision;rich.text=u"New";rich.rtf="{\\rtf1 New}";
  rich.updateDescription=false;
  assert(repo.saveEdit(rich,true).saved==newRich.saved);
  auto updated=repo.detail(newRich.saved);
  assert(updated.text==u"New"&&updated.summary==detail.summary);
  rich.updateDescription=true;rich.revision=updated.revision;
  assert(repo.saveEdit(rich,true).saved==newRich.saved);
  assert(repo.detail(newRich.saved).summary=="New");
 }
 const auto original=bytes(legacy);
 bool refused=false;try{NativeHistoryStore foreign(legacy);}catch(...){refused=true;}assert(refused&&bytes(legacy)==original);
 {
  NativeHistoryStore store(imported);auto report=store.importDitto(legacy);
  assert(report.committed&&report.records==3&&report.formats==3&&report.unsupported==1&&store.count()==3);
  assert(store.readPayload(1).status==ClipboardLoadStatus::unsupported);
  assert(store.readPayload(2).status==ClipboardLoadStatus::loaded);
  assert(store.readPayload(2).payload==text&&store.readPayload(3).status==ClipboardLoadStatus::unsupported);
   assert(store.readPlainPayload(3).status==ClipboardLoadStatus::loaded&&store.readPlainPayload(3).payload==text);
   const auto named=store.readLocalNamed(3);
   assert(named&&named->size()==2&&(*named)[0].name=="CustomVendorFormat"&&(*named)[0].bytes==(std::vector<std::uint8_t>{0,255,1,2}));
   assert((*named)[1].name=="CF_UNICODETEXT"&&(*named)[1].bytes==text.find(ClipboardFormatId::unicodeText)->bytes);
   assert(store.readLocalNamed(1)&&store.readLocalNamed(1)->empty()&&!store.readLocalNamed(999));
   struct NamedWriter final:IClipboardPayloadWriter{
    LocalNamedFormats result;
    ClipboardWriteResult writeLocalNamed(const LocalNamedFormats& p)noexcept override{try{result=p;return {ClipboardWriteStatus::written};}catch(...){return {};}}
    ClipboardWriteResult writeValid(const ClipboardPayload&)noexcept override{return {ClipboardWriteStatus::unsupported};}
   } namedWriter;
   PayloadClipboardLoader loader(store,namedWriter);
   assert(loader.load({{3},PasteMode::Original}).loaded()&&namedWriter.result.size()==2);
   // Ditto saves its format list backwards. Its single-clip LoadFormats
   // enumerates Data.lID DESC (4 then 2), not raw archive order.
   for(std::size_t i=0;i<namedWriter.result.size();++i){
    const auto& expected=named->at(named->size()-1-i);
    assert(namedWriter.result[i].name==expected.name&&namedWriter.result[i].bytes==expected.bytes);
   }
   // DASTECLP stores a sequence without the original Data.lID values.
   NativeHistoryStore copied(":memory:");
   const auto copiedId=copied.importClipContainer(store.exportClipContainer(3));
   auto replay=copied.readPasteFormats(copiedId);
   assert(copiedId>0&&replay&&replay->size()==2);
   assert(replay->front().name=="CF_UNICODETEXT"&&replay->back().bytes==named->front().bytes);
   assert(store.readPayload(3).status==ClipboardLoadStatus::unsupported); // network projection unchanged
   assert(store.readLocalPreview(3).status==ClipboardLoadStatus::loaded&&store.readLocalPreview(3).payload==text);


   assert(store.readPlainPayload(1).status==ClipboardLoadStatus::unsupported&&store.readPlainPayload(999).status==ClipboardLoadStatus::unavailable);
  assert(!store.importDitto(legacy).committed&&store.count()==3);
  NativeHistoryRepository repository(imported);auto group=repository.queryLayers("",0,48,0,1);assert(group.first.rows.size()==1&&group.first.rows[0].id==2&&group.second.rows.size()==1&&group.second.rows[0].id==3);
  assert(!repository.detail(2).revision.complete);
  assert(group.first.rows[0].ownerExe=="word.exe"&&group.first.rows[0].appIcon&&group.first.rows[0].appIcon->bgra.size()==ownerIconBytes);
  assert(group.second.rows[0].ownerExe=="my editor.exe");
  assert(store.copyBuffer(0)==2&&store.copyBuffer(1)==3&&store.copyBuffer(2)==2&&store.copyBuffer(3)==3&&store.copyBuffer(4)==2&&store.copyBuffer(5)==0);
  const auto beforeReadOnly=bytes(imported);
  NativeHistoryRepository readonly(imported,true);assert(readonly.queryLayers("",0,48,0,1).first.rows.front().id==2);
  assert(!readonly.mutate({HistoryMutationKind::favorite,{2},0,false}).committed());HistoryEditRequest denied;denied.source=2;denied.text=u"No";assert(!readonly.saveEdit(denied,false).saved);
  NativeHistoryStore ro(imported,false,true);assert(ro.saveLocal({text,"win32:notepad.exe",1000}).status==LocalSaveStatus::rejected&&!ro.importDitto(legacy).committed);
  assert(bytes(imported)==beforeReadOnly);
  bool deniedMissing=false;try{NativeHistoryStore missing(imported+".absent",false,true);}catch(...){deniedMissing=true;}assert(deniedMissing&&!std::filesystem::exists(imported+".absent"));
  auto raw=open(imported,SQLITE_OPEN_READONLY);
  assert(scalar(raw.get(),"SELECT count(*) FROM native_clip_usage WHERE clip_id=2 AND last_paste_ms=123456000 AND quick_paste='Alias42'")==1);
  assert(scalar(raw.get(),"SELECT count(*) FROM clips WHERE legacy_id=8 AND parent_legacy=7 AND favorite=123 AND pin=4 AND group_pin=5 AND origin=1")==1);
  assert(scalar(raw.get(),"SELECT count(*) FROM imported_formats WHERE format_name='CustomVendorFormat' AND bytes=X'00FF0102'")==1);
 }
 assert(bytes(legacy)==original);
 const auto mergedPath=base+"-merged.db";std::filesystem::remove(mergedPath);
 {
  NativeHistoryStore store(mergedPath);auto saved=store.saveLocal({text,"win32:chrome.exe",1000});assert(saved.status==LocalSaveStatus::inserted);
  assert(store.assignCopyBuffer(0,saved.id));
  auto report=store.importDitto(legacy,"source-fixture-1");
  assert(report.committed&&report.records==3&&report.formats==3&&store.count()==4&&store.readPayload(saved.id).payload==text);
  assert(!store.importDitto(legacy,"source-fixture-1").committed&&store.count()==4);
  NativeHistoryRepository repo(mergedPath);auto group=repo.queryLayers("",0,48,0,2);
  assert(group.first.rows.size()==1&&group.first.rows.front().id==3&&group.first.rows.front().favorite);
  assert(group.second.rows.size()==1&&group.second.rows.front().id==4);
  assert(group.first.rows.front().ownerExe=="word.exe"&&group.first.rows.front().appIcon);
  assert(store.copyBuffer(0)==saved.id&&store.copyBuffer(1)==4&&store.copyBuffer(2)==3&&store.copyBuffer(3)==4&&store.copyBuffer(4)==3);
  auto keys=store.historyShortcuts();assert(keys.size()==4&&keys[0].id==2&&keys[0].group&&keys[0].code==577&&keys[1].id==2&&keys[1].action==HistoryShortcutAction::copyToGroup&&keys[1].code==578&&keys[2].id==3&&keys[2].global&&keys[3].id==4&&!keys[3].global);
  assert(!store.setHistoryShortcut(3,HistoryShortcutAction::copyToGroup,581,true));
  assert(store.readLocalNamed(4)&&store.readLocalNamed(4)->front().name=="CustomVendorFormat");
  assert(store.readPasteFormats(4)->front().name=="CF_UNICODETEXT");
 }
 assert(bytes(legacy)==original);
 {
  const auto recovered=base+"-recovered.db";std::filesystem::remove(recovered);
  {NativeHistoryStore source(mergedPath,false);NativeSettingsStore prefs(mergedPath);assert(prefs.setText(u"DasteStandaloneIdentityV1",u"old-identity"));}
  auto before=bytes(mergedPath);
  {NativeHistoryStore target(recovered);NativeSettingsStore prefs(recovered);assert(prefs.setText(u"DasteStandaloneIdentityV1",u"current-identity"));
   auto existing=target.saveLocal({text,"win32:chrome.exe",1000});assert(existing.status==LocalSaveStatus::inserted);
   assert(target.assignCopyBuffer(0,existing.id));
   auto restored=target.mergeNativeSnapshot(mergedPath,"backup-fixture");
   assert(restored.committed&&restored.records==4&&target.count()==5&&target.readPayload(existing.id).payload==text);
   NativeHistoryRepository restoredRepo(recovered,true);
   assert(restoredRepo.query({":re Alias[0-9]+",0,10}).records.size()==1);
   assert(restoredRepo.queryLayers(":glob alias??",0,10,0).first.rows.size()==1);
   const auto matches=restoredRepo.query({"alias42",0,10});
   assert(matches.records.size()==1&&matches.records.front().id==4);
   assert(restoredRepo.queryLayers("ALIAS42",0,10,0).first.rows.size()==1);
   target.recordPaste({4},123456001);
   assert(restoredRepo.query({"alias42",0,10}).records.size()==1);
   // Native recovery remaps IDs and retains the destination's occupied slot.
   assert(target.copyBuffer(0)==existing.id&&target.copyBuffer(1)==5&&target.copyBuffer(2)==4&&target.copyBuffer(3)==5&&target.copyBuffer(4)==4);
   auto migratedKeys=target.historyShortcuts();assert(migratedKeys.size()==4&&migratedKeys[0].id==3&&migratedKeys[1].id==3&&migratedKeys[2].id==4&&migratedKeys[3].id==5);
   assert(target.setHistoryShortcut(5,HistoryShortcutAction::pasteOrOpen,581,true));assert(target.historyShortcuts().back().code==581&&target.historyShortcuts().back().global);
   assert(target.setHistoryShortcut(5,HistoryShortcutAction::pasteOrOpen,0,true)&&target.historyShortcuts().size()==3);
   assert(target.readLocalNamed(5)&&target.readLocalNamed(5)->front().name=="CustomVendorFormat");
   assert(target.readPasteFormats(5)->front().name=="CF_UNICODETEXT");
   assert(!target.mergeNativeSnapshot(mergedPath,"backup-fixture").committed&&target.count()==5);
   assert(prefs.text(u"DasteStandaloneIdentityV1",u"")==u"current-identity");
   assert(prefs.setInteger(u"DasteAppearance",2));
   const std::vector<std::pair<std::u16string,std::u16string>> legacyPrefs{
    {u"DasteAppearance",u"1"},{u"DasteMaterialMode",u"3"},{u"RestoreClipboardDelay",u"900"},
    {u"MultiPasteReverse",u"1"},{u"DasteNativeReverseMultiPaste",u"0"},
    {u"MultiPasteSeparator",u" [LF] "},{u"DastePanelHeight",u"25"},
    {u"FirstTenHotKeysStart",u"0"},{u"DasteUiScale",u"125"},
    {u"DasteStandaloneIdentityV1",u"foreign"},{u"DasteStandaloneNamedConsentV1",u"foreign"},
    {u"DastePrimaryHotkey",u"123"},{u"NetworkPassword",u"secret"},{u"DasteNativeExpireEnabled",u"1"}
   };
   const auto importedPrefs=prefs.importLegacyPreferences(legacyPrefs);
   assert(importedPrefs.committed&&importedPrefs.imported==5&&importedPrefs.existing==1&&importedPrefs.rejected==2);
   assert(prefs.integer(u"DasteAppearance",0)==2&&prefs.integer(u"DasteMaterialMode",0)==3);
   assert(prefs.integer(u"DasteNativeRestoreClipboardDelay",0)==900&&prefs.integer(u"DasteNativeReverseMultiPaste",1)==0);
   assert(prefs.integer(u"DasteUiScale",0)==125&&prefs.text(u"DasteNativeMultiPasteSeparator",u"")==u" [LF] ");
   assert(prefs.integer(u"DastePanelHeight",-1)==-1&&prefs.integer(u"DasteNativeFirstPosition",-1)==-1);
   assert(prefs.integer(u"DastePrimaryHotkey",0)==0&&prefs.integer(u"DasteNativeExpireEnabled",0)==0);
   assert(prefs.text(u"DasteStandaloneIdentityV1",u"")==u"current-identity"&&prefs.text(u"DasteStandaloneNamedConsentV1",u"")==u"");
   const auto repeated=prefs.importLegacyPreferences(legacyPrefs);assert(repeated.committed&&repeated.imported==0&&repeated.existing==6&&repeated.rejected==2);
   assert(target.count()==5);
   // Shortcut migration is opt-in, never overrides a native key (including
   // an explicit disabled 0) and rejects collisions across different slots.
   assert(prefs.setInteger(u"DastePrimaryHotkey",0));
   assert(prefs.setInteger(u"DasteNativePosition1",577));
   const std::vector<std::pair<std::u16string,std::u16string>> shortcuts{
    {u"DittoHotKey",u"704"},{u"DittoHotKey2",u"578"},
    {u"Position2",u"577"},{u"CopyBufferCopyHotKey_0",u"579"},
    {u"CopyBufferPasteHotKey_0",u"580"},{u"CopyBufferCutHotKey_0",u"581"},
    {u"CopyBufferCopyHotKey_4",u"582"},{u"CopyBufferPasteHotKey_4",u"582"},
    {u"CopyBufferCutHotKey_4",u"4097"},{u"TextOnlyPaste",u"0"},
    {u"SaveClipboard",u"583"}
   };
   assert(prefs.importLegacyPreferences(shortcuts).imported==0);
   auto chordReport=prefs.importLegacyPreferences(shortcuts,true);
   assert(chordReport.committed&&chordReport.imported==7&&chordReport.existing==1&&chordReport.shortcutConflicts==2&&chordReport.rejected==1);
   assert(prefs.integer(u"DastePrimaryHotkey",-1)==0&&prefs.integer(u"DasteNativePosition1",0)==577);
   assert(prefs.integer(u"DasteNativeActivation2",0)==578&&prefs.integer(u"DasteNativePosition2",-1)==-1);
   assert(prefs.integer(u"DasteNativeBuffer1Store",0)==579&&prefs.integer(u"DasteNativeBuffer1Paste",0)==580&&prefs.integer(u"DasteNativeBuffer1Cut",0)==581);
   assert(prefs.integer(u"DasteNativeBuffer5Store",0)==582&&prefs.integer(u"DasteNativeBuffer5Paste",-1)==-1&&prefs.integer(u"DasteNativeBuffer5Cut",-1)==-1);
   assert(prefs.integer(u"DasteNativeTextOnly",-1)==0&&prefs.integer(u"DasteNativeSaveClipboard",0)==583);
   NativeHistoryRepository repo(recovered);auto group=repo.queryLayers("",0,48,0,3);assert(group.first.rows.size()==1&&group.first.rows.front().id==4&&group.second.rows.size()==1&&group.second.rows.front().id==5);
  }assert(bytes(mergedPath)==before);std::filesystem::remove(recovered);
  // Fresh destination: all five slots map to imported history IDs.
  {NativeHistoryStore target(recovered);auto restored=target.mergeNativeSnapshot(mergedPath,"backup-fresh");
   assert(restored.committed&&target.count()==4);
   assert(target.copyBuffer(0)==1&&target.copyBuffer(1)==4&&target.copyBuffer(2)==3&&target.copyBuffer(3)==4&&target.copyBuffer(4)==3);
  }assert(bytes(mergedPath)==before);std::filesystem::remove(recovered);
 }
 // Legacy databases can lack both optional columns. Reject seconds that
 // would overflow in milliseconds without keeping any partial import.
 {auto src=open(legacy);exec(src.get(),"UPDATE Main SET lastPasteDate=9223372036854775807 WHERE lID=9");}
 {NativeHistoryStore target(bad);assert(!target.importDitto(legacy).committed&&target.count()==0);}
 {auto src=open(legacy);exec(src.get(),
   "ALTER TABLE Main RENAME COLUMN lastPasteDate TO ignoredDate;"
   "ALTER TABLE Main RENAME COLUMN QuickPasteText TO ignoredAlias;");}
 {NativeHistoryStore target(bad);assert(target.importDitto(legacy).committed&&target.count()==3);}
 std::filesystem::remove(bad);
 // Pending deletes may repeat. A stale queue entry must not hide live data.
 {auto src=open(legacy);exec(src.get(),
   "CREATE TABLE MainDeletes(clipID INTEGER,modifiedDate);"
   "INSERT INTO MainDeletes(clipID) VALUES(8),(42),(42);"
   "INSERT INTO Data VALUES(5,42,'CF_UNICODETEXT',X'42000000');");}
 const auto queued=bytes(legacy);
 for(const auto identity:{"","queued-source"}){
  {NativeHistoryStore target(bad);auto r=target.importDitto(legacy,identity);
   assert(r.committed&&r.records==3&&r.formats==3&&r.pendingDeleteFormats==1);}
  assert(bytes(legacy)==queued);std::filesystem::remove(bad);
 }
 // Old handle bytes stay archived. Only an original rich alternative
 // allows replay, and only for a visibly marked partial import.
 {auto src=open(legacy);exec(src.get(),
   "INSERT INTO Data VALUES(6,8,'CF_BITMAP',X'0102'),(7,9,'CF_METAFILEPICT',X'0304'),"
   "(8,9,'Rich Text Format',X'7B5C727466317D00');");}
 {NativeHistoryStore target(bad);auto r=target.importDitto(legacy);
  assert(r.committed&&r.formats==6);
  assert(target.readLocalNamed(3)->size()==4&&target.readPasteFormats(3)->size()==3);
  const auto archived=target.readLocalNamed(3),replayed=target.readPasteFormats(3);
  assert(archived->back().name=="Rich Text Format"&&archived->at(2).name=="CF_METAFILEPICT");
  assert(replayed->front().name=="Rich Text Format"&&replayed->front().bytes==archived->back().bytes);
  assert(replayed->at(1).name=="CF_UNICODETEXT"&&replayed->back().name=="CustomVendorFormat");
  // Removing one format from an already partial archive must not delete
  // and rebuild unrelated rows or try to insert the partial marker twice.
  {auto check=open(bad);exec(check.get(),
    "CREATE TRIGGER keep_survivors BEFORE DELETE ON imported_formats "
    "WHEN old.clip_id=3 AND old.ordinal<>2 BEGIN SELECT RAISE(ABORT,'survivor rewritten'); END;");}
  assert(target.removeClipFormat(3,"CustomVendorFormat"));
  assert(!target.removeClipFormat(3,"CustomVendorFormat"));
  {auto check=open(bad);assert(scalar(check.get(),
    "SELECT count(*) FROM imported_formats WHERE clip_id=3 AND ordinal IN(4,7,8)")==3);}
  const auto edited=target.readPasteFormats(3);
  assert(edited&&edited->size()==2&&edited->front().name=="Rich Text Format"&&edited->back().name=="CF_UNICODETEXT");
  assert(target.readPasteFormats(2)->size()==2); // strict writer still rejects handle + text
  NativeHistoryRepository repo(bad);
  auto rows=repo.queryLayers("",0,48,0,1).second.rows;
  assert(rows.size()==1&&rows.front().partial);
 }
 std::filesystem::remove(bad);
 // Unqueued orphan formats must still roll the entire transaction back.
 {auto src=open(legacy);exec(src.get(),"INSERT INTO Data VALUES(3,999,'CF_UNICODETEXT',X'41000000');");}
 const auto malformed=bytes(legacy);
 {NativeHistoryStore store(bad);assert(!store.importDitto(legacy).committed&&store.count()==0);}
 assert(bytes(legacy)==malformed);
 {NativeHistoryStore store(mergedPath);assert(!store.importDitto(legacy,"bad-source").committed&&store.count()==4);}
 std::filesystem::remove(mergedPath);
 {
  const auto namedPath=base+"-named.db";std::filesystem::remove(namedPath);
  {
   NativeHistoryStore store(namedPath);
   LocalClipboardRecord record{text,"win32:word.exe",100,{{"CF_UNICODETEXT",{65,0,0,0}},{"Vendor.Custom",{0,255,3}}}};
   record.sourceIcon.assign(ownerIconBytes,255);record.sourceName="Microsoft Word";
   auto first=store.saveLocal(record);assert(first.status==LocalSaveStatus::inserted);
   auto same=store.saveLocal(record);assert(same.status==LocalSaveStatus::duplicate&&same.id==first.id);
   record.named.back().bytes[1]=254;assert(store.saveLocal(record).status==LocalSaveStatus::inserted);
   auto restored=store.readLocalNamed(first.id);assert(restored&&restored->size()==2&&restored->back().bytes[1]==255);
   assert(store.readPlainPayload(first.id).payload==text);
  }
  // Alpha 196 kept program descriptions in native_source_names; that table
  // is dropped so Windows' own names are used for older cards.
  {auto check=open(namedPath);exec(check.get(),"CREATE TABLE native_source_names(source TEXT PRIMARY KEY,name TEXT NOT NULL);INSERT INTO native_source_names VALUES('win32:word.exe','WINWORD description');");}
  {NativeHistoryStore reopened(namedPath);assert(reopened.count()==2&&reopened.readLocalNamed(1)->back().bytes[1]==255);
   {auto check=open(namedPath);assert(scalar(check.get(),"SELECT count(*) FROM sqlite_master WHERE name='native_source_names'")==0);
    assert(scalar(check.get(),"SELECT count(*) FROM native_app_names WHERE source='win32:word.exe' AND name='Microsoft Word'")==1);}
   {NativeHistoryRepository icons(namedPath);auto page=icons.queryLayers("",0,48,0).second;assert(page.rows.size()==2&&page.rows.front().ownerExe=="word.exe"&&page.rows.front().appIcon&&page.rows.front().appIcon->width==64);assert(page.rows[0].appIcon==page.rows[1].appIcon);
     assert(page.rows[0].ownerLabel=="Microsoft Word"&&page.rows[1].ownerLabel=="Microsoft Word");
     const auto originalIcon=page.rows.front().appIcon;
     LocalClipboardRecord updated{text,"win32:word.exe",150,{{"CF_UNICODETEXT",{65,0,0,0}},{"Vendor.Custom",{0,254,3}}}};
     updated.sourceIcon.assign(ownerIconBytes,0);
     for(std::size_t i=0;i<updated.sourceIcon.size();i+=4){updated.sourceIcon[i]=80;updated.sourceIcon[i+3]=255;}
     auto update=reopened.saveLocal(updated);
     assert(update.status==LocalSaveStatus::duplicate&&update.revision!=0&&reopened.count()==2);
     auto refresh=icons.queryLayers("",0,48,0).second;
     assert(refresh.rows.size()==2&&refresh.rows[0].appIcon&&refresh.rows[0].appIcon==refresh.rows[1].appIcon);
     assert(refresh.rows[0].appIcon->bgra==updated.sourceIcon&&originalIcon->bgra!=updated.sourceIcon);
     assert(refresh.rows[0].ownerLabel=="Microsoft Word"); // a capture without a name keeps the stored one
    }
   LocalClipboardRecord safe{text,"win32:notepad.exe",200,{{"CF_UNICODETEXT",{65,0,0,0}},{"CF_LOCALE",{9,4,0,0}}},true};
   auto saved=reopened.saveLocal(safe);assert(saved.status==LocalSaveStatus::inserted&&reopened.readPayload(saved.id).payload==text&&reopened.readLocalNamed(saved.id)->size()==2);
   assert(reopened.saveLocal(safe).status==LocalSaveStatus::duplicate);
   Protector protection;NativeSyncHistoryStore syncStore(namedPath,protection);
   assert(syncStore.select(saved.id,1,sync::HistorySelection::automatic,false)==std::optional<ClipboardPayload>(text));
   assert(!syncStore.select(1,1,sync::HistorySelection::automatic,false));
   LocalClipboardRecord mixed{text,"win32:fixture.exe",9999,{{"CF_UNICODETEXT",{65,0,0,0}},{"HTML Format",{60,98,62,65,60,47,98,62}},{"Vendor.Custom",{1,2}}}};
   auto mixedSaved=reopened.saveLocal(mixed);assert(mixedSaved.status==LocalSaveStatus::inserted);
   assert(reopened.readPayload(mixedSaved.id).status==ClipboardLoadStatus::unsupported);
   auto preview=reopened.readLocalPreview(mixedSaved.id);assert(preview.status==ClipboardLoadStatus::loaded&&preview.payload.contains(ClipboardFormatId::html)&&preview.payload.contains(ClipboardFormatId::unicodeText));
   NativeHistoryRepository repo(namedPath);auto detail=repo.detail(mixedSaved.id);assert(detail.text==u"A"&&detail.htmlMarkup&&!detail.revision.complete);
   assert(!syncStore.select(mixedSaved.id,1,sync::HistorySelection::automatic,false));
   // A native local-only clip is also origin=1, but starts at ordinal zero.
   assert(reopened.readPasteFormats(mixedSaved.id)->front().name=="CF_UNICODETEXT");
   assert(reopened.removeClipFormat(mixedSaved.id,"CF_UNICODETEXT"));
   auto nativeEdited=reopened.readPasteFormats(mixedSaved.id);
   assert(nativeEdited&&nativeEdited->size()==2&&nativeEdited->front().name=="HTML Format"&&nativeEdited->back().name=="Vendor.Custom");
   assert(reopened.removeClipFormat(mixedSaved.id,"HTML Format"));
   assert(!reopened.removeClipFormat(mixedSaved.id,"Vendor.Custom")); // no empty clip
   auto last=reopened.readLocalNamed(mixedSaved.id);
   assert(last&&last->size()==1&&last->front().bytes==mixed.named.back().bytes);
   LocalClipboardRecord word{text,"win32:winword.exe",10000,{{"CF_UNICODETEXT",{65,0,0,0}},{"Object Descriptor",{1}},{"Rich Text Format",{123,92,114,116,102,49,125,0}}}};
   auto w=reopened.saveLocal(word);assert(w.status==LocalSaveStatus::inserted);
   auto archive=reopened.readLocalNamed(w.id),paste=reopened.readPasteFormats(w.id);
   assert(archive&&paste&&archive->size()==3&&paste->size()==3);
   assert(archive->front().name=="CF_UNICODETEXT"&&paste->front().name=="Rich Text Format");
   assert(paste->front().bytes==archive->back().bytes&&paste->at(1).name=="CF_UNICODETEXT"&&paste->back().name=="Object Descriptor");
   LocalClipboardRecord metadata{{},"win32:test.exe",11000,{{"DataObject",{1}},{"Ole Private Data",{2}}}};
   assert(reopened.saveLocal(metadata).status==LocalSaveStatus::rejected);
   // The archive retains a much wider source than the old 160-pixel card.
   std::vector<std::uint8_t> pixels(40+1200*32*4,255);
   std::fill_n(pixels.begin(),40,0);pixels[0]=40;pixels[4]=176;pixels[5]=4;pixels[8]=32;pixels[12]=1;pixels[14]=32;
   auto shot=reopened.saveLocal({{},"win32:test.exe",12000,{{"CF_DIB",pixels}}});
   assert(shot.status==LocalSaveStatus::inserted);
   auto cards=repo.queryLayers("",0,48,2).second;
   assert(cards.rows.size()==1&&cards.rows.front().preview.width==512);
   auto full=repo.detail(shot.id);
   assert(full.image.width==1200&&full.image.height==32&&full.image.originalWidth==1200);
   auto excel=*archive;local_paste::preferRichText("win32:excel.exe",excel);assert(excel.front().name=="CF_UNICODETEXT");
   LocalNamedFormats wordEmbedded{
    {"Object Descriptor",{1,2}},
    {"Rich Text Format",{3,4}},
    {"HTML Format",{5,6}},
    {"PNG",{7,8}},
    {"Daste.Media.V1/Storage/Embedded Object",{9,10}}
   };
   local_paste::preferRichText("win32:winword.exe",wordEmbedded);
   assert(std::none_of(wordEmbedded.begin(),wordEmbedded.end(),[](const auto& f){return f.name=="HTML Format";}));
   assert(std::any_of(wordEmbedded.begin(),wordEmbedded.end(),[](const auto& f){return f.name=="Daste.Media.V1/Storage/Embedded Object";}));
   assert(std::any_of(wordEmbedded.begin(),wordEmbedded.end(),[](const auto& f){return f.name=="PNG";}));
   // Normal Word rich-text clips (with CF_UNICODETEXT) must keep HTML Format intact.
   LocalNamedFormats wordRich{
    {"CF_UNICODETEXT",{1,0,0,0}},
    {"Rich Text Format",{3,4}},
    {"HTML Format",{5,6}},
    {"Daste.Media.V1/Storage/Embed Source",{9,10}}
   };
   local_paste::preferRichText("win32:winword.exe",wordRich);
   assert(wordRich.front().name=="Rich Text Format");
   assert(std::any_of(wordRich.begin(),wordRich.end(),[](const auto& f){return f.name=="HTML Format";}));
   // Verify format inspection & single-format removal, manual text creation,
   // DasteNativeIgnoreBitmapApps stripping, deleteUnprotectedClips, and DASTECLP round-trip.
   auto storedFormats=reopened.listClipFormats(w.id);
   assert(storedFormats.size()==3&&storedFormats[0].name=="CF_UNICODETEXT");
   assert(reopened.removeClipFormat(w.id,"Object Descriptor"));
   assert(reopened.listClipFormats(w.id).size()==2);
   auto exported=reopened.exportClipContainer(w.id);
   assert(exported.size()>16);
   const auto containerDest=base+"-container.db";std::filesystem::remove(containerDest);
   {
    NativeHistoryStore destStore(containerDest);
    auto importedClip=destStore.importClipContainer(exported);
    assert(importedClip>0&&destStore.listClipFormats(importedClip).size()==2);
    auto createdClip=destStore.createTextClip(u"Manual entry \u4e2d\u6587");
    assert(createdClip>0&&destStore.count()==2);
    NativeHistoryRepository destRepo(containerDest);
    assert(destRepo.mutate({HistoryMutationKind::favorite,{importedClip},0,true}).committed());
    assert(destStore.deleteUnprotectedClips()==1&&destStore.count()==1);
    NativeSettingsStore destSettings(containerDest);
    assert(destSettings.setText(u"DasteNativeIgnoreBitmapApps",u"excel.exe;winword.exe"));
    LocalClipboardRecord richWithDib{text,"win32:excel.exe",13000,{{"CF_UNICODETEXT",{67,0,0,0}},{"CF_DIB",pixels}}};
    assert(destStore.prepareLocal(richWithDib));
    auto stripped=destStore.saveLocal(richWithDib);
    assert(stripped.status==LocalSaveStatus::inserted);
    auto strippedFormats=destStore.listClipFormats(stripped.id);
    assert(strippedFormats.size()==1&&strippedFormats[0].name=="CF_UNICODETEXT");
   }
   std::filesystem::remove(containerDest);
  }
  std::filesystem::remove(namedPath);
 }
 archiveImagePreview(base+"-hdr.db");
 for(const auto& path:{local,legacy,imported,bad})std::filesystem::remove(path);
}
