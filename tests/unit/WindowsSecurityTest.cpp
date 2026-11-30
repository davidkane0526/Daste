#include "SchannelHandshake.h"
#include <cassert>
int main(){using namespace dk::sync::win;
 auto a=randomId(),b=randomId();assert(a&&b&&a->size()==32&&*a!=*b&&(*a)[12]=='4');
 std::vector<std::uint8_t> secret{1,2,3,4};auto enc=protect(secret,true);assert(enc&&*enc!=secret);auto dec=protect(*enc,false);assert(dec&&*dec==secret);
 assert(!certificatePin(nullptr));SchannelHandshake bad(false,nullptr,std::string(64,'a'));assert(bad.advance({}).state==SchannelHandshake::State::Failed);
}
