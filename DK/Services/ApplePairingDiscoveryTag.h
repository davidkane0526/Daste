#pragma once
#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <string_view>

namespace dk::sync::apple {
using DiscoveryKey=std::array<std::uint8_t,16>;
using DiscoveryTag=std::array<std::uint8_t,6>;

// Apple Remote Pairing advertises a truncated SipHash-2-4 tag over the
// advertised identifier. This identifies candidates only, since an observed
// advertisement can be replayed independently of the actual connection.
inline DiscoveryTag discoveryTag(const DiscoveryKey& key,std::string_view identifier) noexcept{
 auto word=[](const std::uint8_t* bytes){
  std::uint64_t value=0;
  for(unsigned i=0;i<8;++i)value|=std::uint64_t{bytes[i]}<<(8*i);
  return value;
 };
 auto v0=0x736f6d6570736575ULL^word(key.data());
 auto v1=0x646f72616e646f6dULL^word(key.data()+8);
 auto v2=0x6c7967656e657261ULL^word(key.data());
 auto v3=0x7465646279746573ULL^word(key.data()+8);
 auto round=[&]{
  v0+=v1;v1=std::rotl(v1,13)^v0;v0=std::rotl(v0,32);
  v2+=v3;v3=std::rotl(v3,16)^v2;
  v0+=v3;v3=std::rotl(v3,21)^v0;
  v2+=v1;v1=std::rotl(v1,17)^v2;v2=std::rotl(v2,32);
 };
 auto mix=[&](std::uint64_t value){v3^=value;round();round();v0^=value;};
 const auto* bytes=reinterpret_cast<const std::uint8_t*>(identifier.data());
 std::size_t offset=0;
 for(;identifier.size()-offset>=8;offset+=8)mix(word(bytes+offset));
 std::uint64_t finalWord=std::uint64_t{identifier.size()&0xff}<<56;
 for(unsigned i=0;offset+i<identifier.size();++i)finalWord|=std::uint64_t{bytes[offset+i]}<<(8*i);
 mix(finalWord);
 v2^=0xff;
 for(unsigned i=0;i<4;++i)round();
 const auto hash=v0^v1^v2^v3;
 DiscoveryTag tag{};
 for(unsigned i=0;i<tag.size();++i)tag[i]=static_cast<std::uint8_t>(hash>>(8*(tag.size()-1-i)));
 return tag;
}

inline bool matchesDiscoveryTag(const DiscoveryKey& key,std::string_view identifier,std::span<const std::uint8_t> offered) noexcept{
 if(identifier.empty()||identifier.size()>255||offered.size()!=DiscoveryTag{}.size())return false;
 const auto expected=discoveryTag(key,identifier);
 unsigned difference=0;
 for(std::size_t i=0;i<expected.size();++i)difference|=expected[i]^offered[i];
 return difference==0;
}
}
