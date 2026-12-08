#pragma once
#include "../Core/DeviceIdentity.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

namespace dk::sync {
// C++17 host-facing contract; no sockets, Windows SDK or database handles.
enum class PeerConnectionRole { connect, listen };
enum class PeerConnectionPhase {
 idle, starting, listening, connecting, authenticating,
 authenticated, denied, cancelled, failed
};
struct PeerConnectionRequest {
 std::wstring historyDatabasePath,sidecarDatabasePath,address;
 std::uint16_t port=0;
 PeerConnectionRole role=PeerConnectionRole::connect;
 core::DeviceIdentity local,peer;
 // Explicit one-shot connectivity consent, NOT consent to clipboard transfer.
 bool explicitlyConfirmed=false;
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
}
