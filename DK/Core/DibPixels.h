#pragma once
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "../Models/HistoryPresentation.h"
namespace dk {
// Bounded uncompressed Windows DIB (BITMAPINFOHEADER/V4/V5, RGB24/32).
// Ignore source alpha; unsupported/invalid layouts return an empty thumbnail.
inline constexpr std::size_t dibSourceLimit=64u*1024u*1024u;
inline constexpr std::uint64_t imagePixelLimit=16777216;
inline bool thumbnailCancelled(const std::atomic<bool>* flag){return flag&&flag->load(std::memory_order_relaxed);}
inline Thumbnail dibThumbnail(const std::uint8_t* data,std::size_t size,unsigned edge=160,const std::atomic<bool>* cancelled=nullptr,std::size_t fullPixelBudget=0){
 if(thumbnailCancelled(cancelled)||!data||size<40||size>dibSourceLimit||!edge||edge>2048)return {};
 auto u16=[&](std::size_t p){return unsigned(data[p])|(unsigned(data[p+1])<<8);};
 auto u32=[&](std::size_t p){return std::uint32_t(data[p])|(std::uint32_t(data[p+1])<<8)|(std::uint32_t(data[p+2])<<16)|(std::uint32_t(data[p+3])<<24);};
 const auto hsize=u32(0),w=u32(4),rawH=u32(8);bool top=(rawH&0x80000000u)!=0;
 const auto h=top?0u-rawH:rawH;auto bits=u16(14);
 if((hsize!=40&&hsize!=108&&hsize!=124)||hsize>size||!w||!h||w>8192||h>8192||std::uint64_t(w)*h>imagePixelLimit||u16(12)!=1||(bits!=24&&bits!=32)||u32(16)!=0||u32(32)!=0)return {};
 // Reject V5 embedded/linked profiles, whose extra data affects packed-DIB offsets.
 if(hsize==124&&(u32(112)!=0||u32(116)!=0))return {};
 std::uint64_t stride=((std::uint64_t(w)*bits+31)/32)*4;
 if(stride*h>size-hsize)return {};
 if(fullPixelBudget){
  if(std::uint64_t(w)*h>fullPixelBudget)return {};
  edge=8192;
 }
 unsigned tw=w,th=h;
 if(w>edge||h>edge){if(w>=h){tw=edge;th=(std::max)(1u,unsigned(std::uint64_t(h)*edge/w));}else{th=edge;tw=(std::max)(1u,unsigned(std::uint64_t(w)*edge/h));}}
 Thumbnail out{tw,th,std::vector<std::uint8_t>(std::size_t(tw)*th*4),w,h};
 // Box average covers each source pixel once, avoiding nearest-neighbor
 // aliasing of thin text/lines in screenshots. Source size is already bounded.
 for(unsigned y=0;y<th;++y){
  if(thumbnailCancelled(cancelled))return {};
  unsigned y0=unsigned(std::uint64_t(y)*h/th),y1=unsigned(std::uint64_t(y+1)*h/th);
  for(unsigned x=0;x<tw;++x){
   unsigned x0=unsigned(std::uint64_t(x)*w/tw),x1=unsigned(std::uint64_t(x+1)*w/tw);
   std::uint64_t sums[3]={0,0,0};unsigned samples=(x1-x0)*(y1-y0);
   for(unsigned yy=y0;yy<y1;++yy){auto sy=top?yy:h-1-yy;
    for(unsigned xx=x0;xx<x1;++xx){auto p=std::size_t(hsize+stride*sy+std::uint64_t(xx)*(bits/8));for(int k=0;k<3;++k)sums[k]+=data[p+k];}
   }
   auto q=(std::size_t(y)*tw+x)*4;for(int k=0;k<3;++k)out.bgra[q+k]=static_cast<std::uint8_t>((sums[k]+samples/2)/samples);out.bgra[q+3]=255;
  }
 }
 if(thumbnailCancelled(cancelled))return {};
 return out;
}
}
