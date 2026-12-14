#pragma once
#include "PeerConnectionContract.h"
#include "SyncRuntimeTypes.h"
#include "AutoCapturePolicy.h"
#include <atomic>
#include <memory>

namespace dk::sync {
// Runtime-only, explicitly approved connectivity service. No stored auto-send
// permission, clipboard access or receive-to-history permission is implied.

struct SyncServiceRequest {
 std::wstring historyDatabasePath,sidecarDatabasePath,address;
 std::uint16_t port=0;
 PeerConnectionRole role=PeerConnectionRole::connect;
 core::DeviceIdentity local,peer;
 bool explicitlyConfirmed=false;
 bool queueNewNotepadText=false;
 bool automaticTextTransfer=false;
 AutoCapturePolicy capturePolicy; // exact consent for this peer
 bool startupRestore=false; // must match an already pinned history file
 HistoryBackendKind historyBackend=HistoryBackendKind::ditto;
 // Only when address is the relay endpoint name: the user's relay server and
 // its access key (port is the relay port). Never saved in the startup record.
 std::wstring relayHost;
 std::string relayKey;
 // Optional second path to the same peer, used with the same role: the
 // relay endpoint name when the main address is direct, or a direct private
 // IPv4 and port when the main address is the relay. Runtime only; its own
 // profile record holds it (SyncBackupChannel.h), never the startup record.
 std::wstring backupAddress;
 std::uint16_t backupPort=0;
};
inline LiveProtocol liveProtocol(const SyncServiceRequest& r)noexcept{return !r.automaticTextTransfer?LiveProtocol::connectivity:r.capturePolicy.richText?LiveProtocol::textImageRich:r.capturePolicy.images?LiveProtocol::textAndImage:LiveProtocol::text;}
// Same standalone C++20 implementation unit as the one-shot connection.
// Caller owns the joinable worker and cancels before draining it.
SyncServiceResult runSyncService(const SyncServiceRequest&,const std::shared_ptr<SyncServiceControl>&) noexcept;
}
