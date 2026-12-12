#pragma once
#include <cstddef>
#include <cstdint>

namespace dk {
inline constexpr unsigned ownerIconEdge=64;
inline constexpr std::size_t ownerIconBytes=ownerIconEdge*ownerIconEdge*4;
// Persistent source icons use premultiplied BGRA, independent of the renderer.
inline bool validOwnerIconPixels(const std::uint8_t* bytes,std::size_t n)noexcept{
 if(!bytes||n!=ownerIconBytes)return false;
 for(std::size_t i=0;i<n;i+=4){
  const auto alpha=bytes[i+3];
  if(bytes[i]>alpha||bytes[i+1]>alpha||bytes[i+2]>alpha)return false;
 }
 return true;
}
}
