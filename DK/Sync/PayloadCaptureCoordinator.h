#pragma once
#include "PayloadOutbox.h"
#include <cstdint>
#include <string>
#include <vector>

namespace dk::sync {
struct ApprovedPayloadPeer {
    core::DeviceIdentity identity;
    bool explicitlyApproved = false;
};
struct PayloadCaptureRequest {
    std::int64_t localClipId = 0;
    std::string event, origin, object;
    const ClipboardPayload* payload = nullptr;
    std::vector<ApprovedPayloadPeer> peers;
    bool localCommitSucceeded = false;
    bool syncEnabled = false;
    bool privacyAllowed = false;
    bool locallyOriginated = false;
};
enum class PayloadCaptureResult {
    queued,
    disabled,
    notCommitted,
    noTargets,
    denied,
    invalid,
    rejected
};

// Called only after Ditto has committed a local history record. This coordinator
// never reads the OS clipboard, starts a network session, or enables sync itself.
class PayloadCaptureCoordinator {
    PayloadOutbox& outbox_;
public:
    explicit PayloadCaptureCoordinator(PayloadOutbox& outbox) : outbox_(outbox) {}
    PayloadCaptureResult enqueueCommitted(const PayloadCaptureRequest& request) {
        if (!request.localCommitSucceeded) return PayloadCaptureResult::notCommitted;
        if (!request.syncEnabled) return PayloadCaptureResult::disabled;
        if (!request.privacyAllowed || !request.locallyOriginated)
            return PayloadCaptureResult::denied;
        if (request.localClipId <= 0 || !core::validWireId(request.event) ||
            !core::validWireId(request.origin) || !core::validWireId(request.object) ||
            !request.payload || !request.payload->valid() || request.payload->empty())
            return PayloadCaptureResult::invalid;
        if (request.peers.empty()) return PayloadCaptureResult::noTargets;
        if (request.peers.size() > PayloadOutbox::peerLimit) return PayloadCaptureResult::invalid;
        std::vector<core::DeviceIdentity> targets;
        targets.reserve(request.peers.size());
        for (const auto& peer : request.peers) {
            if (!peer.explicitlyApproved) return PayloadCaptureResult::denied;
            if (!core::validIdentity(peer.identity) || peer.identity.id == request.origin)
                return PayloadCaptureResult::invalid;
            targets.push_back(peer.identity);
        }
        return outbox_.enqueueToPeers(request.event, request.origin, request.object,
                                      request.localClipId, targets, *request.payload,
                                      true, true, true)
            ? PayloadCaptureResult::queued : PayloadCaptureResult::rejected;
    }
};
} // namespace dk::sync
