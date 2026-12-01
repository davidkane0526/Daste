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
}
