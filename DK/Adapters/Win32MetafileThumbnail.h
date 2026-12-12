#pragma once
#ifdef _WIN32
#include <windows.h>
#include <atomic>
#include <cstring>
#include "../Core/DibPixels.h"

namespace dk::win32 {
// Render only the archived presentation. Never start an OLE server, resolve
// links, load color profiles, or replay driver escapes from a clipboard.
struct MetafilePlayback {
 const std::atomic_bool* cancel;
 unsigned remaining=50000;
 bool drew=false;
 static int CALLBACK play(HDC dc,HANDLETABLE* handles,const ENHMETARECORD* r,int count,LPARAM context){
  auto& state=*reinterpret_cast<MetafilePlayback*>(context);
  if(!state.remaining--||thumbnailCancelled(state.cancel))return 0;
  switch(r->iType){
   case EMR_HEADER:case EMR_EOF:case EMR_GDICOMMENT:case EMR_SETICMMODE:
   case EMR_SETICMPROFILEA:case EMR_SETICMPROFILEW:return 1;
   case EMR_ALPHABLEND:case EMR_SETLAYOUT:case EMR_TRANSPARENTBLT:case EMR_GRADIENTFILL:break;
   default:if(r->iType<EMR_MIN||r->iType>EMR_POLYTEXTOUTW)return 0;
  }
  if(r->iType>EMR_MAX||!PlayEnhMetaFileRecord(dc,handles,r,count))return 0;
  state.drew=true;return 1;
 }
};
inline Thumbnail metafileThumbnail(const std::uint8_t* bytes,std::size_t size,unsigned edge,const std::atomic_bool* cancel){
 if(!bytes||size<88||size>16*1024*1024||!edge||edge>2048||thumbnailCancelled(cancel))return {};
 ENHMETAHEADER header{};std::memcpy(&header,bytes,88);
 if(header.iType!=EMR_HEADER||header.dSignature!=ENHMETA_SIGNATURE||header.nBytes!=size||header.nRecords>50000)return {};
 const auto w=std::int64_t(header.rclBounds.right)-header.rclBounds.left+1;
 const auto h=std::int64_t(header.rclBounds.bottom)-header.rclBounds.top+1;
 if(w<=0||h<=0||w>32768||h>32768)return {};
 auto scale=[&](auto n){return unsigned((std::max)(std::int64_t(1),n*edge/(std::max)(w,h)));};
 const unsigned tw=scale(w),th=scale(h);
 Thumbnail out{tw,th,std::vector<std::uint8_t>(std::size_t(tw)*th*4),unsigned(w),unsigned(h)};
 auto emf=SetEnhMetaFileBits(static_cast<UINT>(size),bytes);
 if(!emf)return {};
 BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),LONG(tw),-LONG(th),1,32,BI_RGB};
 auto dc=CreateCompatibleDC(nullptr);void* pixels=nullptr;
 auto bitmap=dc?CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0):nullptr;
 bool ok=false;
 if(bitmap&&pixels){
  auto previous=SelectObject(dc,bitmap);
  if(previous&&previous!=HGDI_ERROR){
   std::memset(pixels,255,out.bgra.size());
   RECT rect{0,0,LONG(tw),LONG(th)};MetafilePlayback state{cancel};
   ok=EnumEnhMetaFile(dc,emf,MetafilePlayback::play,&state,&rect)&&state.drew&&!thumbnailCancelled(cancel);
   GdiFlush();if(ok)std::memcpy(out.bgra.data(),pixels,out.bgra.size());
   SelectObject(dc,previous);
  }
 }
 if(dc)DeleteDC(dc);
 if(bitmap)DeleteObject(bitmap);
 DeleteEnhMetaFile(emf);
 if(!ok)return {};
 for(std::size_t i=3;i<out.bgra.size();i+=4)out.bgra[i]=255;
 return out;
}
}
#endif
