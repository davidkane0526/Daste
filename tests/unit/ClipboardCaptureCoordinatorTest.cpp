#include "ClipboardCaptureCoordinator.h"
#include <atomic>
#include <cassert>
#include <cstdint>
#include <vector>

namespace {
class FakePort final : public dk::IClipboardCapturePort {
public:
    dk::ClipboardCaptureObservation observation{dk::ClipboardCaptureStatus::observed, {5, 9}, 100};
    dk::ClipboardCaptureStatus validation = dk::ClipboardCaptureStatus::observed;
    int observeCalls = 0;
    int validateCalls = 0;

    dk::ClipboardCaptureObservation observe() noexcept override {
        ++observeCalls;
        return observation;
    }

    dk::ClipboardCaptureStatus validate(const dk::ClipboardCaptureToken& token) noexcept override {
        ++validateCalls;
        if (validation != dk::ClipboardCaptureStatus::observed) return validation;
        return token.matches(observation.token) ? dk::ClipboardCaptureStatus::observed
                                                : dk::ClipboardCaptureStatus::stale;
    }
};

class FakeReader final : public dk::IClipboardPayloadReader {
public:
    dk::ClipboardPayloadReadStatus status = dk::ClipboardPayloadReadStatus::ok;
    bool mutateClipboard = false;
    bool cancelDuringRead = false;
    bool returnEmptyPayload = false;

    dk::ClipboardPayloadReadResult read(
        dk::IClipboardCapturePort& port,
        const dk::ClipboardCaptureToken&,
        const std::atomic_bool* cancellation) noexcept override {
        if (cancellation && cancellation->load(std::memory_order_relaxed))
            return {dk::ClipboardPayloadReadStatus::cancelled, {}};
        if (mutateClipboard) {
            auto& fake = static_cast<FakePort&>(port);
            ++fake.observation.token.generation;
        }
        if (cancelDuringRead)
            return {dk::ClipboardPayloadReadStatus::cancelled, {}};

        dk::ClipboardPayloadReadResult result;
        result.status = status;
        if (status == dk::ClipboardPayloadReadStatus::ok && !returnEmptyPayload)
            result.payload.add(dk::ClipboardFormatId::unicodeText, std::vector<std::uint8_t>{65, 0, 0, 0});
        return result;
    }
};
}

int main() {
    using namespace dk;
    FakePort port;
    FakeReader reader;

    auto success = ClipboardCaptureCoordinator::capture(port, reader);
    assert(success.captured());
    assert(success.payload.contains(ClipboardFormatId::unicodeText));
    assert(port.observeCalls == 1 && port.validateCalls == 2);

    const int beforeReuse = port.observeCalls;
    auto reused = ClipboardCaptureCoordinator::captureObserved(port, reader, port.observation.token);
    assert(reused.captured() && port.observeCalls == beforeReuse);

    reader.mutateClipboard = true;
    auto stale = ClipboardCaptureCoordinator::capture(port, reader);
    assert(stale.outcome == ClipboardCaptureOutcome::stale && stale.payload.empty());
    reader.mutateClipboard = false;

    reader.status = ClipboardPayloadReadStatus::tooLarge;
    auto oversized = ClipboardCaptureCoordinator::capture(port, reader);
    assert(oversized.outcome == ClipboardCaptureOutcome::tooLarge && oversized.payload.empty());

    reader.status = ClipboardPayloadReadStatus::noFormats;
    auto noFormats = ClipboardCaptureCoordinator::capture(port, reader);
    assert(noFormats.outcome == ClipboardCaptureOutcome::unsupported);

    reader.status = ClipboardPayloadReadStatus::permissionDenied;
    auto denied = ClipboardCaptureCoordinator::capture(port, reader);
    assert(denied.outcome == ClipboardCaptureOutcome::permissionDenied);

    reader.status = ClipboardPayloadReadStatus::ok;
    reader.cancelDuringRead = true;
    std::atomic_bool cancellation{false};
    auto cancelled = ClipboardCaptureCoordinator::capture(port, reader, &cancellation);
    assert(cancelled.outcome == ClipboardCaptureOutcome::cancelled && cancelled.payload.empty());
    reader.cancelDuringRead = false;

    cancellation.store(true);
    const int beforeObserve = port.observeCalls;
    auto cancelledBeforeStart = ClipboardCaptureCoordinator::capture(port, reader, &cancellation);
    assert(cancelledBeforeStart.outcome == ClipboardCaptureOutcome::cancelled);
    assert(port.observeCalls == beforeObserve);
    cancellation.store(false);

    reader.returnEmptyPayload = true;
    auto emptyRead = ClipboardCaptureCoordinator::capture(port, reader);
    assert(emptyRead.outcome == ClipboardCaptureOutcome::failed && emptyRead.payload.empty());
    reader.returnEmptyPayload = false;

    port.observation = {ClipboardCaptureStatus::permissionDenied, {}, 0};
    auto deniedAtObserve = ClipboardCaptureCoordinator::capture(port, reader);
    assert(deniedAtObserve.outcome == ClipboardCaptureOutcome::permissionDenied);

    port.observation = {ClipboardCaptureStatus::observed, {}, 0};
    auto invalidToken = ClipboardCaptureCoordinator::capture(port, reader);
    assert(invalidToken.outcome == ClipboardCaptureOutcome::invalidRequest);

    port.observation = {ClipboardCaptureStatus::observed, {7, 1}, 200};
    port.validation = ClipboardCaptureStatus::unavailable;
    auto unavailableAfterRead = ClipboardCaptureCoordinator::capture(port, reader);
    assert(unavailableAfterRead.outcome == ClipboardCaptureOutcome::unavailable);
}
