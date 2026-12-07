#pragma once
#include "TextInbox.h"
#include <climits>
namespace dk::sync {
// Experimental adapter for a backed-up, offline database with the pinned Ditto schema.
// Never run against a live user's DB until Windows compatibility is verified.
enum class ApplyResult { Rejected, Applied, Duplicate };
class OfflineTextImport {
 sqlite3* db_;
 struct Finalize{void operator()(sqlite3_stmt* p)const{sqlite3_finalize(p);}};
 using Stmt=std::unique_ptr<sqlite3_stmt,Finalize>;
 static void check(int rc){if(rc!=SQLITE_OK)throw std::runtime_error("Import SQLite error");}
 void exec(const char* s){check(sqlite3_exec(db_,s,nullptr,nullptr,nullptr));}
 Stmt prepare(const char* s){sqlite3_stmt* p=nullptr;auto rc=sqlite3_prepare_v2(db_,s,-1,&p,nullptr);Stmt q(p);check(rc);return q;}
 static void bind(Stmt& s,int i,const std::string& v){check(sqlite3_bind_text(s.get(),i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT));}
 static void bind(Stmt& s,int i,std::int64_t v){check(sqlite3_bind_int64(s.get(),i,v));}
 static bool row(Stmt& s){auto rc=sqlite3_step(s.get());if(rc==SQLITE_ROW)return true;if(rc!=SQLITE_DONE)throw std::runtime_error("Import step failed");return false;}
 struct Tx{OfflineTextImport& o;bool done=false;explicit Tx(OfflineTextImport& v):o(v){o.exec("BEGIN IMMEDIATE");}~Tx(){if(!done)sqlite3_exec(o.db_,"ROLLBACK",nullptr,nullptr,nullptr);}void commit(){o.exec("COMMIT");done=true;}};
 static std::string text(const Bytes& bytes){
  std::string out;
  auto u=[&](std::size_t i){return unsigned(bytes[i])|(unsigned(bytes[i+1])<<8);};
  for(std::size_t i=0;i+2<bytes.size()&&out.size()<2048;i+=2){
   unsigned c=u(i);if(c>=0xd800&&c<=0xdbff){c=0x10000+((c-0xd800)<<10)+(u(i+2)-0xdc00);i+=2;}
   if(c<0x80)out.push_back(static_cast<char>(c));
   else if(c<0x800){out.push_back(static_cast<char>(0xc0|(c>>6)));out.push_back(static_cast<char>(0x80|(c&63)));}
   else if(c<0x10000){out.push_back(static_cast<char>(0xe0|(c>>12)));out.push_back(static_cast<char>(0x80|((c>>6)&63)));out.push_back(static_cast<char>(0x80|(c&63)));}
   else{out.push_back(static_cast<char>(0xf0|(c>>18)));out.push_back(static_cast<char>(0x80|((c>>12)&63)));out.push_back(static_cast<char>(0x80|((c>>6)&63)));out.push_back(static_cast<char>(0x80|(c&63)));}
  }
  return out;
 }
 static std::int64_t crc(const Bytes& b){std::uint32_t c=0xffffffffu;for(auto v:b){c^=v;for(int i=0;i<8;++i)c=(c>>1)^((c&1)?0xedb88320u:0u);}c=~c;return c>0x7fffffffu?static_cast<std::int64_t>(c)-4294967296LL:c;}
public:
 explicit OfflineTextImport(sqlite3* db):db_(db){if(!db_||!sqlite3_get_autocommit(db_))throw std::invalid_argument("Expected idle database");exec("PRAGMA foreign_keys=ON");}
 ApplyResult apply(const TextEvent& e,const std::string& peer,const std::string& pin,std::int64_t now,bool approved){
  if(!approved||e.origin!=peer||!core::validTextEvent(e)||now<=0)return ApplyResult::Rejected;
  if(!core::validIdentity({peer,pin}))return ApplyResult::Rejected;
  Tx tx(*this);
  auto trust=prepare("SELECT 1 FROM dk_devices WHERE device_uuid=?1 AND public_key_fingerprint=?2 AND trust_state=1");bind(trust,1,peer);bind(trust,2,pin);if(!row(trust))return ApplyResult::Rejected;trust.reset();
  auto q=prepare("SELECT 1 FROM dk_text_inbox WHERE event_uuid=?1 AND origin_device_id=?2 AND origin_seq=?3 AND object_uuid=?4 AND payload=?5");
  bind(q,1,e.id);bind(q,2,e.origin);bind(q,3,e.seq);bind(q,4,e.object);check(sqlite3_bind_blob(q.get(),5,e.bytes.data(),static_cast<int>(e.bytes.size()),SQLITE_TRANSIENT));if(!row(q))return ApplyResult::Rejected;q.reset();
  auto receipt=prepare("SELECT 1 FROM dk_text_applied WHERE event_uuid=?1");bind(receipt,1,e.id);if(row(receipt)){receipt.reset();tx.commit();return ApplyResult::Duplicate;}receipt.reset();
  auto conflict=prepare("SELECT 1 FROM dk_clip_metadata WHERE clip_uuid=?1 UNION ALL SELECT 1 FROM dk_tombstones WHERE object_uuid=?1");bind(conflict,1,e.object);if(row(conflict))return ApplyResult::Rejected;conflict.reset();
  auto main=prepare("INSERT INTO Main(lDate,mText,lShortCut,lDontAutoDelete,CRC,bIsGroup,lParentID,QuickPasteText,clipOrder,clipGroupOrder,globalShortCut,lastPasteDate,stickyClipOrder,stickyClipGroupOrder,MoveToGroupShortCut,GlobalMoveToGroupShortCut) VALUES(?1,?2,0,0,?3,0,-1,'',(SELECT coalesce(max(clipOrder),0)+1 FROM Main),0,0,?1,-2147483647,-2147483647,0,0)");
  bind(main,1,now);bind(main,2,text(e.bytes));bind(main,3,crc(e.bytes));row(main);auto id=sqlite3_last_insert_rowid(db_);if(id<=0||id>INT_MAX)throw std::runtime_error("Clip ID out of range");
  auto data=prepare("INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(?1,'CF_UNICODETEXT',?2)");bind(data,1,id);check(sqlite3_bind_blob(data.get(),2,e.bytes.data(),static_cast<int>(e.bytes.size()),SQLITE_TRANSIENT));row(data);
  auto meta=prepare("INSERT INTO dk_clip_metadata(clip_uuid,local_clip_id,origin_device_id,sync_policy) VALUES(?1,?2,?3,0)");bind(meta,1,e.object);bind(meta,2,id);bind(meta,3,e.origin);row(meta);
  auto applied=prepare("INSERT INTO dk_text_applied(event_uuid,local_clip_id) VALUES(?1,?2)");bind(applied,1,e.id);bind(applied,2,id);row(applied);tx.commit();return ApplyResult::Applied;
 }
 // A committed exact receipt can be acknowledged again after lost ACK,
 // without reimporting or asking the user to approve the same event again.
 bool alreadyApplied(const TextEvent& e,const core::DeviceIdentity& peer,bool enabled){
  if(!enabled||!core::validIdentity(peer)||!core::validTextEvent(e)||e.origin!=peer.id)return false;
  auto q=prepare("SELECT 1 FROM dk_text_applied a JOIN dk_text_inbox i ON i.event_uuid=a.event_uuid JOIN dk_devices d ON d.device_uuid=i.origin_device_id WHERE i.event_uuid=?1 AND i.origin_device_id=?2 AND i.origin_seq=?3 AND i.object_uuid=?4 AND i.payload=?5 AND d.public_key_fingerprint=?6 AND d.trust_state=1");
  bind(q,1,e.id);bind(q,2,e.origin);bind(q,3,e.seq);bind(q,4,e.object);check(sqlite3_bind_blob(q.get(),5,e.bytes.data(),static_cast<int>(e.bytes.size()),SQLITE_TRANSIENT));bind(q,6,peer.pin);return row(q);
 }
 // Record suppression only after a local, explicitly approved deletion has
 // actually removed the imported clip and its data. Never deletes a clip itself.
 // This is an offline local marker, not a remote delete event or wire message.
 bool recordLocalDeletion(const std::string& object,const std::string& deletion,
                          const std::string& local,std::int64_t clock,bool approved){
  if(!approved||!core::validWireId(object)||!core::validWireId(deletion)||
     !core::validWireId(local)||clock<=0)return false;
  Tx tx(*this);
  auto existing=prepare("SELECT 1 FROM dk_tombstones WHERE object_uuid=?1 AND delete_event_uuid=?2 AND origin_id=?3 AND logical_clock=?4");
  bind(existing,1,object);bind(existing,2,deletion);bind(existing,3,local);bind(existing,4,clock);
  if(row(existing)){existing.reset();tx.commit();return true;}existing.reset();
  auto removed=prepare("SELECT 1 FROM dk_clip_metadata m JOIN dk_text_applied a ON a.local_clip_id=m.local_clip_id JOIN dk_text_inbox i ON i.event_uuid=a.event_uuid AND i.object_uuid=m.clip_uuid AND i.origin_device_id=m.origin_device_id WHERE m.clip_uuid=?1 AND m.origin_device_id<>?2 AND NOT EXISTS(SELECT 1 FROM Main WHERE lID=m.local_clip_id) AND NOT EXISTS(SELECT 1 FROM Data WHERE lParentID=m.local_clip_id)");
  bind(removed,1,object);bind(removed,2,local);if(!row(removed))return false;removed.reset();
  auto collision=prepare("SELECT 1 FROM dk_tombstones WHERE object_uuid=?1 OR delete_event_uuid=?2 UNION ALL SELECT 1 FROM dk_sync_events WHERE event_uuid=?2 UNION ALL SELECT 1 FROM dk_text_inbox WHERE event_uuid=?2 LIMIT 1");
  bind(collision,1,object);bind(collision,2,deletion);if(row(collision))return false;collision.reset();
  auto marker=prepare("INSERT INTO dk_tombstones(object_uuid,delete_event_uuid,logical_clock,origin_id) VALUES(?1,?2,?3,?4)");
  bind(marker,1,object);bind(marker,2,deletion);bind(marker,3,clock);bind(marker,4,local);row(marker);tx.commit();return true;
 }

};
}
