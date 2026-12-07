#pragma once
#include "TextModel.h"
#include <chrono>
#include <optional>
#include <utility>

namespace dk::core {
// Identity uses the exact SHA-256 DER certificate pin, not an address or display name.
struct DeviceIdentity {
    std::string id, pin;
    bool operator==(const DeviceIdentity&) const = default;
};
inline bool validPin(std::string_view pin) noexcept {
    if (pin.size()!=64) return false;
    for (char v:pin) if (!((v>='0'&&v<='9')||(v>='a'&&v<='f'))) return false;
    return true;
}
inline bool validIdentity(const DeviceIdentity& device) noexcept {
    return validWireId(device.id)&&validPin(device.pin);
}
inline bool validDeviceName(std::string_view name) noexcept {
    if (name.empty()||name.size()>128) return false;
    for (unsigned char v:name) if (v<32||v==127) return false;
    return true;
}
struct PairCandidate {
    DeviceIdentity device;
    std::string name;
};
// Worker-owned one-shot manual fingerprint ceremony. Display local identity
// and candidate on each device. User must independently obtain the remote
// ID and full pin from the other trusted screen/channel, never from the offer.
// This is not proof of private-key possession; pinned mutual TLS is still
// mandatory before ANY clipboard transfer. No wire-triggered approval.
class PairingSession final {
public:
    using Clock=std::chrono::steady_clock;
    static constexpr auto lifetime=std::chrono::minutes(5);
    PairingSession()=default;
    PairingSession(const PairingSession&)=delete;
    PairingSession& operator=(const PairingSession&)=delete;
    PairingSession(PairingSession&&)=delete;
    PairingSession& operator=(PairingSession&&)=delete;
    bool begin(const DeviceIdentity& local,PairCandidate candidate,Clock::time_point now) {
        if (pending_) return false; // Never silently replace a displayed offer.
        if (!validIdentity(local)||!validIdentity(candidate.device)||
            !validDeviceName(candidate.name)||local.id==candidate.device.id||
            local.pin==candidate.device.pin) return false;
        pending_=std::move(candidate);
        started_=now;
        return true;
    }
    void cancel() noexcept { pending_.reset(); }
    std::optional<PairCandidate> confirm(const DeviceIdentity& independentlyVerified,
                                         bool explicitlyApproved,Clock::time_point now) {
        auto candidate=std::move(pending_);
        pending_.reset(); // Every attempt, including a mismatch, consumes the offer.
        if (!candidate||!explicitlyApproved||now<started_||
            now-started_>=lifetime||candidate->device!=independentlyVerified)
            return {};
        return candidate;
    }
private:
    std::optional<PairCandidate> pending_;
    Clock::time_point started_{};
};
}
