#pragma once
#include <atomic>
#include <cstdint>
namespace dk::app::memory_counters {
// Sizes only, never contents. The panel thread stores them; the diagnostic
// bridge reads them for daste_performance. Bytes held by Daste itself.
inline std::atomic<std::uint64_t> cardPreviewBytes{0};  // decoded card thumbnails on the current page
inline std::atomic<std::uint64_t> openPreviewBytes{0};  // decoded image of the open (or parked) preview
inline std::atomic<std::uint64_t> renderCacheBytes{0};  // renderer bitmap cache
inline std::uint32_t kib(std::uint64_t bytes)noexcept{
 const auto value=bytes/1024+(bytes%1024?1:0);
 return value>0xffffffffull?0xffffffffu:static_cast<std::uint32_t>(value);
}
}
