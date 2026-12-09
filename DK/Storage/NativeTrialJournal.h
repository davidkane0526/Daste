#pragma once
#include "NativeHistoryStore.h"
#include "../Services/BackendTrialPolicy.h"
namespace dk {
// Journal lives only in native history. No edit to the legacy profile.
// Immutable source identity and candidate path are supplied by the migration
// host; production activation still requires a real readiness assessment.
class NativeTrialJournal{
 NativeHistoryStore store_;
 std::string source_;
 using S=NativeHistoryStore;
 BackendTrialPhase phaseLocked(){
  auto q=sqlite_write::prepare(store_.db_.get(),"SELECT phase,source_identity FROM native_trial WHERE singleton=1");
  if(sqlite3_step(q.get())!=SQLITE_ROW)throw std::runtime_error("trial journal missing");
  if(S::columnText(q.get(),1)!=source_)throw std::runtime_error("trial source mismatch");
  auto p=sqlite3_column_int(q.get(),0);sqlite_write::require(p>=0&&p<=static_cast<int>(BackendTrialPhase::rolledBack));return static_cast<BackendTrialPhase>(p);
 }
public:
 NativeTrialJournal(std::string path,std::string sourceIdentity):store_(path,false),source_(std::move(sourceIdentity)){
  if(source_.empty()||source_.size()>4096||source_.find('\0')!=source_.npos)throw std::invalid_argument("source identity");
  auto* db=store_.db_.get();S::Tx tx(db);
  S::exec(db,"CREATE TABLE IF NOT EXISTS native_trial(singleton INTEGER PRIMARY KEY CHECK(singleton=1),phase INTEGER NOT NULL,source_identity TEXT NOT NULL)");
  auto q=sqlite_write::prepare(db,"INSERT OR IGNORE INTO native_trial VALUES(1,0,?)");S::text(q.get(),1,source_);sqlite_write::require(sqlite3_step(q.get())==SQLITE_DONE);q.reset();phaseLocked();tx.commit();
 }
 BackendTrialPhase phase(){return phaseLocked();}
 bool change(BackendTrialEvent e,const BackendTrialGates& gates={}){
  try{auto* db=store_.db_.get();S::Tx tx(db);auto old=phaseLocked(),next=old;if(!backendTrialTransition(next,e,gates))return false;
   auto q=sqlite_write::prepare(db,"UPDATE native_trial SET phase=? WHERE singleton=1 AND phase=?");sqlite_write::integer(q.get(),1,static_cast<int>(next));sqlite_write::integer(q.get(),2,static_cast<int>(old));sqlite_write::changed(db,q.get(),1);q.reset();tx.commit();return true;
  }catch(...){return false;}
 }
 bool recoverInterrupted(){return phase()!=BackendTrialPhase::running||change(BackendTrialEvent::rollback);}
};
}
