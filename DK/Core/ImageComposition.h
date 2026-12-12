#pragma once
#include "ClipboardPayload.h"
#include "DibPixels.h"
namespace dk {
// Inputs are opaque, top-down BGRA. Output is a packed bottom-up 32-bit
// CF_DIB. Account for white padding as well as decoded source pixels.
class ImageComposition {
 static constexpr std::size_t capacity=(ClipboardPayload::maxBytes-40)/4;
 std::vector<Thumbnail> images_;
 unsigned width_=0,height_=0;
 bool horizontal_;
 std::size_t left_=capacity;
public:
 explicit ImageComposition(bool horizontal):horizontal_(horizontal){}
 std::size_t remaining()const noexcept{return left_;}
 bool append(Thumbnail image){
  const auto w=image.width,h=image.height;
  if(!w||!h||w>8192||h>8192||w*h>left_||image.bgra.size()!=4u*w*h)return false;
  const auto width=horizontal_?width_+w:(std::max)(width_,w);
  const auto height=horizontal_?(std::max)(height_,h):height_+h;
  if(width>8192||height>8192||width*height>capacity)return false;
  images_.push_back(std::move(image));
  width_=width;height_=height;left_-=w*h;
  return true;
 }
 ClipboardPayload finish()const{
  if(images_.size()<2)return {};
  std::vector<std::uint8_t> dib(40+4*width_*height_,255);
  std::fill_n(dib.begin(),40,0);
  auto put=[&](unsigned at,unsigned n){
   for(unsigned i=0;i<4;++i)dib[at+i]=static_cast<std::uint8_t>(n>>(8*i));
  };
  put(0,40);put(4,width_);put(8,height_);dib[12]=1;dib[14]=32;put(20,4*width_*height_);
  unsigned x=0,y=0;
  for(const auto& image:images_){
   for(unsigned row=0;row<image.height;++row){
    auto offset=40+4*((height_-1-y-row)*width_+x);
    std::copy_n(image.bgra.data()+4*row*image.width,4*image.width,dib.data()+offset);
   }
   if(horizontal_)x+=image.width;else y+=image.height;
  }
  ClipboardPayload result;
  if(result.add(ClipboardFormatId::dib,std::move(dib))!=ClipboardPayloadStatus::ok)return {};
  return result;
 }
};
}
