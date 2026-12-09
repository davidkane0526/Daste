#pragma once
#include "WindowsTextHistory.h"
#include "../Storage/NativeTrialJournal.h"
#include "../Services/NativeTrialArchiveContract.h"
namespace dk::app {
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
