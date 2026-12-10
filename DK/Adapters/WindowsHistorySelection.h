#pragma once
#include "WindowsTextHistory.h"
#ifndef DASTE_NATIVE_BACKEND_ONLY
#include "DittoSyncHistoryStore.h"
#endif
#include "../Storage/NativeSyncHistoryStore.h"
#include "../Services/PeerConnectionContract.h"
namespace dk::sync::win {
// Select only at worker construction, with pinned physical file identities.
// Native history must already exist and have the native schema; sidecar
// binding is common so a legacy sidecar already bound to another file is
// rejected. Native callers must provide an explicit sidecar path.
class WindowsHistorySelection{
 HistoryFile file_,sidecar_;
 std::unique_ptr<ISyncHistoryStore> store_;
 HistoryBackendKind kind_;
public:
 WindowsHistorySelection(const std::wstring& history,const std::wstring& sidecar,HistoryBackendKind kind,const PayloadProtector& protector)
 :file_(history),sidecar_(sidecar),kind_(kind){
  if(!file_||!sidecar_||file_.identity()==sidecar_.identity())return;
  if(kind==HistoryBackendKind::ditto){
   #ifndef DASTE_NATIVE_BACKEND_ONLY
   auto legacy=std::make_unique<DittoSyncHistoryStore>(history,sidecar,protector);
   if(legacy->ready())store_=std::move(legacy);
   #else
   return; // independent binary cannot open a legacy provider for live sync
   #endif
  }else if(kind==HistoryBackendKind::native){
   // Read-only probe; never let native selection initialize a foreign file.
   sqlite3* raw=nullptr;int rc=sqlite3_open_v2(file_.path().c_str(),&raw,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);HistoryDb db(raw,sqlite3_close);
   if(rc!=SQLITE_OK)return;
   auto q=dk::sqlite_write::prepare(raw,"PRAGMA application_id");
   if(sqlite3_step(q.get())!=SQLITE_ROW||sqlite3_column_int(q.get(),0)!=0x44415354)return;
   q.reset();db.reset();
   store_=std::make_unique<dk::NativeSyncHistoryStore>(file_.path(),protector,decodeHistoryPng);
  }
 }
 bool ready()const noexcept{return bool(store_);}
 bool bind(sqlite3* sidecar,bool restored){return ready()&&(kind_==HistoryBackendKind::native?bindNative(sidecar):restored?matchesTextHistoryBinding(sidecar,file_):bindTextHistory(sidecar,file_));}
 // Native provisioning is explicit and must use a new empty delivery ledger.
 // Paired identities may already exist, but never adopt pending legacy IDs.
 bool bindNative(sqlite3* sidecar){
  if(!ready()||!sidecar)return false;
  if(matchesTextHistoryBinding(sidecar,file_))return true;
  return false; // binding must be prepared explicitly before service launch
 }
 bool prepareNativeBinding(sqlite3* sidecar){
  if(kind_!=HistoryBackendKind::native||!ready()||!sidecar||!sqlite3_get_autocommit(sidecar))return false;
  try{
   using namespace dk::sqlite_write;
   auto q=prepare(sidecar,"SELECT (SELECT count(*) FROM dk_sync_events)+(SELECT count(*) FROM dk_payload_outbox)+(SELECT count(*) FROM dk_text_inbox)+(SELECT count(*) FROM dk_protected_text_inbox)+(SELECT count(*) FROM dk_clip_metadata)");
   if(sqlite3_step(q.get())!=SQLITE_ROW||sqlite3_column_int64(q.get(),0)!=0)return false;
   q.reset();return bindTextHistory(sidecar,file_);
  }catch(...){return false;}
 }
 std::string scope()const{return file_.identity()+":"+sidecar_.identity();}
 ISyncHistoryStore* get()const noexcept{return store_.get();}
 ISyncHistoryStore* operator->()const noexcept{return store_.get();}
};
}
