#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cmath>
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
 std::array<float,maxVisiblePins> weights_{},velocity_{};
 std::size_t count_=0,front_=0,target_=0;
 std::uint64_t start_=0,last_=0;
 bool active_=false,stacked_=true;
 float flatGap_=12.f;
 void finish()noexcept{front_=target_;weights_.fill(0.f);velocity_.fill(0.f);if(count_)weights_[front_]=1.f;active_=false;}
public:
 // Analytic critically damped spring: no accumulated integration error,
 // and both the displayed position and its velocity survive retargeting.
 static constexpr std::uint64_t duration=440;
 void reset()noexcept{count_=front_=target_=0;active_=false;weights_.fill(0.f);velocity_.fill(0.f);start_=last_=0;}
 void sync(std::size_t n,bool stacked=true,float gap=12.f)noexcept{
  n=(std::min)(n,maxVisiblePins);flatGap_=gap;
  if(n!=count_||stacked!=stacked_){count_=n;stacked_=stacked;target_=0;finish();}
 }
 bool stacked()const noexcept{return stacked_;}
 float depth(std::size_t i)const noexcept{return i<count_&&stacked_?weights_[i]:1.f;}
 std::size_t front()const noexcept{return count_?front_:noPin;}
 std::size_t count()const noexcept{return count_;}
 bool active()const noexcept{return active_;}
 void advance(std::uint64_t now,bool animate=true)noexcept{
  if(!active_)return;
  if(!animate||!stacked_||now-start_>=duration){finish();return;}
  if(now<=last_)return;
  const float dt=float(now-last_)*.001f,omega=27.f,decay=std::exp(-omega*dt);last_=now;
  float residual=0.f;
  for(std::size_t i=0;i<count_;++i){
   const float goal=i==target_?1.f:0.f;
   const float error=weights_[i]-goal,v=velocity_[i],b=v+omega*error;
   const float next=goal+(error+b*dt)*decay;
   velocity_[i]=(v-omega*b*dt)*decay;
   weights_[i]=(std::max)(0.f,(std::min)(1.f,next));
   residual=(std::max)(residual,std::abs(weights_[i]-goal)+std::abs(velocity_[i])*.025f);
  }
  if(weights_[target_]>=weights_[front_])front_=target_;
  if(residual<.001f)finish();
 }
 void retarget(std::size_t index,std::uint64_t now,bool animate)noexcept{
  if(!count_||!stacked_)return;index=index<count_?index:0;
  if(index==target_){if(!animate)finish();return;}
  // Preserve the last painted position AND velocity, including rapid reversals.
  target_=index;start_=last_=now;active_=animate&&count_>1;
  if(!active_)finish();
 }
 PinPose pose(std::size_t i,float left,float top,float width,float height)const noexcept{
  if(i>=count_)return {};
  if(!stacked_)return {left+float(i)*(width+flatGap_),top,1.f,0.f,width,height};
  const float back=1.f-weights_[i];
  // Blend the depth of neighbouring cards continuously; the discrete
  // hit-test/z-order front switch must not jump their scale mid-spring.
  float distance=0.f,total=0.f;
  for(std::size_t j=0;j<count_;++j){
   distance+=weights_[j]*(std::min)(3.f,float(i>j?i-j:j-i));
   total+=weights_[j];
  }
  if(total>0.f)distance/=total;
  const float scale=1.f-(.045f+.020f*distance)*back,skew=.005f*back;
  const float x=left+float(i)*pinPitch(width)+width*(1.f-scale)*.5f;
  const float y=top+height*(1.f-scale)*.5f+3.f*back-skew*width*.5f;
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
  if(!stacked_)return r;
  if(i<front_)r.right=(std::min)(r.right,pose(i+1,left,top,width,height).x);
  if(i>front_)r.left=(std::max)(r.left,pose(i-1,left,top,width,height).right());
  r.right=(std::max)(r.left,r.right);return r;
 }
};
}
