#include "PngThumbnail.h"
#include "ArchiveImageFixtures.h"
#include "../../DK/Adapters/Win32ExtendedHdrPixels.h"
#include <cassert>
#include <iostream>
#include "AvifHdrFixtures.h"
namespace {
// Independent native probe. The optional HEIF/AV1 extensions need not exist
// in Windows CI; on a capable system, returning an empty thumbnail must fail.
bool nativeAvifHalf(const std::uint8_t* bytes,UINT len){
 using Microsoft::WRL::ComPtr;
 ComPtr<IWICImagingFactory> factory;ComPtr<IWICStream> stream;
 ComPtr<IWICBitmapDecoder> decoder;ComPtr<IWICBitmapFrameDecode> frame;
 WICPixelFormatGUID format{};UINT contexts=0;WICRect first{0,0,64,1};BYTE row[64*8]{};
 return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.GetAddressOf())))&&
  SUCCEEDED(factory->CreateStream(stream.GetAddressOf()))&&SUCCEEDED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes),len))&&
  SUCCEEDED(factory->CreateDecoder(GUID_ContainerFormatHeif,nullptr,decoder.GetAddressOf()))&&
  SUCCEEDED(decoder->Initialize(stream.Get(),WICDecodeMetadataCacheOnDemand))&&SUCCEEDED(decoder->GetFrame(0,frame.GetAddressOf()))&&
  SUCCEEDED(frame->GetPixelFormat(&format))&&IsEqualGUID(format,GUID_WICPixelFormat64bppRGBAHalf)&&
  frame->GetColorContexts(0,nullptr,&contexts)==S_OK&&contexts==0&&
  SUCCEEDED(frame->CopyPixels(&first,sizeof(row),sizeof(row),row));
}
template<std::size_t N>void checkAvif(const std::uint8_t(&bytes)[N],bool red){
 if(!nativeAvifHalf(bytes,static_cast<UINT>(N))){
  std::cout<<"SKIP native AVIF half: no compatible WIC output for "<<(red?"PQ":"HLG")<<"\n";return;
 }
 const auto t=dk::extendedHdrThumbnail("image/avif",bytes,N,16);
 assert(t.width==16&&t.height==16&&t.hdrWidth==16&&t.hdrHeight==16&&t.hdrPixels);
 assert(t.hdrEncoding==dk::Thumbnail::HdrEncoding::scRgb&&t.hdrPixels->size()==16*16*4);
 const auto& c=*t.hdrPixels;
 assert(c[0]>0x3c00&&c[0]<0x7c00&&c[3]==0x3c00);
 if(red)assert((c[2]>=0x8000||c[2]<0x3c00)&&t.bgra.at(2)>t.bgra.at(0));
 else assert(c[0]==c[1]&&c[1]==c[2]);
}
}
int main(){
 const auto& png=dk::test_image::png;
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
 const auto& pq=dk::test_image::pq;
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
 assert(dk::hdrFloatProfileAllowed(true,S_OK,0));
 assert(!dk::hdrFloatProfileAllowed(true,S_OK,1)&&!dk::hdrFloatProfileAllowed(true,S_FALSE,0));
 assert(!dk::hdrFloatProfileAllowed(true,WINCODEC_ERR_UNSUPPORTEDOPERATION,0));
 assert(dk::hdrFloatProfileAllowed(false,WINCODEC_ERR_UNSUPPORTEDOPERATION,0));
 const auto init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);assert(SUCCEEDED(init));
 checkAvif(dk::test_image::pqRedAvif,true);
 checkAvif(dk::test_image::hlgGreyAvif,false);
 const auto& sdr=dk::test_image::sdrGreyAvif;
 assert(!dk::extendedHdrThumbnail("image/avif",sdr,sizeof(sdr),16).hdrPixels);
 assert(!dk::extendedHdrThumbnail("FileNameW",dk::test_image::pqRedAvif,sizeof(dk::test_image::pqRedAvif),16).width);
 CoUninitialize();
}
