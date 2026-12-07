#include "DibThumbnail.h"
#include <cassert>
#include "ThumbnailSourceCache.h"
int main(){
 std::vector<std::uint8_t> b(56);b[0]=40;b[4]=2;b[8]=2;b[12]=1;b[14]=24;
 // 2x2, bottom row blue/green; top row red/white, padded rows.
 b[40]=255;b[44]=255;b[50]=255;b[51]=255;b[52]=255;b[53]=255;
 auto t=dk::dibThumbnail(b.data(),b.size());assert(t.width==2&&t.height==2&&t.bgra.size()==16);
 assert(t.bgra[0]==0&&t.bgra[1]==0&&t.bgra[2]==255&&t.bgra[3]==255);
 assert(t.bgra[8]==255&&t.bgra[9]==0&&t.bgra[10]==0);
 auto averaged=dk::dibThumbnail(b.data(),b.size(),1);assert(averaged.width==1&&averaged.height==1&&averaged.bgra[0]==128&&averaged.bgra[1]==128&&averaged.bgra[2]==128);
 for(std::size_t n=0;n<b.size();++n)assert(dk::dibThumbnail(b.data(),n).bgra.empty());
 auto x=b;x[16]=1;assert(dk::dibThumbnail(x.data(),x.size()).bgra.empty());x=b;x[4]=0;assert(dk::dibThumbnail(x.data(),x.size()).bgra.empty());
 x=b;x[8]=254;x[9]=x[10]=x[11]=255;t=dk::dibThumbnail(x.data(),x.size());assert(t.bgra[0]==255&&t.bgra[2]==0);
 x.assign(40+320*4,0);x[0]=40;x[4]=64;x[5]=1;x[8]=1;x[12]=1;x[14]=32;t=dk::dibThumbnail(x.data(),x.size());assert(t.width==160&&t.height==1&&t.bgra.size()==640);
 const unsigned w=3840,h=2160;std::vector<std::uint8_t> large(40+std::size_t(w)*h*4,0);
 auto set32=[&](unsigned p,unsigned v){for(unsigned i=0;i<4;++i)large[p+i]=static_cast<std::uint8_t>(v>>(8*i));};
 set32(0,40);set32(4,w);set32(8,h);large[12]=1;large[14]=32;
 auto uhd=dk::dibThumbnail(large.data(),large.size(),448);
 assert(uhd.width==448&&uhd.height==252&&uhd.originalWidth==w&&uhd.originalHeight==h&&uhd.bgra[3]==255);
 std::atomic<bool> cancelled{true};
 assert(dk::dibThumbnail(large.data(),large.size(),448,&cancelled).bgra.empty());
 cancelled.store(false);assert(dk::dibThumbnail(b.data(),b.size(),1,&cancelled).width==1);
 dk::ThumbnailSourceCache cache(1024);
 auto first=dk::dibThumbnail(b.data(),b.size(),2);
 assert(!cache.find(7,2,"CF_DIB",b.data(),b.size()));
 cache.store(7,2,"CF_DIB",b.data(),b.size(),first);
 auto hit=cache.find(7,2,"CF_DIB",b.data(),b.size());assert(hit&&hit->bgra==first.bgra);
 auto altered=b;altered[40]^=255;
 assert(!cache.find(7,2,"CF_DIB",altered.data(),altered.size()));
 assert(cache.count()==0&&cache.bytes()==0&&cache.hits()==1);
 for(int i=0;i<100;++i)cache.store(i,2,"CF_DIB",b.data(),b.size(),first);
 assert(cache.bytes()<=1024&&cache.count()<=48);
 assert(!cache.find(0,2,"CF_DIB",b.data(),b.size()));
}
