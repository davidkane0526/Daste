#include <sqlite3.h>
#include "WindowsPayloadStore.h"
#include "WindowsPayloadProtector.h"
#include "WindowsLocalIdentityStore.h"
#include "WindowsSyncSettingsJob.h"
#include "PayloadOutbox.h"
#include <cassert>
#include <string>
#include <vector>

namespace {
std::wstring tempPath(const wchar_t* suffix){
 wchar_t dir[MAX_PATH]{};DWORD n=GetTempPathW(MAX_PATH,dir);assert(n&&n<MAX_PATH);
 wchar_t file[MAX_PATH]{};assert(GetTempFileNameW(dir,L"dps",0,file));
 DeleteFileW(file);return std::wstring(file)+suffix;
}
std::int64_t scalar(sqlite3* db,const char* sql){
 sqlite3_stmt* s=nullptr;assert(sqlite3_prepare_v2(db,sql,-1,&s,nullptr)==SQLITE_OK);
 assert(sqlite3_step(s)==SQLITE_ROW);auto v=sqlite3_column_int64(s,0);sqlite3_finalize(s);return v;
}
}
int main(){
 const auto path=tempPath(L".sync.db"),history=tempPath(L".history.db");
 const dk::core::DeviceIdentity peer{"peer-a",std::string(64,'a')};
 dk::ClipboardPayload payload;
 assert(payload.add(dk::ClipboardFormatId::unicodeText,{65,0,0,0})==dk::ClipboardPayloadStatus::ok);
 std::string localId;
 {
  dk::sync::win::PayloadStore store(path,history);
  assert(scalar(store.database(),"SELECT max(version) FROM dk_schema_version")==6);
  assert(scalar(store.database(),"SELECT sync_enabled FROM dk_sync_preferences WHERE singleton=1")==0);
  {
   dk::sync::win::LocalIdentityStore identity(store.database());
   auto local=identity.loadOrCreate("Lab Desktop");
   assert(dk::core::validWireId(local.id)&&local.displayName=="Lab Desktop");
   localId=local.id;
   auto defaults=identity.preferences();
   assert(!defaults.enabled&&!defaults.receiveToClipboard);
   assert(!identity.setSyncEnabled(true,false));
   assert(identity.setSyncEnabled(true,true));
   assert(!identity.setReceiveToClipboard(true,false));
   assert(identity.setReceiveToClipboard(true,true));
   auto enabled=identity.preferences();
   assert(enabled.enabled&&enabled.receiveToClipboard);
   assert(identity.setSyncEnabled(false,false));
   auto disabled=identity.preferences();
   assert(!disabled.enabled&&!disabled.receiveToClipboard);
   assert(identity.rename("Lab PC"));
  }
  assert(sqlite3_exec(store.database(),"INSERT INTO dk_devices(device_uuid,display_name,public_key_fingerprint,trust_state) VALUES('peer-a','A','aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',1)",nullptr,nullptr,nullptr)==SQLITE_OK);
  dk::sync::win::WindowsPayloadProtector protector;
  dk::sync::PayloadOutbox outbox(store.database(),protector);
  assert(outbox.enqueueToPeers("event-1","local","object-1",1,{peer},payload,true,true,true));
 }
 {
  dk::sync::win::PayloadStore store(path,history);
  dk::sync::win::LocalIdentityStore identity(store.database());
  auto local=identity.loadOrCreate("Must Not Replace Stored Name");
  assert(local.id==localId&&local.displayName=="Lab PC");
  dk::sync::win::WindowsPayloadProtector protector;
  dk::sync::PayloadOutbox outbox(store.database(),protector);
  auto pending=outbox.claim(peer,0,true);
  assert(pending&&pending->event=="event-1");
  auto decoded=dk::sync::decodeClip(pending->envelope);
  assert(decoded&&*decoded==payload);
  assert(outbox.finish(peer,{"event-1","local","object-1",1,true},true));
  assert(scalar(store.database(),"SELECT count(*) FROM dk_payload_blobs")==0);
 }
 const auto settingsPath=tempPath(L".settings-sync.db");
 auto firstSettings=dk::sync::win::runWindowsSyncSettingsJob({history,settingsPath,"CI Desktop",{}});
 assert(firstSettings.ready&&firstSettings.displayName=="CI Desktop");
 assert(dk::core::validWireId(firstSettings.deviceId)&&!firstSettings.preferences.enabled&&!firstSettings.preferences.receiveToClipboard);
 auto renamedSettings=dk::sync::win::runWindowsSyncSettingsJob({history,settingsPath,"Fallback Name","CI Workstation"});
 assert(renamedSettings.ready&&renamedSettings.deviceId==firstSettings.deviceId&&renamedSettings.displayName=="CI Workstation");
 DeleteFileW(settingsPath.c_str());DeleteFileW((settingsPath+L"-wal").c_str());DeleteFileW((settingsPath+L"-shm").c_str());
 bool sameRejected=false;try{dk::sync::win::PayloadStore invalid(history,history);}catch(const std::invalid_argument&){sameRejected=true;}
 assert(sameRejected);
 // A valid multi-peer v5 sidecar is migrated without losing queued deliveries.
 const auto previous=tempPath(L".v5.db");
 sqlite3* v5=nullptr;assert(sqlite3_open16(previous.c_str(),&v5)==SQLITE_OK);
 assert(sqlite3_exec(v5,"CREATE TABLE dk_schema_version(version INTEGER PRIMARY KEY,applied_at INTEGER NOT NULL);INSERT INTO dk_schema_version VALUES(5,0);CREATE TABLE dk_payload_blobs(event_uuid TEXT PRIMARY KEY,envelope BLOB NOT NULL);CREATE TABLE dk_payload_outbox(event_uuid TEXT NOT NULL,peer_id TEXT NOT NULL,peer_pin TEXT NOT NULL,attempts INTEGER NOT NULL DEFAULT 0,retry_at INTEGER NOT NULL DEFAULT 0,PRIMARY KEY(event_uuid,peer_id));INSERT INTO dk_payload_blobs VALUES('kept-event',x'010203');INSERT INTO dk_payload_outbox VALUES('kept-event','peer-a','aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',1,123)",nullptr,nullptr,nullptr)==SQLITE_OK);
 sqlite3_close(v5);
 {
  dk::sync::win::PayloadStore migrated(previous,history);
  assert(scalar(migrated.database(),"SELECT max(version) FROM dk_schema_version")==6);
  assert(scalar(migrated.database(),"SELECT count(*) FROM dk_payload_outbox WHERE event_uuid='kept-event'")==1);
  assert(scalar(migrated.database(),"SELECT sync_enabled FROM dk_sync_preferences WHERE singleton=1")==0);
 }
 DeleteFileW(previous.c_str());DeleteFileW((previous+L"-wal").c_str());DeleteFileW((previous+L"-shm").c_str());
 const auto legacy=tempPath(L".legacy.db");
 sqlite3* old=nullptr;assert(sqlite3_open16(legacy.c_str(),&old)==SQLITE_OK);
 assert(sqlite3_exec(old,"CREATE TABLE dk_schema_version(version INTEGER PRIMARY KEY,applied_at INTEGER NOT NULL);INSERT INTO dk_schema_version VALUES(5,0);CREATE TABLE dk_payload_blobs(event_uuid TEXT PRIMARY KEY,envelope BLOB);CREATE TABLE dk_payload_outbox(event_uuid TEXT PRIMARY KEY,peer_id TEXT,peer_pin TEXT,attempts INTEGER,retry_at INTEGER,envelope BLOB)",nullptr,nullptr,nullptr)==SQLITE_OK);
 sqlite3_close(old);
 bool legacyRejected=false;try{dk::sync::win::PayloadStore invalid(legacy,history);}catch(const std::runtime_error&){legacyRejected=true;}
 assert(legacyRejected);
 DeleteFileW(legacy.c_str());DeleteFileW((legacy+L"-wal").c_str());DeleteFileW((legacy+L"-shm").c_str());
 const auto unknown=tempPath(L".unknown.db");
 sqlite3* raw=nullptr;assert(sqlite3_open16(unknown.c_str(),&raw)==SQLITE_OK);
 assert(sqlite3_exec(raw,"CREATE TABLE unrelated(value TEXT)",nullptr,nullptr,nullptr)==SQLITE_OK);sqlite3_close(raw);
 bool unknownRejected=false;try{dk::sync::win::PayloadStore invalid(unknown,history);}catch(const std::runtime_error&){unknownRejected=true;}
 assert(unknownRejected);
 DeleteFileW(path.c_str());DeleteFileW((path+L"-wal").c_str());DeleteFileW((path+L"-shm").c_str());
 DeleteFileW(history.c_str());DeleteFileW(unknown.c_str());DeleteFileW((unknown+L"-wal").c_str());DeleteFileW((unknown+L"-shm").c_str());
}
