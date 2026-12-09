#pragma once
#include "SyncRuntimeTypes.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

namespace dk::sync {
// C++17 host-facing contract; no sockets, Windows SDK or database handles.

enum class PeerConnectionPhase {
 idle, starting, listening, connecting, authenticating,
 authenticated, denied, cancelled, failed, transferring, applied, quarantined, noPendingText
};
enum class HistoryBackendKind { ditto, native };
enum class PeerConnectionMode { probe, sendText, receiveText, sendPayload, receivePayload };
struct PeerConnectionRequest {
 std::wstring historyDatabasePath,sidecarDatabasePath,address;
 std::uint16_t port=0;
 PeerConnectionRole role=PeerConnectionRole::connect;
 core::DeviceIdentity local,peer;
 // Explicit consent for the selected one-shot mode; probe never sends a clip.
 bool explicitlyConfirmed=false;
 PeerConnectionMode mode=PeerConnectionMode::probe;
 std::int64_t selectedClipId=0;
 std::int64_t expectedCrc=0;
 HistoryBackendKind historyBackend=HistoryBackendKind::ditto;
};
struct PeerConnectionControl {
 std::atomic_bool stop{false};
 std::atomic<PeerConnectionPhase> phase{PeerConnectionPhase::idle};
 std::atomic<std::uint16_t> boundPort{0};
 void cancel() noexcept {stop.store(true);}
};
struct PeerConnectionResult {
 PeerConnectionPhase phase=PeerConnectionPhase::failed;
 std::uint16_t boundPort=0;
};
// Implemented in a separate C++20 Windows translation unit. The C++17
// native panel consumes only this value/control contract.
PeerConnectionResult runPeerConnection(const PeerConnectionRequest& request,
    const std::shared_ptr<PeerConnectionControl>& control) noexcept;
}
