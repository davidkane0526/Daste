#pragma once
#include "../Core/ClipboardPayload.h"
#include <optional>
namespace dk {
// DROPFILES is a 20-byte Win32 wire structure, not an OS handle.
// Compose same-encoding path lists in selection order; never open the files.
// Mixed ANSI/Unicode lists require an explicit platform conversion.
inline std::optional<std::vector<std::uint8_t>> composeFileDrops(const std::vector<std::vector<std::uint8_t>>& drops){
 if(drops.empty())return {};
 auto u32=[](const auto& v,std::size_t at){return std::uint32_t(v[at])|(std::uint32_t(v[at+1])<<8)|(std::uint32_t(v[at+2])<<16)|(std::uint32_t(v[at+3])<<24);};
 std::vector<std::uint8_t> out(20);out[0]=20;
 std::size_t unit=0,entries=0;
 for(const auto& d:drops){
  if(d.size()<22)return {};
  auto offset=u32(d,0);const auto width=u32(d,16)?2u:1u;
  if(!unit){unit=width;out[16]=width==2?1:0;}
  if(unit!=width||offset<20||offset>=d.size()||(unit==2&&offset%2)||(d.size()-offset)%unit)return {};
  bool inName=false,hadName=false,ended=false;
  for(std::size_t i=offset;i<d.size();i+=unit){
   const bool zero=d[i]==0&&(unit==1||d[i+1]==0);
   if(zero&&!inName){if(!hadName)return {};ended=true;break;}
   if(zero){inName=false;hadName=true;if(++entries>4096)return {};}
   else inName=true;
   if(out.size()>ClipboardPayload::maxBytes-2*unit)return {};
   out.insert(out.end(),d.begin()+i,d.begin()+i+unit);
  }
  if(!ended)return {};
 }
 out.insert(out.end(),unit,0);return out;
}
}
