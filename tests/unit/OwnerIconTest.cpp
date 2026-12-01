#include "OwnerIcon.h"
#include <cassert>
int main(){
 std::vector<std::uint8_t> b(dk::ownerIconBytes,255);b[0]=42;
 auto icon=dk::ownerIcon(b.data(),b.size());
 assert(icon.width==32&&icon.height==32&&icon.bgra.size()==4096&&icon.bgra[0]==42);
 assert(dk::ownerIcon(nullptr,b.size()).bgra.empty());
 assert(dk::ownerIcon(b.data(),b.size()-1).bgra.empty());
 b[7]=0;assert(dk::ownerIcon(b.data(),b.size()).bgra.empty());
}
