#pragma once
#include <cstddef>
#include <cstdint>
#include <utility>
#include "../Models/HistoryPresentation.h"

namespace dk {
// DROPFILES is a 20-byte little-endian header followed by double-NUL UTF-16 paths.
// Never resolve, stat, open or extract icons from paths (including UNC paths).
inline FileList dropFiles(const std::uint8_t* data,std::size_t size){
 FileList out;
 if(!data||size<24||size>65536)return out;
 auto u32=[&](std::size_t p){return std::uint32_t(data[p])|(std::uint32_t(data[p+1])<<8)|(std::uint32_t(data[p+2])<<16)|(std::uint32_t(data[p+3])<<24);};
 auto p=std::size_t(u32(0));if(p<20||p>size-4||p%2||u32(16)==0||(size-p)%2)return {};
 std::u16string path;bool terminated=false;
 for(;p+1<size;p+=2){
   auto c=char16_t(unsigned(data[p])|(unsigned(data[p+1])<<8));
   if(!c){if(path.empty()){terminated=true;break;}if(out.names.size()<128)out.names.push_back(std::move(path));else out.truncated=true;path.clear();continue;}
   if(c<32||c==127)return {};
   if(c>=0xd800&&c<=0xdbff){if(p+3>=size)return {};auto next=char16_t(unsigned(data[p+2])|(unsigned(data[p+3])<<8));if(next<0xdc00||next>0xdfff)return {};path.push_back(c);path.push_back(next);p+=2;}
   else if(c>=0xdc00&&c<=0xdfff)return {};
   else path.push_back(c);
 }
 if(!terminated)return {};
 return out;
}
}
