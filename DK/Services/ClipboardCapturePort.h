#pragma once
#include <cstdint>

namespace dk {

enum class ClipboardCaptureStatus : std::uint8_t {
    observed,
    unavailable,
    permissionDenied,
    unsupported,
    cancelled,
    stale,
    invalidRequest,
    failed
};

// A process-local observation key. Never persist or send it over the network.
// `owner` is an opaque platform token and may legitimately be zero.
struct ClipboardCaptureToken {
    std::uint64_t generation = 0;
    std::uint64_t owner = 0;

    bool valid() const noexcept { return generation != 0; }
    bool matches(const ClipboardCaptureToken& other) const noexcept {
        return valid() && generation == other.generation && owner == other.owner;
    }
};

struct ClipboardCaptureObservation {
    ClipboardCaptureStatus status = ClipboardCaptureStatus::failed;
    ClipboardCaptureToken token{};
    // Diagnostic wall-clock time only; never use it for ordering or identity.
    std::uint64_t observedAtUnixMs = 0;

    bool ready() const noexcept {
        return status == ClipboardCaptureStatus::observed && token.valid();
    }
};

// This boundary observes and revalidates a native clipboard generation. It
// deliberately does not expose OS handles or own format/OLE serialization.
// Implementations define their own thread-affinity and permission semantics.
class IClipboardCapturePort {
public:
    virtual ~IClipboardCapturePort() = default;
    virtual ClipboardCaptureObservation observe() noexcept = 0;
    virtual ClipboardCaptureStatus validate(const ClipboardCaptureToken& token) noexcept = 0;
};

} // namespace dk
