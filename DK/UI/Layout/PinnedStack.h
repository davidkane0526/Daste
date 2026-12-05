#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
namespace dk {
inline constexpr std::size_t maxVisiblePins=8,noPin=std::size_t(-1);
inline constexpr float pinGap=4.f;
inline constexpr float pinPeek(float width)noexcept{return width*.30f;}
inline constexpr float pinPitch(float width)noexcept{return pinPeek(width)+pinGap;}
inline constexpr float pinSpan(std::size_t n,float width)noexcept{return n?width+float(n-1)*pinPitch(width):0.f;}
struct PinPose{
 float x=0,y=0,scale=1,skew=0,width=0,height=0;
 float right()const noexcept{return x+width*scale;}
 float bottom()const noexcept{return y+height*scale+width*skew;}
 float localX(float sx)const noexcept{return (sx-x)/scale;}
 float localY(float sx,float sy)const noexcept{return (sy-y-skew*localX(sx))/scale;}
 bool contains(float sx,float sy,float radius=0)const noexcept{
  if(width<=0||height<=0)return false;
  const float u=localX(sx),v=localY(sx,sy);
  if(u<0||u>=width||v<0||v>=height)return false;
  const float r=(std::min)(radius,(std::min)(width,height)*.5f);
  if(r<=0)return true;
  const float cx=(std::max)(r,(std::min)(u,width-r)),cy=(std::max)(r,(std::min)(v,height-r));
  const float dx=u-cx,dy=v-cy;return dx*dx+dy*dy<=r*r;
 }
};
struct PinBounds{float left=0,top=0,right=0,bottom=0;};
class PinnedStack {
 std::array<float,maxVisiblePins> weights_{},from_{};
 std::size_t count_=0,front_=0,target_=0;
 std::uint64_t start_=0;
 bool active_=false;
 void finish()noexcept{front_=target_;weights_.fill(0.f);if(count_)weights_[front_]=1.f;active_=false;}
public:
 static constexpr std::uint64_t duration=260;
 void reset()noexcept{count_=front_=target_=0;active_=false;weights_.fill(0.f);from_.fill(0.f);}
 void sync(std::size_t n)noexcept{n=(std::min)(n,maxVisiblePins);if(n!=count_){count_=n;target_=0;finish();}}
 std::size_t front()const noexcept{return count_?front_:noPin;}
 std::size_t count()const noexcept{return count_;}
 bool active()const noexcept{return active_;}
 void advance(std::uint64_t now,bool animate=true)noexcept{
  if(!active_)return;
  if(!animate||now-start_>=duration){finish();return;}
  float t=float(now-start_)/float(duration);
  t=t*t*t*(t*(6.f*t-15.f)+10.f);
  for(std::size_t i=0;i<count_;++i)weights_[i]=from_[i]*(1.f-t)+(i==target_?t:0.f);
  // Only cross the actual z-order when the incoming card reaches the old card's depth.
  // Keep order stable before that crossover; pointer hit testing uses the same order.
  if(weights_[target_]>=weights_[front_])front_=target_;
 }
 void retarget(std::size_t index,std::uint64_t now,bool animate)noexcept{
  if(!count_)return;index=index<count_?index:0;
  if(index==target_){if(!animate)finish();return;}
  from_=weights_;target_=index;start_=now;active_=animate&&count_>1;
  if(!active_)finish();
 }
 PinPose pose(std::size_t i,float left,float top,float width,float height)const noexcept{
  if(i>=count_)return {};
  const float back=1.f-weights_[i],scale=1.f-.075f*back,skew=.015f*back;
  const float x=left+float(i)*pinPitch(width)+width*(1.f-scale)*.5f;
  const float y=top+height*(1.f-scale)*.5f+4.f*back-skew*width*.5f;
  return {x,y,scale,skew,width,height};
 }
 // Farthest cards on each side first; nearest neighbours then active front.
 // Returning a fixed array avoids per-frame allocation.
 std::array<std::size_t,maxVisiblePins> order()const noexcept{
  std::array<std::size_t,maxVisiblePins> result{};std::size_t n=0;
  if(!count_)return result;
  for(std::size_t i=0;i<front_;++i)result[n++]=i;
  for(std::size_t i=count_;i>front_+1;--i)result[n++]=i-1;
  result[n]=front_;return result;
 }
 std::size_t hit(float x,float y,float left,float top,float width,float height,float radius=0)const noexcept{
  const auto z=order();
  for(std::size_t n=count_;n>0;--n){const auto i=z[n-1];if(pose(i,left,top,width,height).contains(x,y,radius))return i;}
  return noPin;
 }
 // A conservative exposed horizontal strip for MSAA. The actual polygon
 // inverse-transform hit test above is authoritative for clicks.
 PinBounds exposed(std::size_t i,float left,float top,float width,float height)const noexcept{
  if(i>=count_)return {};
  const auto p=pose(i,left,top,width,height);
  PinBounds r{p.x,p.y,p.right(),p.bottom()};
  if(i<front_)r.right=(std::min)(r.right,pose(i+1,left,top,width,height).x);
  if(i>front_)r.left=(std::max)(r.left,pose(i-1,left,top,width,height).right());
  r.right=(std::max)(r.left,r.right);return r;
 }
};
}
