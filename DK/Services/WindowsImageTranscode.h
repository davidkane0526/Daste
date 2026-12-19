#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace dk::win32 {

// In-memory WIC image conversion for iPhone pasteboard sync. No file or
// network access; COM is initialised per call (multithreaded apartment).
// Decoding uses whatever codecs Windows has: PNG, JPEG, GIF, TIFF and BMP are
// built in; HEIC and WebP need the optional Microsoft Store extensions.
struct TranscodedImage {
    std::vector<std::uint8_t> png;   // PNG file bytes
    std::vector<std::uint8_t> dib;   // CF_DIB: BITMAPINFOHEADER + 32 bpp BGRA, bottom-up
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

// Kept below what one RemoteXPC message and the Windows clipboard handle well.
inline constexpr std::size_t kMaxSyncedImageBytes = 64u * 1024u * 1024u;
inline constexpr std::uint64_t kMaxSyncedImagePixels = 100'000'000ull;

// Recognised container by magic bytes, never by the peer's type name alone.
enum class ImageContainer { unknown, png, jpeg, gif, tiff, bmp, heif, webp };
ImageContainer sniffImageContainer(std::span<const std::uint8_t> bytes) noexcept;

// Decode the first frame of any supported container and produce both a PNG
// and a 32 bpp CF_DIB. A PNG input is passed through unchanged as `png`.
std::optional<TranscodedImage> transcodeImageForClipboard(std::span<const std::uint8_t> bytes) noexcept;

// Encode a CF_DIB / CF_DIBV5 (no BITMAPFILEHEADER) as a PNG file.
std::optional<std::vector<std::uint8_t>> pngFromDib(std::span<const std::uint8_t> dib) noexcept;

} // namespace dk::win32
