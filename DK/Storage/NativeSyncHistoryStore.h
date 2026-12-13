#pragma once
#include "NativeHistoryStore.h"
#include "../Services/SyncHistoryStore.h"
#include "../Sync/PayloadProtector.h"
#include "../Adapters/RichHistoryPolicy.h"
namespace dk {
// Independent local history provider. Worker still owns peer trust, durable
// inbox/outbox and physical profile binding. No startup switch or migration
// of old replay receipts; never reuse a legacy sidecar with native IDs.
class NativeSyncHistoryStore final:public sync::ISyncHistoryStore{
 NativeHistoryStore store_;
 const sync::PayloadProtector& protector_;
 sync::PngDecodeCheck png_;
 using S=NativeHistoryStore;
 sqlite3* db()const{return store_.db_.get();}
 std::optional<ClipboardPayload> selectLocal(std::int64_t id,std::optional<std::int64_t> rev,sync::HistorySelection mode,bool images){
  using namespace sqlite_write;
  auto q=prepare(db(),"SELECT origin,legacy_crc FROM clips WHERE id=? AND is_group=0");integer(q.get(),1,id);if(sqlite3_step(q.get())!=SQLITE_ROW||sqlite3_column_int(q.get(),0)!=0||(rev&&sqlite3_column_int64(q.get(),1)!=*rev))return {};
  q.reset();auto p=store_.readPayload(id);if(p.status!=ClipboardLoadStatus::loaded)return {};
  if(mode==sync::HistorySelection::automatic||mode==sync::HistorySelection::automaticRich){auto out=sync::projectAutoPayload(p.payload,images,mode==sync::HistorySelection::automaticRich);if(!out||!admit(*out))return {};return out;}
  if(mode==sync::HistorySelection::text){
   const auto* item=p.payload.find(ClipboardFormatId::unicodeText);if(p.payload.formatCount()!=1||!item||!core::validText(item->bytes))return {};
  }else if(!admit(p.payload)||(p.payload.formatCount()==1&&p.payload.contains(ClipboardFormatId::unicodeText)))return {};
  return p.payload;
 }
public:
 NativeSyncHistoryStore(const std::string& path,const sync::PayloadProtector& protector,sync::PngDecodeCheck png={})
 :store_(path),protector_(protector),png_(std::move(png)){}
 std::optional<ClipboardPayload> select(std::int64_t id,std::int64_t rev,sync::HistorySelection mode,bool images=false)override{
  try{S::Tx tx(db(),"BEGIN");auto p=selectLocal(id,rev,mode,images);tx.commit();return p;}catch(...){return {};}
 }
 sync::SourceSnapshotState inspect(std::int64_t id,const ClipboardPayload& payload,bool images)override{
  using R=sync::SourceSnapshotState;using namespace sqlite_write;
  try{
   S::Tx tx(db(),"BEGIN");auto q=prepare(db(),"SELECT 1 FROM clips WHERE id=?");integer(q.get(),1,id);int rc=sqlite3_step(q.get());q.reset();if(rc==SQLITE_DONE){tx.commit();return R::missing;}require(rc==SQLITE_ROW);
   auto p=selectLocal(id,{},sync::autoRichTextPayload(payload)?sync::HistorySelection::automaticRich:sync::HistorySelection::automatic,images);tx.commit();return p&&*p==payload?R::exact:R::changedOrUnavailable;
  }catch(...){return R::changedOrUnavailable;}
 }
 bool admit(const ClipboardPayload& p)override{return sync::safeHistoryPayload(p,png_);}
 sync::HistoryApplyResult apply(const sync::wire::Message& m,const core::DeviceIdentity& peer,std::int64_t now,bool approved,sync::wire::Protocol protocol)override{
  using namespace sqlite_write;using R=sync::HistoryApplyResult;namespace wire=sync::wire;
  if(!approved||now<=0||now>INT64_MAX/1000||!core::validIdentity(peer)||m.origin!=peer.id||!wire::isCreate(m.kind,protocol))return R::rejected;
  try{
   auto encoded=wire::encode(m,protocol);if(!encoded)return R::rejected;
   ClipboardPayload payload;
   if(protocol==wire::Protocol::PayloadV2){auto decoded=sync::decodeClip(m.data);if(!decoded||!admit(*decoded))return R::rejected;payload=std::move(*decoded);}
   else if(payload.addCopy(ClipboardFormatId::unicodeText,m.data.data(),m.data.size())!=ClipboardPayloadStatus::ok)return R::rejected;
   auto envelope=sync::encodeClip(payload);if(!envelope)return R::rejected;
   const auto limit=protocol==wire::Protocol::PayloadV2?16781312u:1053184u;
   S::Tx tx(db());
   auto q=prepare(db(),"SELECT envelope FROM native_receipts WHERE event=?1 AND origin=?2 AND seq=?3 AND object=?4 AND pin=?5 AND protocol=?6");
   S::text(q.get(),1,m.event);S::text(q.get(),2,m.origin);integer(q.get(),3,m.seq);S::text(q.get(),4,m.object);S::text(q.get(),5,peer.pin);integer(q.get(),6,wire::version(protocol));
   auto rc=sqlite3_step(q.get());
   if(rc==SQLITE_ROW){
    const auto* p=static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),0));const int n=sqlite3_column_bytes(q.get(),0);if(!p||n<=0||static_cast<unsigned>(n)>limit)return R::rejected;
    auto plain=protector_.unprotect(std::vector<std::uint8_t>(p,p+n));if(!plain||*plain!=*encoded)return R::rejected;
    q.reset();tx.commit();return R::duplicate;
   }require(rc==SQLITE_DONE);q.reset();
   auto conflict=prepare(db(),"SELECT 1 FROM native_receipts WHERE event=?1 OR object=?2 OR (origin=?3 AND seq=?4) LIMIT 1");S::text(conflict.get(),1,m.event);S::text(conflict.get(),2,m.object);S::text(conflict.get(),3,m.origin);integer(conflict.get(),4,m.seq);
   if(sqlite3_step(conflict.get())!=SQLITE_DONE)return R::rejected;conflict.reset();
   auto encrypted=protector_.protect(*encoded);if(!encrypted||encrypted->empty()||encrypted->size()>limit)return R::rejected;
   auto quota=prepare(db(),"SELECT count(*),coalesce(sum(length(envelope)),0) FROM native_receipts");require(sqlite3_step(quota.get())==SQLITE_ROW);
   if(sqlite3_column_int64(quota.get(),0)>=4096||sqlite3_column_int64(quota.get(),1)>64*1024*1024-static_cast<std::int64_t>(encrypted->size()))return R::rejected;quota.reset();
   const bool appendSender=S::nativeNumber(db(),"DasteNativeSyncAppendSender",1)!=0;
   const std::string senderSource=appendSender?("sync:"+peer.id.substr(0,std::min<std::size_t>(8,peer.id.size()))):std::string{};
   auto id=S::insertPayload(db(),payload,*envelope,1,senderSource,now*1000);
   auto receipt=prepare(db(),"INSERT INTO native_receipts(event,origin,seq,object,pin,protocol,clip_id,envelope) VALUES(?,?,?,?,?,?,?,?)");
   S::text(receipt.get(),1,m.event);S::text(receipt.get(),2,m.origin);integer(receipt.get(),3,m.seq);S::text(receipt.get(),4,m.object);S::text(receipt.get(),5,peer.pin);integer(receipt.get(),6,wire::version(protocol));integer(receipt.get(),7,id);S::blob(receipt.get(),8,*encrypted);changed(db(),receipt.get(),1);receipt.reset();
   auto lastReceived=prepare(db(),"INSERT INTO native_settings VALUES('DasteNativeLastReceivedClipId',0,?,NULL) ON CONFLICT(key) DO UPDATE SET kind=0,number=excluded.number,value=NULL");
   integer(lastReceived.get(),1,id);require(sqlite3_step(lastReceived.get())==SQLITE_DONE);lastReceived.reset();
   tx.commit();return R::applied;
  }catch(...){return R::rejected;}
 }
};
}
