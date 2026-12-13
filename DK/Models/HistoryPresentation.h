#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <memory>
namespace dk {
// Owned view values only. Native decoding and icon lookup are adapter work.
struct Thumbnail { unsigned width=0,height=0; std::vector<std::uint8_t> bgra; unsigned originalWidth=0,originalHeight=0; bool premultiplied=false;
 // Optional opaque linear scRGB RGBA half-floats for the dedicated HDR preview.
 // Independent of the ordinary BGRA image and never used as clipboard data.
 std::shared_ptr<const std::vector<std::uint16_t>> hdrPixels;
 unsigned hdrWidth=0,hdrHeight=0;
 enum class HdrEncoding { none,pq,hlg,scRgb };
 HdrEncoding hdrEncoding=HdrEncoding::none;
 std::size_t storageBytes()const noexcept{return bgra.size()+(hdrPixels?hdrPixels->size()*sizeof(std::uint16_t):0);}
 };
struct FileList{std::vector<std::u16string> names;bool truncated=false;};
}
