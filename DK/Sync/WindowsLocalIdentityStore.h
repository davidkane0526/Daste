#pragma once
#ifndef _WIN32
#error Windows local identity storage is Windows-only
#endif
#include "../Core/DeviceIdentity.h"
#include <windows.h>
#include <bcrypt.h>
// SQLite API is provided by Ditto's PCH in the application; standalone tests include sqlite3.h first.
#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#pragma comment(lib,"bcrypt.lib")

namespace dk::sync::win {
struct LocalDeviceIdentity {
    std::string id;
    std::string displayName;
};
struct SyncPreferences {
    bool enabled=false;
    bool receiveToClipboard=false;
};

// Worker-owned access to the v6 sidecar identity and consent rows.
// Device IDs are random, stable installation identifiers; certificate pins
// are enrolled separately and remain mandatory for network authentication.
class LocalIdentityStore {
    sqlite3* db_=nullptr;
    struct Statement {
        sqlite3_stmt* value=nullptr;
        ~Statement(){if(value)sqlite3_finalize(value);}
        Statement(const Statement&)=delete;
        Statement& operator=(const Statement&)=delete;
        Statement()=default;
        Statement(Statement&& other)noexcept:value(std::exchange(other.value,nullptr)){}
        Statement& operator=(Statement&& other)noexcept{
            if(this!=&other){if(value)sqlite3_finalize(value);value=std::exchange(other.value,nullptr);}
            return *this;
        }
    };
    static void check(int rc) {
        if(rc!=SQLITE_OK)throw std::runtime_error("Local identity SQLite error");
    }
    static Statement prepare(sqlite3* db,const char* sql) {
        Statement s;
        check(sqlite3_prepare_v2(db,sql,-1,&s.value,nullptr));
        return s;
    }
    static bool stepRow(Statement& s) {
        const int rc=sqlite3_step(s.value);
        if(rc==SQLITE_ROW)return true;
        if(rc==SQLITE_DONE)return false;
        throw std::runtime_error("Local identity SQLite query failed");
    }
    static void bindInt(Statement& s,int index,int value) {
        check(sqlite3_bind_int(s.value,index,value));
    }
    static void bindText(Statement& s,int index,const std::string& value) {
        check(sqlite3_bind_text(s.value,index,value.data(),static_cast<int>(value.size()),SQLITE_TRANSIENT));
    }
    static std::string columnText(Statement& s,int column) {
        const auto* p=sqlite3_column_text(s.value,column);
        const int n=sqlite3_column_bytes(s.value,column);
        if(!p||n<=0||n>128)throw std::runtime_error("Invalid persisted local identity");
        return {reinterpret_cast<const char*>(p),static_cast<std::size_t>(n)};
    }
    struct Transaction {
        sqlite3* db;
        bool committed=false;
        explicit Transaction(sqlite3* value):db(value) {
            check(sqlite3_exec(db,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr));
        }
        ~Transaction(){if(!committed)sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);}
        void commit(){check(sqlite3_exec(db,"COMMIT",nullptr,nullptr,nullptr));committed=true;}
    };
    static std::string generateId() {
        std::array<std::uint8_t,16> bytes{};
        if(BCryptGenRandom(nullptr,bytes.data(),static_cast<ULONG>(bytes.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)
            throw std::runtime_error("Could not generate local device identity");
        bytes[6]=static_cast<std::uint8_t>((bytes[6]&0x0f)|0x40);
        bytes[8]=static_cast<std::uint8_t>((bytes[8]&0x3f)|0x80);
        static constexpr char hex[]="0123456789abcdef";
        std::string id;id.reserve(bytes.size()*2);
        for(const auto b:bytes){id.push_back(hex[b>>4]);id.push_back(hex[b&0x0f]);}
        return id;
    }
public:
    explicit LocalIdentityStore(sqlite3* db):db_(db) {
        if(!db_||!sqlite3_get_autocommit(db_))throw std::invalid_argument("Expected idle sync sidecar");
        auto version=prepare(db_,"SELECT coalesce(max(version),0) FROM dk_schema_version");
        if(!stepRow(version)||sqlite3_column_int(version.value,0)!=10)
            throw std::invalid_argument("Sync sidecar schema v10 required");
        auto shape=prepare(db_,"SELECT device_uuid,display_name FROM dk_local_identity LIMIT 0");
        auto prefs=prepare(db_,"SELECT sync_enabled,receive_to_clipboard FROM dk_sync_preferences LIMIT 0");
    }

    LocalDeviceIdentity loadOrCreate(const std::string& defaultName="Windows PC") {
        if(!core::validDeviceName(defaultName))throw std::invalid_argument("Invalid default device name");
        Transaction tx(db_);
        std::optional<LocalDeviceIdentity> existing;
        {
            auto query=prepare(db_,"SELECT device_uuid,display_name FROM dk_local_identity WHERE singleton=1");
            if(stepRow(query)) {
                existing=LocalDeviceIdentity{columnText(query,0),columnText(query,1)};
                if(!core::validWireId(existing->id)||!core::validDeviceName(existing->displayName))
                    throw std::runtime_error("Persisted local identity is invalid");
            }
        }
        if(existing){tx.commit();return *existing;}
        const auto id=generateId();
        auto insert=prepare(db_,"INSERT INTO dk_local_identity(singleton,device_uuid,display_name,created_at) VALUES(1,?1,?2,CAST(strftime('%s','now') AS INTEGER))");
        bindText(insert,1,id);bindText(insert,2,defaultName);
        if(sqlite3_step(insert.value)!=SQLITE_DONE)throw std::runtime_error("Could not persist local identity");
        tx.commit();return {id,defaultName};
    }

    bool rename(const std::string& name) {
        if(!core::validDeviceName(name))return false;
        Transaction tx(db_);
        auto update=prepare(db_,"UPDATE dk_local_identity SET display_name=?1 WHERE singleton=1");
        bindText(update,1,name);
        if(sqlite3_step(update.value)!=SQLITE_DONE)throw std::runtime_error("Could not rename local device");
        const bool changed=sqlite3_changes(db_)==1;
        if(!changed)return false;
        tx.commit();return true;
    }

    SyncPreferences preferences() {
        auto query=prepare(db_,"SELECT sync_enabled,receive_to_clipboard FROM dk_sync_preferences WHERE singleton=1");
        if(!stepRow(query))throw std::runtime_error("Missing sync preferences");
        const int enabled=sqlite3_column_int(query.value,0);
        const int receive=sqlite3_column_int(query.value,1);
        if((enabled!=0&&enabled!=1)||(receive!=0&&receive!=1))
            throw std::runtime_error("Invalid persisted sync preferences");
        return {enabled==1,receive==1};
    }

    // Enabling either behavior requires an explicit user-confirmation signal.
    // Disabling is always allowed. This class never starts networking itself.
    bool setSyncEnabled(bool enabled,bool explicitlyConfirmed) {
        if(enabled&&!explicitlyConfirmed)return false;
        Transaction tx(db_);
        auto update=prepare(db_,"UPDATE dk_sync_preferences SET sync_enabled=?1,receive_to_clipboard=CASE WHEN ?1=0 THEN 0 ELSE receive_to_clipboard END,updated_at=CAST(strftime('%s','now') AS INTEGER) WHERE singleton=1");
        bindInt(update,1,enabled?1:0);
        if(sqlite3_step(update.value)!=SQLITE_DONE)throw std::runtime_error("Could not update sync preference");
        if(sqlite3_changes(db_)!=1)return false;
        tx.commit();return true;
    }

    bool setReceiveToClipboard(bool enabled,bool explicitlyConfirmed) {
        if(enabled&&!explicitlyConfirmed)return false;
        Transaction tx(db_);
        {
            auto current=prepare(db_,"SELECT sync_enabled FROM dk_sync_preferences WHERE singleton=1");
            if(!stepRow(current)||sqlite3_column_int(current.value,0)!=1)return false;
        }
        auto update=prepare(db_,"UPDATE dk_sync_preferences SET receive_to_clipboard=?1,updated_at=CAST(strftime('%s','now') AS INTEGER) WHERE singleton=1");
        bindInt(update,1,enabled?1:0);
        if(sqlite3_step(update.value)!=SQLITE_DONE)throw std::runtime_error("Could not update receive preference");
        if(sqlite3_changes(db_)!=1)return false;
        tx.commit();return true;
    }
};
}
