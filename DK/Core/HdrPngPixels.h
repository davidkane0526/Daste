#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace dk::hdr_png {
// Only unambiguously identified 16-bit full-range BT.2020/PQ or HLG RGB(A).
// No inference from bit depth, ICC, or a file extension.
inline std::uint32_t be32(const std::uint8_t* p)noexcept{
 return (std::uint32_t(p[0])<<24)|(std::uint32_t(p[1])<<16)|(std::uint32_t(p[2])<<8)|p[3];
}
inline std::uint32_t crc32(const std::uint8_t* p,std::size_t size)noexcept{
 std::uint32_t c=0xffffffffu;
 for(std::size_t i=0;i<size;++i){c^=p[i];for(unsigned b=0;b<8;++b)c=(c>>1)^(0xedb88320u&(0u-(c&1u)));}
 return ~c;
}
enum class Transfer { none, pq, hlg };
inline Transfer transfer2020(const std::uint8_t* data,std::size_t size)noexcept{
 constexpr std::uint8_t sig[]={137,80,78,71,13,10,26,10};
 if(!data||size<33||size>8u*1024u*1024u||std::memcmp(data,sig,8)!=0||
    be32(data+8)!=13||std::memcmp(data+12,"IHDR",4)!=0||data[24]!=16||(data[25]!=2&&data[25]!=6))return Transfer::none;
 if(crc32(data+12,17)!=be32(data+29))return Transfer::none;
 Transfer found=Transfer::none;
 for(std::size_t at=33;at+12<=size;){
  const auto n=be32(data+at);if(n>size-at-12)return Transfer::none;
  const auto* type=data+at+4;
  if(std::memcmp(type,"IDAT",4)==0)return found;
  if(std::memcmp(type,"IEND",4)==0)return Transfer::none;
  // Conflicting legacy colour metadata is deliberately not interpreted here.
  if(std::memcmp(type,"iCCP",4)==0||std::memcmp(type,"sRGB",4)==0||std::memcmp(type,"tRNS",4)==0)return Transfer::none;
  if(std::memcmp(type,"cICP",4)==0){
   if(found!=Transfer::none||n!=4||crc32(type,8)!=be32(type+8))return Transfer::none;
   const auto* v=type+4;if(v[0]!=9||(v[1]!=16&&v[1]!=18)||v[2]!=0||v[3]!=1)return Transfer::none;
   found=v[1]==16?Transfer::pq:Transfer::hlg;
  }
  at+=12+std::size_t(n);
 }
 return Transfer::none;
}
inline bool isPq2020(const std::uint8_t* data,std::size_t size)noexcept{return transfer2020(data,size)==Transfer::pq;}
inline float pqToScRgb(float code)noexcept{
 // SMPTE ST 2084 EOTF: absolute 10000-nit scale, scRGB 1.0 = 80 nits.
 constexpr double m1=2610.0/16384,m2=2523.0/32,c1=3424.0/4096,c2=2413.0/128,c3=2392.0/128;
 const double v=std::pow((std::clamp)(double(code),0.0,1.0),1/m2);
 return float(125.0*std::pow((std::max)(v-c1,0.0)/(c2-c3*v),1/m1));
}
struct LinearRgb {float r,g,b;};
// BT.2100 HLG reference display: 1000 nit, gamma 1.2, zero black.
// HLG is relative; the reference rendering is deliberately not called absolute.
inline float hlgScene(float code)noexcept{
 constexpr float a=.17883277f,b=.28466892f,c=.55991073f;
 const float v=(std::clamp)(code,0.f,1.f);
 return v<=.5f?v*v/3.f:(std::exp((v-c)/a)+b)/12.f;
}
inline LinearRgb decode(std::uint16_t r,std::uint16_t g,std::uint16_t b,std::uint16_t alpha,Transfer transfer=Transfer::pq)noexcept{
 float x=0,y=0,z=0;
 if(transfer==Transfer::hlg){
  x=hlgScene(r/65535.f);y=hlgScene(g/65535.f);z=hlgScene(b/65535.f);
  const float scale=12.5f*std::pow((std::max)(0.f,.2627f*x+.6780f*y+.0593f*z),.2f);
  x*=scale;y*=scale;z*=scale;
 }else{x=pqToScRgb(r/65535.f);y=pqToScRgb(g/65535.f);z=pqToScRgb(b/65535.f);}
 const float a=alpha/65535.f,white=1-a;
 // Linear BT.2020 -> linear BT.709/scRGB. Preserve negative gamut excursions.
 return {(1.660491f*x-.587641f*y-.072850f*z)*a+white,
         (-.124550f*x+1.132900f*y-.008350f*z)*a+white,
         (-.018151f*x-.100579f*y+1.118730f*z)*a+white};
}
// WIC's explicitly identified HDR10 packed format places R in bits 20..29,
// G in 10..19, B in 0..9 and A in 30..31 (not the RGBA1010102 format).
inline LinearRgb decodeWicHdr10(std::uint32_t p)noexcept{
 auto expand=[](std::uint32_t v){return static_cast<std::uint16_t>((v*65535u+511u)/1023u);};
 return decode(expand((p>>20)&1023u),expand((p>>10)&1023u),expand(p&1023u),static_cast<std::uint16_t>((p>>30)*21845u));
}
inline std::uint16_t half(float f)noexcept{
 // Inputs are finite and bounded by the PQ EOTF/matrix. IEEE 754 round-to-nearest-even.
 std::uint32_t bits=0;std::memcpy(&bits,&f,4);
 const auto sign=std::uint16_t((bits>>16)&0x8000u);
 const int exp=int((bits>>23)&255u)-127+15;
 const auto frac=bits&0x7fffffu;
 if(exp<=0){
  if(exp< -10)return sign;
  const auto mant=frac|0x800000u;const unsigned shift=unsigned(14-exp);
  auto q=mant>>shift;const auto rem=mant&((1u<<shift)-1u),mid=1u<<(shift-1);
  if(rem>mid||(rem==mid&&(q&1)))++q;
  return std::uint16_t(sign|q);
 }
 if(exp>=31)return std::uint16_t(sign|0x7bffu);
 auto q=(std::uint32_t(exp)<<10)|(frac>>13);const auto rem=frac&8191u;
 if(rem>4096u||(rem==4096u&&(q&1)))++q;
 return std::uint16_t(sign|q);
}
inline std::uint8_t sdr(float x,float peak)noexcept{
 // Shared luminance headroom compresses highlights rather than hard clipping each channel.
 x=(std::clamp)(x/(1.f+peak),0.f,1.f);
 const float encoded=x<=.0031308f?12.92f*x:1.055f*std::pow(x,1.f/2.4f)-.055f;
 return static_cast<std::uint8_t>((std::clamp)(encoded*255.f+.5f,0.f,255.f));
}
}
