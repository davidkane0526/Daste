#include "PngThumbnail.h"
#include <cassert>
int main(){
 const std::uint8_t png[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,2,0,0,0,1,8,6,0,0,0,244,34,127,138,0,0,0,15,73,68,65,84,120,156,99,248,207,192,240,31,8,27,0,16,121,3,126,125,99,206,215,0,0,0,0,73,69,78,68,174,66,96,130};
 auto t=dk::pngThumbnail(png,sizeof(png));
 assert(t.width==2&&t.height==1&&t.bgra.size()==8);
 assert(t.bgra[0]==0&&t.bgra[1]==0&&t.bgra[2]==255&&t.bgra[3]==255);
 assert(t.bgra[4]==127&&t.bgra[5]==255&&t.bgra[6]==127&&t.bgra[7]==255);
 assert(dk::pngThumbnail(png,8).bgra.empty());
 std::atomic<bool> cancelled{true};assert(dk::pngThumbnail(png,sizeof(png),160,&cancelled).bgra.empty());
 assert(dk::pngThumbnail(png,sizeof(png),1,nullptr,1).bgra.empty());
 assert(dk::pngThumbnail(png,sizeof(png),1,nullptr,2).bgra==t.bgra);
 auto reduced=dk::pngThumbnail(png,sizeof(png),1);assert(reduced.width==1&&reduced.height==1);
}
