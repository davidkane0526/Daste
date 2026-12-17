#include "ApplePairingDiscoveryTag.h"
#include <cassert>

int main(){
 using namespace dk::sync::apple;
 DiscoveryKey key{};
 for(unsigned i=0;i<key.size();++i)key[i]=static_cast<std::uint8_t>(i);
 // SipHash-2-4 reference vectors, truncated in Apple discovery wire order.
 assert((discoveryTag(key,{})==DiscoveryTag{0xdb,0x47,0xdd,0x0e,0x0e,0x31}));
 const std::string_view identifier("\0\1\2\3\4\5\6\7\10\11\12\13\14\15\16",15);
 const DiscoveryTag tag{0xca,0x61,0x49,0xbe,0x45,0xe5};
 assert(discoveryTag(key,identifier)==tag);
 assert(matchesDiscoveryTag(key,identifier,tag));
 key.front()^=1;
 assert(!matchesDiscoveryTag(key,identifier,tag));
 key.front()^=1;
 assert(!matchesDiscoveryTag(key,identifier.substr(1),tag));
 assert(!matchesDiscoveryTag(key,{},tag));
 assert(!matchesDiscoveryTag(key,identifier,std::span(tag).first(5)));
}
