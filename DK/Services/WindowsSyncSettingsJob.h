#pragma once
#ifndef _WIN32
#error Windows sync settings job is Windows-only
#endif
#include "../Sync/WindowsPayloadStore.h"
#include "../Sync/WindowsLocalIdentityStore.h"
#include "../Sync/WindowsLocalCertificateStore.h"
#include "../Sync/DeviceTrustStore.h"
#include <string>
#include <exception>
#include <utility>

namespace dk::sync::win {
struct WindowsSyncSettingsRequest {
    std::wstring historyDatabasePath;
    std::wstring sidecarDatabasePath;
    std::string defaultDisplayName="Windows PC";
    std::string renameDisplayName;
    std::optional<core::PairCandidate> candidate;
    core::DeviceIdentity independentlyVerified,expectedLocal;
    core::PairingSession::Clock::time_point pairingStarted{};
    bool explicitlyConfirmed=false;
    std::optional<core::DeviceIdentity> revokePeer;
};
struct WindowsSyncSettingsResult {
    bool ready=false;
    std::wstring historyDatabasePath;
    std::string deviceId;
    std::string displayName;
    SyncPreferences preferences;
    std::string error,certificatePin;
    std::vector<core::PairCandidate> trustedPeers;
    bool trustChangeRequested=false,trustChangeSucceeded=false;
};

// This function is intended to run entirely inside a BackgroundTaskSlot.
// It creates no listener, reads no clipboard data and never touches the
// original history database; the PayloadStore rejects a path collision.
inline WindowsSyncSettingsResult runWindowsSyncSettingsJob(const WindowsSyncSettingsRequest& request) {
    WindowsSyncSettingsResult result;
    result.historyDatabasePath=request.historyDatabasePath;
    if(request.historyDatabasePath.empty()) {
        result.error="History database path unavailable";
        return result;
    }
    try {
        auto sidecar=request.sidecarDatabasePath;
        if(sidecar.empty()) {
            auto path=PayloadStore::defaultPath();
            if(!path) {
                result.error="Local sync storage unavailable";
                return result;
            }
            sidecar=*path;
        }
        PayloadStore store(sidecar,request.historyDatabasePath);
        LocalIdentityStore identity(store.database());
        auto local=identity.loadOrCreate(request.defaultDisplayName.empty()?"Windows PC":request.defaultDisplayName);
        if(!request.renameDisplayName.empty()&&request.renameDisplayName!=local.displayName) {
            if(!identity.rename(request.renameDisplayName)) {
                result.error="Could not save local device name";
                return result;
            }
            local.displayName=request.renameDisplayName;
        }
        result.preferences=identity.preferences();
        LocalCertificateStore certificates(store.database());
        result.certificatePin=certificates.loadOrCreate(local.id);
        DeviceTrustStore trust(store.database());
        const core::DeviceIdentity own{local.id,result.certificatePin};
        if(request.candidate||request.revokePeer){
            result.trustChangeRequested=true;
            if(request.expectedLocal==own&&request.explicitlyConfirmed){
                if(request.candidate&&!request.revokePeer){
                    core::PairingSession session;
                    if(session.begin(own,*request.candidate,request.pairingStarted))
                        result.trustChangeSucceeded=trust.approve(own,session,request.independentlyVerified,true);
                }else if(request.revokePeer&&!request.candidate)
                    result.trustChangeSucceeded=trust.revoke(*request.revokePeer);
            }
        }
        result.trustedPeers=trust.trustedPeers();
        result.deviceId=std::move(local.id);
        result.displayName=std::move(local.displayName);
        result.ready=true;
        return result;
    } catch(const std::exception& error) {
        result.error=error.what();
        return result;
    } catch(...) {
        result.error="Unknown local sync storage error";
        return result;
    }
}
}
