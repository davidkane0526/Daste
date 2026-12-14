#pragma once
#include "../Core/DeviceIdentity.h"
#include <atomic>
#include <cstdint>
#include <string>
namespace dk::sync {
enum class PeerConnectionRole { connect, listen };
enum class LiveProtocol { connectivity, text, textAndImage, textImageRich };
enum class SyncServicePhase { idle, starting, listening, connecting, authenticating, online, backoff, stopping, stopped, denied, failed };
enum class SyncIssue { none, sourceChanged, queueRejected, unsupportedFormat, quarantined, storageError, transport };
// Link/setup failures are independent of delivery/storage diagnostics.
// Which network path carries the current session (status only).
enum class SyncChannelKind : std::uint8_t { none, direct, relay };
enum class SyncFault { none, bindFailed, addressMissing, portBusy, transport, handshake, trust, configuration, certificate, profile, capture, storage };
struct SyncServiceControl {
 std::atomic_bool stop{false};
 std::atomic<SyncServicePhase> phase{SyncServicePhase::idle};
 std::atomic<std::uint16_t> boundPort{0};
 std::atomic<std::uint64_t> authenticatedSessions{0},heartbeats{0},sentClips{0},receivedClips{0},pendingClips{0},skippedClips{0};
 std::atomic_bool purgeAutomatic{false},reconnect{false};
 std::atomic<SyncFault> fault{SyncFault::none};
 std::atomic<SyncIssue> issue{SyncIssue::none};
 std::atomic<SyncChannelKind> channel{SyncChannelKind::none};
 void cancel() noexcept {stop.store(true);}
};
struct SyncServiceResult { SyncServicePhase phase=SyncServicePhase::failed; };

struct RuntimeEndpoint {std::string address;std::uint16_t port=0;PeerConnectionRole role=PeerConnectionRole::connect;};
struct RuntimeSyncPlan {RuntimeEndpoint endpoint;LiveProtocol protocol=LiveProtocol::connectivity;};
}
