#include "ClipPayload.h"
#include <cassert>
int main() {
 using namespace dk::sync;
 std::vector<FormatData> input{{"CF_UNICODETEXT",{65,0,0,0}},{"PNG",{1,2,3}},{"HTML Format",{60,62}}};
 auto encoded=encodeClip(input); assert(encoded); auto decoded=decodeClip(*encoded); assert(decoded && *decoded==input);
 for(std::size_t n=0;n<encoded->size();++n) assert(!decodeClip(std::span(*encoded).first(n)));
 auto bad=*encoded; bad.push_back(0); assert(!decodeClip(bad));
 bad=*encoded; bad[3]=255; assert(!decodeClip(bad));
 bad=*encoded; bad[8]=255; assert(!decodeClip(bad));
 bad=*encoded; bad[12]='X'; assert(!decodeClip(bad));
 auto dup=input; dup.push_back(input.front()); assert(!encodeClip(dup));
 auto file=input; file[0].name="CF_HDROP"; assert(!encodeClip(file));
 auto empty=input; empty[0].bytes.clear(); assert(!encodeClip(empty));
 std::vector<FormatData> huge{{"PNG",std::vector<std::uint8_t>(payloadLimit,1)}}; assert(!encodeClip(huge));
 std::vector<FormatData> exact{{"PNG",std::vector<std::uint8_t>(payloadLimit-15,1)}};
 auto full=encodeClip(exact); assert(full&&full->size()==payloadLimit&&decodeClip(*full));
}
