#include "WindowsImageTranscode.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cstring>

namespace dk::win32 {
namespace {
using Microsoft::WRL::ComPtr;

struct CoScope {
    HRESULT hr;
    CoScope() noexcept : hr(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}
    ~CoScope() {
        if (SUCCEEDED(hr)) CoUninitialize();
    }
    // RPC_E_CHANGED_MODE: the thread already has an STA; WIC still works there.
    bool ok() const noexcept { return SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE; }
};

ComPtr<IWICImagingFactory> factory() noexcept {
    ComPtr<IWICImagingFactory> f;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(f.GetAddressOf())))) {
        return {};
    }
    return f;
}

ComPtr<IWICBitmapFrameDecode> decodeFirstFrame(IWICImagingFactory& f, std::span<const std::uint8_t> bytes,
                                               ComPtr<IWICStream>& keepStream) noexcept {
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    if (bytes.empty() || bytes.size() > kMaxSyncedImageBytes) return {};
    if (FAILED(f.CreateStream(keepStream.GetAddressOf())) ||
        FAILED(keepStream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()), static_cast<DWORD>(bytes.size()))) ||
        FAILED(f.CreateDecoderFromStream(keepStream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, decoder.GetAddressOf())) ||
        FAILED(decoder->GetFrame(0, frame.GetAddressOf()))) {
        return {};
    }
    return frame;
}

std::optional<std::vector<std::uint8_t>> encodePng(IWICImagingFactory& f, IWICBitmapSource& source) noexcept {
    ComPtr<IStream> mem;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, mem.GetAddressOf()))) return std::nullopt;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(f.CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.GetAddressOf())) ||
        FAILED(encoder->Initialize(mem.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr)) ||
        FAILED(frame->Initialize(nullptr))) {
        return std::nullopt;
    }
    UINT w = 0, h = 0;
    if (FAILED(source.GetSize(&w, &h)) || FAILED(frame->SetSize(w, h))) return std::nullopt;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&fmt)) || FAILED(frame->WriteSource(&source, nullptr)) ||
        FAILED(frame->Commit()) || FAILED(encoder->Commit())) {
        return std::nullopt;
    }
    HGLOBAL global = nullptr;
    if (FAILED(GetHGlobalFromStream(mem.Get(), &global)) || !global) return std::nullopt;
    STATSTG stat{};
    if (FAILED(mem->Stat(&stat, STATFLAG_NONAME)) || stat.cbSize.QuadPart == 0 ||
        stat.cbSize.QuadPart > kMaxSyncedImageBytes) {
        return std::nullopt;
    }
    const auto size = static_cast<std::size_t>(stat.cbSize.QuadPart);
    const void* p = GlobalLock(global);
    if (!p) return std::nullopt;
    std::vector<std::uint8_t> out(static_cast<const std::uint8_t*>(p), static_cast<const std::uint8_t*>(p) + size);
    GlobalUnlock(global);
    return out;
}

} // namespace

ImageContainer sniffImageContainer(std::span<const std::uint8_t> b) noexcept {
    auto starts = [&](std::initializer_list<std::uint8_t> sig, std::size_t at = 0) {
        if (b.size() < at + sig.size()) return false;
        std::size_t i = at;
        for (auto c : sig) {
            if (b[i++] != c) return false;
        }
        return true;
    };
    if (starts({0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A})) return ImageContainer::png;
    if (starts({0xFF, 0xD8, 0xFF})) return ImageContainer::jpeg;
    if (starts({'G', 'I', 'F', '8'})) return ImageContainer::gif;
    if (starts({'I', 'I', 0x2A, 0x00}) || starts({'M', 'M', 0x00, 0x2A})) return ImageContainer::tiff;
    if (starts({'B', 'M'})) return ImageContainer::bmp;
    if (starts({'R', 'I', 'F', 'F'}) && starts({'W', 'E', 'B', 'P'}, 8)) return ImageContainer::webp;
    if (starts({'f', 't', 'y', 'p'}, 4) &&
        (starts({'h', 'e', 'i', 'c'}, 8) || starts({'h', 'e', 'i', 'x'}, 8) || starts({'m', 'i', 'f', '1'}, 8) ||
         starts({'h', 'e', 'v', 'c'}, 8) || starts({'m', 's', 'f', '1'}, 8))) {
        return ImageContainer::heif;
    }
    return ImageContainer::unknown;
}

std::optional<TranscodedImage> transcodeImageForClipboard(std::span<const std::uint8_t> bytes) noexcept {
    try {
        const auto kind = sniffImageContainer(bytes);
        if (kind == ImageContainer::unknown || bytes.size() > kMaxSyncedImageBytes) return std::nullopt;
        CoScope co;
        if (!co.ok()) return std::nullopt;
        auto f = factory();
        if (!f) return std::nullopt;
        ComPtr<IWICStream> stream;
        auto frame = decodeFirstFrame(*f.Get(), bytes, stream);
        if (!frame) return std::nullopt;
        UINT w = 0, h = 0;
        if (FAILED(frame->GetSize(&w, &h)) || !w || !h || w > 32768 || h > 32768 ||
            std::uint64_t(w) * h > kMaxSyncedImagePixels) {
            return std::nullopt;
        }
        ComPtr<IWICFormatConverter> bgra;
        if (FAILED(f->CreateFormatConverter(bgra.GetAddressOf())) ||
            FAILED(bgra->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                    WICBitmapPaletteTypeCustom))) {
            return std::nullopt;
        }
        TranscodedImage out;
        out.width = w;
        out.height = h;
        const std::size_t stride = std::size_t(w) * 4;
        const std::size_t pixelBytes = stride * h;
        if (pixelBytes > 512u * 1024u * 1024u) return std::nullopt;
        out.dib.resize(sizeof(BITMAPINFOHEADER) + pixelBytes);
        BITMAPINFOHEADER bih{};
        bih.biSize = sizeof(bih);
        bih.biWidth = static_cast<LONG>(w);
        bih.biHeight = static_cast<LONG>(h); // bottom-up for the widest compatibility
        bih.biPlanes = 1;
        bih.biBitCount = 32;
        bih.biCompression = BI_RGB;
        bih.biSizeImage = static_cast<DWORD>(pixelBytes);
        std::memcpy(out.dib.data(), &bih, sizeof(bih));
        std::vector<std::uint8_t> row(stride);
        std::uint8_t* pixels = out.dib.data() + sizeof(bih);
        for (UINT y = 0; y < h; ++y) {
            WICRect r{0, static_cast<INT>(y), static_cast<INT>(w), 1};
            if (FAILED(bgra->CopyPixels(&r, static_cast<UINT>(stride), static_cast<UINT>(stride), row.data()))) {
                return std::nullopt;
            }
            std::memcpy(pixels + std::size_t(h - 1 - y) * stride, row.data(), stride);
        }
        if (kind == ImageContainer::png) {
            out.png.assign(bytes.begin(), bytes.end());
        } else {
            auto png = encodePng(*f.Get(), *bgra.Get());
            if (!png) return std::nullopt;
            out.png = std::move(*png);
        }
        return out;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<std::vector<std::uint8_t>> pngFromDib(std::span<const std::uint8_t> dib) noexcept {
    try {
        if (dib.size() < sizeof(BITMAPINFOHEADER) || dib.size() > kMaxSyncedImageBytes) return std::nullopt;
        BITMAPINFOHEADER bih{};
        std::memcpy(&bih, dib.data(), sizeof(bih));
        if (bih.biSize < sizeof(BITMAPINFOHEADER) || bih.biSize > dib.size() || bih.biWidth <= 0 || bih.biHeight == 0) {
            return std::nullopt;
        }
        // Offset to the pixels: header, colour masks for BI_BITFIELDS with a
        // plain info header, then the palette.
        std::size_t offset = bih.biSize;
        if (bih.biSize == sizeof(BITMAPINFOHEADER) && bih.biCompression == BI_BITFIELDS) offset += 12;
        std::size_t colours = bih.biClrUsed;
        if (!colours && bih.biBitCount <= 8) colours = std::size_t(1) << bih.biBitCount;
        offset += colours * 4;
        if (offset >= dib.size()) return std::nullopt;
        std::vector<std::uint8_t> file(sizeof(BITMAPFILEHEADER) + dib.size());
        BITMAPFILEHEADER bfh{};
        bfh.bfType = 0x4D42;
        bfh.bfSize = static_cast<DWORD>(file.size());
        bfh.bfOffBits = static_cast<DWORD>(sizeof(BITMAPFILEHEADER) + offset);
        std::memcpy(file.data(), &bfh, sizeof(bfh));
        std::memcpy(file.data() + sizeof(bfh), dib.data(), dib.size());
        CoScope co;
        if (!co.ok()) return std::nullopt;
        auto f = factory();
        if (!f) return std::nullopt;
        ComPtr<IWICStream> stream;
        auto frame = decodeFirstFrame(*f.Get(), file, stream);
        if (!frame) return std::nullopt;
        UINT w = 0, h = 0;
        if (FAILED(frame->GetSize(&w, &h)) || !w || !h || std::uint64_t(w) * h > kMaxSyncedImagePixels) return std::nullopt;
        ComPtr<IWICFormatConverter> bgra;
        if (FAILED(f->CreateFormatConverter(bgra.GetAddressOf())) ||
            FAILED(bgra->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                    WICBitmapPaletteTypeCustom))) {
            return std::nullopt;
        }
        return encodePng(*f.Get(), *bgra.Get());
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace dk::win32
