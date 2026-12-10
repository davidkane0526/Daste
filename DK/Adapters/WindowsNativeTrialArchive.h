#pragma once
#include "WindowsTextHistory.h"
#include "../Storage/NativeTrialJournal.h"
#include "../Storage/NativeHistoryRepository.h"
#include "../Services/ApplicationBackend.h"
#include "../Services/NativeTrialArchiveContract.h"
namespace dk::app {
// Pin both identities for the complete panel worker lifetime. All archive
// connections are read-only, never initialize/upgrade schema or trial state.
class NativeArchiveReadSession final:public IHistoryReadSession{
 sync::win::HistoryFile source_,archive_;
 bool editable_=false;
public:
 void verify(){
  using namespace sqlite_write;
  require(source_&&archive_&&source_.identity()!=archive_.identity());
  sqlite3* raw=nullptr;auto rc=sqlite3_open_v2(archive_.path().c_str(),&raw,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);sync::win::HistoryDb db(raw,sqlite3_close);require(rc==SQLITE_OK);
  sqlite3_busy_timeout(raw,1500);
  require(sqlite3_exec(raw,"PRAGMA query_only=ON;PRAGMA trusted_schema=OFF;",nullptr,nullptr,nullptr)==SQLITE_OK);
  auto q=prepare(raw,"SELECT 1 FROM native_trial WHERE singleton=1 AND source_identity=? AND phase=?");
  require(sqlite3_bind_text(q.get(),1,source_.identity().c_str(),-1,SQLITE_TRANSIENT)==SQLITE_OK);integer(q.get(),2,static_cast<int>(BackendTrialPhase::prepared));require(sqlite3_step(q.get())==SQLITE_ROW);
 }
public:
 explicit NativeArchiveReadSession(const std::wstring& source,bool editable=false):source_(source),archive_(source+L".native-trial.db"),editable_(editable){verify();NativeHistoryStore check(archive_.path(),false,true);}
 std::pair<PanelPage,PanelPage> queryLayers(std::string_view text,std::int64_t before,std::size_t limit,int kind,std::int64_t board,bool favorites,const std::atomic_bool& cancel)override{
  if(cancel.load())return {};verify();NativeHistoryRepository repository(archive_.path(),!editable_,&cancel,false);return repository.queryLayers(text,before,limit,kind,board,favorites);
 }
 ClipDetail detail(std::int64_t id,const std::atomic_bool& cancel)override{
  if(cancel.load())return {};verify();NativeHistoryRepository repository(archive_.path(),!editable_,&cancel,false);return repository.detail(id);
 }
 HistoryReadStats stats()const noexcept override{return {};}
 const std::string& archivePath()const noexcept{return archive_.path();}
};
inline NativeArchiveResult nativeTrialArchive(const std::wstring& source,bool rollback)noexcept{
 using sync::win::HistoryFile;
 NativeArchiveResult result;
 try{
  HistoryFile original(source);if(!original)return result;
  sqlite3* probe=nullptr;const auto rc=sqlite3_open_v2(original.path().c_str(),&probe,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);sync::win::HistoryDb check(probe,sqlite3_close);if(rc!=SQLITE_OK)return result;
  auto shape=sqlite_write::prepare(probe,"SELECT m.lID,d.lParentID,d.strClipBoardFormat,d.ooData FROM Main m JOIN Data d ON m.lID=d.lParentID LIMIT 0");if(sqlite3_step(shape.get())!=SQLITE_DONE)return result;shape.reset();check.reset();
  result.destination=source+L".native-trial.db";
  if(rollback){
   HistoryFile candidate(result.destination);if(!candidate||candidate.identity()==original.identity())return result;
   NativeTrialJournal journal(candidate.path(),original.identity());
   if(journal.phase()==BackendTrialPhase::legacy||journal.phase()==BackendTrialPhase::rolledBack||journal.change(BackendTrialEvent::rollback))result.status=NativeArchiveStatus::rolledBack;
   return result;
  }
  // CREATE_NEW is atomic: never overwrite an archive or another DB.
  HANDLE created=CreateFileW(result.destination.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(created==INVALID_HANDLE_VALUE){if(GetLastError()==ERROR_FILE_EXISTS||GetLastError()==ERROR_ALREADY_EXISTS)result.status=NativeArchiveStatus::exists;return result;}
  CloseHandle(created);
  HistoryFile candidate(result.destination);if(!candidate||candidate.identity()==original.identity())return result;
  NativeHistoryStore target(candidate.path());
  auto report=target.importDitto(original.path());if(!report.committed)return result;
  NativeTrialJournal journal(candidate.path(),original.identity());
  BackendTrialGates gates;gates.sourcePreserved=true;gates.archiveVerified=true;
  if(!journal.change(BackendTrialEvent::prepare,gates))return result;
  result.records=report.records;result.formats=report.formats;result.unsupported=report.unsupported;result.status=NativeArchiveStatus::prepared;
 }catch(...){}
 return result;
}
}
