#pragma once
#include "PayloadOutbox.h"
#include "RichPayloadValidation.h"

#include <functional>

namespace dk::sync {
// Durable encrypted quarantine only. The full validated wire event is
// protected, including its identity fields. No OS clipboard write.
enum class ProtectedReceipt { stored, duplicate, rejected };
class ProtectedTextInbox {
 sqlite3* db_;
 const PayloadProtector& protector_;
 wire::Protocol protocol_;
 std::size_t limit()const noexcept{return protocol_==wire::Protocol::PayloadV2?PayloadOutbox::storedPayloadLimit:1053184;}
 bool valid(const wire::Message& m)const{return wire::isCreate(m.kind,protocol_)&&(protocol_!=wire::Protocol::PayloadV2||admissibleRichEnvelope(m.data));}
 struct Free{void operator()(sqlite3_stmt* p)const noexcept{sqlite3_finalize(p);}};
 using Stmt=std::unique_ptr<sqlite3_stmt,Free>;
 static void check(int rc){if(rc!=SQLITE_OK)throw std::runtime_error("Protected inbox SQLite error");}
 void exec(const char* sql){check(sqlite3_exec(db_,sql,nullptr,nullptr,nullptr));}
 Stmt prepare(const char* sql){sqlite3_stmt* p=nullptr;const int rc=sqlite3_prepare_v2(db_,sql,-1,&p,nullptr);Stmt q(p);check(rc);return q;}
 static void bind(Stmt& q,int i,const std::string& v){check(sqlite3_bind_text(q.get(),i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT));}
 static void bind(Stmt& q,int i,std::int64_t v){check(sqlite3_bind_int64(q.get(),i,v));}
 static bool row(Stmt& q){const int rc=sqlite3_step(q.get());if(rc==SQLITE_ROW)return true;if(rc==SQLITE_DONE)return false;throw std::runtime_error("Protected inbox query failed");}
 struct Tx{ProtectedTextInbox& s;bool done=false;explicit Tx(ProtectedTextInbox& v):s(v){s.exec("BEGIN IMMEDIATE");}~Tx(){if(!done)sqlite3_exec(s.db_,"ROLLBACK",nullptr,nullptr,nullptr);}void commit(){s.exec("COMMIT");done=true;}};
public:
 explicit ProtectedTextInbox(sqlite3* db,const PayloadProtector& p,wire::Protocol protocol=wire::Protocol::TextV1):db_(db),protector_(p),protocol_(protocol){
  if(!db_||!sqlite3_get_autocommit(db_))throw std::invalid_argument("Expected idle sidecar");
  exec("PRAGMA foreign_keys=ON");
  auto q=prepare(protocol_==wire::Protocol::PayloadV2?"SELECT 1 FROM dk_schema_version WHERE version=9":"SELECT 1 FROM dk_schema_version WHERE version=8");if(!row(q))throw std::invalid_argument("Compatible protected inbox schema required");
 }
 ProtectedReceipt receive(const wire::Message& m,const core::DeviceIdentity& peer,bool approved){
  using R=ProtectedReceipt;
  if(!approved||!core::validIdentity(peer)||!valid(m)||m.origin!=peer.id)return R::rejected;
  const auto encoded=wire::encode(m,protocol_);if(!encoded)return R::rejected;
  Tx tx(*this);
  auto trust=prepare("SELECT 1 FROM dk_devices WHERE device_uuid=?1 AND public_key_fingerprint=?2 AND trust_state=1");
  bind(trust,1,peer.id);bind(trust,2,peer.pin);if(!row(trust))return R::rejected;trust.reset();
  auto existing=prepare("SELECT envelope FROM dk_protected_text_inbox WHERE event_uuid=?1 AND origin_device_id=?2 AND origin_seq=?3 AND object_uuid=?4 AND peer_pin=?5");
  bind(existing,1,m.event);bind(existing,2,m.origin);bind(existing,3,static_cast<std::int64_t>(m.seq));bind(existing,4,m.object);bind(existing,5,peer.pin);
  if(row(existing)){
   const auto n=sqlite3_column_bytes(existing.get(),0);
   const auto* p=static_cast<const std::uint8_t*>(sqlite3_column_blob(existing.get(),0));
   if(!p||n<=0||static_cast<std::size_t>(n)>limit())return R::rejected;
   const auto plain=protector_.unprotect(std::vector<std::uint8_t>(p,p+n));
   if(!plain||*plain!=*encoded)return R::rejected;
   existing.reset();tx.commit();return R::duplicate;
  }
  existing.reset();
  auto conflict=prepare("SELECT 1 FROM dk_protected_text_inbox WHERE event_uuid=?1 OR object_uuid=?2 OR (origin_device_id=?3 AND origin_seq=?4) UNION ALL SELECT 1 FROM dk_text_inbox WHERE event_uuid=?1 OR object_uuid=?2 OR (origin_device_id=?3 AND origin_seq=?4) UNION ALL SELECT 1 FROM dk_sync_events WHERE event_uuid=?1 OR object_uuid=?2 OR (origin_device_id=?3 AND origin_seq=?4) UNION ALL SELECT 1 FROM dk_clip_metadata WHERE clip_uuid=?2 UNION ALL SELECT 1 FROM dk_tombstones WHERE object_uuid=?2 OR delete_event_uuid=?1 LIMIT 1");
  bind(conflict,1,m.event);bind(conflict,2,m.object);bind(conflict,3,m.origin);bind(conflict,4,static_cast<std::int64_t>(m.seq));if(row(conflict))return R::rejected;conflict.reset();
  const auto encrypted=protector_.protect(*encoded);
  if(!encrypted||encrypted->empty()||encrypted->size()>limit())return R::rejected;
  auto quota=prepare("SELECT count(*),coalesce(sum(length(envelope)),0) FROM dk_protected_text_inbox");
  if(!row(quota)||sqlite3_column_int64(quota.get(),0)>=1024||sqlite3_column_int64(quota.get(),1)>64*1024*1024-static_cast<std::int64_t>(encrypted->size()))return R::rejected;
  quota.reset();
  auto add=prepare("INSERT INTO dk_protected_text_inbox(event_uuid,origin_device_id,origin_seq,object_uuid,peer_pin,envelope) VALUES(?1,?2,?3,?4,?5,?6)");
  bind(add,1,m.event);bind(add,2,m.origin);bind(add,3,static_cast<std::int64_t>(m.seq));bind(add,4,m.object);bind(add,5,peer.pin);
  check(sqlite3_bind_blob(add.get(),6,encrypted->data(),static_cast<int>(encrypted->size()),SQLITE_TRANSIENT));row(add);
  if(sqlite3_changes(db_)!=1)return R::rejected;
  add.reset();tx.commit();return R::stored;
 }
 // Lock the sidecar writer during authorization and history commit, so a
 // concurrent trust revocation cannot cross the commit boundary. The callback
 // owns a DIFFERENT database and must never reenter this sidecar/session gate.
 // If the process stops after history COMMIT but before this deletion, replay
 // finds the durable history receipt. Never acknowledge on callback failure.
 bool applyStored(const wire::Message& m,const core::DeviceIdentity& peer,bool approved,
                  const std::function<bool(const wire::Message&,const core::DeviceIdentity&)>& apply){
  if(!approved||!apply||!core::validIdentity(peer)||!valid(m)||m.origin!=peer.id)return false;
  const auto encoded=wire::encode(m,protocol_);if(!encoded)return false;
  Tx tx(*this);
  auto q=prepare("SELECT i.envelope FROM dk_protected_text_inbox i JOIN dk_devices d ON d.device_uuid=i.origin_device_id WHERE i.event_uuid=?1 AND i.origin_device_id=?2 AND i.origin_seq=?3 AND i.object_uuid=?4 AND i.peer_pin=?5 AND d.public_key_fingerprint=?5 AND d.trust_state=1");
  bind(q,1,m.event);bind(q,2,m.origin);bind(q,3,static_cast<std::int64_t>(m.seq));bind(q,4,m.object);bind(q,5,peer.pin);
  if(!row(q))return false;
  const auto n=sqlite3_column_bytes(q.get(),0);
  const auto* p=static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),0));
  if(!p||n<=0||static_cast<std::size_t>(n)>limit())return false;
  const auto plain=protector_.unprotect(std::vector<std::uint8_t>(p,p+n));
  q.reset();if(!plain||*plain!=*encoded||!apply(m,peer))return false;
  auto del=prepare("DELETE FROM dk_protected_text_inbox WHERE event_uuid=?1 AND peer_pin=?2");
  bind(del,1,m.event);bind(del,2,peer.pin);row(del);
  if(sqlite3_changes(db_)!=1)return false;
  del.reset();tx.commit();return true;
 }
};
}
