#pragma once
#include "../Core/PairingSession.h"
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
namespace dk::sync {
class DeviceTrustStore {
 sqlite3* db_;
 struct Finalize{void operator()(sqlite3_stmt* p)const noexcept{sqlite3_finalize(p);}};
 using Stmt=std::unique_ptr<sqlite3_stmt,Finalize>;
 static void check(int rc){if(rc!=SQLITE_OK)throw std::runtime_error("Trust SQLite error");}
 void exec(const char* sql){check(sqlite3_exec(db_,sql,nullptr,nullptr,nullptr));}
 Stmt prepare(const char* sql){sqlite3_stmt* p=nullptr;int rc=sqlite3_prepare_v2(db_,sql,-1,&p,nullptr);Stmt q(p);check(rc);return q;}
 static bool row(Stmt& q){int rc=sqlite3_step(q.get());if(rc==SQLITE_ROW)return true;if(rc==SQLITE_DONE)return false;throw std::runtime_error("Trust query failed");}
 static std::string field(Stmt& q,int i){const auto* p=sqlite3_column_text(q.get(),i);int n=sqlite3_column_bytes(q.get(),i);if(!p||n<1||n>128)throw std::runtime_error("Invalid stored peer");return {reinterpret_cast<const char*>(p),static_cast<std::size_t>(n)};}
 static void bind(Stmt& q,int i,const std::string& v){check(sqlite3_bind_text(q.get(),i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT));}
 struct Tx{DeviceTrustStore& s;bool done=false;explicit Tx(DeviceTrustStore& x):s(x){s.exec("BEGIN IMMEDIATE");}~Tx(){if(!done)sqlite3_exec(s.db_,"ROLLBACK",nullptr,nullptr,nullptr);}void commit(){s.exec("COMMIT");done=true;}};
public:
 explicit DeviceTrustStore(sqlite3* db):db_(db){if(!db_||!sqlite3_get_autocommit(db_))throw std::invalid_argument("Expected idle sync database");exec("PRAGMA foreign_keys=ON");}
 std::vector<core::PairCandidate> trustedPeers(){
  auto q=prepare("SELECT device_uuid,public_key_fingerprint,display_name FROM dk_devices WHERE trust_state=1 ORDER BY device_uuid LIMIT 9");
  std::vector<core::PairCandidate> out;while(row(q)){core::PairCandidate p{{field(q,0),field(q,1)},field(q,2)};if(!core::validIdentity(p.device)||!core::validDeviceName(p.name)||out.size()>=8)throw std::runtime_error("Invalid trusted peer list");out.push_back(std::move(p));}return out;
 }
 bool approve(const core::DeviceIdentity& local,core::PairingSession& session,const core::DeviceIdentity& verified,bool confirmed){
  auto p=session.confirm(verified,confirmed,core::PairingSession::Clock::now());if(!p)return false;
  Tx tx(*this);
  auto own=prepare("SELECT device_uuid,pin FROM dk_local_certificate WHERE singleton=1");
  if(!row(own)||field(own,0)!=local.id||field(own,1)!=local.pin||local.id==p->device.id||local.pin==p->device.pin)return false;
  own.reset();if(trustedPeers().size()>=8)return false;
  auto q=prepare("INSERT INTO dk_devices(device_uuid,display_name,public_key_fingerprint,trust_state) VALUES(?1,?2,?3,1) ON CONFLICT DO NOTHING");
  bind(q,1,p->device.id);bind(q,2,p->name);bind(q,3,p->device.pin);row(q);
  if(sqlite3_changes(db_)!=1)return false;
  tx.commit();return true;
 }
 bool revoke(const core::DeviceIdentity& peer){
  if(!core::validIdentity(peer))return false;
  Tx tx(*this);
  auto q=prepare("UPDATE dk_devices SET trust_state=2 WHERE device_uuid=?1 AND public_key_fingerprint=?2 AND trust_state=1");
  bind(q,1,peer.id);bind(q,2,peer.pin);row(q);if(sqlite3_changes(db_)!=1)return false;
  for(auto sql:{"DELETE FROM dk_sync_outbox WHERE peer_id=?1","DELETE FROM dk_sync_cursors WHERE peer_id=?1"}){auto d=prepare(sql);bind(d,1,peer.id);row(d);}
  // Existing v5 trigger clears this peer's payload deliveries and orphan blobs.
  tx.commit();return true;
 }
};
}
