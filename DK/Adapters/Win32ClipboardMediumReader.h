#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Win32StreamReserve.h"
#include <windows.h>
#include <objidl.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <new>
#include <vector>
#include "../Core/ClipboardPayload.h"
#include "../Services/ClipboardCapturePort.h"
#include "Win32ClipboardFormatMap.h"

namespace dk::win32 {

enum class ClipboardMediumReadStatus : std::uint8_t {
    ok,
    invalidRequest,
    unavailable,
    permissionDenied,
    unsupported,
    cancelled,
    stale,
    tooLarge,
    emptyData,
    duplicateFormat,
    invalidMetadata,
    allocationFailure,
    failed
};

class Win32ClipboardMediumReader {
public:
    // The caller retains ownership of STGMEDIUM and must call ReleaseStgMedium.
    // This helper only copies bytes into the platform-neutral owned payload.
    static ClipboardMediumReadStatus append(
        const ClipboardFormatMapping& mapping,
        const STGMEDIUM& medium,
        ClipboardPayload& payload,
        IClipboardCapturePort& capturePort,
        const ClipboardCaptureToken& token,
        const std::atomic_bool* cancellation = nullptr) noexcept {
        auto checkpoint = check(capturePort, token, cancellation);
        if (checkpoint != ClipboardMediumReadStatus::ok) return checkpoint;
        if (!clipboardFormatDescriptor(mapping.format)) return ClipboardMediumReadStatus::invalidRequest;
        if (payload.contains(mapping.format)) return ClipboardMediumReadStatus::duplicateFormat;
        if (payload.totalBytes() > ClipboardPayload::maxBytes) return ClipboardMediumReadStatus::tooLarge;
        const std::size_t remaining = ClipboardPayload::maxBytes - payload.totalBytes();

        std::vector<std::uint8_t> bytes;
        if (medium.tymed == TYMED_HGLOBAL) {
            if (medium.hGlobal == nullptr) return ClipboardMediumReadStatus::failed;
            const SIZE_T size = ::GlobalSize(medium.hGlobal);
            if (size == 0) return ClipboardMediumReadStatus::emptyData;
            if (size > remaining) return ClipboardMediumReadStatus::tooLarge;
            void* locked = ::GlobalLock(medium.hGlobal);
            if (locked == nullptr) return ClipboardMediumReadStatus::failed;
            try {
                const auto* first = static_cast<const std::uint8_t*>(locked);
                bytes.assign(first, first + static_cast<std::size_t>(size));
            } catch (const std::bad_alloc&) {
                ::GlobalUnlock(medium.hGlobal);
                return ClipboardMediumReadStatus::allocationFailure;
            }
            ::GlobalUnlock(medium.hGlobal);
        } else if (medium.tymed == TYMED_ISTREAM) {
            if (medium.pstm == nullptr) return ClipboardMediumReadStatus::failed;
            const auto result = readStream(medium.pstm, remaining, bytes, capturePort, token, cancellation);
            if (result != ClipboardMediumReadStatus::ok) return result;
        } else {
            return ClipboardMediumReadStatus::unsupported;
        }

        checkpoint = check(capturePort, token, cancellation);
        if (checkpoint != ClipboardMediumReadStatus::ok) return checkpoint;
        const auto status = payload.add(mapping.format, std::move(bytes), mapping.encoding, mapping.codePage);
        switch (status) {
        case ClipboardPayloadStatus::ok: return ClipboardMediumReadStatus::ok;
        case ClipboardPayloadStatus::emptyData: return ClipboardMediumReadStatus::emptyData;
        case ClipboardPayloadStatus::duplicateFormat: return ClipboardMediumReadStatus::duplicateFormat;
        case ClipboardPayloadStatus::tooLarge: return ClipboardMediumReadStatus::tooLarge;
        case ClipboardPayloadStatus::invalidMetadata: return ClipboardMediumReadStatus::invalidMetadata;
        case ClipboardPayloadStatus::allocationFailure: return ClipboardMediumReadStatus::allocationFailure;
        case ClipboardPayloadStatus::unsupportedFormat: return ClipboardMediumReadStatus::unsupported;
        case ClipboardPayloadStatus::invalidBuffer: return ClipboardMediumReadStatus::failed;
        }
        return ClipboardMediumReadStatus::failed;
    }

private:
    static ClipboardMediumReadStatus check(
        IClipboardCapturePort& capturePort,
        const ClipboardCaptureToken& token,
        const std::atomic_bool* cancellation) noexcept {
        if (cancellation && cancellation->load(std::memory_order_relaxed))
            return ClipboardMediumReadStatus::cancelled;
        switch (capturePort.validate(token)) {
        case ClipboardCaptureStatus::observed: return ClipboardMediumReadStatus::ok;
        case ClipboardCaptureStatus::unavailable: return ClipboardMediumReadStatus::unavailable;
        case ClipboardCaptureStatus::permissionDenied: return ClipboardMediumReadStatus::permissionDenied;
        case ClipboardCaptureStatus::unsupported: return ClipboardMediumReadStatus::unsupported;
        case ClipboardCaptureStatus::cancelled: return ClipboardMediumReadStatus::cancelled;
        case ClipboardCaptureStatus::stale: return ClipboardMediumReadStatus::stale;
        case ClipboardCaptureStatus::invalidRequest: return ClipboardMediumReadStatus::invalidRequest;
        case ClipboardCaptureStatus::failed: return ClipboardMediumReadStatus::failed;
        }
        return ClipboardMediumReadStatus::failed;
    }

    static ClipboardMediumReadStatus readStream(
        IStream* stream,
        std::size_t remaining,
        std::vector<std::uint8_t>& bytes,
        IClipboardCapturePort& capturePort,
        const ClipboardCaptureToken& token,
        const std::atomic_bool* cancellation) noexcept {
        std::array<std::uint8_t, 64 * 1024> chunk{};
        reserveStreamRemainder(stream, bytes, remaining);
        for (;;) {
            const auto checkpoint = check(capturePort, token, cancellation);
            if (checkpoint != ClipboardMediumReadStatus::ok) return checkpoint;
            if (bytes.size() > remaining) return ClipboardMediumReadStatus::tooLarge;
            const std::size_t budget = remaining - bytes.size();
            const ULONG request = static_cast<ULONG>(std::min<std::size_t>(chunk.size(), budget + 1));
            ULONG read = 0;
            const HRESULT hr = stream->Read(chunk.data(), request, &read);
            if (FAILED(hr) || read > request) return ClipboardMediumReadStatus::failed;
            if (read > budget) return ClipboardMediumReadStatus::tooLarge;
            try {
                bytes.insert(bytes.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(read));
            } catch (const std::bad_alloc&) {
                return ClipboardMediumReadStatus::allocationFailure;
            }
            if (hr == S_FALSE || read == 0) break;
            // Some valid IStream implementations return S_OK with a short read.
            // Continue from the current position; a zero-byte read ends the stream.
            if (read < request) continue;
        }
        return bytes.empty() ? ClipboardMediumReadStatus::emptyData : ClipboardMediumReadStatus::ok;
    }
};

} // namespace dk::win32
