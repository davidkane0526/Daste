#pragma once
#ifdef _WIN32
#include "Win32PngPixels.h"
#include "../Core/ClipboardImageFormat.h"
#include <limits>
#include <string_view>
namespace dk {
inline bool hdrFloatProfileAllowed(bool avif,HRESULT result,UINT contexts)noexcept{
 // AVIF requires positive confirmation that no profile overrides scRGB.
 // Preserve the pre-existing JPEG XR exception for unsupported queries.
 return !contexts&&(avif?result==S_OK:SUCCEEDED(result)||result==WINCODEC_ERR_UNSUPPORTEDOPERATION);
}
// Only exact named in-memory clipboard image formats. Never open paths,
// auto-discover arbitrary codecs, or interpret an untagged integer image as HDR.
inline Thumbnail extendedHdrThumbnail(std::string_view name,const std::uint8_t* data,std::size_t size,unsigned edge,const std::atomic<bool>* cancelled=nullptr){
 if(!extendedHdrName(name)||!data||size<16||size>8u*1024u*1024u||!edge||edge>2048||thumbnailCancelled(cancelled))return {};
 const bool jxr=clipboardImageCodec(name)==ClipboardImageCodec::jpegXr;
 if(jxr){if(data[0]!=0x49||data[1]!=0x49||data[2]!=0xbc||data[3]!=1)return {};}
 else if(std::memcmp(data+4,"ftyp",4)!=0)return {};
 const auto init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);if(FAILED(init))return {};
 struct CoScope{~CoScope(){CoUninitialize();}} co;
 try{
  using Microsoft::WRL::ComPtr;
  ComPtr<IWICImagingFactory> factory;ComPtr<IWICStream> stream;ComPtr<IWICBitmapDecoder> decoder;ComPtr<IWICBitmapFrameDecode> frame;
  if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.GetAddressOf())))||
     FAILED(factory->CreateStream(stream.GetAddressOf()))||FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(data),static_cast<DWORD>(size)))||
     FAILED(factory->CreateDecoder(jxr?GUID_ContainerFormatWmp:GUID_ContainerFormatHeif,nullptr,decoder.GetAddressOf()))||
     FAILED(decoder->Initialize(stream.Get(),WICDecodeMetadataCacheOnDemand))||FAILED(decoder->GetFrame(0,frame.GetAddressOf())))return {};
  UINT w=0,h=0,frames=0;WICPixelFormatGUID format{};
  if(FAILED(decoder->GetFrameCount(&frames))||frames!=1||FAILED(frame->GetSize(&w,&h))||!w||!h||w>8192||h>8192||
     std::uint64_t(w)*h>imagePixelLimit||FAILED(frame->GetPixelFormat(&format)))return {};
  const bool pq=IsEqualGUID(format,GUID_WICPixelFormat32bppR10G10B10A2HDR10)!=FALSE;
  // Windows HEIF extension can decode AVIF PQ/HLG directly to linear
  // scRGB half. Never apply PQ a second time or request a conversion from
  // ordinary integer SDR. Restrict this path to an actual AVIF major brand.
  const bool avifHalf=!jxr&&std::memcmp(data+8,"avif",4)==0&&IsEqualGUID(format,GUID_WICPixelFormat64bppRGBAHalf);
  const bool floating=avifHalf||(jxr&&(IsEqualGUID(format,GUID_WICPixelFormat64bppRGBAHalf)||IsEqualGUID(format,GUID_WICPixelFormat64bppRGBHalf)||
      IsEqualGUID(format,GUID_WICPixelFormat128bppRGBAFloat)||IsEqualGUID(format,GUID_WICPixelFormat128bppRGBFloat)||IsEqualGUID(format,GUID_WICPixelFormat96bppRGBFloat)));
  if(!pq&&!floating)return {}; // no guessed HEIF gain map or ordinary 8-bit decoder output
  if(floating){
   UINT contexts=0;const auto hr=frame->GetColorContexts(0,nullptr,&contexts);
   if(!hdrFloatProfileAllowed(avifHalf,hr,contexts))return {}; // unknown profile: don't assume scRGB
  }
  ComPtr<IWICFormatConverter> converter;IWICBitmapSource* source=frame.Get();
  if(floating&&!IsEqualGUID(format,GUID_WICPixelFormat128bppRGBAFloat)){
   if(FAILED(factory->CreateFormatConverter(converter.GetAddressOf()))||
      FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat128bppRGBAFloat,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return {};
   source=converter.Get();
  }
  const auto limit=(std::min)(edge,1024u);
  const unsigned tw=w>=h?(std::min)(w,limit):(std::max)(1u,unsigned(std::uint64_t(w)*(std::min)(h,limit)/h));
  const unsigned th=h>=w?(std::min)(h,limit):(std::max)(1u,unsigned(std::uint64_t(h)*(std::min)(w,limit)/w));
  Thumbnail out{tw,th,std::vector<std::uint8_t>(std::size_t(tw)*th*4),w,h};
  auto native=std::make_shared<std::vector<std::uint16_t>>(std::size_t(tw)*th*4);
  const unsigned stride=w*(pq?4u:16u);std::vector<std::uint8_t> row(stride);
  for(unsigned y=0;y<th;++y){
   if(thumbnailCancelled(cancelled))return {};
   WICRect scan{0,static_cast<INT>(std::uint64_t(y)*h/th),static_cast<INT>(w),1};
   if(FAILED(source->CopyPixels(&scan,stride,stride,row.data())))return {};
   for(unsigned x=0;x<tw;++x){
    const auto index=std::uint64_t(x)*w/tw;hdr_png::LinearRgb linear{};
    if(pq){std::uint32_t packed=0;std::memcpy(&packed,row.data()+index*4,4);linear=hdr_png::decodeWicHdr10(packed);}
    else{
     float rgba[4]{};std::memcpy(rgba,row.data()+index*16,16);
     for(float value:rgba)if(!std::isfinite(value))return {};
     const float a=(std::clamp)(rgba[3],0.f,1.f);
     auto composite=[&](float c){return (std::clamp)(c,-512.f,512.f)*a+1.f-a;};
     linear={composite(rgba[0]),composite(rgba[1]),composite(rgba[2])};
    }
    const auto i=(std::size_t(y)*tw+x)*4;
    (*native)[i]=hdr_png::half(linear.r);(*native)[i+1]=hdr_png::half(linear.g);(*native)[i+2]=hdr_png::half(linear.b);(*native)[i+3]=0x3c00;
    const auto peak=(std::max)({0.f,linear.r,linear.g,linear.b});
    out.bgra[i]=hdr_png::sdr(linear.b,peak);out.bgra[i+1]=hdr_png::sdr(linear.g,peak);out.bgra[i+2]=hdr_png::sdr(linear.r,peak);out.bgra[i+3]=255;
   }
  }
  out.hdrPixels=std::move(native);out.hdrWidth=tw;out.hdrHeight=th;out.hdrEncoding=pq?Thumbnail::HdrEncoding::pq:Thumbnail::HdrEncoding::scRgb;
  return out;
 }catch(...){return {};}
}
}
#endif
