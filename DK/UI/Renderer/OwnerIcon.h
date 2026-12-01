#pragma once
#include "DibThumbnail.h"
namespace dk {
inline constexpr unsigned ownerIconEdge=32;
inline constexpr std::size_t ownerIconBytes=ownerIconEdge*ownerIconEdge*4;
inline Thumbnail ownerIcon(const std::uint8_t* bytes,std::size_t n){
 if(!bytes||n!=ownerIconBytes)return {};
 for(std::size_t i=3;i<n;i+=4)if(bytes[i]!=255)return {};
 return {ownerIconEdge,ownerIconEdge,std::vector<std::uint8_t>(bytes,bytes+n)};
}
}
