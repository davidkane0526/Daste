#include "ClipboardCapturePort.h"
#include <array>
#include <cassert>
#include <type_traits>

namespace {
class FakeCapturePort final : public dk::IClipboardCapturePort {
public:
    dk::ClipboardCaptureObservation current{
        dk::ClipboardCaptureStatus::observed, {17, 42}, 1234};

    dk::ClipboardCaptureObservation observe() noexcept override { return current; }

    dk::ClipboardCaptureStatus validate(const dk::ClipboardCaptureToken& token) noexcept override {
        if (!token.valid()) return dk::ClipboardCaptureStatus::invalidRequest;
        if (current.status != dk::ClipboardCaptureStatus::observed) return current.status;
        return current.token.matches(token) ? dk::ClipboardCaptureStatus::observed
                                            : dk::ClipboardCaptureStatus::stale;
    }
};
}

int main() {
    using namespace dk;
    static_assert(std::has_virtual_destructor<IClipboardCapturePort>::value);
    static_assert(sizeof(ClipboardCaptureToken::generation) == sizeof(std::uint64_t));

    FakeCapturePort port;
    const auto first = port.observe();
    assert(first.ready());
    assert(first.observedAtUnixMs == 1234);
    assert(port.validate(first.token) == ClipboardCaptureStatus::observed);

    port.current.token.generation++;
    assert(port.validate(first.token) == ClipboardCaptureStatus::stale);
    const auto second = port.observe();
    assert(second.ready());

    port.current.token.owner++;
    assert(port.validate(second.token) == ClipboardCaptureStatus::stale);

    // A platform may have a valid generation but no meaningful owner handle.
    port.current = ClipboardCaptureObservation{ClipboardCaptureStatus::observed, {19, 0}, 2000};
    const auto ownerless = port.observe();
    assert(ownerless.ready());
    assert(ownerless.token.owner == 0);
    assert(port.validate(ownerless.token) == ClipboardCaptureStatus::observed);

    const ClipboardCaptureToken invalid{};
    assert(!invalid.valid());
    assert(!invalid.matches(invalid));
    assert(port.validate(invalid) == ClipboardCaptureStatus::invalidRequest);

    const std::array<ClipboardCaptureStatus, 5> failures{{
        ClipboardCaptureStatus::unavailable, ClipboardCaptureStatus::permissionDenied,
        ClipboardCaptureStatus::unsupported, ClipboardCaptureStatus::cancelled,
        ClipboardCaptureStatus::failed}};
    for (const auto status : failures) {
        port.current = ClipboardCaptureObservation{status, {}, 3000};
        const auto unavailable = port.observe();
        assert(!unavailable.ready());
        assert(unavailable.status == status);
        assert(port.validate(ownerless.token) == status);
    }

    port.current = ClipboardCaptureObservation{ClipboardCaptureStatus::observed, {20, 1}, 4000};
    assert(port.validate(ownerless.token) == ClipboardCaptureStatus::stale);
}
