#pragma once
#ifdef _WIN32
#include "../Core/DibPixels.h"
#include "../Core/HdrPngPixels.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cstring>
#pragma comment(lib,"windowscodecs.lib")
#pragma comment(lib,"ole32.lib")
namespace dk {
// In-memory PNG only. Worker-local COM objects. No file or network access.
inline Thumbnail pngThumbnail(const std::uint8_t* data,std::size_t size,unsigned edge=160,const std::atomic<bool>* cancelled=nullptr,std::size_t fullPixelBudget=0,bool retainHdr=false){
 static constexpr std::uint8_t sig[]={137,80,78,71,13,10,26,10};
 if(thumbnailCancelled(cancelled)||!data||size<33||size>8*1024*1024||!edge||edge>2048||std::memcmp(data,sig,8)!=0)return {};
 auto be=[&](std::size_t p){return (std::uint32_t(data[p])<<24)|(std::uint32_t(data[p+1])<<16)|(std::uint32_t(data[p+2])<<8)|data[p+3];};
 auto w=be(16),h=be(20);
 if(be(8)!=13||std::memcmp(data+12,"IHDR",4)!=0||!w||!h||w>8192||h>8192||std::uint64_t(w)*h>imagePixelLimit)return {};
 const auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 if(FAILED(hr))return {};
 struct CoScope{~CoScope(){CoUninitialize();}} scope;
 using Microsoft::WRL::ComPtr;
 ComPtr<IWICImagingFactory> factory;ComPtr<IWICStream> stream;ComPtr<IWICBitmapDecoder> decoder;ComPtr<IWICBitmapFrameDecode> frame;
 if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.GetAddressOf())))||
    FAILED(factory->CreateStream(stream.GetAddressOf()))||
    FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(data),static_cast<DWORD>(size)))||
    FAILED(factory->CreateDecoder(GUID_ContainerFormatPng,nullptr,decoder.GetAddressOf()))||
    FAILED(decoder->Initialize(stream.Get(),WICDecodeMetadataCacheOnDemand))||
    FAILED(decoder->GetFrame(0,frame.GetAddressOf())))return {};
 if(thumbnailCancelled(cancelled))return {};
 UINT actualW=0,actualH=0;if(FAILED(frame->GetSize(&actualW,&actualH))||actualW!=w||actualH!=h)return {};
 if(fullPixelBudget){
  if(std::uint64_t(w)*h>fullPixelBudget)return {};
  edge=8192;
 }
 unsigned tw=w,th=h;if(w>edge||h>edge){if(w>=h){tw=edge;th=(std::max)(1u,unsigned(std::uint64_t(h)*edge/w));}else{th=edge;tw=(std::max)(1u,unsigned(std::uint64_t(w)*edge/h));}}
 // Retain native HDR only in the dedicated preview, bounded independently of
 // card thumbnails and image composition. WIC must expose a true 16-bit RGB source.
 const auto transfer=retainHdr&&!fullPixelBudget?hdr_png::transfer2020(data,size):hdr_png::Transfer::none;
 if(transfer!=hdr_png::Transfer::none){
  try{
   WICPixelFormatGUID format{};
   if(SUCCEEDED(frame->GetPixelFormat(&format))&&(IsEqualGUID(format,GUID_WICPixelFormat48bppRGB)||IsEqualGUID(format,GUID_WICPixelFormat64bppRGBA))){
    // Sample original encoded 16-bit rows, without a WIC 8-bit conversion or
    // transfer-function-dependent scaler. Bounded nearest-neighbour preview.
    const auto limit=(std::min)(edge,1024u);
    const unsigned hw=w>=h?(std::min)(w,limit):(std::max)(1u,unsigned(std::uint64_t(w)*(std::min)(h,limit)/h));
    const unsigned hh=h>=w?(std::min)(h,limit):(std::max)(1u,unsigned(std::uint64_t(h)*(std::min)(w,limit)/w));
    ComPtr<IWICFormatConverter> high;
    if(SUCCEEDED(factory->CreateFormatConverter(high.GetAddressOf()))&&SUCCEEDED(high->Initialize(frame.Get(),GUID_WICPixelFormat64bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))){
     auto pixels=std::make_shared<std::vector<std::uint16_t>>(std::size_t(hw)*hh*4);
     std::vector<std::uint16_t> row(std::size_t(w)*4);
     Thumbnail hdr{hw,hh,std::vector<std::uint8_t>(std::size_t(hw)*hh*4),w,h};
     bool ok=true;
     for(unsigned y=0;y<hh;++y){
      if(thumbnailCancelled(cancelled))return {};
      WICRect scan{0,static_cast<INT>(std::uint64_t(y)*h/hh),static_cast<INT>(w),1};
      if(FAILED(high->CopyPixels(&scan,w*8,w*8,reinterpret_cast<BYTE*>(row.data())))){ok=false;break;}
      for(unsigned x=0;x<hw;++x){
       const auto* p=row.data()+4*(std::uint64_t(x)*w/hw);
       const auto linear=hdr_png::decode(p[0],p[1],p[2],p[3],transfer);const auto i=(std::size_t(y)*hw+x)*4;
       (*pixels)[i]=hdr_png::half(linear.r);(*pixels)[i+1]=hdr_png::half(linear.g);(*pixels)[i+2]=hdr_png::half(linear.b);(*pixels)[i+3]=0x3c00;
       const float peak=(std::max)({0.f,linear.r,linear.g,linear.b});
       hdr.bgra[i]=hdr_png::sdr(linear.b,peak);hdr.bgra[i+1]=hdr_png::sdr(linear.g,peak);hdr.bgra[i+2]=hdr_png::sdr(linear.r,peak);hdr.bgra[i+3]=255;
      }
     }
     if(ok){hdr.hdrPixels=std::move(pixels);hdr.hdrWidth=hw;hdr.hdrHeight=hh;hdr.hdrEncoding=transfer==hdr_png::Transfer::hlg?Thumbnail::HdrEncoding::hlg:Thumbnail::HdrEncoding::pq;return hdr;}
    }
   }
  }catch(...){/* Optional HDR allocation/decoder failure: preserve existing preview. */}
 }
 ComPtr<IWICBitmapScaler> scaler;IWICBitmapSource* source=frame.Get();
 if(tw!=w||th!=h){if(FAILED(factory->CreateBitmapScaler(scaler.GetAddressOf()))||FAILED(scaler->Initialize(source,tw,th,WICBitmapInterpolationModeFant)))return {};source=scaler.Get();}
 ComPtr<IWICFormatConverter> converter;
 if(FAILED(factory->CreateFormatConverter(converter.GetAddressOf()))||FAILED(converter->Initialize(source,GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return {};
 Thumbnail out{tw,th,std::vector<std::uint8_t>(std::size_t(tw)*th*4),w,h};
 if(thumbnailCancelled(cancelled)||FAILED(converter->CopyPixels(nullptr,tw*4,static_cast<UINT>(out.bgra.size()),out.bgra.data()))||thumbnailCancelled(cancelled))return {};
 for(std::size_t i=0;i<out.bgra.size();i+=4){if((i&16383u)==0&&thumbnailCancelled(cancelled))return {};unsigned a=out.bgra[i+3];for(unsigned k=0;k<3;++k)out.bgra[i+k]=static_cast<std::uint8_t>((out.bgra[i+k]*a+255*(255-a)+127)/255);out.bgra[i+3]=255;}
 return out;
}
}
#endif
