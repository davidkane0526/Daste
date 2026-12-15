#pragma once
#include "../Core/DeviceIdentity.h"
#include <atomic>
#include <cstdint>
#include <string>
#include <mutex>
#include <optional>
namespace dk::sync {
enum class PeerConnectionRole { connect, listen };
enum class LiveProtocol { connectivity, text, textAndImage, textImageRich };
enum class SyncServicePhase { idle, starting, listening, connecting, authenticating, online, backoff, stopping, stopped, denied, failed };
enum class SyncIssue { none, sourceChanged, queueRejected, unsupportedFormat, quarantined, storageError, transport };
// Link/setup failures are independent of delivery/storage diagnostics.
// Which network path carries the current session (status only).
enum class SyncChannelKind : std::uint8_t { none, direct, relay };
// Path diagnostics are separate from the authenticated peer session.
enum class SyncRouteState { unconfigured, connecting, waiting, unavailable, authenticationFailed, addressMissing, portBusy, standby, peerAuthenticationFailed };
struct RelayRuntimeSettings {
 std::wstring host;std::uint16_t port=0;std::string key;
 bool operator==(const RelayRuntimeSettings&)const=default;
};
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
 std::atomic<SyncRouteState> relayState{SyncRouteState::unconfigured},directState{SyncRouteState::unconfigured};
 // A settings update affects transport only. The worker, capture lease and
 // durable outbox remain alive. The worker reads a complete snapshot.
 mutable std::mutex relayMutex;
 std::optional<RelayRuntimeSettings> relayOverride;
 bool publishRelay(const RelayRuntimeSettings& settings){
  std::lock_guard lock(relayMutex);
  if(relayOverride&&*relayOverride==settings)return false;
  relayOverride=settings;reconnect.store(true);return true;
 }
 RelayRuntimeSettings relaySettings(const RelayRuntimeSettings& initial)const{
  std::lock_guard lock(relayMutex);return relayOverride.value_or(initial);
 }
 void cancel() noexcept {stop.store(true);}
};
struct SyncServiceResult { SyncServicePhase phase=SyncServicePhase::failed; };

struct RuntimeEndpoint {std::string address;std::uint16_t port=0;PeerConnectionRole role=PeerConnectionRole::connect;};
struct RuntimeSyncPlan {RuntimeEndpoint endpoint;LiveProtocol protocol=LiveProtocol::connectivity;};
}
