#pragma once
#include "McpSelectedText.h"
#include <algorithm>
#include <memory>
#include <new>
#include <span>
#include <string>

namespace dk::app::selected_image {
// Only an already displayed, explicitly approved, flattened preview. No
// paths, encoded input, EXIF, ICC, alpha channel or native bitmap handles.
inline constexpr unsigned maxSide=256;
inline constexpr std::size_t wireSize=6+maxSide*maxSide*3;
inline constexpr std::size_t maxResponse=288*1024;
class Frame {
 std::unique_ptr<unsigned char[]> bytes_{new(std::nothrow) unsigned char[wireSize]{}};
public:
 std::size_t wireBytes()const noexcept{return wireSize;}
 Frame()=default;
 Frame(const Frame&)=delete;
 Frame& operator=(const Frame&)=delete;
 ~Frame(){clear();}
 unsigned char* data()noexcept{return bytes_.get();}
 void clear()noexcept{
  if(bytes_)selected_text::erase(reinterpret_cast<char*>(bytes_.get()),wireSize);
 }
 unsigned width()const noexcept{return bytes_?unsigned(bytes_[4])+1:0;}
 unsigned height()const noexcept{return bytes_?unsigned(bytes_[5])+1:0;}
 bool valid()const noexcept{
  if(!bytes_||bytes_[0]!='D'||bytes_[1]!='S'||bytes_[2]!='I'||bytes_[3]!=1)return false;
  const auto used=6+3*width()*height();
  return used<=wireSize&&std::all_of(bytes_.get()+used,bytes_.get()+wireSize,[](auto c){return c==0;});
 }
 bool receive(const Frame& approved)noexcept{
  if(!bytes_||!approved.bytes_)return false;
  std::copy_n(approved.bytes_.get(),wireSize,bytes_.get());return true;
 }
 bool set(unsigned w,unsigned h,std::span<const std::uint8_t> bgra)noexcept{
  clear();
  if(!bytes_||!w||w>maxSide||!h||h>maxSide||bgra.size()!=w*h*4)return false;
  for(std::size_t offset=3;offset<bgra.size();offset+=4)if(bgra[offset]!=255)return false;
  bytes_[0]='D';bytes_[1]='S';bytes_[2]='I';bytes_[3]=1;
  bytes_[4]=static_cast<unsigned char>(w-1);bytes_[5]=static_cast<unsigned char>(h-1);
  std::size_t out=6;
  for(std::size_t i=0;i<bgra.size();i+=4){
   bytes_[out++]=bgra[i+2];bytes_[out++]=bgra[i+1];bytes_[out++]=bgra[i];
  }
  return true;
 }
 std::span<const unsigned char> rgb()const noexcept{
  if(!valid())return {};
  return {bytes_.get()+6,width()*height()*3u};
 }
};

// Construct a new PNG from validated RGB8 samples ONLY. Single IDAT,
// zlib stored blocks, no external codec, source chunks or optional metadata.
// Worst case 256*(1+3*256) scanline bytes + 83 bytes -> 262,596 base64
// characters. Never increase the JSON request limit for image responses.
inline std::string pngBase64(const Frame& frame){
 const auto rgb=frame.rgb();if(rgb.empty())return {};
 const unsigned row=frame.width()*3+1,raw=row*frame.height();
 const unsigned blocks=(raw+65534)/65535;
 std::string png{"\x89PNG\r\n\x1a\n",8};
 png.reserve(63u+raw+5u*blocks);
 auto byte=[&](unsigned b){png+=static_cast<char>(b&255u);};
 auto big=[&](unsigned n){byte(n>>24);byte(n>>16);byte(n>>8);byte(n);};
 auto little=[&](unsigned n){byte(n);byte(n>>8);};
 auto crc=[&](std::size_t from){
  std::uint32_t r=0xffffffffu;
  for(;from<png.size();++from){
   r^=static_cast<unsigned char>(png[from]);
   for(int i=0;i<8;++i)r=(r>>1)^((r&1u)?0xedb88320u:0u);
  }
  big(r^0xffffffffu);
 };
 big(13);png+="IHDR";big(frame.width());big(frame.height());
 byte(8);byte(2);byte(0);byte(0);byte(0);crc(12);
 big(6+5*blocks+raw);const auto start=png.size();png+="IDAT";byte(0x78);byte(1);
 std::size_t pixel=0;
 unsigned a=1,b=0;
 for(unsigned pos=0;pos<raw;){
  const unsigned count=(std::min)(65535u,raw-pos);
  byte(pos+count==raw?1:0);little(count);little(~count);
  for(unsigned i=0;i<count;++i,++pos){
   const auto x=pos%row?rgb[pixel++]:0u;
   byte(x);a=(a+x)%65521u;b=(b+a)%65521u;
  }
 }
 big((b<<16)|a);crc(start);big(0);png+="IEND";crc(png.size()-4);
 constexpr auto table="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
 std::string encoded;encoded.reserve(((png.size()+2)/3)*4);
 const auto get=[&](std::size_t i){return i<png.size()?static_cast<unsigned char>(png[i]):0u;};
 for(std::size_t i=0;i<png.size();i+=3){
  const auto n=(get(i)<<16)|(get(i+1)<<8)|get(i+2);
  encoded+=table[n>>18];encoded+=table[(n>>12)&63];
  encoded+=i+1<png.size()?table[(n>>6)&63]:'=';
  encoded+=i+2<png.size()?table[n&63]:'=';
 }
 selected_text::erase(png.data(),png.size());return encoded;
}
}
