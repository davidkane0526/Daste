#pragma once

#include "StandaloneSyncHistory.h"
#include "../Sync/ProtectedTextInbox.h"

namespace dk::standalone {

class StandaloneSyncPort final:public sync::AutomaticHistoryPort {
    DasteStore& store_;
    sqlite3* sidecar_;
    const sync::PayloadProtector& protector_;
    const core::DeviceIdentity& peer_;
    const sync::SyncServiceControl& control_;
    StandaloneSyncHistory history_;
    sync::PngDecodeCheck decodePng_;
    std::function<void()> committed_;
public:
    StandaloneSyncPort(DasteStore& store,std::string_view path,sqlite3* sidecar,
                       const sync::PayloadProtector& protector,const core::DeviceIdentity& peer,
                       const sync::SyncServiceControl& control,sync::PngDecodeCheck decodePng={},
                       std::function<void()> committed={})
        :store_(store),sidecar_(sidecar),protector_(protector),peer_(peer),control_(control),
         history_(store,path,protector),decodePng_(std::move(decodePng)),committed_(std::move(committed)){}
    sync::SourceSnapshotState inspect(const sync::AutomaticQueueItem& item,const ClipboardPayload& payload,bool images) override {
        using State=sync::SourceSnapshotState;
        if(const auto current=store_.load(item.localClipId)){
            const auto projected=sync::projectAutoPayload(*current,images);
            return projected&&*projected==payload?State::exact:State::changedOrUnavailable;
        }
        const auto exists=store_.clipExists(item.localClipId);
        return exists&&!*exists?State::missing:State::changedOrUnavailable;
    }
    bool admitImage(const ClipboardPayload& payload) override {
        return sync::autoImagePayload(payload)&&sync::safeHistoryPayload(payload,decodePng_);
    }
    sync::ReceiveCommit receive(const sync::wire::Message& message,sync::wire::Protocol protocol) override {
        using namespace sync;
        if(control_.stop.load())return ReceiveCommit::rejected;
        ProtectedTextInbox inbox(sidecar_,protector_,protocol);
        if(inbox.receive(message,peer_,true)==ProtectedReceipt::rejected)return ReceiveCommit::rejected;
        auto result=ReceiveCommit::rejected;
        const bool consumed=inbox.applyStored(message,peer_,true,[&](const wire::Message& approved,const core::DeviceIdentity& identity){
            if(control_.stop.load())return false;
            result=history_.apply(approved,identity,protocol,true,decodePng_);
            return result==ReceiveCommit::applied||result==ReceiveCommit::replay;
        });
        if(!consumed)return ReceiveCommit::quarantined;
        if(result==ReceiveCommit::applied&&committed_)committed_();
        return result;
    }
};

}
