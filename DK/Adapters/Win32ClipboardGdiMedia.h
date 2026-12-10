#pragma once
#include <windows.h>
#include <objidl.h>
#include <vector>
#include <cstdint>
#include <cstring>
#include <climits>
#include <string_view>
#include "../Core/LocalNamedClipboard.h"
namespace dk::win32 {
// Stable byte encoding of GDI media, not a serialized handle. Names are
// reserved for our own typed storage; never interpret legacy CF_* blobs
// as handles. A bitmap is normalized to a 32-bit top-down BI_RGB DIB.
inline DWORD namedGdiMedium(CLIPFORMAT id)noexcept{
 switch(id){
 case CF_BITMAP:case CF_DSPBITMAP:case CF_PALETTE:return TYMED_GDI;
 case CF_ENHMETAFILE:case CF_DSPENHMETAFILE:return TYMED_ENHMF;
 case CF_METAFILEPICT:case CF_DSPMETAFILEPICT:return TYMED_MFPICT;
 default:return TYMED_HGLOBAL;
 }
}
inline const char* gdiStoredName(CLIPFORMAT id)noexcept{
 switch(id){
 case CF_BITMAP:return "Daste.Media.V1/Bitmap";case CF_DSPBITMAP:return "Daste.Media.V1/DisplayBitmap";
 case CF_PALETTE:return "Daste.Media.V1/Palette";
 case CF_ENHMETAFILE:return "Daste.Media.V1/EnhancedMetafile";case CF_DSPENHMETAFILE:return "Daste.Media.V1/DisplayEnhancedMetafile";
 case CF_METAFILEPICT:return "Daste.Media.V1/Metafile";case CF_DSPMETAFILEPICT:return "Daste.Media.V1/DisplayMetafile";
 default:return nullptr;
 }
}
inline CLIPFORMAT gdiStoredId(std::string_view name)noexcept{
 for(auto id:{CF_BITMAP,CF_DSPBITMAP,CF_PALETTE,CF_ENHMETAFILE,CF_DSPENHMETAFILE,CF_METAFILEPICT,CF_DSPMETAFILEPICT}){
  const auto* n=gdiStoredName(static_cast<CLIPFORMAT>(id));if(n&&name==n)return static_cast<CLIPFORMAT>(id);
 }return 0;
}
inline bool gdiBitmapSize(const BITMAPINFOHEADER& h,std::size_t& size)noexcept{
 if(h.biSize!=sizeof(h)||h.biWidth<=0||h.biHeight>=0||h.biHeight==LONG_MIN||h.biPlanes!=1||h.biBitCount!=32||h.biCompression!=BI_RGB)return false;
 const auto w=static_cast<std::uint64_t>(h.biWidth),height=static_cast<std::uint64_t>(-h.biHeight);
 const auto bytes=w*height*4;
 if(bytes>localNamedByteLimit-sizeof(h))return false;size=static_cast<std::size_t>(bytes);return true;
}
inline bool captureGdiBytes(CLIPFORMAT id,const STGMEDIUM& m,std::size_t budget,std::vector<std::uint8_t>& out){
 if(!gdiStoredName(id)||m.tymed!=namedGdiMedium(id))return false;
 if(id==CF_BITMAP||id==CF_DSPBITMAP){
  BITMAP bm{};if(!m.hBitmap||GetObjectW(m.hBitmap,sizeof(bm),&bm)!=sizeof(bm)||bm.bmHeight<=0)return false;
  BITMAPINFO info{};auto& h=info.bmiHeader;h.biSize=sizeof(h);h.biWidth=bm.bmWidth;h.biHeight=-bm.bmHeight;h.biPlanes=1;h.biBitCount=32;h.biCompression=BI_RGB;
  std::size_t n=0;if(!gdiBitmapSize(h,n)||budget<sizeof(h)||n>budget-sizeof(h))return false;
  out.resize(sizeof(h)+n);
  HDC dc=GetDC(nullptr);if(!dc)return false;
  const int lines=GetDIBits(dc,m.hBitmap,0,static_cast<UINT>(bm.bmHeight),out.data()+sizeof(h),&info,DIB_RGB_COLORS);ReleaseDC(nullptr,dc);
  if(lines!=bm.bmHeight)return false;
  std::memcpy(out.data(),&h,sizeof(h));return true;
 }
 if(id==CF_PALETTE){
  const auto palette=reinterpret_cast<HPALETTE>(m.hBitmap);WORD count=0;
  if(!palette||GetObjectW(palette,sizeof(count),&count)!=sizeof(count)||!count)return false;
  const auto n=sizeof(WORD)*2+static_cast<std::size_t>(count)*sizeof(PALETTEENTRY);if(n>budget)return false;
  out.resize(n);WORD version=0x300;std::memcpy(out.data(),&version,2);std::memcpy(out.data()+2,&count,2);
  std::vector<PALETTEENTRY> entries(count);if(GetPaletteEntries(palette,0,count,entries.data())!=count)return false;
  std::memcpy(out.data()+4,entries.data(),entries.size()*sizeof(PALETTEENTRY));return true;
 }
 if(m.tymed==TYMED_ENHMF){
  const UINT n=GetEnhMetaFileBits(m.hEnhMetaFile,0,nullptr);if(!n||n>budget)return false;
  out.resize(n);return GetEnhMetaFileBits(m.hEnhMetaFile,n,out.data())==n;
 }
 if(!m.hMetaFilePict||GlobalSize(m.hMetaFilePict)<sizeof(METAFILEPICT))return false;
 auto* p=static_cast<METAFILEPICT*>(GlobalLock(m.hMetaFilePict));if(!p)return false;
 METAFILEPICT value=*p;GlobalUnlock(m.hMetaFilePict);
 const UINT n=GetMetaFileBitsEx(value.hMF,0,nullptr);constexpr std::size_t prefix=3*sizeof(LONG);
 if(!n||budget<prefix||n>budget-prefix)return false;
 out.resize(prefix+n);LONG fields[]{value.mm,value.xExt,value.yExt};std::memcpy(out.data(),fields,prefix);
 return GetMetaFileBitsEx(value.hMF,n,out.data()+prefix)==n;
}
inline bool restoreGdiBytes(CLIPFORMAT id,const std::vector<std::uint8_t>& bytes,STGMEDIUM& m)noexcept{
 m={};if(!gdiStoredName(id)||bytes.empty()||bytes.size()>localNamedByteLimit)return false;
 const auto kind=namedGdiMedium(id);
 if(id==CF_BITMAP||id==CF_DSPBITMAP){
  BITMAPINFO info{};if(bytes.size()<sizeof(BITMAPINFOHEADER))return false;std::memcpy(&info.bmiHeader,bytes.data(),sizeof(BITMAPINFOHEADER));
  std::size_t n=0;if(!gdiBitmapSize(info.bmiHeader,n)||bytes.size()!=sizeof(BITMAPINFOHEADER)+n)return false;
  void* pixels=nullptr;HBITMAP h=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
  if(!h||!pixels){if(h)DeleteObject(h);return false;}std::memcpy(pixels,bytes.data()+sizeof(BITMAPINFOHEADER),n);
  m.tymed=kind;m.hBitmap=h;return true;
 }
 if(id==CF_PALETTE){
  WORD version=0,count=0;if(bytes.size()<4)return false;std::memcpy(&version,bytes.data(),2);std::memcpy(&count,bytes.data()+2,2);
  if(version!=0x300||!count||bytes.size()!=4+static_cast<std::size_t>(count)*sizeof(PALETTEENTRY))return false;
  try{std::vector<WORD> aligned((bytes.size()+1)/2);std::memcpy(aligned.data(),bytes.data(),bytes.size());
   const auto h=CreatePalette(reinterpret_cast<const LOGPALETTE*>(aligned.data()));if(!h)return false;m.tymed=kind;m.hBitmap=reinterpret_cast<HBITMAP>(h);return true;}catch(...){return false;}
 }
 if(kind==TYMED_ENHMF){
  const auto h=SetEnhMetaFileBits(static_cast<UINT>(bytes.size()),bytes.data());if(!h)return false;m.tymed=kind;m.hEnhMetaFile=h;return true;
 }
 constexpr std::size_t prefix=3*sizeof(LONG);if(bytes.size()<=prefix)return false;LONG fields[3];std::memcpy(fields,bytes.data(),prefix);
 if(fields[0]<MM_TEXT||fields[0]>MM_ANISOTROPIC)return false;
 HMETAFILE meta=SetMetaFileBitsEx(static_cast<UINT>(bytes.size()-prefix),bytes.data()+prefix);if(!meta)return false;
 HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE,sizeof(METAFILEPICT));if(!h){DeleteMetaFile(meta);return false;}
 auto* p=static_cast<METAFILEPICT*>(GlobalLock(h));if(!p){GlobalFree(h);DeleteMetaFile(meta);return false;}
 *p={fields[0],fields[1],fields[2],meta};GlobalUnlock(h);m.tymed=kind;m.hMetaFilePict=h;return true;
}
}
