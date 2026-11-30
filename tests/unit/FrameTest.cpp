#include "Frame.h"
#include <array>
#include <cassert>
int main(){
 using namespace dk::sync;
 std::array<std::uint8_t,12> b{0,0,0,10,0,1,0,4,0,0,0,2};
 auto h=parseHeader(b); assert(h && h->metadataSize==2 && h->type==Type::ClipCreate);
 assert(complete(*h,10) && !complete(*h,9));
 assert(!parseHeader(std::span(b).first(11)));
 auto bad=b; bad[5]=2; assert(!parseHeader(bad));
 bad=b; bad[7]=0; assert(!parseHeader(bad));
 bad=b; bad[7]=15; assert(!parseHeader(bad));
 bad=b; bad[11]=11; assert(!parseHeader(bad));
 bad=b; bad[0]=255; assert(!parseHeader(bad));
 bad=b; bad[1]=2; bad[9]=2; assert(!parseHeader(bad));
 bad=b; bad[1]=5; bad[7]=11; assert(!parseHeader(bad));
}
