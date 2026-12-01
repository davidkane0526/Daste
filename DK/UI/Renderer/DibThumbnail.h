#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>
namespace dk {
struct Thumbnail { unsigned width=0,height=0; std::vector<std::uint8_t> bgra; unsigned originalWidth=0,originalHeight=0; };
// Bounded uncompressed Windows DIB (BITMAPINFOHEADER/V4/V5, RGB24/32).
// Ignore source alpha; unsupported/invalid layouts return an empty thumbnail.
inline Thumbnail dibThumbnail(const std::uint8_t* data,std::size_t size,unsigned edge=160){
 if(!data||size<40||size>8*1024*1024||!edge||edge>640)return {};
 auto u16=[&](std::size_t p){return unsigned(data[p])|(unsigned(data[p+1])<<8);};
 auto u32=[&](std::size_t p){return std::uint32_t(data[p])|(std::uint32_t(data[p+1])<<8)|(std::uint32_t(data[p+2])<<16)|(std::uint32_t(data[p+3])<<24);};
 const auto hsize=u32(0),w=u32(4),rawH=u32(8);bool top=(rawH&0x80000000u)!=0;
 const auto h=top?0u-rawH:rawH;auto bits=u16(14);
 if((hsize!=40&&hsize!=108&&hsize!=124)||hsize>size||!w||!h||w>8192||h>8192||u16(12)!=1||(bits!=24&&bits!=32)||u32(16)!=0||u32(32)!=0)return {};
 // Reject V5 embedded/linked profiles, whose extra data affects packed-DIB offsets.
 if(hsize==124&&(u32(112)!=0||u32(116)!=0))return {};
 std::uint64_t stride=((std::uint64_t(w)*bits+31)/32)*4;
 if(stride*h>size-hsize)return {};
 unsigned tw=w,th=h;
 if(w>edge||h>edge){if(w>=h){tw=edge;th=(std::max)(1u,unsigned(std::uint64_t(h)*edge/w));}else{th=edge;tw=(std::max)(1u,unsigned(std::uint64_t(w)*edge/h));}}
 Thumbnail out{tw,th,std::vector<std::uint8_t>(std::size_t(tw)*th*4),w,h};
 for(unsigned y=0;y<th;++y){auto sy=unsigned(std::uint64_t(y)*h/th);if(!top)sy=h-1-sy;
  for(unsigned x=0;x<tw;++x){auto sx=unsigned(std::uint64_t(x)*w/tw);auto p=std::size_t(hsize+stride*sy+std::uint64_t(sx)*(bits/8));auto q=(std::size_t(y)*tw+x)*4;
   out.bgra[q]=data[p];out.bgra[q+1]=data[p+1];out.bgra[q+2]=data[p+2];out.bgra[q+3]=255;}}
 return out;
}
}
