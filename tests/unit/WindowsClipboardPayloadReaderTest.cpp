#include "Win32ClipboardMediumReader.h"
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {
class FakePort final : public dk::IClipboardCapturePort {
public:
    dk::ClipboardCaptureStatus status = dk::ClipboardCaptureStatus::observed;
    int validations = 0;
    int staleOnValidation = 0;
    dk::ClipboardCaptureObservation observe() noexcept override {
        return {dk::ClipboardCaptureStatus::observed, {11, 22}, 1};
    }
    dk::ClipboardCaptureStatus validate(const dk::ClipboardCaptureToken&) noexcept override {
        ++validations;
        if (staleOnValidation != 0 && validations >= staleOnValidation)
            return dk::ClipboardCaptureStatus::stale;
        return status;
    }
};

HGLOBAL makeGlobal(const std::vector<std::uint8_t>& bytes) {
    HGLOBAL memory = ::GlobalAlloc(GMEM_MOVEABLE, bytes.size());
    assert(memory != nullptr);
    void* target = ::GlobalLock(memory);
    assert(target != nullptr);
    std::memcpy(target, bytes.data(), bytes.size());
    ::GlobalUnlock(memory);
    return memory;
}
}

int main() {
    using namespace dk;
    using namespace dk::win32;
    const ClipboardCaptureToken token{11, 22};
    FakePort port;

    auto unicode = mapClipboardFormat(CF_UNICODETEXT);
    assert(unicode && unicode->format == ClipboardFormatId::unicodeText);
    assert(unicode->encoding == ClipboardDataEncoding::utf16LittleEndian);
    auto ansi = mapClipboardFormat(CF_TEXT);
    assert(ansi && ansi->format == ClipboardFormatId::ansiText);
    assert(ansi->encoding == ClipboardDataEncoding::legacyCodePage && ansi->codePage == 0);
    auto dib = mapClipboardFormat(CF_DIB);
    assert(dib && dib->format == ClipboardFormatId::dib);
    auto dibv5 = mapClipboardFormat(static_cast<CLIPFORMAT>(17));
    assert(dibv5 && dibv5->format == ClipboardFormatId::dibV5);
    auto pngNative = static_cast<CLIPFORMAT>(::RegisterClipboardFormatW(L"PNG"));
    auto png = mapClipboardFormat(pngNative);
    assert(png && png->format == ClipboardFormatId::png);
    auto fileDrop=mapClipboardFormat(CF_HDROP);assert(fileDrop&&fileDrop->format==ClipboardFormatId::fileDrop&&fileDrop->encoding==ClipboardDataEncoding::fileDrop);

    const std::vector<std::uint8_t> raw{65, 0, 0, 0};
    STGMEDIUM globalMedium{};
    globalMedium.tymed = TYMED_HGLOBAL;
    globalMedium.hGlobal = makeGlobal(raw);
    ClipboardPayload payload;
    assert(Win32ClipboardMediumReader::append(*unicode, globalMedium, payload, port, token) == ClipboardMediumReadStatus::ok);
    assert(payload.find(ClipboardFormatId::unicodeText)->bytes == raw);
    ::GlobalFree(globalMedium.hGlobal);

    IStream* stream = nullptr;
    assert(SUCCEEDED(::CreateStreamOnHGlobal(nullptr, TRUE, &stream)) && stream != nullptr);
    std::vector<std::uint8_t> streamBytes(160u * 1024u + 7u, 0x5a);
    ULONG written = 0;
    assert(SUCCEEDED(stream->Write(streamBytes.data(), static_cast<ULONG>(streamBytes.size()), &written)));
    assert(static_cast<std::size_t>(written) == streamBytes.size());
    LARGE_INTEGER zero{};
    assert(SUCCEEDED(stream->Seek(zero, STREAM_SEEK_SET, nullptr)));
    STGMEDIUM streamMedium{};
    streamMedium.tymed = TYMED_ISTREAM;
    streamMedium.pstm = stream;
    ClipboardPayload streamPayload;
    assert(Win32ClipboardMediumReader::append(*png, streamMedium, streamPayload, port, token) == ClipboardMediumReadStatus::ok);
    assert(streamPayload.find(ClipboardFormatId::png)->bytes == streamBytes);
    stream->Release();

    std::atomic_bool cancelled{true};
    ClipboardPayload cancelledPayload;
    globalMedium = {};
    globalMedium.tymed = TYMED_HGLOBAL;
    globalMedium.hGlobal = makeGlobal(raw);
    assert(Win32ClipboardMediumReader::append(*unicode, globalMedium, cancelledPayload, port, token, &cancelled) == ClipboardMediumReadStatus::cancelled);
    assert(cancelledPayload.empty());
    ::GlobalFree(globalMedium.hGlobal);

    port.status = ClipboardCaptureStatus::permissionDenied;
    ClipboardPayload deniedPayload;
    globalMedium = {};
    globalMedium.tymed = TYMED_HGLOBAL;
    globalMedium.hGlobal = makeGlobal(raw);
    assert(Win32ClipboardMediumReader::append(*unicode, globalMedium, deniedPayload, port, token) == ClipboardMediumReadStatus::permissionDenied);
    assert(deniedPayload.empty());
    ::GlobalFree(globalMedium.hGlobal);
    port.status = ClipboardCaptureStatus::observed;

    port.validations = 0;
    port.staleOnValidation = 2;
    ClipboardPayload stalePayload;
    globalMedium = {};
    globalMedium.tymed = TYMED_HGLOBAL;
    globalMedium.hGlobal = makeGlobal(raw);
    assert(Win32ClipboardMediumReader::append(*unicode, globalMedium, stalePayload, port, token) == ClipboardMediumReadStatus::stale);
    assert(stalePayload.empty());
    ::GlobalFree(globalMedium.hGlobal);

    port.staleOnValidation = 0;
    std::vector<std::uint8_t> oversized(ClipboardPayload::maxBytes + 1, 1);
    globalMedium = {};
    globalMedium.tymed = TYMED_HGLOBAL;
    globalMedium.hGlobal = makeGlobal(oversized);
    ClipboardPayload tooLargePayload;
    assert(Win32ClipboardMediumReader::append(*png, globalMedium, tooLargePayload, port, token) == ClipboardMediumReadStatus::tooLarge);
    assert(tooLargePayload.empty());
    ::GlobalFree(globalMedium.hGlobal);

    STGMEDIUM unsupportedMedium{};
    unsupportedMedium.tymed = TYMED_FILE;
    ClipboardPayload unsupportedPayload;
    assert(Win32ClipboardMediumReader::append(*png, unsupportedMedium, unsupportedPayload, port, token) == ClipboardMediumReadStatus::unsupported);
}
