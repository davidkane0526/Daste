#pragma once
#include "McpSelectedImage.h"
#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace dk::app::mcp_setup {
// Accept *only* the bounded bitmap already used by the history card. There
// is no filename, source object, clipboard, screen or platform decoder here.
// Flatten before reduction, so fully transparent RGB never affects output.
class DisplayedPreview {
 unsigned width_=0,height_=0;
 std::vector<std::uint8_t> pixels_;
 void clear()noexcept{
  if(!pixels_.empty())selected_text::erase(reinterpret_cast<char*>(pixels_.data()),pixels_.size());
  pixels_.clear();width_=height_=0;
 }
public:
 DisplayedPreview()=default;
 DisplayedPreview(const DisplayedPreview&)=delete;
 DisplayedPreview& operator=(const DisplayedPreview&)=delete;
 ~DisplayedPreview(){clear();}
 static bool eligible(unsigned w,unsigned h,std::size_t n)noexcept{
  return w&&h&&w<=512&&h<=512&&n==w*h*4;
 }
 unsigned width()const noexcept{return width_;}
 unsigned height()const noexcept{return height_;}
 std::span<const std::uint8_t> bytes()const noexcept{return pixels_;}
 bool set(unsigned w,unsigned h,std::span<const std::uint8_t> input,bool premultiplied){
  clear();
  if(!eligible(w,h,input.size()))return false;
  const unsigned side=(std::max)(w,h),cap=selected_image::maxSide;
  auto scaled=[&](unsigned x){return side<=cap?x:(std::max)(1u,(x*cap+side/2)/side);};
  width_=scaled(w);height_=scaled(h);pixels_.resize(width_*height_*4);
  for(unsigned y=0;y<height_;++y)for(unsigned x=0;x<width_;++x){
   const auto x0=x*w/width_,x1=(x+1)*w/width_,y0=y*h/height_,y1=(y+1)*h/height_;
   const auto n=(x1-x0)*(y1-y0);
   unsigned channels[3]{};
   for(unsigned j=y0;j<y1;++j)for(unsigned i=x0;i<x1;++i){
    const auto src=4*(j*w+i);
    const unsigned a=input[src+3];
    for(unsigned c=0;c<3;++c){
     const unsigned v=input[src+c];
     channels[c]+=255-a+(premultiplied?(std::min)(a,v):(v*a+127)/255);
    }
   }
   const auto dst=4*(y*width_+x);
   for(unsigned c=0;c<3;++c)pixels_[dst+c]=static_cast<std::uint8_t>((channels[c]+n/2)/n);
   pixels_[dst+3]=255;
  }
  return true;
 }
 bool sameAs(const DisplayedPreview& other)const noexcept{
  return width_&&width_==other.width_&&height_==other.height_&&pixels_==other.pixels_;
 }
};
}
