#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace dk {
// Owned view values only. Native decoding and icon lookup are adapter work.
struct Thumbnail { unsigned width=0,height=0; std::vector<std::uint8_t> bgra; unsigned originalWidth=0,originalHeight=0; bool premultiplied=false; };
struct FileList{std::vector<std::u16string> names;bool truncated=false;};
}
