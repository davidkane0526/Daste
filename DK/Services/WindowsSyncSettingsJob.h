#pragma once
#ifndef _WIN32
#error Windows sync settings job is Windows-only
#endif
#include "../Sync/WindowsPayloadStore.h"
#include "../Sync/WindowsLocalIdentityStore.h"
#include <string>
#include <exception>
#include <utility>

namespace dk::sync::win {
struct WindowsSyncSettingsRequest {
    std::wstring historyDatabasePath;
    std::wstring sidecarDatabasePath;
    std::string defaultDisplayName="Windows PC";
    std::string renameDisplayName;
};
struct WindowsSyncSettingsResult {
    bool ready=false;
    std::wstring historyDatabasePath;
    std::string deviceId;
    std::string displayName;
    SyncPreferences preferences;
    std::string error;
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
