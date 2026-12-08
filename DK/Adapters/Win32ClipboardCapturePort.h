#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <cstdint>

#include "../Services/ClipboardCapturePort.h"

namespace dk::win32 {

// This adapter observes clipboard identity only. Ditto remains responsible
// for OLE format enumeration, delayed rendering and CClip serialization.
class Win32ClipboardCapturePort final : public dk::IClipboardCapturePort {
    static std::uint64_t nowUnixMs() noexcept {
        const auto elapsed = std::chrono::system_clock::now().time_since_epoch();
        const auto value = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
        return value > 0 ? static_cast<std::uint64_t>(value) : 0;
    }

    static ClipboardCaptureToken readStableToken(ClipboardCaptureStatus& status) noexcept {
        const DWORD before = ::GetClipboardSequenceNumber();
        if (before == 0) {
            status = ClipboardCaptureStatus::unavailable;
            return {};
        }

        const HWND owner = ::GetClipboardOwner();
        const DWORD after = ::GetClipboardSequenceNumber();
        if (after == 0) {
            status = ClipboardCaptureStatus::unavailable;
            return {};
        }
        if (before != after) {
            status = ClipboardCaptureStatus::stale;
            return {};
        }

        status = ClipboardCaptureStatus::observed;
        return {
            static_cast<std::uint64_t>(after),
            static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(owner))
        };
    }

public:
    ClipboardCaptureObservation observe() noexcept override {
        ClipboardCaptureStatus status = ClipboardCaptureStatus::failed;
        const auto token = readStableToken(status);
        return {status, token, nowUnixMs()};
    }

    ClipboardCaptureStatus validate(const ClipboardCaptureToken& token) noexcept override {
        if (!token.valid()) return ClipboardCaptureStatus::invalidRequest;

        ClipboardCaptureStatus status = ClipboardCaptureStatus::failed;
        const auto current = readStableToken(status);
        if (status != ClipboardCaptureStatus::observed) return status;
        return token.matches(current) ? ClipboardCaptureStatus::observed
                                      : ClipboardCaptureStatus::stale;
    }
};

} // namespace dk::win32
