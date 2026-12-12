#pragma once
#ifdef _WIN32
#include "../Core/DibPixels.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cstring>
#pragma comment(lib,"windowscodecs.lib")
#pragma comment(lib,"ole32.lib")
namespace dk {
// In-memory PNG only. Worker-local COM objects. No file or network access.
inline Thumbnail pngThumbnail(const std::uint8_t* data,std::size_t size,unsigned edge=160,const std::atomic<bool>* cancelled=nullptr,std::size_t fullPixelBudget=0){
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
