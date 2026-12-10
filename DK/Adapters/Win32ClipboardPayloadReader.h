#pragma once
#include "Win32ClipboardMediumReader.h"
#include "../Services/ClipboardCaptureCoordinator.h"
#include <ole2.h>
#include <memory>

namespace dk::win32 {

// Invoke on an OLE-initialized capture thread after the caller's privacy and
// exclusion checks. This does not initialize COM or access the UI thread.
class Win32ClipboardPayloadReader final : public IClipboardPayloadReader {
    template<class T> struct Release {
        void operator()(T* p) const noexcept { if (p) p->Release(); }
    };
    struct OwnedMedium {
        STGMEDIUM data{};
        bool acquired = false;
        ~OwnedMedium() { if (acquired) ::ReleaseStgMedium(&data); }
    };
    struct FormatTarget {
        FORMATETC data{};
        ~FormatTarget() { ::CoTaskMemFree(data.ptd); }
    };

public:
    using Open = HRESULT (WINAPI*)(IDataObject**);
    explicit Win32ClipboardPayloadReader(Open open,bool strictFormats=false,bool localFallback=false) noexcept : open_(open),strict_(strictFormats),localFallback_(localFallback) {}

    ClipboardPayloadReadResult read(
        IClipboardCapturePort& port, const ClipboardCaptureToken& token,
        const std::atomic_bool* cancellation) noexcept override {
        using S = ClipboardPayloadReadStatus;
        auto status = checkpoint(port, token, cancellation);
        if (status != S::ok) return {status, {}};
        if (!open_) return {S::failed, {}};
        IDataObject* raw = nullptr;
        const HRESULT opened = open_(&raw);
        std::unique_ptr<IDataObject, Release<IDataObject>> object(raw);
        if (FAILED(opened)) return {fromHRESULT(opened), {}};
        if (!object) return {S::unavailable, {}};
        status = checkpoint(port, token, cancellation);
        if (status != S::ok) return {status, {}};

        IEnumFORMATETC* enumeration = nullptr;
        const HRESULT enumerated = object->EnumFormatEtc(DATADIR_GET, &enumeration);
        std::unique_ptr<IEnumFORMATETC, Release<IEnumFORMATETC>> formats(enumeration);
        if (FAILED(enumerated)) return {fromHRESULT(enumerated), {}};
        if (!formats) return {S::failed, {}};

        ClipboardPayload payload;
        // Bound hostile or malformed enumerators even when they repeat entries.
        constexpr unsigned maxNativeFormats = 256;
        for (unsigned i = 0; i <= maxNativeFormats; ++i) {
            status = checkpoint(port, token, cancellation);
            if (status != S::ok) return {status, {}};
            FormatTarget format;
            ULONG count = 0;
            const HRESULT hr = formats->Next(1, &format.data, &count);
            if (hr == S_FALSE && count == 0) {
                status = checkpoint(port, token, cancellation);
                if (status != S::ok) return {status, {}};
                if (payload.empty()) return {S::noFormats, {}};
                return {S::ok, std::move(payload)};
            }
            if (FAILED(hr)) return {fromHRESULT(hr), {}};
            if (hr != S_OK || count != 1 || i == maxNativeFormats)
                return {S::failed, {}};

            auto& f = format.data;
            if (f.dwAspect != DVASPECT_CONTENT || f.lindex != -1 || f.ptd){
                if(strict_)return {S::unsupported,{}};
                continue;
            }
            auto mapping = mapClipboardFormat(f.cfFormat);
            if(!mapping){
                if(strict_&&f.cfFormat!=CF_LOCALE)return {S::unsupported,{}};
                continue;
            }
            if(mapping->format==ClipboardFormatId::fileDrop&&!strict_&&!localFallback_)continue; // do not expand the legacy capture path
            if(payload.contains(mapping->format))continue;
            f.tymed &= (TYMED_HGLOBAL | TYMED_ISTREAM);
            if (!f.tymed){if(strict_)return {S::unsupported,{}};continue;}
            status = checkpoint(port, token, cancellation);
            if (status != S::ok) return {status, {}};

            // CF_TEXT is locale-dependent. Do not claim the machine ACP
            // describes the source; leave it unknown when CF_LOCALE is absent.
            if (mapping->format == ClipboardFormatId::ansiText)
                mapping->codePage = ansiCodePage(*object);
            status = checkpoint(port, token, cancellation);
            if (status != S::ok) return {status, {}};

            OwnedMedium medium;
            const HRESULT dataStatus = object->GetData(&f, &medium.data);
            if (FAILED(dataStatus)){if(localFallback_&&dataStatus!=E_ACCESSDENIED)continue;return {fromHRESULT(dataStatus), {}};}
            medium.acquired = true;
            status = checkpoint(port, token, cancellation);
            if (status != S::ok) return {status, {}};
            if (medium.data.tymed == TYMED_ISTREAM) {
                if (!medium.data.pstm) return {S::failed, {}};
                LARGE_INTEGER start{};
                if (FAILED(medium.data.pstm->Seek(start, STREAM_SEEK_SET, nullptr)))
                    return {S::failed, {}};
            }
            const auto appended = Win32ClipboardMediumReader::append(
                *mapping, medium.data, payload, port, token, cancellation);
            if (appended != ClipboardMediumReadStatus::ok){if(localFallback_&&appended!=ClipboardMediumReadStatus::permissionDenied&&appended!=ClipboardMediumReadStatus::stale&&appended!=ClipboardMediumReadStatus::cancelled)continue;return {fromMedium(appended), {}};}
        }
        return {S::failed, {}};
    }

private:
    Open open_;
    bool strict_=false,localFallback_=false;
    static std::uint32_t ansiCodePage(IDataObject& object) noexcept {
        FORMATETC locale{CF_LOCALE, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        OwnedMedium medium;
        if (FAILED(object.GetData(&locale, &medium.data))) return 0;
        medium.acquired = true;
        if (medium.data.tymed != TYMED_HGLOBAL || !medium.data.hGlobal ||
            ::GlobalSize(medium.data.hGlobal) < sizeof(LCID)) return 0;
        const auto* p = static_cast<const LCID*>(::GlobalLock(medium.data.hGlobal));
        if (!p) return 0;
        const LCID id = *p;
        ::GlobalUnlock(medium.data.hGlobal);
        DWORD codePage = 0;
        if (!::GetLocaleInfoW(id, LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER,
                             reinterpret_cast<LPWSTR>(&codePage), sizeof(codePage)/sizeof(wchar_t)))
            return 0;
        return codePage;
    }
    static ClipboardPayloadReadStatus checkpoint(
        IClipboardCapturePort& port, const ClipboardCaptureToken& token,
        const std::atomic_bool* cancellation) noexcept {
        using S = ClipboardPayloadReadStatus;
        if (cancellation && cancellation->load(std::memory_order_relaxed)) return S::cancelled;
        if (!token.valid()) return S::failed;
        switch (port.validate(token)) {
        case ClipboardCaptureStatus::observed: return S::ok;
        case ClipboardCaptureStatus::unavailable: return S::unavailable;
        case ClipboardCaptureStatus::permissionDenied: return S::permissionDenied;
        case ClipboardCaptureStatus::unsupported: return S::unsupported;
        case ClipboardCaptureStatus::cancelled: return S::cancelled;
        case ClipboardCaptureStatus::stale: return S::stale;
        default: return S::failed;
        }
    }
    static ClipboardPayloadReadStatus fromHRESULT(HRESULT hr) noexcept {
        using S = ClipboardPayloadReadStatus;
        if (hr == E_ACCESSDENIED) return S::permissionDenied;
        if (hr == CLIPBRD_E_CANT_OPEN) return S::unavailable;
        if (hr == E_NOTIMPL) return S::unsupported;
        return S::failed;
    }
    static ClipboardPayloadReadStatus fromMedium(ClipboardMediumReadStatus status) noexcept {
        using S = ClipboardPayloadReadStatus;
        switch (status) {
        case ClipboardMediumReadStatus::ok: return S::ok;
        case ClipboardMediumReadStatus::unavailable: return S::unavailable;
        case ClipboardMediumReadStatus::permissionDenied: return S::permissionDenied;
        case ClipboardMediumReadStatus::unsupported: return S::unsupported;
        case ClipboardMediumReadStatus::cancelled: return S::cancelled;
        case ClipboardMediumReadStatus::stale: return S::stale;
        case ClipboardMediumReadStatus::tooLarge: return S::tooLarge;
        default: return S::failed;
        }
    }
};

} // namespace dk::win32
