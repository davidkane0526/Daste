#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace dk {
// Local original-format bytes only. Never serialize this into the sync wire.
struct LocalNamedFormat{std::string name;std::vector<std::uint8_t> bytes;};
using LocalNamedFormats=std::vector<LocalNamedFormat>;
inline constexpr std::size_t localNamedFormatLimit=512,localNamedByteLimit=256u*1024u*1024u;
// Local storage ceiling only. The portable sync payload limit is unchanged.
inline bool validLocalNamedFormats(const LocalNamedFormats& formats)noexcept{
 if(formats.empty()||formats.size()>localNamedFormatLimit)return false;
 std::size_t total=0;
 for(const auto& f:formats){if(f.name.empty()||f.name.size()>1024||f.name.find('\0')!=f.name.npos||f.bytes.empty()||f.bytes.size()>localNamedByteLimit-total)return false;total+=f.bytes.size();}
 return true;
}
}
