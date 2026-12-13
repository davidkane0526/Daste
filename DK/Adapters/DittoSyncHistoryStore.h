#pragma once
#include "WindowsTextHistory.h"
#include "../Services/SyncHistoryStore.h"
namespace dk::sync::win {
// Keeps the physical-file binding and original schema validation inside
// the adapter. One instance belongs to one worker; no handle escapes.
class DittoSyncHistoryStore final:public ISyncHistoryStore{
 HistoryFile file_,sidecarFile_;
 HistoryDb db_{nullptr,sqlite3_close};
 const PayloadProtector& protector_;
public:
 DittoSyncHistoryStore(const std::wstring& history,const std::wstring& sidecar,const PayloadProtector& protector)
 :file_(history),sidecarFile_(sidecar),protector_(protector){
  if(file_&&sidecarFile_&&file_.identity()!=sidecarFile_.identity())db_=openTextHistory(file_);
 }
 bool ready()const noexcept{return bool(db_);}
 bool bind(sqlite3* sidecar,bool restored){return ready()&&(restored?matchesTextHistoryBinding(sidecar,file_):bindTextHistory(sidecar,file_));}
 std::string scope()const{return file_.identity()+":"+sidecarFile_.identity();}
 std::optional<ClipboardPayload> select(std::int64_t id,std::int64_t revision,HistorySelection mode,bool images=false)override{
  return db_?selectedText(db_.get(),id,revision,mode==HistorySelection::rich,mode==HistorySelection::automatic||mode==HistorySelection::automaticRich,images,mode==HistorySelection::automaticRich):std::nullopt;
 }
 SourceSnapshotState inspect(std::int64_t id,const ClipboardPayload& payload,bool images)override{
  using S=SourceSnapshotState;if(!db_||id<=0)return S::changedOrUnavailable;
  auto q=dk::sqlite_write::prepare(db_.get(),"SELECT CRC,bIsGroup FROM Main WHERE lID=?");
  dk::sqlite_write::integer(q.get(),1,id);const auto rc=sqlite3_step(q.get());
  if(rc==SQLITE_DONE)return S::missing;
  if(rc!=SQLITE_ROW||sqlite3_column_int(q.get(),1)!=0)return S::changedOrUnavailable;
  const auto crc=sqlite3_column_int64(q.get(),0);q.reset();
  const auto current=select(id,crc,autoRichTextPayload(payload)?HistorySelection::automaticRich:HistorySelection::automatic,images);
  return current&&*current==payload?S::exact:S::changedOrUnavailable;
 }
 bool admit(const ClipboardPayload& p)override{return safeHistoryPayload(p,decodeHistoryPng);}
 HistoryApplyResult apply(const wire::Message& m,const core::DeviceIdentity& peer,std::int64_t now,bool approved,wire::Protocol protocol)override{
  if(!db_)return HistoryApplyResult::rejected;
  return ReceivedTextHistory(db_.get(),protector_).apply(m,peer,now,approved,protocol,decodeHistoryPng);
 }
};
}
