#include "PngThumbnail.h"
#include "../../DK/Adapters/Win32ExtendedHdrPixels.h"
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
 assert(!t.hdrPixels&&!dk::hdr_png::isPq2020(png,sizeof(png)));
 const std::uint8_t pq[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,2,0,0,0,1,16,6,0,0,0,164,178,163,201,0,0,0,4,99,73,67,80,9,16,0,1,77,35,35,254,0,0,0,28,73,68,65,84,120,1,1,17,0,238,255,0,192,128,192,128,192,128,255,255,0,0,0,0,0,0,255,255,72,251,7,189,14,36,208,119,0,0,0,0,73,69,78,68,174,66,96,130};
 assert(dk::hdr_png::isPq2020(pq,sizeof(pq)));
 auto broken=std::vector<std::uint8_t>(pq,pq+sizeof(pq));broken[41]=1;assert(!dk::hdr_png::isPq2020(broken.data(),broken.size()));
 auto native=dk::pngThumbnail(pq,sizeof(pq),160,nullptr,0,true);
 assert(native.width==2&&native.height==1&&native.hdrWidth==2&&native.hdrHeight==1&&native.hdrPixels&&native.hdrPixels->size()==8);
 const auto& fp=*native.hdrPixels;
 assert(fp[0]>0x3c00&&fp[0]==fp[1]&&fp[1]==fp[2]&&fp[3]==0x3c00);
 assert(fp[4]==0&&fp[5]==0&&fp[6]==0&&fp[7]==0x3c00);
 assert(!dk::pngThumbnail(pq,sizeof(pq)).hdrPixels);
 assert(native.hdrEncoding==dk::Thumbnail::HdrEncoding::pq&&native.storageBytes()==24);
 auto reducedHdr=dk::pngThumbnail(pq,sizeof(pq),1,nullptr,0,true);
 assert(reducedHdr.hdrWidth==1&&reducedHdr.hdrHeight==1&&reducedHdr.storageBytes()==12);
 auto hlg=std::vector<std::uint8_t>(pq,pq+sizeof(pq));hlg[42]=18;
 const auto checksum=dk::hdr_png::crc32(hlg.data()+37,8);
 for(unsigned i=0;i<4;++i)hlg[45+i]=static_cast<std::uint8_t>(checksum>>(24-8*i));
 assert(dk::hdr_png::transfer2020(hlg.data(),hlg.size())==dk::hdr_png::Transfer::hlg);
 auto relative=dk::pngThumbnail(hlg.data(),hlg.size(),160,nullptr,0,true);
 assert(relative.hdrPixels&&relative.hdrEncoding==dk::Thumbnail::HdrEncoding::hlg&&(*relative.hdrPixels)[0]>0x3c00);
 auto white=dk::hdr_png::decode(65535,65535,65535,65535,dk::hdr_png::Transfer::hlg);
 assert(std::abs(white.r-12.5f)<.01f&&std::abs(white.g-12.5f)<.01f);
 assert(std::abs(dk::hdr_png::hlgScene(.5f)-1.f/12)<.00001f);
 assert(std::abs(dk::hdr_png::pqToScRgb(.751827f)-12.5f)<.01f);
 assert(dk::hdr_png::half(1.f)==0x3c00&&dk::hdr_png::half(-2.f)==0xc000);
 const auto red=dk::hdr_png::decodeWicHdr10(0xfff00000u);
 assert(red.r>100.f&&red.g<0.f&&red.b<0.f);
 const auto black=dk::hdr_png::decodeWicHdr10(0xc0000000u);
 assert(black.r==0.f&&black.g==0.f&&black.b==0.f);
 assert(dk::extendedHdrName("image/jxr")&&!dk::extendedHdrName("FileNameW"));
 assert(!dk::extendedHdrThumbnail("image/jxr",pq,sizeof(pq),160).width);
 assert(!dk::extendedHdrThumbnail("image/avif",pq,sizeof(pq),160).width);
}
