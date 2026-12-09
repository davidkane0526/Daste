#pragma once

#include "DasteStore.h"
#include "../Adapters/RichHistoryPolicy.h"
#include "../Adapters/SqliteWrite.h"
#include "../Services/SyncWorkerPorts.h"
#include "../Sync/PayloadProtector.h"

namespace dk::standalone {

// Called only under the sidecar's current peer-trust transaction. Receipt
// creation shares the clip transaction. This path never submits a capture
// event, touches the Windows clipboard, or calls back into the sidecar.
class StandaloneSyncHistory {
    DasteStore& store_;
    std::string_view path_;
    const sync::PayloadProtector& protector_;
    static void text(sqlite3_stmt* statement,int index,const std::string& value){
        sqlite_write::require(sqlite3_bind_text(statement,index,value.data(),
            static_cast<int>(value.size()),SQLITE_TRANSIENT)==SQLITE_OK);
    }
public:
    StandaloneSyncHistory(DasteStore& store,std::string_view path,const sync::PayloadProtector& protector)
        :store_(store),path_(path),protector_(protector){}

    sync::ReceiveCommit apply(const sync::wire::Message& message,const core::DeviceIdentity& peer,
                               sync::wire::Protocol protocol,bool approved,const sync::PngDecodeCheck& decodePng={}) {
        using namespace sync;
        using namespace sqlite_write;
        using Result=ReceiveCommit;
        if(!approved||!core::validIdentity(peer)||message.origin!=peer.id||!wire::isCreate(message.kind,protocol))return Result::rejected;
        try{
            const auto envelope=wire::encode(message,protocol);
            if(!envelope||message.seq>static_cast<std::uint64_t>(INT64_MAX))return Result::rejected;
            ClipboardPayload payload;
            if(protocol==wire::Protocol::PayloadV2){
                auto rich=decodeClip(message.data);
                if(!rich||!safeHistoryPayload(*rich,decodePng))return Result::rejected;
                payload=std::move(*rich);
            }else{
                if(!core::validText(message.data)||
                   payload.addCopy(ClipboardFormatId::unicodeText,message.data.data(),message.data.size())!=ClipboardPayloadStatus::ok)
                    return Result::rejected;
            }
            const auto stored=encodeClip(payload);
            const auto protectedEnvelope=protector_.protect(*envelope);
            constexpr auto quotaBytes=64u*1024u*1024u;
            if(!stored||!protectedEnvelope||protectedEnvelope->empty()||protectedEnvelope->size()>quotaBytes)return Result::rejected;

            std::lock_guard lock(store_.mutex_);
            auto* db=store_.db_;
            if(!db||!sqlite3_get_autocommit(db))return Result::rejected;
            auto version=prepare(db,"PRAGMA user_version");
            require(sqlite3_step(version.get())==SQLITE_ROW);
            const bool newSchema=sqlite3_column_int(version.get(),0)<4;
            version.reset();
            if(newSchema&&!store_.backupHistory(path_,"sync"))return Result::rejected;
            if(!store_.exec("PRAGMA synchronous=FULL; BEGIN IMMEDIATE"))return Result::rejected;
            struct Transaction {
                sqlite3* db;
                bool committed=false;
                ~Transaction(){if(!committed)sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);}
            } transaction{db};
            if(newSchema&&!store_.exec(
              "CREATE TABLE IF NOT EXISTS sync_receipts("
              " event_id TEXT PRIMARY KEY NOT NULL,object_id TEXT NOT NULL UNIQUE,"
              " origin TEXT NOT NULL,seq INTEGER NOT NULL,peer_pin TEXT NOT NULL,"
              " protocol INTEGER NOT NULL,clip_id INTEGER NOT NULL,envelope BLOB NOT NULL,"
              " UNIQUE(origin,seq));PRAGMA user_version=4;"))return Result::rejected;
            auto existing=prepare(db,"SELECT envelope FROM sync_receipts WHERE event_id=?1 AND object_id=?2"
                " AND origin=?3 AND seq=?4 AND peer_pin=?5 AND protocol=?6");
            const auto bindIdentity=[&](sqlite3_stmt* s){
                text(s,1,message.event);text(s,2,message.object);text(s,3,message.origin);
                integer(s,4,static_cast<std::int64_t>(message.seq));text(s,5,peer.pin);
                integer(s,6,static_cast<std::int64_t>(protocol));
            };
            bindIdentity(existing.get());
            const int found=sqlite3_step(existing.get());
            if(found==SQLITE_ROW){
                const auto size=sqlite3_column_bytes(existing.get(),0);
                const auto* bytes=static_cast<const std::uint8_t*>(sqlite3_column_blob(existing.get(),0));
                if(!bytes||size<=0||static_cast<unsigned>(size)>quotaBytes)return Result::rejected;
                const auto unprotected=protector_.unprotect(std::vector<std::uint8_t>(bytes,bytes+size));
                if(!unprotected||*unprotected!=*envelope)return Result::rejected;
                existing.reset();
                transaction.committed=store_.exec("COMMIT");
                return transaction.committed?Result::replay:Result::rejected;
            }
            if(found!=SQLITE_DONE)return Result::rejected;
            existing.reset();
            auto quota=prepare(db,"SELECT count(*),coalesce(sum(length(envelope)),0) FROM sync_receipts");
            if(sqlite3_step(quota.get())!=SQLITE_ROW||sqlite3_column_int64(quota.get(),0)>=4096||
               sqlite3_column_int64(quota.get(),1)>static_cast<std::int64_t>(quotaBytes-protectedEnvelope->size()))
                return Result::rejected;
            quota.reset();
            const auto clip=store_.insertEncoded(DasteStore::nowMs(),DasteStore::previewOf(payload),"Synced",*stored);
            if(!clip)return Result::rejected;
            auto insert=prepare(db,"INSERT INTO sync_receipts(event_id,object_id,origin,seq,peer_pin,protocol,clip_id,envelope)"
                " VALUES(?1,?2,?3,?4,?5,?6,?7,?8)");
            bindIdentity(insert.get());integer(insert.get(),7,*clip);
            require(sqlite3_bind_blob(insert.get(),8,protectedEnvelope->data(),
                static_cast<int>(protectedEnvelope->size()),SQLITE_TRANSIENT)==SQLITE_OK);
            changed(db,insert.get(),1);insert.reset();
            transaction.committed=store_.exec("COMMIT");
            return transaction.committed?Result::applied:Result::rejected;
        }catch(...){return Result::rejected;}
    }
};

}
