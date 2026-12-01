#pragma once
#include "DibThumbnail.h"
namespace dk {
inline constexpr unsigned ownerIconEdge=64;
inline constexpr std::size_t ownerIconBytes=ownerIconEdge*ownerIconEdge*4;
inline Thumbnail ownerIcon(const std::uint8_t* bytes,std::size_t n){
 if(!bytes||(n!=ownerIconBytes&&n!=4096))return {};
 unsigned edge=n==4096?32u:ownerIconEdge;
 for(std::size_t i=3;i<n;i+=4)if(bytes[i]!=255)return {};
 return {edge,edge,std::vector<std::uint8_t>(bytes,bytes+n)};
}
}
