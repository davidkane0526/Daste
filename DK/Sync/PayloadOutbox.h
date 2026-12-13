#pragma once
#include "ClipPayload.h"
#include "PayloadProtector.h"
#include "../Core/DeviceIdentity.h"
#if __has_include("../../src/sqlite/sqlite3mc_amalgamation.h")
#include "../../src/sqlite/sqlite3mc_amalgamation.h"
#else
#include <sqlite3.h>
#endif
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace dk::sync {
enum class PayloadQueueScope { manual, automatic };
struct PayloadQueueRequest {
    std::string event, origin, object;
    core::DeviceIdentity peer; // compatibility wrapper for one-peer callers
    bool explicitlyApproved = false;
    bool privacyAllowed = false;
    bool locallyOriginated = false;
    std::int64_t localClipId = 0;
};
struct QueuedPayload {
    std::string event, origin, object;
    std::int64_t sequence = 0;
    std::vector<std::uint8_t> envelope;
    std::int64_t localClipId=0;
};
struct PayloadReceipt {
    std::string event, origin, object;
    std::int64_t sequence = 0;
    bool applied = false;
};
class PayloadOutbox {
    sqlite3* db_;
    const PayloadProtector& protector_;
    struct Finalize { void operator()(sqlite3_stmt* s) const noexcept { sqlite3_finalize(s); } };
    using Stmt = std::unique_ptr<sqlite3_stmt, Finalize>;
    static void check(int rc) { if (rc != SQLITE_OK) throw std::runtime_error("Payload outbox SQLite error"); }
    void exec(const char* sql) { check(sqlite3_exec(db_,sql,nullptr,nullptr,nullptr)); }
    Stmt prepare(const char* sql) {
        sqlite3_stmt* raw=nullptr; const int rc=sqlite3_prepare_v2(db_,sql,-1,&raw,nullptr);
        Stmt s(raw); check(rc); return s;
    }
    static void bind(Stmt& s,int i,const std::string& v) {
        check(sqlite3_bind_text(s.get(),i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT));
    }
    static void bind(Stmt& s,int i,std::int64_t v) { check(sqlite3_bind_int64(s.get(),i,v)); }
    static bool row(Stmt& s) {
        const int rc=sqlite3_step(s.get());
        if(rc==SQLITE_ROW)return true;
        if(rc==SQLITE_DONE)return false;
        throw std::runtime_error("Payload outbox step failed");
    }
    static std::string id(Stmt& s,int col) {
        const auto* p=sqlite3_column_text(s.get(),col);const int n=sqlite3_column_bytes(s.get(),col);
        if(!p||n<1||n>128)throw std::runtime_error("Invalid stored identity");
        std::string v(reinterpret_cast<const char*>(p),static_cast<std::size_t>(n));
        if(!core::validWireId(v))throw std::runtime_error("Invalid stored identity");
        return v;
    }
    struct Tx {
        PayloadOutbox& o;bool done=false;
        explicit Tx(PayloadOutbox& v):o(v){o.exec("BEGIN IMMEDIATE");}
        ~Tx(){if(!done)sqlite3_exec(o.db_,"ROLLBACK",nullptr,nullptr,nullptr);}
        void commit(){o.exec("COMMIT");done=true;}
    };
    bool trusted(const core::DeviceIdentity& peer) {
        auto q=prepare("SELECT 1 FROM dk_devices WHERE device_uuid=?1 AND public_key_fingerprint=?2 AND trust_state=1");
        bind(q,1,peer.id);bind(q,2,peer.pin);return row(q);
    }
    bool autoSchema(){
        auto q=prepare("SELECT 1 FROM dk_schema_version WHERE version=10");return row(q);
    }
    // Older schemas have only manual items. Never let either scope claim
    // another scope's snapshot, even if the exact event ID is supplied.
    std::string scopeFilter(PayloadQueueScope scope,const char* eventColumn){
        if(!autoSchema())return scope==PayloadQueueScope::manual?"":" AND 0";
        return std::string(scope==PayloadQueueScope::automatic?" AND EXISTS(":" AND NOT EXISTS(")+
            "SELECT 1 FROM dk_auto_payload_events a WHERE a.event_uuid="+eventColumn+")";
    }
    static bool validTime(std::int64_t now) noexcept {
        return now>=0&&now<=(std::numeric_limits<std::int64_t>::max)()-300000;
    }
public:
    static constexpr std::size_t storedPayloadLimit=payloadLimit+4096;
    static constexpr std::int64_t quotaBytes=64*1024*1024;
    static constexpr std::int64_t quotaItems=1024;
    static constexpr std::size_t peerLimit=8;
    explicit PayloadOutbox(sqlite3* db,const PayloadProtector& protector):db_(db),protector_(protector) {
        if(!db_||!sqlite3_get_autocommit(db_))throw std::invalid_argument("Expected idle database");
        exec("PRAGMA foreign_keys=ON");
        auto q=prepare("SELECT 1 FROM dk_schema_version WHERE version=5");if(!row(q))throw std::invalid_argument("Offline payload schema v5 required");
    }
    PayloadOutbox(const PayloadOutbox&)=delete;
    PayloadOutbox& operator=(const PayloadOutbox&)=delete;

    bool enqueue(const PayloadQueueRequest& r,const ClipboardPayload& payload) {
        if(!r.explicitlyApproved||!r.privacyAllowed||!r.locallyOriginated||
           !core::validIdentity(r.peer)||!core::validWireId(r.event)||
           !core::validWireId(r.origin)||!core::validWireId(r.object)||r.origin==r.peer.id||r.localClipId<=0)return false;
        return enqueueToPeers(r.event,r.origin,r.object,r.localClipId,{r.peer},payload,true,true,true);
    }

    // One event and one immutable envelope are committed once, then fanned out
    // to up to eight independently trusted/approved peers in the same transaction.
    bool enqueueToPeers(const std::string& eventId,const std::string& origin,
                        const std::string& object,std::int64_t localClipId,const std::vector<core::DeviceIdentity>& peers,
                        const ClipboardPayload& payload,bool explicitlyApproved,
                        bool privacyAllowed,bool locallyOriginated,PayloadQueueScope scope=PayloadQueueScope::manual) {
        if(!explicitlyApproved||!privacyAllowed||!locallyOriginated||
           !core::validWireId(eventId)||!core::validWireId(origin)||!core::validWireId(object)||localClipId<=0||
           peers.empty()||peers.size()>peerLimit)return false;
        for(std::size_t i=0;i<peers.size();++i) {
            if(!core::validIdentity(peers[i])||peers[i].id==origin)return false;
            for(std::size_t j=0;j<i;++j)
                if(peers[i].id==peers[j].id||peers[i].pin==peers[j].pin)return false;
        }
        auto encoded=encodeClip(payload);if(!encoded)return false;
        auto protectedEnvelope=protector_.protect(*encoded);
        if(!protectedEnvelope||protectedEnvelope->empty()||protectedEnvelope->size()>storedPayloadLimit)return false;
        Tx tx(*this);
        // Manual requests retain all-or-nothing semantics. An automatic
        // fanout must not lose eligible peers because another was revoked.
        std::vector<core::DeviceIdentity> eligible;
        for(const auto& peer:peers){
            if(trusted(peer))eligible.push_back(peer);
            else if(scope==PayloadQueueScope::manual)return false;
        }
        if(eligible.empty()||(scope==PayloadQueueScope::automatic&&!autoSchema()))return false;
        auto schema8=prepare("SELECT 1 FROM dk_schema_version WHERE version=8");
        const bool protectedInbox=row(schema8);schema8.reset();
        if(protectedInbox){
            auto inbound=prepare("SELECT 1 FROM dk_protected_text_inbox WHERE event_uuid=?1 OR object_uuid=?2 LIMIT 1");
            bind(inbound,1,eventId);bind(inbound,2,object);if(row(inbound))return false;
        }
        auto conflict=prepare("SELECT 1 FROM dk_sync_events WHERE event_uuid=?1 OR object_uuid=?2 UNION ALL SELECT 1 FROM dk_text_inbox WHERE event_uuid=?1 OR object_uuid=?2 UNION ALL SELECT 1 FROM dk_clip_metadata WHERE clip_uuid=?2 OR local_clip_id=?3 UNION ALL SELECT 1 FROM dk_tombstones WHERE delete_event_uuid=?1 OR object_uuid=?2 LIMIT 1");
        bind(conflict,1,eventId);bind(conflict,2,object);bind(conflict,3,localClipId);if(row(conflict))return false;conflict.reset();
        auto quota=prepare("SELECT count(*),coalesce(sum(length(envelope)),0) FROM dk_payload_blobs");
        if(!row(quota)||sqlite3_column_int64(quota.get(),0)>=quotaItems||
           sqlite3_column_int64(quota.get(),1)>quotaBytes-static_cast<std::int64_t>(protectedEnvelope->size()))return false;
        quota.reset();
        auto seq=prepare(protectedInbox?
            "SELECT coalesce(max(origin_seq),0) FROM (SELECT origin_seq FROM dk_sync_events WHERE origin_device_id=?1 UNION ALL SELECT origin_seq FROM dk_text_inbox WHERE origin_device_id=?1 UNION ALL SELECT origin_seq FROM dk_protected_text_inbox WHERE origin_device_id=?1)":
            "SELECT coalesce(max(origin_seq),0) FROM (SELECT origin_seq FROM dk_sync_events WHERE origin_device_id=?1 UNION ALL SELECT origin_seq FROM dk_text_inbox WHERE origin_device_id=?1)");
        bind(seq,1,origin);if(!row(seq))throw std::runtime_error("Missing sequence");
        const auto previous=sqlite3_column_int64(seq.get(),0);seq.reset();
        if(previous==(std::numeric_limits<std::int64_t>::max)())return false;
        auto metadata=prepare("INSERT INTO dk_clip_metadata(clip_uuid,local_clip_id,origin_device_id,revision,sync_policy) VALUES(?1,?2,?3,1,1)");
        bind(metadata,1,object);bind(metadata,2,localClipId);bind(metadata,3,origin);row(metadata);
        auto event=prepare("INSERT INTO dk_sync_events(event_uuid,origin_device_id,origin_seq,object_uuid,event_type,logical_clock) VALUES(?1,?2,?3,?4,4,?3)");
        bind(event,1,eventId);bind(event,2,origin);bind(event,3,previous+1);bind(event,4,object);row(event);
        auto blob=prepare("INSERT INTO dk_payload_blobs(event_uuid,envelope) VALUES(?1,?2)");
        bind(blob,1,eventId);check(sqlite3_bind_blob(blob.get(),2,protectedEnvelope->data(),static_cast<int>(protectedEnvelope->size()),SQLITE_TRANSIENT));row(blob);
        auto out=prepare("INSERT INTO dk_payload_outbox(event_uuid,peer_id,peer_pin) VALUES(?1,?2,?3)");
        for(const auto& peer:eligible) {
            sqlite3_reset(out.get());sqlite3_clear_bindings(out.get());
            bind(out,1,eventId);bind(out,2,peer.id);bind(out,3,peer.pin);row(out);
        }
        if(scope==PayloadQueueScope::automatic){
            auto mark=prepare("INSERT INTO dk_auto_payload_events(event_uuid) VALUES(?1)");
            bind(mark,1,eventId);row(mark);
        }
        tx.commit();return true;
    }

    std::optional<QueuedPayload> claim(const core::DeviceIdentity& peer,std::int64_t now,bool enabled,const std::string& onlyEvent={},PayloadQueueScope scope=PayloadQueueScope::manual) {
        if(!enabled||!core::validIdentity(peer)||!validTime(now)||(!onlyEvent.empty()&&!core::validWireId(onlyEvent)))return {};
        Tx tx(*this);if(!trusted(peer))return {};
        // retry_at gates eligibility. For automatic captures, a due retry must
        // not lose to every fresh row (whose retry_at is zero). Manual sends
        // retain their existing priority and explicit event selection.
        const auto order=scope==PayloadQueueScope::automatic?
            " ORDER BY e.origin_seq,e.event_uuid LIMIT 1":
            " ORDER BY o.retry_at,e.origin_seq,e.event_uuid LIMIT 1";
        auto q=prepare((std::string("SELECT e.event_uuid,e.origin_device_id,e.object_uuid,e.origin_seq,b.envelope,(SELECT local_clip_id FROM dk_clip_metadata WHERE clip_uuid=e.object_uuid AND origin_device_id=e.origin_device_id) FROM dk_payload_outbox o JOIN dk_sync_events e USING(event_uuid) JOIN dk_payload_blobs b USING(event_uuid) WHERE o.peer_id=?1 AND o.peer_pin=?2 AND o.retry_at<=?3 AND e.event_type=4 AND (?4='' OR e.event_uuid=?4)")+scopeFilter(scope,"e.event_uuid")+order).c_str());
        bind(q,1,peer.id);bind(q,2,peer.pin);bind(q,3,now);bind(q,4,onlyEvent);if(!row(q))return {};
        const auto* bytes=static_cast<const std::uint8_t*>(sqlite3_column_blob(q.get(),4));
        const int n=sqlite3_column_bytes(q.get(),4);
        if(!bytes||n<1||static_cast<std::size_t>(n)>storedPayloadLimit)
            throw std::runtime_error("Invalid protected payload envelope");
        std::vector<std::uint8_t> protectedBytes(bytes,bytes+n);
        const auto event=id(q,0),origin=id(q,1),object=id(q,2);
        const auto sequence=sqlite3_column_int64(q.get(),3);
        const auto clipId=sqlite3_column_int64(q.get(),5);
        q.reset();
        auto plaintext=protector_.unprotect(protectedBytes);
        if(!plaintext||plaintext->empty()||plaintext->size()>payloadLimit||!decodeClip(*plaintext))
            throw std::runtime_error("Payload protection or DCP1 validation failed");
        QueuedPayload result{event,origin,object,sequence,std::move(*plaintext),clipId};
        if(result.sequence<=0||result.origin==peer.id)throw std::runtime_error("Invalid stored event");
        auto update=prepare("UPDATE dk_payload_outbox SET retry_at=?4+min(300000,1000*(1 << min(attempts,9))),attempts=min(attempts+1,10) WHERE event_uuid=?1 AND peer_id=?2 AND peer_pin=?3 AND retry_at<=?4");
        bind(update,1,result.event);bind(update,2,peer.id);bind(update,3,peer.pin);bind(update,4,now);row(update);
        if(sqlite3_changes(db_)!=1)return {};
        tx.commit();return result;
    }

    bool recover(const core::DeviceIdentity& peer,std::int64_t now,bool enabled,PayloadQueueScope scope=PayloadQueueScope::manual) {
        if(!enabled||!core::validIdentity(peer)||!validTime(now))return false;
        Tx tx(*this);if(!trusted(peer))return false;
        auto q=prepare((std::string("UPDATE dk_payload_outbox SET retry_at=?3+300000 WHERE peer_id=?1 AND peer_pin=?2 AND retry_at>?3+300000")+scopeFilter(scope,"dk_payload_outbox.event_uuid")).c_str());
        bind(q,1,peer.id);bind(q,2,peer.pin);bind(q,3,now);row(q);tx.commit();return true;
    }

    bool finish(const core::DeviceIdentity& peer,const PayloadReceipt& receipt,bool enabled,PayloadQueueScope scope=PayloadQueueScope::manual) {
        if(!enabled||!receipt.applied||!core::validIdentity(peer)||
           !core::validWireId(receipt.event)||!core::validWireId(receipt.origin)||
           !core::validWireId(receipt.object)||receipt.sequence<=0||receipt.origin==peer.id)return false;
        Tx tx(*this);if(!trusted(peer))return false;
        auto q=prepare((std::string("DELETE FROM dk_payload_outbox WHERE event_uuid=?1 AND peer_id=?2 AND peer_pin=?3 AND attempts>0 AND EXISTS(SELECT 1 FROM dk_sync_events WHERE event_uuid=?1 AND origin_device_id=?4 AND object_uuid=?5 AND origin_seq=?6 AND event_type=4)")+scopeFilter(scope,"dk_payload_outbox.event_uuid")).c_str());
        bind(q,1,receipt.event);bind(q,2,peer.id);bind(q,3,peer.pin);
        bind(q,4,receipt.origin);bind(q,5,receipt.object);bind(q,6,receipt.sequence);row(q);
        if(sqlite3_changes(db_)!=1)return false;
        auto blob=prepare("DELETE FROM dk_payload_blobs WHERE event_uuid=?1 AND NOT EXISTS(SELECT 1 FROM dk_payload_outbox WHERE event_uuid=?1)");
        bind(blob,1,receipt.event);row(blob);
        tx.commit();return true;
    }

    // Discard a stale local snapshot delivery without manufacturing an ACK.
    // The exact event identity and automatic scope are required.
    bool discardAutomatic(const core::DeviceIdentity& peer,const QueuedPayload& item){
        if(!core::validIdentity(peer)||!core::validWireId(item.event)||!core::validWireId(item.origin)||!core::validWireId(item.object)||item.sequence<=0||!autoSchema())return false;
        Tx tx(*this);if(!trusted(peer))return false;
        auto q=prepare("DELETE FROM dk_payload_outbox WHERE event_uuid=?1 AND peer_id=?2 AND peer_pin=?3 AND EXISTS(SELECT 1 FROM dk_auto_payload_events WHERE event_uuid=?1) AND EXISTS(SELECT 1 FROM dk_sync_events WHERE event_uuid=?1 AND origin_device_id=?4 AND object_uuid=?5 AND origin_seq=?6 AND event_type=4)");
        bind(q,1,item.event);bind(q,2,peer.id);bind(q,3,peer.pin);bind(q,4,item.origin);bind(q,5,item.object);bind(q,6,item.sequence);row(q);
        if(sqlite3_changes(db_)!=1)return false;q.reset();
        auto blob=prepare("DELETE FROM dk_payload_blobs WHERE event_uuid=?1 AND NOT EXISTS(SELECT 1 FROM dk_payload_outbox WHERE event_uuid=?1)");
        bind(blob,1,item.event);row(blob);blob.reset();tx.commit();return true;
    }
    std::int64_t pendingAutomatic(const core::DeviceIdentity& peer){
        if(!core::validIdentity(peer)||!autoSchema()||!trusted(peer))return 0;
        auto q=prepare("SELECT count(*) FROM dk_payload_outbox o JOIN dk_auto_payload_events a USING(event_uuid) WHERE o.peer_id=?1 AND o.peer_pin=?2");
        bind(q,1,peer.id);bind(q,2,peer.pin);return row(q)?sqlite3_column_int64(q.get(),0):0;
    }
    bool purgeAutomatic(const core::DeviceIdentity& peer){
        if(!core::validIdentity(peer)||!autoSchema())return false;
        Tx tx(*this);if(!trusted(peer))return false;
        auto q=prepare("DELETE FROM dk_payload_outbox WHERE peer_id=?1 AND peer_pin=?2 AND EXISTS(SELECT 1 FROM dk_auto_payload_events a WHERE a.event_uuid=dk_payload_outbox.event_uuid)");
        bind(q,1,peer.id);bind(q,2,peer.pin);row(q);q.reset();
        exec("DELETE FROM dk_payload_blobs WHERE NOT EXISTS(SELECT 1 FROM dk_payload_outbox WHERE dk_payload_outbox.event_uuid=dk_payload_blobs.event_uuid)");
        tx.commit();return true;
    }

    void cleanupUntrusted() {
        Tx tx(*this);
        exec("DELETE FROM dk_payload_outbox WHERE NOT EXISTS(SELECT 1 FROM dk_devices d WHERE d.device_uuid=dk_payload_outbox.peer_id AND d.public_key_fingerprint=dk_payload_outbox.peer_pin AND d.trust_state=1)");
        exec("DELETE FROM dk_payload_blobs WHERE NOT EXISTS(SELECT 1 FROM dk_payload_outbox WHERE event_uuid=dk_payload_blobs.event_uuid)");
        tx.commit();
    }
};
} // namespace dk::sync
