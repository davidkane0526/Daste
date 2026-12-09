#pragma once

#include "DasteStore.h"
#include "LegacyImportScan.h"

namespace dk::standalone {

struct DittoImportResult {
    std::int64_t clips=0, boards=0, previouslyImported=0;
};
struct DittoArchive {std::string path,sourceKey;};

// The caller supplies a read-only snapshot and a stable identifier for its original
// database. Source archive and destination backup are created before inserting rows.
class DittoHistoryImport {
    using Statement=DasteStore::Statement;
    static bool prepare(sqlite3* db,const char* sql,Statement& statement) noexcept {
        return DasteStore::prepare(db,sql,statement);
    }
    static void reset(Statement& statement) noexcept {
        sqlite3_reset(statement.value);sqlite3_clear_bindings(statement.value);
    }
    static std::string_view text(sqlite3_stmt* row,int column) noexcept {
        const auto* value=reinterpret_cast<const char*>(sqlite3_column_text(row,column));
        return value?std::string_view(value,sqlite3_column_bytes(row,column)):std::string_view{};
    }
    static void bind(sqlite3_stmt* statement,int index,std::string_view value) noexcept {
        sqlite3_bind_text(statement,index,value.empty()?"":value.data(),static_cast<int>(value.size()),SQLITE_TRANSIENT);
    }
    static std::optional<ClipboardPayload> readPayload(Statement& formats,std::int64_t clip) {
        reset(formats);sqlite3_bind_int64(formats.value,1,clip);
        ClipboardPayload payload;
        int status=SQLITE_OK;
        while((status=sqlite3_step(formats.value))==SQLITE_ROW){
            const auto format=legacyImportFormat(text(formats.value,0));
            const auto* bytes=static_cast<const std::uint8_t*>(sqlite3_column_blob(formats.value,1));
            const int count=sqlite3_column_bytes(formats.value,1);
            if(!format||sqlite3_column_type(formats.value,1)!=SQLITE_BLOB||count<=0||
               (*format==ClipboardFormatId::windowsLocale&&count!=4)||
               payload.addCopy(*format,bytes,static_cast<std::size_t>(count))!=ClipboardPayloadStatus::ok)return {};
        }
        if(status!=SQLITE_DONE||payload.empty()||
           (payload.formatCount()==1&&payload.contains(ClipboardFormatId::windowsLocale)))return {};
        return payload;
    }
public:
    static std::optional<DittoImportResult> apply(DasteStore& destination,std::string_view destinationPath,
                                                 std::string_view snapshot,std::string_view sourceKey,
                                                 const std::atomic_bool* stop=nullptr) {
        const auto stopped=[stop]{return stop&&stop->load();};
        if(sourceKey.empty()||sourceKey.size()>4096||stopped())return {};
        const auto assessment=inspectLegacyHistory(snapshot,stop);
        if(!assessment||assessment->unsupportedClips)return {};
        sqlite3* raw=nullptr;
        const std::string path(snapshot);
        const auto opened=sqlite3_open_v2(path.c_str(),&raw,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);
        std::unique_ptr<sqlite3,decltype(&sqlite3_close)> source(raw,sqlite3_close);
        if(opened!=SQLITE_OK||
           sqlite3_exec(source.get(),"PRAGMA trusted_schema=OFF; PRAGMA query_only=ON; BEGIN",
                        nullptr,nullptr,nullptr)!=SQLITE_OK)return {};

        std::lock_guard lock(destination.mutex_);
        auto* db=destination.db_;
        if(!db||stopped()||!destination.backupHistory(destinationPath,"ditto-import")||!destination.exec("BEGIN IMMEDIATE"))return {};
        struct Transaction {
            sqlite3* database;
            bool committed=false;
            ~Transaction(){if(!committed)sqlite3_exec(database,"ROLLBACK",nullptr,nullptr,nullptr);}
        } transaction{db};
        if(!destination.exec(
               "CREATE TABLE IF NOT EXISTS ditto_import_ids("
               "source_key TEXT NOT NULL,legacy_id INTEGER NOT NULL,new_id INTEGER NOT NULL,kind INTEGER NOT NULL,"
               "PRIMARY KEY(source_key,legacy_id)) WITHOUT ROWID;"))return {};
        Statement version;
        if(!prepare(db,"PRAGMA user_version",version)||sqlite3_step(version.value)!=SQLITE_ROW)return {};
        const auto current=sqlite3_column_int(version.value,0);
        reset(version);
        if(current<3&&!destination.exec("PRAGMA user_version=3;"))return {};
        Statement records,formats,lookup,remember,addBoard,member;
        if(!prepare(source.get(),
             "SELECT lID,coalesce(mText,''),coalesce(lDate,0),bIsGroup,coalesce(lParentID,0),"
             " coalesce(lDontAutoDelete,0)>0,coalesce(stickyClipOrder,-2147483647)>-2147483647"
             " OR coalesce(stickyClipGroupOrder,-2147483647)>-2147483647"
             " FROM Main ORDER BY bIsGroup<>0 DESC,lID",records)||
           !prepare(source.get(),"SELECT strClipBoardFormat,ooData FROM Data WHERE lParentID=?1 ORDER BY lID",formats)||
           !prepare(db,"SELECT new_id,kind FROM ditto_import_ids WHERE source_key=?1 AND legacy_id=?2",lookup)||
           !prepare(db,"INSERT INTO ditto_import_ids VALUES(?1,?2,?3,?4)",remember)||
           !prepare(db,"INSERT INTO boards(name) VALUES(?1)",addBoard)||
           !prepare(db,"INSERT INTO board_clips VALUES(?1,?2)",member))return {};
        const auto seek=[&](std::int64_t legacy){
            reset(lookup);bind(lookup.value,1,sourceKey);sqlite3_bind_int64(lookup.value,2,legacy);
            return sqlite3_step(lookup.value);
        };
        DittoImportResult result;
        int status=SQLITE_OK;
        while((status=sqlite3_step(records.value))==SQLITE_ROW){
            if(stopped())return {};
            const auto legacy=sqlite3_column_int64(records.value,0);
            const bool board=sqlite3_column_int(records.value,3)!=0;
            const auto parent=sqlite3_column_int64(records.value,4);
            if(legacy<=0||(board&&parent>0))return {};
            const auto matched=seek(legacy);
            if(matched==SQLITE_ROW){
                if(sqlite3_column_int(lookup.value,1)!=static_cast<int>(board))return {};
                ++result.previouslyImported;continue;
            }
            if(matched!=SQLITE_DONE)return {};
            std::int64_t id=0;
            if(board){
                const auto name=text(records.value,1);
                if(name.empty()||name.size()>320||name.find('\0')!=name.npos)return {};
                reset(addBoard);bind(addBoard.value,1,name);
                if(sqlite3_step(addBoard.value)!=SQLITE_DONE)return {};
                id=sqlite3_last_insert_rowid(db);++result.boards;
            }else{
                const auto payload=readPayload(formats,legacy);
                if(!payload)return {};
                const auto encoded=sync::encodeClip(*payload);
                const auto timestamp=sqlite3_column_int64(records.value,2);
                if(!encoded||timestamp<0||timestamp>INT64_MAX/1000)return {};
                auto preview=text(records.value,1);
                if(preview.size()>4096||preview.find('\0')!=preview.npos)return {};
                std::string fallback;
                if(preview.empty()){fallback=DasteStore::previewOf(*payload);preview=fallback;}
                const auto inserted=destination.insertEncoded(timestamp*1000,preview,{},*encoded,
                    sqlite3_column_int(records.value,6)!=0,sqlite3_column_int(records.value,5)!=0);
                if(!inserted)return {};
                id=*inserted;++result.clips;
                if(parent>0){
                    if(seek(parent)!=SQLITE_ROW||sqlite3_column_int(lookup.value,1)!=1)return {};
                    reset(member);sqlite3_bind_int64(member.value,1,sqlite3_column_int64(lookup.value,0));
                    sqlite3_bind_int64(member.value,2,id);
                    if(sqlite3_step(member.value)!=SQLITE_DONE)return {};
                }
            }
            reset(remember);bind(remember.value,1,sourceKey);
            sqlite3_bind_int64(remember.value,2,legacy);sqlite3_bind_int64(remember.value,3,id);
            sqlite3_bind_int(remember.value,4,board);
            if(sqlite3_step(remember.value)!=SQLITE_DONE)return {};
        }
        if(status!=SQLITE_DONE||stopped()||!destination.exec("COMMIT"))return {};
        transaction.committed=true;return result;
    }
};

}
