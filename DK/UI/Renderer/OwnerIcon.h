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
// Shared icons accept opaque legacy pixels or proper premultiplied alpha.
inline Thumbnail sharedOwnerIcon(const std::uint8_t* bytes,std::size_t n){
 if(!bytes||n!=ownerIconBytes)return {};
 for(std::size_t i=0;i<n;i+=4)if(bytes[i]>bytes[i+3]||bytes[i+1]>bytes[i+3]||bytes[i+2]>bytes[i+3])return {};
 return {ownerIconEdge,ownerIconEdge,std::vector<std::uint8_t>(bytes,bytes+n),ownerIconEdge,ownerIconEdge,true};
}
// Reconstruct alpha from two GDI composites, with opaque fallback for
// unusual XOR-only icons. Black-background RGB is already premultiplied.
inline std::vector<std::uint8_t> iconAlpha(const std::uint8_t* black,const std::uint8_t* white,std::size_t n){
 if(!black||!white||n!=ownerIconBytes)return {};
 std::vector<std::uint8_t> out(n);bool visible=false;
 for(std::size_t i=0;i<n;i+=4){
   int d[3]={int(white[i])-black[i],int(white[i+1])-black[i+1],int(white[i+2])-black[i+2]};
   std::sort(d,d+3);
   unsigned a=d[0]<0||d[2]-d[0]>12?255u:255u-static_cast<unsigned>(d[1]);
   if(a==255&&d[0]<0){for(int k=0;k<3;++k)out[i+k]=white[i+k];}
   else for(int k=0;k<3;++k)out[i+k]=static_cast<std::uint8_t>((std::min)(a,static_cast<unsigned>(black[i+k])));
   out[i+3]=static_cast<std::uint8_t>(a);visible=visible||a!=0;
 }
 return visible?out:std::vector<std::uint8_t>{};
}
}
