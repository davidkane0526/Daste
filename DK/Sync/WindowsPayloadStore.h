#pragma once
#ifndef _WIN32
#error PayloadStore uses the Windows per-user profile path
#endif
#include <windows.h>
#include <shlobj.h>
#include <knownfolders.h>
// SQLite API is provided by Ditto's PCH in the application; standalone tests include sqlite3.h first.
#include <string>
#include <cstdint>
#include <stdexcept>
#include <optional>
#include <vector>
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"ole32.lib")

namespace dk::sync::win {
class PayloadStore {
    sqlite3* db_=nullptr;
    std::wstring path_;
    static std::string utf8(const std::wstring& value) {
        if(value.empty())throw std::invalid_argument("Empty payload store path");
        const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
        if(n<=0)throw std::runtime_error("Payload store path conversion failed");
        std::string out(static_cast<std::size_t>(n),'\0');
        if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),n,nullptr,nullptr)!=n)
            throw std::runtime_error("Payload store path conversion failed");
        return out;
    }
    static std::wstring fullPath(const std::wstring& path) {
        DWORD n=GetFullPathNameW(path.c_str(),0,nullptr,nullptr);
        if(!n||n>32768)throw std::runtime_error("Payload store path invalid");
        std::wstring out(n,L'\0');
        DWORD got=GetFullPathNameW(path.c_str(),n,out.data(),nullptr);
        if(!got||got>=n)throw std::runtime_error("Payload store path invalid");
        out.resize(got);return out;
    }
    static bool samePath(const std::wstring& a,const std::wstring& b) {
        const auto x=fullPath(a),y=fullPath(b);
        return CompareStringOrdinal(x.c_str(),-1,y.c_str(),-1,TRUE)==CSTR_EQUAL;
    }
    static bool directorySafe(const std::wstring& path) {
        const DWORD attr=GetFileAttributesW(path.c_str());
        return attr!=INVALID_FILE_ATTRIBUTES&&(attr&FILE_ATTRIBUTE_DIRECTORY)&&!(attr&FILE_ATTRIBUTE_REPARSE_POINT);
    }
    static void exec(sqlite3* db,const char* sql) {
        if(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)!=SQLITE_OK)
            throw std::runtime_error("Payload store SQLite operation failed");
    }
    static std::int64_t scalar(sqlite3* db,const char* sql) {
        sqlite3_stmt* raw=nullptr;
        if(sqlite3_prepare_v2(db,sql,-1,&raw,nullptr)!=SQLITE_OK)throw std::runtime_error("Payload store schema query failed");
        struct Finalize{sqlite3_stmt* p;~Finalize(){sqlite3_finalize(p);}} done{raw};
        if(sqlite3_step(raw)!=SQLITE_ROW)throw std::runtime_error("Payload store schema query failed");
        return sqlite3_column_int64(raw,0);
    }
    static bool schemaExists(sqlite3* db) {
        sqlite3_stmt* raw=nullptr;
        if(sqlite3_prepare_v2(db,"SELECT 1 FROM sqlite_master WHERE type='table' AND name='dk_schema_version'",-1,&raw,nullptr)!=SQLITE_OK)
            throw std::runtime_error("Payload store schema query failed");
        struct Finalize{sqlite3_stmt* p;~Finalize(){sqlite3_finalize(p);}} done{raw};
        return sqlite3_step(raw)==SQLITE_ROW;
    }
    static void applySchema(sqlite3* db) {
        static constexpr char sql[]=R"SQL(
BEGIN IMMEDIATE;
CREATE TABLE IF NOT EXISTS dk_schema_version(version INTEGER PRIMARY KEY,applied_at INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS dk_clip_metadata(clip_uuid TEXT PRIMARY KEY NOT NULL,local_clip_id INTEGER NOT NULL UNIQUE,origin_device_id TEXT NOT NULL,revision INTEGER NOT NULL DEFAULT 1 CHECK(revision>0),sync_policy INTEGER NOT NULL DEFAULT 0 CHECK(sync_policy IN(0,1)));
CREATE TABLE IF NOT EXISTS dk_devices(device_uuid TEXT PRIMARY KEY NOT NULL,display_name TEXT NOT NULL,public_key_fingerprint TEXT NOT NULL UNIQUE,trust_state INTEGER NOT NULL DEFAULT 0 CHECK(trust_state IN(0,1,2)));
CREATE TABLE IF NOT EXISTS dk_sync_events(event_uuid TEXT PRIMARY KEY NOT NULL,origin_device_id TEXT NOT NULL,origin_seq INTEGER NOT NULL CHECK(origin_seq>0),object_uuid TEXT NOT NULL,event_type INTEGER NOT NULL,logical_clock INTEGER NOT NULL CHECK(logical_clock>0),UNIQUE(origin_device_id,origin_seq));
CREATE TABLE IF NOT EXISTS dk_sync_outbox(peer_id TEXT NOT NULL REFERENCES dk_devices(device_uuid),event_uuid TEXT NOT NULL REFERENCES dk_sync_events(event_uuid),attempts INTEGER NOT NULL DEFAULT 0 CHECK(attempts>=0),retry_at INTEGER NOT NULL DEFAULT 0,PRIMARY KEY(peer_id,event_uuid));
CREATE INDEX IF NOT EXISTS dk_outbox_due ON dk_sync_outbox(peer_id,retry_at);
CREATE TABLE IF NOT EXISTS dk_sync_cursors(peer_id TEXT NOT NULL,origin_id TEXT NOT NULL,contiguous_ack INTEGER NOT NULL DEFAULT 0 CHECK(contiguous_ack>=0),PRIMARY KEY(peer_id,origin_id));
CREATE TABLE IF NOT EXISTS dk_tombstones(object_uuid TEXT PRIMARY KEY NOT NULL,delete_event_uuid TEXT NOT NULL,logical_clock INTEGER NOT NULL,origin_id TEXT NOT NULL);
INSERT OR IGNORE INTO dk_schema_version VALUES(1,CAST(strftime('%s','now') AS INTEGER));
CREATE TABLE IF NOT EXISTS dk_text_inbox(event_uuid TEXT PRIMARY KEY NOT NULL,origin_device_id TEXT NOT NULL,origin_seq INTEGER NOT NULL CHECK(origin_seq>0),object_uuid TEXT NOT NULL UNIQUE,payload BLOB NOT NULL CHECK(typeof(payload)='blob' AND length(payload) BETWEEN 4 AND 1048576),UNIQUE(origin_device_id,origin_seq));
INSERT OR IGNORE INTO dk_schema_version VALUES(2,CAST(strftime('%s','now') AS INTEGER));
CREATE TABLE IF NOT EXISTS dk_text_payloads(event_uuid TEXT PRIMARY KEY NOT NULL REFERENCES dk_sync_events(event_uuid),payload BLOB NOT NULL CHECK(typeof(payload)='blob' AND length(payload) BETWEEN 4 AND 1048576));
INSERT OR IGNORE INTO dk_schema_version VALUES(3,CAST(strftime('%s','now') AS INTEGER));
CREATE TABLE IF NOT EXISTS dk_text_applied(event_uuid TEXT PRIMARY KEY NOT NULL REFERENCES dk_text_inbox(event_uuid),local_clip_id INTEGER NOT NULL UNIQUE);
INSERT OR IGNORE INTO dk_schema_version VALUES(4,CAST(strftime('%s','now') AS INTEGER));
CREATE TABLE IF NOT EXISTS dk_payload_blobs(event_uuid TEXT PRIMARY KEY NOT NULL REFERENCES dk_sync_events(event_uuid),envelope BLOB NOT NULL CHECK(typeof(envelope)='blob' AND length(envelope) BETWEEN 20 AND 16781312));
CREATE TABLE IF NOT EXISTS dk_payload_outbox(event_uuid TEXT NOT NULL REFERENCES dk_payload_blobs(event_uuid) ON DELETE CASCADE,peer_id TEXT NOT NULL REFERENCES dk_devices(device_uuid),peer_pin TEXT NOT NULL CHECK(length(peer_pin)=64),attempts INTEGER NOT NULL DEFAULT 0 CHECK(attempts BETWEEN 0 AND 10),retry_at INTEGER NOT NULL DEFAULT 0 CHECK(retry_at>=0),PRIMARY KEY(event_uuid,peer_id));
CREATE INDEX IF NOT EXISTS dk_payload_outbox_due ON dk_payload_outbox(peer_id,retry_at,event_uuid);
CREATE TRIGGER IF NOT EXISTS dk_payload_outbox_revoke AFTER UPDATE OF trust_state,public_key_fingerprint ON dk_devices WHEN NEW.trust_state<>1 OR NEW.public_key_fingerprint<>OLD.public_key_fingerprint BEGIN DELETE FROM dk_payload_outbox WHERE peer_id=OLD.device_uuid;DELETE FROM dk_payload_blobs WHERE event_uuid NOT IN(SELECT event_uuid FROM dk_payload_outbox);END;
INSERT OR IGNORE INTO dk_schema_version VALUES(5,CAST(strftime('%s','now') AS INTEGER));
CREATE TABLE IF NOT EXISTS dk_local_identity(singleton INTEGER PRIMARY KEY CHECK(singleton=1),device_uuid TEXT NOT NULL UNIQUE CHECK(length(device_uuid) BETWEEN 1 AND 128),display_name TEXT NOT NULL CHECK(length(display_name) BETWEEN 1 AND 128),created_at INTEGER NOT NULL CHECK(created_at>0));
CREATE TABLE IF NOT EXISTS dk_sync_preferences(singleton INTEGER PRIMARY KEY CHECK(singleton=1),sync_enabled INTEGER NOT NULL DEFAULT 0 CHECK(sync_enabled IN(0,1)),receive_to_clipboard INTEGER NOT NULL DEFAULT 0 CHECK(receive_to_clipboard IN(0,1)),updated_at INTEGER NOT NULL CHECK(updated_at>=0));
INSERT OR IGNORE INTO dk_sync_preferences VALUES(1,0,0,CAST(strftime('%s','now') AS INTEGER));
INSERT OR IGNORE INTO dk_schema_version VALUES(6,CAST(strftime('%s','now') AS INTEGER));
CREATE TABLE IF NOT EXISTS dk_local_certificate(singleton INTEGER PRIMARY KEY CHECK(singleton=1),device_uuid TEXT NOT NULL UNIQUE REFERENCES dk_local_identity(device_uuid),pin TEXT NOT NULL UNIQUE CHECK(length(pin)=64),created_at INTEGER NOT NULL CHECK(created_at>0));
INSERT OR IGNORE INTO dk_schema_version VALUES(7,CAST(strftime('%s','now') AS INTEGER));
CREATE TABLE IF NOT EXISTS dk_protected_text_inbox(
 event_uuid TEXT PRIMARY KEY NOT NULL,
 origin_device_id TEXT NOT NULL REFERENCES dk_devices(device_uuid),
 origin_seq INTEGER NOT NULL CHECK(origin_seq>0),
 object_uuid TEXT NOT NULL UNIQUE,
 peer_pin TEXT NOT NULL CHECK(length(peer_pin)=64),
 envelope BLOB NOT NULL CHECK(typeof(envelope)='blob' AND length(envelope) BETWEEN 1 AND 1053184),
 UNIQUE(origin_device_id,origin_seq)
);
CREATE TRIGGER IF NOT EXISTS dk_protected_text_revoke
AFTER UPDATE OF trust_state,public_key_fingerprint ON dk_devices
WHEN NEW.trust_state<>1 OR NEW.public_key_fingerprint<>OLD.public_key_fingerprint
BEGIN
 DELETE FROM dk_protected_text_inbox WHERE origin_device_id=OLD.device_uuid;
END;
INSERT OR IGNORE INTO dk_schema_version VALUES(8,CAST(strftime('%s','now') AS INTEGER));
COMMIT;
)SQL";
        if(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)!=SQLITE_OK){
            sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);
            throw std::runtime_error("Payload store schema migration failed");
        }
    }
    void validateSchema(std::int64_t expectedVersion,bool requireIdentity) {
        if(scalar(db_,"SELECT coalesce(max(version),0) FROM dk_schema_version")!=expectedVersion)
            throw std::runtime_error("Unsupported payload store schema version");
        sqlite3_stmt* raw=nullptr;
        const char* shape="SELECT b.envelope,o.event_uuid,o.peer_id,o.peer_pin,o.attempts,o.retry_at FROM dk_payload_blobs b LEFT JOIN dk_payload_outbox o ON o.event_uuid=b.event_uuid LIMIT 0";
        if(sqlite3_prepare_v2(db_,shape,-1,&raw,nullptr)!=SQLITE_OK)
            throw std::runtime_error("Unsupported payload store schema shape");
        sqlite3_finalize(raw);
        raw=nullptr;
        if(sqlite3_prepare_v2(db_,"PRAGMA table_info(dk_payload_outbox)",-1,&raw,nullptr)!=SQLITE_OK)
            throw std::runtime_error("Unsupported payload store schema shape");
        int eventPk=0,peerPk=0;bool legacyEnvelopeColumn=false;
        while(sqlite3_step(raw)==SQLITE_ROW){
            const auto* name=sqlite3_column_text(raw,1);
            if(!name)continue;
            const std::string column(reinterpret_cast<const char*>(name));
            const int pk=sqlite3_column_int(raw,5);
            if(column=="event_uuid")eventPk=pk;
            else if(column=="peer_id")peerPk=pk;
            else if(column=="envelope")legacyEnvelopeColumn=true;
        }
        sqlite3_finalize(raw);
        if(eventPk!=1||peerPk!=2||legacyEnvelopeColumn)
            throw std::runtime_error("Unsupported single-peer payload schema");
        if(requireIdentity){
            if(sqlite3_prepare_v2(db_,"SELECT device_uuid,display_name FROM dk_local_identity LIMIT 0",-1,&raw,nullptr)!=SQLITE_OK)
                throw std::runtime_error("Unsupported local identity schema");
            sqlite3_finalize(raw);raw=nullptr;
            if(sqlite3_prepare_v2(db_,"SELECT sync_enabled,receive_to_clipboard FROM dk_sync_preferences LIMIT 0",-1,&raw,nullptr)!=SQLITE_OK)
                throw std::runtime_error("Unsupported sync preference schema");
            sqlite3_finalize(raw);raw=nullptr;
            if(scalar(db_,"SELECT count(*) FROM dk_sync_preferences WHERE singleton=1")!=1)
                throw std::runtime_error("Missing sync preferences");
        }
        if(sqlite3_prepare_v2(db_,"PRAGMA quick_check",-1,&raw,nullptr)!=SQLITE_OK)
            throw std::runtime_error("Payload store integrity check failed");
        bool ok=false;
        if(sqlite3_step(raw)==SQLITE_ROW){
            const auto* p=sqlite3_column_text(raw,0);
            ok=p&&std::string(reinterpret_cast<const char*>(p))=="ok";
        }
        sqlite3_finalize(raw);
        if(!ok||scalar(db_,"SELECT count(*) FROM pragma_foreign_key_check")!=0)
            throw std::runtime_error("Payload store integrity check failed");
    }
    void validateCertificateSchema(std::int64_t version) {
        validateSchema(version,true);
        sqlite3_stmt* raw=nullptr;
        if(sqlite3_prepare_v2(db_,"SELECT device_uuid,pin FROM dk_local_certificate LIMIT 0",-1,&raw,nullptr)!=SQLITE_OK)
            throw std::runtime_error("Unsupported local certificate schema");
        sqlite3_finalize(raw);
    }
    void validate(std::int64_t version) {
        validateCertificateSchema(version);
        sqlite3_stmt* raw=nullptr;
        if(sqlite3_prepare_v2(db_,"SELECT event_uuid,origin_device_id,origin_seq,object_uuid,peer_pin,envelope FROM dk_protected_text_inbox LIMIT 0",-1,&raw,nullptr)!=SQLITE_OK)
            throw std::runtime_error("Unsupported protected text inbox schema");
        sqlite3_finalize(raw);
    }
    void upgradeRichInbox() {
        static constexpr char sql[]=R"SQL(BEGIN IMMEDIATE;
DROP TRIGGER IF EXISTS dk_protected_text_revoke;
ALTER TABLE dk_protected_text_inbox RENAME TO dk_protected_text_inbox_v8;
CREATE TABLE dk_protected_text_inbox(
 event_uuid TEXT PRIMARY KEY NOT NULL,
 origin_device_id TEXT NOT NULL REFERENCES dk_devices(device_uuid),
 origin_seq INTEGER NOT NULL CHECK(origin_seq>0),
 object_uuid TEXT NOT NULL UNIQUE,
 peer_pin TEXT NOT NULL CHECK(length(peer_pin)=64),
 envelope BLOB NOT NULL CHECK(typeof(envelope)='blob' AND length(envelope) BETWEEN 1 AND 16781312),
 UNIQUE(origin_device_id,origin_seq)
);
INSERT INTO dk_protected_text_inbox SELECT event_uuid,origin_device_id,origin_seq,object_uuid,peer_pin,envelope FROM dk_protected_text_inbox_v8;
DROP TABLE dk_protected_text_inbox_v8;
CREATE TRIGGER dk_protected_text_revoke
AFTER UPDATE OF trust_state,public_key_fingerprint ON dk_devices
WHEN NEW.trust_state<>1 OR NEW.public_key_fingerprint<>OLD.public_key_fingerprint
BEGIN
 DELETE FROM dk_protected_text_inbox WHERE origin_device_id=OLD.device_uuid;
END;
INSERT INTO dk_schema_version VALUES(9,CAST(strftime('%s','now') AS INTEGER));
COMMIT;)SQL";
        if(sqlite3_exec(db_,sql,nullptr,nullptr,nullptr)!=SQLITE_OK){
            sqlite3_exec(db_,"ROLLBACK",nullptr,nullptr,nullptr);
            throw std::runtime_error("Protected inbox migration v9 failed");
        }
    }
    void upgradeAutoScope() {
        static constexpr char sql[]=R"SQL(BEGIN IMMEDIATE;
CREATE TABLE dk_auto_payload_events(event_uuid TEXT PRIMARY KEY NOT NULL REFERENCES dk_sync_events(event_uuid) ON DELETE CASCADE);
INSERT INTO dk_schema_version VALUES(10,CAST(strftime('%s','now') AS INTEGER));
COMMIT;)SQL";
        if(sqlite3_exec(db_,sql,nullptr,nullptr,nullptr)!=SQLITE_OK){
            sqlite3_exec(db_,"ROLLBACK",nullptr,nullptr,nullptr);
            throw std::runtime_error("Automatic scope migration v10 failed");
        }
    }
    void validateAutoScope(){
        validate(10);
        sqlite3_stmt* raw=nullptr;
        if(sqlite3_prepare_v2(db_,"SELECT event_uuid FROM dk_auto_payload_events LIMIT 0",-1,&raw,nullptr)!=SQLITE_OK)
            throw std::runtime_error("Unsupported automatic scope schema");
        sqlite3_finalize(raw);
    }
public:
    static std::optional<std::wstring> defaultPath() {
        PWSTR raw=nullptr;
        if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_CREATE,nullptr,&raw))||!raw)return {};
        std::wstring base(raw);CoTaskMemFree(raw);
        if(base.empty()||base.size()>30000)return {};
        const DWORD baseAttr=GetFileAttributesW(base.c_str());
        if(baseAttr==INVALID_FILE_ATTRIBUTES||!(baseAttr&FILE_ATTRIBUTE_DIRECTORY)||(baseAttr&FILE_ATTRIBUTE_REPARSE_POINT))return {};
        const auto app=base+L"\\Daste",dir=app+L"\\Sync";
        if(!CreateDirectoryW(app.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return {};
        if(!directorySafe(app))return {};
        if(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return {};
        if(!directorySafe(dir))return {};
        wchar_t volume[MAX_PATH]{};
        if(!GetVolumePathNameW(dir.c_str(),volume,MAX_PATH))return {};
        const UINT drive=GetDriveTypeW(volume);
        if(drive!=DRIVE_FIXED&&drive!=DRIVE_RAMDISK)return {};
        return dir+L"\\sync.db";
    }
    explicit PayloadStore(const std::wstring& path,const std::wstring& historyDatabasePath):path_(fullPath(path)) {
        if(path_.empty()||historyDatabasePath.empty()||samePath(path_,historyDatabasePath))
            throw std::invalid_argument("Payload store must be separate from history database");
        const DWORD attr=GetFileAttributesW(path_.c_str());
        if(attr!=INVALID_FILE_ATTRIBUTES&&(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))
            throw std::invalid_argument("Unsafe payload store path");
        const auto separator=path_.find_last_of(L"\\/");
        if(separator==std::wstring::npos||!directorySafe(path_.substr(0,separator)))
            throw std::invalid_argument("Payload store parent directory is unsafe");
        wchar_t volume[MAX_PATH]{};
        if(!GetVolumePathNameW(path_.substr(0,separator).c_str(),volume,MAX_PATH))throw std::runtime_error("Payload store volume unavailable");
        const UINT drive=GetDriveTypeW(volume);
        if(drive!=DRIVE_FIXED&&drive!=DRIVE_RAMDISK)throw std::runtime_error("Payload store requires a local fixed volume");
        const auto encoded=utf8(path_);
        const int rc=sqlite3_open_v2(encoded.c_str(),&db_,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_FULLMUTEX,nullptr);
        if(rc!=SQLITE_OK){if(db_)sqlite3_close_v2(db_);db_=nullptr;throw std::runtime_error("Could not open payload store");}
        try{
            sqlite3_busy_timeout(db_,5000);
            exec(db_,"PRAGMA foreign_keys=ON;PRAGMA journal_mode=WAL;PRAGMA synchronous=FULL;PRAGMA secure_delete=ON;PRAGMA trusted_schema=OFF;PRAGMA temp_store=MEMORY;");
            if(!schemaExists(db_)){
                if(scalar(db_,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'")!=0)
                    throw std::runtime_error("Refusing to initialize an unknown database");
                applySchema(db_);
            }else{
                const auto version=scalar(db_,"SELECT coalesce(max(version),0) FROM dk_schema_version");
                if(version>10)throw std::runtime_error("Newer payload store schema is unsupported");
                if(version==0&&scalar(db_,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'")>1)
                    throw std::runtime_error("Refusing to migrate an unversioned database");
                if(version==5)validateSchema(5,false);
                else if(version==6)validateSchema(6,true);
                else if(version==7)validateCertificateSchema(7);
                else if(version==8||version==9)validate(version);
                else if(version==10)validateAutoScope();
                if(version<8)applySchema(db_);
            }
            if(scalar(db_,"SELECT max(version) FROM dk_schema_version")==8){validate(8);upgradeRichInbox();}
            if(scalar(db_,"SELECT max(version) FROM dk_schema_version")==9){validate(9);upgradeAutoScope();}
            validateAutoScope();
        }catch(...){sqlite3_close_v2(db_);db_=nullptr;throw;}
    }
    PayloadStore(const PayloadStore&)=delete;
    PayloadStore& operator=(const PayloadStore&)=delete;
    ~PayloadStore(){
        if(db_){
            sqlite3_wal_checkpoint_v2(db_,nullptr,SQLITE_CHECKPOINT_PASSIVE,nullptr,nullptr);
            sqlite3_close_v2(db_);
        }
    }
    sqlite3* database()const noexcept{return db_;}
    const std::wstring& path()const noexcept{return path_;}
};
}
