#pragma once

#include "StandaloneSyncPort.h"
#include "../Services/WindowsSyncService.h"

namespace dk::standalone {

inline sync::SyncServiceResult runStandaloneSync(
    const sync::SyncServiceRequest& request,
    const std::shared_ptr<sync::SyncServiceControl>& control,
    std::int64_t selectedClipId=0,std::function<void()> committed={}) noexcept {
    using namespace sync;
    using namespace sync::win;
    using Phase=SyncServicePhase;
    if(!control)return {Phase::denied};
    auto idle=Phase::idle;
    if(!control->phase.compare_exchange_strong(idle,Phase::starting))return {Phase::denied};
    const auto finish=[&](Phase phase){
        if(control->stop.load())phase=Phase::stopped;
        control->boundPort.store(0);control->phase.store(phase);return SyncServiceResult{phase};
    };
    if(!request.explicitlyConfirmed||!request.automaticTextTransfer||request.queueNewNotepadText||
       request.startupRestore||request.historyDatabasePath.empty()||request.sidecarDatabasePath.empty()||
       !privateSyncAddress(request.address)||
       !core::validIdentity(request.local)||!core::validIdentity(request.peer)||
       request.local.id==request.peer.id||request.local.pin==request.peer.pin||
       (request.role!=PeerConnectionRole::listen&&request.role!=PeerConnectionRole::connect)||
       (request.role==PeerConnectionRole::connect&&!request.port)||control->stop.load())return finish(Phase::denied);
    try{
        HistoryFile file(request.historyDatabasePath),sidecar(request.sidecarDatabasePath);
        if(!file||!sidecar||file.identity()==sidecar.identity())return finish(Phase::denied);
        PayloadStore store(request.sidecarDatabasePath,request.historyDatabasePath);
        sqlite3_busy_timeout(store.database(),200);
        WindowsSyncAuthority authority(store.database(),request,*control);
        const auto gate=[&]{return authority.authorized();};
        if(!gate()||!bindTextHistory(store.database(),file))return finish(Phase::denied);
        const auto certificate=findLocalCertificate(request.local.pin);
        if(!certificate)return finish(Phase::denied);
        DasteStore history;
        if(!history.open(file.path()))return finish(Phase::failed);
        WindowsPayloadProtector protector;
        if(selectedClipId>0){
            const auto saved=history.load(selectedClipId);
            const auto selected=saved?projectAutoPayload(*saved,request.capturePolicy.images):std::nullopt;
            if(!selected||!safeHistoryPayload(*selected,decodeHistoryPng)||!gate())return finish(Phase::denied);
            const auto event=randomId(),object=randomId();
            if(!event||!object||!PayloadOutbox(store.database(),protector).enqueueToPeers(
                *event,request.local.id,*object,selectedClipId,{request.peer},*selected,true,true,true,PayloadQueueScope::automatic))
                return finish(Phase::failed);
        }
        WinsockRuntime winsock;if(!winsock.ok())return finish(Phase::failed);
        const auto stop=std::shared_ptr<const std::atomic_bool>(control,&control->stop);
        WindowsAutomaticPorts queue(store.database(),nullptr,protector,request.peer,*control);
        StandaloneSyncPort port(history,file.path(),store.database(),protector,request.peer,*control,decodeHistoryPng,std::move(committed));
        CaptureQueuePump pump(autoCaptureMailbox.core(),0,queue,queue,authority,*control,true);
        WindowsSyncConnection network(certificate.get(),request.peer.pin,stop,gate);
        const RuntimeSyncPlan plan{{std::string(request.address.begin(),request.address.end()),request.port,request.role},liveProtocol(request)};
        return runPersistentSync(plan,network,authority,queue,port,*control,[&]{pump();});
    }catch(...){return finish(Phase::failed);}
}

}
