#pragma once
#include "../Sync/ProtectedTextInbox.h"
#include "SqliteWrite.h"
#include <climits>
#include <cmath>
#include <ctime>
#include <string>

namespace dk::sync {
// Worker-owned existing Ditto history connection. Explicit receive approval
// is mandatory. Main, Data and a Daste-only replay receipt share one commit.
// The caller must hold current sidecar trust across this transaction.
enum class HistoryApplyResult { rejected, applied, duplicate };
class ReceivedTextHistory {
 sqlite3* db_;
 const PayloadProtector& protector_;
 using Stmt=dk::sqlite_write::Statement;
 using R=HistoryApplyResult;
 static void require(bool b){dk::sqlite_write::require(b);}
 static void bind(sqlite3_stmt* q,int i,const std::string& s){
  require(sqlite3_bind_text(q,i,s.data(),static_cast<int>(s.size()),SQLITE_TRANSIENT)==SQLITE_OK);
 }
 static void bind(sqlite3_stmt* q,int i,std::int64_t n){dk::sqlite_write::integer(q,i,n);}
 static bool row(sqlite3_stmt* q){const int rc=sqlite3_step(q);if(rc==SQLITE_ROW)return true;require(rc==SQLITE_DONE);return false;}
 static std::u16string description(const wire::Bytes& b){
  std::u16string out;
  for(std::size_t i=0;i+2<b.size()&&out.size()<1024;i+=2){
   const auto u=static_cast<char16_t>(b[i]|(unsigned(b[i+1])<<8));
   if(u>=0xd800&&u<=0xdbff&&out.size()==1023)break;
   out.push_back(u);
  }
  return out;
 }
 static std::int64_t crc(const wire::Bytes& b){
  std::uint32_t c=0xffffffffu;
  for(auto v:b){c^=v;for(int i=0;i<8;++i)c=(c>>1)^((c&1)?0xedb88320u:0u);}
  c=~c;return c>0x7fffffffu?static_cast<std::int64_t>(c)-4294967296LL:c;
 }
 struct Tx{
  sqlite3* db;bool done=false;
  explicit Tx(sqlite3* d):db(d){require(sqlite3_exec(db,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)==SQLITE_OK);}
  ~Tx(){if(!done)sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);}
  void commit(){require(sqlite3_exec(db,"COMMIT",nullptr,nullptr,nullptr)==SQLITE_OK);done=true;}
 };
public:
 explicit ReceivedTextHistory(sqlite3* history,const PayloadProtector& p):db_(history),protector_(p){}
 R apply(const wire::Message& m,const core::DeviceIdentity& peer,std::int64_t now,bool approved){
  using namespace dk::sqlite_write;
  if(!db_||!sqlite3_get_autocommit(db_)||!approved||now<=0||!core::validIdentity(peer)||m.kind!=wire::Kind::Create||m.origin!=peer.id)return R::rejected;
  try{
   const auto encoded=wire::encode(m);if(!encoded)return R::rejected;
   Tx tx(db_);
   // Do not initialize a blank database or the sync sidecar as history.
   auto shape=prepare(db_,"SELECT m.lID,d.lParentID,d.strClipBoardFormat,d.ooData FROM Main m JOIN Data d ON d.lParentID=m.lID LIMIT 0");shape.reset();
   require(sqlite3_exec(db_,"CREATE TABLE IF NOT EXISTS daste_received_text_v1(event_uuid TEXT PRIMARY KEY NOT NULL,origin_device_id TEXT NOT NULL,origin_seq INTEGER NOT NULL CHECK(origin_seq>0),object_uuid TEXT NOT NULL UNIQUE,peer_pin TEXT NOT NULL CHECK(length(peer_pin)=64),local_clip_id INTEGER NOT NULL,envelope BLOB NOT NULL CHECK(typeof(envelope)='blob' AND length(envelope) BETWEEN 1 AND 1053184),UNIQUE(origin_device_id,origin_seq))",nullptr,nullptr,nullptr)==SQLITE_OK);
   auto q=prepare(db_,"SELECT envelope FROM daste_received_text_v1 WHERE event_uuid=?1 AND origin_device_id=?2 AND origin_seq=?3 AND object_uuid=?4 AND peer_pin=?5");
   bind(q.get(),1,m.event);bind(q.get(),2,m.origin);bind(q.get(),3,static_cast<std::int64_t>(m.seq));bind(q.get(),4,m.object);bind(q.get(),5,peer.pin);
   if(row(q.get())){
    const auto n=sqlite3_column_bytes(q.get(),0);
    const auto* p=static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),0));
    if(!p||n<=0||n>1053184)return R::rejected;
    const auto plain=protector_.unprotect(std::vector<std::uint8_t>(p,p+n));
    if(!plain||*plain!=*encoded)return R::rejected;
    q.reset();tx.commit();return R::duplicate; // even after local deletion
   }
   q.reset();
   auto conflict=prepare(db_,"SELECT 1 FROM daste_received_text_v1 WHERE event_uuid=?1 OR object_uuid=?2 OR (origin_device_id=?3 AND origin_seq=?4) LIMIT 1");
   bind(conflict.get(),1,m.event);bind(conflict.get(),2,m.object);bind(conflict.get(),3,m.origin);bind(conflict.get(),4,static_cast<std::int64_t>(m.seq));if(row(conflict.get()))return R::rejected;conflict.reset();
   const auto protectedEvent=protector_.protect(*encoded);
   if(!protectedEvent||protectedEvent->empty()||protectedEvent->size()>1053184)return R::rejected;
   auto quota=prepare(db_,"SELECT count(*),coalesce(sum(length(envelope)),0) FROM daste_received_text_v1");
   if(!row(quota.get())||sqlite3_column_int64(quota.get(),0)>=4096||sqlite3_column_int64(quota.get(),1)>64*1024*1024-static_cast<std::int64_t>(protectedEvent->size()))return R::rejected;
   quota.reset();
   auto latest=prepare(db_,"SELECT max(clipOrder) FROM Main");
   require(row(latest.get()));const double top=sqlite3_column_double(latest.get(),0);
   const double order=top+1.0;require(std::isfinite(order)&&order>top);latest.reset();
   const auto desc=description(m.data);
   auto main=prepare(db_,"INSERT INTO Main(lDate,mText,lShortCut,lDontAutoDelete,CRC,bIsGroup,lParentID,QuickPasteText,clipOrder,clipGroupOrder,globalShortCut,lastPasteDate,stickyClipOrder,stickyClipGroupOrder,MoveToGroupShortCut,GlobalMoveToGroupShortCut) VALUES(?,?,0,0,?,0,-1,'',?,0,0,?,-2147483647,-2147483647,0,0)");
   bind(main.get(),1,now);
   require(sqlite3_bind_text16(main.get(),2,desc.data(),static_cast<int>(desc.size()*sizeof(char16_t)),SQLITE_TRANSIENT)==SQLITE_OK);
   bind(main.get(),3,crc(m.data));require(sqlite3_bind_double(main.get(),4,order)==SQLITE_OK);bind(main.get(),5,now);
   changed(db_,main.get(),1);const auto id=sqlite3_last_insert_rowid(db_);require(id>0&&id<=INT_MAX);main.reset();
   auto data=prepare(db_,"INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(?,'CF_UNICODETEXT',?)");
   bind(data.get(),1,static_cast<std::int64_t>(id));require(sqlite3_bind_blob(data.get(),2,m.data.data(),static_cast<int>(m.data.size()),SQLITE_TRANSIENT)==SQLITE_OK);changed(db_,data.get(),1);data.reset();
   auto receipt=prepare(db_,"INSERT INTO daste_received_text_v1(event_uuid,origin_device_id,origin_seq,object_uuid,peer_pin,local_clip_id,envelope) VALUES(?,?,?,?,?,?,?)");
   bind(receipt.get(),1,m.event);bind(receipt.get(),2,m.origin);bind(receipt.get(),3,static_cast<std::int64_t>(m.seq));bind(receipt.get(),4,m.object);bind(receipt.get(),5,peer.pin);bind(receipt.get(),6,static_cast<std::int64_t>(id));
   require(sqlite3_bind_blob(receipt.get(),7,protectedEvent->data(),static_cast<int>(protectedEvent->size()),SQLITE_TRANSIENT)==SQLITE_OK);changed(db_,receipt.get(),1);receipt.reset();
   tx.commit();return R::applied;
  }catch(...){return R::rejected;}
 }
};
}
