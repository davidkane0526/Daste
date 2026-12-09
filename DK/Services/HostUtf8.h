#pragma once
#include <string>
#include <string_view>
#include <optional>
#include <cstdint>
namespace dk::sync::host {
// Native compatibility conversion; no lossy narrowing or path canonicalization.
inline std::optional<std::string> hostUtf8(std::wstring_view s){
 std::string out;
 for(std::size_t i=0;i<s.size();++i){
  auto c=static_cast<std::uint32_t>(s[i]);
  if constexpr(sizeof(wchar_t)==2){
   if(c>=0xd800&&c<=0xdbff){
    if(++i==s.size())return {};
    auto low=static_cast<std::uint32_t>(s[i]);if(low<0xdc00||low>0xdfff)return {};
    c=0x10000+((c-0xd800)<<10)+(low-0xdc00);
   }
  }
  if(!c||c>0x10ffff||(c>=0xd800&&c<=0xdfff))return {};
  if(c<0x80)out.push_back(char(c));
  else if(c<0x800){out.push_back(char(0xc0|(c>>6)));out.push_back(char(0x80|(c&63)));}
  else if(c<0x10000){out.push_back(char(0xe0|(c>>12)));out.push_back(char(0x80|((c>>6)&63)));out.push_back(char(0x80|(c&63)));}
  else{out.push_back(char(0xf0|(c>>18)));out.push_back(char(0x80|((c>>12)&63)));out.push_back(char(0x80|((c>>6)&63)));out.push_back(char(0x80|(c&63)));}
 }
 return out;
}
}
