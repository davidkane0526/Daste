#include "OwnerIcon.h"
#include <cassert>
int main(){
 std::vector<std::uint8_t> b(dk::ownerIconBytes,255);b[0]=42;
 auto icon=dk::ownerIcon(b.data(),b.size());
 assert(icon.width==64&&icon.height==64&&icon.bgra.size()==16384&&icon.bgra[0]==42);
 assert(dk::ownerIcon(nullptr,b.size()).bgra.empty());
 assert(dk::ownerIcon(b.data(),b.size()-1).bgra.empty());
 std::vector<std::uint8_t> old(4096,255);assert(dk::ownerIcon(old.data(),old.size()).width==32);
 b[7]=0;assert(dk::ownerIcon(b.data(),b.size()).bgra.empty());
 std::vector<std::uint8_t> black(dk::ownerIconBytes,0),white(dk::ownerIconBytes,255);black[0]=50;white[0]=177;white[1]=white[2]=127;
 auto alpha=dk::iconAlpha(black.data(),white.data(),black.size());assert(alpha.size()==dk::ownerIconBytes&&alpha[0]==50&&alpha[3]==128&&alpha[7]==0);
 auto shared=dk::sharedOwnerIcon(alpha.data(),alpha.size());assert(shared.premultiplied&&shared.width==64);alpha[0]=255;assert(dk::sharedOwnerIcon(alpha.data(),alpha.size()).bgra.empty());
}
