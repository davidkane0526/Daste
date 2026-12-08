#pragma once
#include "ClipboardCapturePort.h"
#include "../Core/ClipboardPayload.h"
#include <atomic>
#include <cstdint>
#include <utility>

namespace dk {

enum class ClipboardPayloadReadStatus : std::uint8_t {
    ok,
    noFormats,
    unavailable,
    permissionDenied,
    unsupported,
    cancelled,
    stale,
    tooLarge,
    failed
};

enum class ClipboardCaptureOutcome : std::uint8_t {
    captured,
    unavailable,
    permissionDenied,
    unsupported,
    cancelled,
    stale,
    invalidRequest,
    tooLarge,
    failed
};

struct ClipboardPayloadReadResult {
    ClipboardPayloadReadStatus status = ClipboardPayloadReadStatus::failed;
    ClipboardPayload payload;
};

class IClipboardPayloadReader {
public:
    virtual ~IClipboardPayloadReader() = default;
    // Readers should check cancellation and revalidate the token during long
    // reads, not only after the complete payload has been assembled.
    virtual ClipboardPayloadReadResult read(
        IClipboardCapturePort& capturePort,
        const ClipboardCaptureToken& token,
        const std::atomic_bool* cancellation) noexcept = 0;
};

struct ClipboardCaptureResult {
    ClipboardCaptureOutcome outcome = ClipboardCaptureOutcome::failed;
    ClipboardPayload payload;

    bool captured() const noexcept { return outcome == ClipboardCaptureOutcome::captured; }
};

class ClipboardCaptureCoordinator {
public:
    static ClipboardCaptureResult capture(
        IClipboardCapturePort& capturePort,
        IClipboardPayloadReader& reader,
        const std::atomic_bool* cancellation = nullptr) noexcept {
        if (isCancelled(cancellation)) return {ClipboardCaptureOutcome::cancelled, {}};

        const auto observation = capturePort.observe();
        if (!observation.ready())
            return {mapPortStatus(observation.status, observation.token.valid()), {}};
        if (isCancelled(cancellation)) return {ClipboardCaptureOutcome::cancelled, {}};

        auto read = reader.read(capturePort, observation.token, cancellation);
        if (read.status != ClipboardPayloadReadStatus::ok)
            return {mapReadStatus(read.status), {}};
        if (isCancelled(cancellation)) return {ClipboardCaptureOutcome::cancelled, {}};
        if (read.payload.empty() || !read.payload.valid())
            return {ClipboardCaptureOutcome::failed, {}};

        const auto finalStatus = capturePort.validate(observation.token);
        if (finalStatus != ClipboardCaptureStatus::observed)
            return {mapPortStatus(finalStatus, observation.token.valid()), {}};

        if (isCancelled(cancellation)) return {ClipboardCaptureOutcome::cancelled, {}};
        return {ClipboardCaptureOutcome::captured, std::move(read.payload)};
    }

private:
    static bool isCancelled(const std::atomic_bool* cancellation) noexcept {
        return cancellation && cancellation->load(std::memory_order_relaxed);
    }

    static ClipboardCaptureOutcome mapPortStatus(ClipboardCaptureStatus status, bool tokenValid) noexcept {
        if (status == ClipboardCaptureStatus::observed && !tokenValid)
            return ClipboardCaptureOutcome::invalidRequest;
        switch (status) {
        case ClipboardCaptureStatus::unavailable: return ClipboardCaptureOutcome::unavailable;
        case ClipboardCaptureStatus::permissionDenied: return ClipboardCaptureOutcome::permissionDenied;
        case ClipboardCaptureStatus::unsupported: return ClipboardCaptureOutcome::unsupported;
        case ClipboardCaptureStatus::cancelled: return ClipboardCaptureOutcome::cancelled;
        case ClipboardCaptureStatus::stale: return ClipboardCaptureOutcome::stale;
        case ClipboardCaptureStatus::invalidRequest: return ClipboardCaptureOutcome::invalidRequest;
        case ClipboardCaptureStatus::failed: return ClipboardCaptureOutcome::failed;
        case ClipboardCaptureStatus::observed: return ClipboardCaptureOutcome::failed;
        }
        return ClipboardCaptureOutcome::failed;
    }

    static ClipboardCaptureOutcome mapReadStatus(ClipboardPayloadReadStatus status) noexcept {
        switch (status) {
        case ClipboardPayloadReadStatus::ok: return ClipboardCaptureOutcome::failed;
        case ClipboardPayloadReadStatus::noFormats: return ClipboardCaptureOutcome::unsupported;
        case ClipboardPayloadReadStatus::unavailable: return ClipboardCaptureOutcome::unavailable;
        case ClipboardPayloadReadStatus::permissionDenied: return ClipboardCaptureOutcome::permissionDenied;
        case ClipboardPayloadReadStatus::unsupported: return ClipboardCaptureOutcome::unsupported;
        case ClipboardPayloadReadStatus::cancelled: return ClipboardCaptureOutcome::cancelled;
        case ClipboardPayloadReadStatus::stale: return ClipboardCaptureOutcome::stale;
        case ClipboardPayloadReadStatus::tooLarge: return ClipboardCaptureOutcome::tooLarge;
        case ClipboardPayloadReadStatus::failed: return ClipboardCaptureOutcome::failed;
        }
        return ClipboardCaptureOutcome::failed;
    }
};

} // namespace dk
