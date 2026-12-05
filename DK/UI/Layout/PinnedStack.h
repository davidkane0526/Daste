#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
namespace dk {
inline constexpr std::size_t maxVisiblePins=8;
inline constexpr std::size_t noPin=std::size_t(-1);
inline constexpr float pinGap=4.f;
inline constexpr float pinPeek(float width)noexcept{return width*.42f;}
inline constexpr float pinSpan(std::size_t n,float width)noexcept{return n?width+float(n-1)*(pinPeek(width)+pinGap):0.f;}
struct PinSlice{float x=0,width=0;};
class PinnedStack {
 std::array<float,maxVisiblePins> weights_{},from_{};
 std::size_t count_=0,front_=0;
 std::uint64_t start_=0;
 bool active_=false;
 void finish()noexcept{weights_.fill(0.f);if(count_)weights_[front_]=1.f;active_=false;}
public:
 void reset()noexcept{count_=front_=0;active_=false;weights_.fill(0.f);from_.fill(0.f);}
 void sync(std::size_t n)noexcept{n=(std::min)(n,maxVisiblePins);if(n!=count_){count_=n;front_=0;finish();}}
 std::size_t front()const noexcept{return count_?front_:noPin;}
 bool active()const noexcept{return active_;}
 void advance(std::uint64_t now,bool animate=true)noexcept{
  if(!active_)return;
  if(!animate||now-start_>=180){finish();return;}
  float t=float(now-start_)/180.f;t=t*t*(3.f-2.f*t);
  for(std::size_t i=0;i<count_;++i)weights_[i]=from_[i]*(1.f-t)+(i==front_?t:0.f);
 }
 void retarget(std::size_t index,std::uint64_t now,bool animate)noexcept{
  if(!count_)return;index=index<count_?index:0;
  if(index==front_){if(!animate)finish();return;}
  from_=weights_;front_=index;start_=now;active_=animate&&count_>1;
  if(!active_)finish();
 }
 PinSlice slice(std::size_t i,float left,float width)const noexcept{
  if(i>=count_)return {left,0.f};
  const float peek=pinPeek(width),extra=width-peek;
  for(std::size_t j=0;j<i;++j)left+=peek+extra*weights_[j]+pinGap;
  return {left,peek+extra*weights_[i]};
 }
 std::size_t hit(float x,float left,float width)const noexcept{
  for(std::size_t i=0;i<count_;++i){const auto r=slice(i,left,width);if(x>=r.x&&x<r.x+r.width)return i;}
  return noPin;
 }
};
}
