#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace dk::sync {
struct FormatData { std::string name; std::vector<std::uint8_t> bytes; bool operator==(const FormatData&) const=default; };
inline constexpr std::size_t payloadLimit=16*1024*1024, formatLimit=16;
// Explicit allowlist; do not accept file paths, OLE objects or arbitrary registered formats.
inline bool allowedFormat(std::string_view n) {
 return n=="CF_UNICODETEXT" || n=="CF_TEXT" || n=="CF_DIB" || n=="CF_DIBV5" || n=="PNG" || n=="HTML Format" || n=="Rich Text Format";
}
inline void put32(std::vector<std::uint8_t>& v,std::uint32_t n) {
 for(int s=24;s>=0;s-=8) v.push_back(static_cast<std::uint8_t>(n>>s));
}
inline bool get32(std::span<const std::uint8_t> v,std::size_t& p,std::uint32_t& n) {
 if(p>v.size()||v.size()-p<4) return false;
 n=0; for(int i=0;i<4;++i) n=(n<<8)|v[p++]; return true;
}
inline std::optional<std::vector<std::uint8_t>> encodeClip(std::span<const FormatData> formats) {
 if(formats.empty()||formats.size()>formatLimit) return {};
 std::size_t size=4;
 for(std::size_t i=0;i<formats.size();++i) {
  const auto& f=formats[i];
  if(!allowedFormat(f.name)||f.bytes.empty()||f.bytes.size()>payloadLimit||size>payloadLimit-8-f.name.size()||f.bytes.size()>payloadLimit-size-8-f.name.size()) return {};
  for(std::size_t j=0;j<i;++j) if(formats[j].name==f.name) return {};
  size+=8+f.name.size()+f.bytes.size();
 }
 std::vector<std::uint8_t> out; out.reserve(size); put32(out,static_cast<std::uint32_t>(formats.size()));
 for(const auto& f:formats) {
  put32(out,static_cast<std::uint32_t>(f.name.size())); put32(out,static_cast<std::uint32_t>(f.bytes.size()));
  out.insert(out.end(),f.name.begin(),f.name.end()); out.insert(out.end(),f.bytes.begin(),f.bytes.end());
 }
 return out;
}
inline std::optional<std::vector<FormatData>> decodeClip(std::span<const std::uint8_t> bytes) {
 if(bytes.size()>payloadLimit) return {};
 std::size_t p=0; std::uint32_t count=0;
 if(!get32(bytes,p,count)||count==0||count>formatLimit) return {};
 std::vector<FormatData> out; out.reserve(count);
 for(std::uint32_t i=0;i<count;++i) {
  std::uint32_t n=0,b=0;
  if(!get32(bytes,p,n)||!get32(bytes,p,b)||!n||n>64||!b||n>bytes.size()-p||b>bytes.size()-p-n) return {};
  std::string name(reinterpret_cast<const char*>(bytes.data()+p),n); p+=n;
  if(!allowedFormat(name)||std::any_of(out.begin(),out.end(),[&](const auto& f){return f.name==name;})) return {};
  out.push_back({std::move(name),{bytes.begin()+p,bytes.begin()+p+b}}); p+=b;
 }
 if(p!=bytes.size()) return {};
 return out;
}
}
