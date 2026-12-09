#pragma once
#include "PeerConnectionContract.h"
#include "AutoCapturePolicy.h"
#include <atomic>
#include <memory>

namespace dk::sync {
// Runtime-only, explicitly approved connectivity service. No stored auto-send
// permission, clipboard access or receive-to-history permission is implied.
enum class SyncServicePhase { idle, starting, listening, connecting, authenticating, online, backoff, stopping, stopped, denied, failed };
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

};
enum class SyncIssue { none, sourceChanged, queueRejected, unsupportedFormat, quarantined, storageError, transport };
struct SyncServiceControl {
 std::atomic_bool stop{false};
 std::atomic<SyncServicePhase> phase{SyncServicePhase::idle};
 std::atomic<std::uint16_t> boundPort{0};
 std::atomic<std::uint64_t> authenticatedSessions{0},heartbeats{0},sentClips{0},receivedClips{0},pendingClips{0},skippedClips{0};
 std::atomic_bool purgeAutomatic{false};
 std::atomic<SyncIssue> issue{SyncIssue::none};
 void cancel() noexcept {stop.store(true);}
};
struct SyncServiceResult { SyncServicePhase phase=SyncServicePhase::failed; };
// Same standalone C++20 implementation unit as the one-shot connection.
// Caller owns the joinable worker and cancels before draining it.
SyncServiceResult runSyncService(const SyncServiceRequest&,const std::shared_ptr<SyncServiceControl>&) noexcept;
}
