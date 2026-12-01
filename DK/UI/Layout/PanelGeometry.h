#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
namespace dk {
struct PanelRect {
 float left=0,top=0,right=0,bottom=0;
 bool contains(float x,float y)const noexcept{return x>=left&&x<right&&y>=top&&y<bottom;}
};
struct PanelGeometry {
 bool compact=false;
 float cardTop=66,cardBottom=334,footerTop=346,divider=55;
 bool showTarget=false;
 PanelRect logo,search,footerStatus,footerTarget,prev,next;
 std::array<PanelRect,5> tabs{};
 explicit PanelGeometry(float width,float height=386.f) noexcept {
  width=(std::max)(0.f,width);compact=width<930.f;
  cardBottom=(std::max)(130.f,height-52.f);footerTop=cardBottom+12.f;
  prev={width-108,footerTop,width-64,footerTop+24};next={width-58,footerTop,width-14,footerTop+24};
  showTarget=width>=620;footerTarget={width-278,footerTop,width-120,footerTop+24};
  footerStatus={16,footerTop,(std::max)(16.f,showTarget?footerTarget.left-12:prev.left-12),footerTop+24};
  logo={16,12,105,46};
  if(!compact){
   constexpr float start=112,step=108;
   for(std::size_t i=0;i<tabs.size();++i)tabs[i]={start+i*step,12,start+(i+1)*step-6,46};
   search={width-266,13,width-16,47};
  }else{
   search={110,13,(std::max)(111.f,width-16),47};
   float step=(std::max)(0.f,width-32)/5;
   for(std::size_t i=0;i<tabs.size();++i){float x=16+float(i)*step;tabs[i]={x,53,(std::max)(x,x+step-4),85};}
   divider=94;cardTop=104;
  }
 }
 int tabAt(float x,float y)const noexcept {for(std::size_t i=0;i<tabs.size();++i)if(tabs[i].contains(x,y))return static_cast<int>(i);return -1;}
};
// Shared settings paint/hit-test geometry, centered and bounded on wide monitors.
struct SettingsGeometry{
 float edge,usable,rowHeight,rowGap,top;int columns;
 explicit SettingsGeometry(float w,float maxWidth=1800,float height=58,float gap=19)noexcept:edge((std::max)(16.f,(w-maxWidth)/2)),usable((std::max)(0.f,w-2*edge)),rowHeight(w<930?(std::min)(height,48.f):height),rowGap(w<930?(std::min)(gap,10.f):gap),top(w<930?142.f:103.f),columns(usable>=1200?3:2){}
 PanelRect tile(int i)const noexcept{float step=usable/columns,x=edge+(i%columns)*step,y=top+(i/columns)*(rowHeight+rowGap);return {x,y,x+step-8,y+rowHeight};}
 PanelRect tab(int i)const noexcept{float step=usable/4;return {edge+i*step,top-48,edge+(i+1)*step-6,top-14};}
};
// Accumulate sub-notch trackpad/wheel deltas; never turn each partial event into a whole card.
class WheelSteps {
 int remainder_=0;
public:
 void reset() noexcept{remainder_=0;}
 int feed(int delta) noexcept{
  delta=(std::max)(-960,(std::min)(960,delta));
  int total=remainder_+delta;int steps=total/120;remainder_=total%120;return steps;
 }
};
// Short bounded, demand-driven visual transition; no timer when settled.
class VisualProgress {
 std::uint64_t start_=0;bool running_=false;unsigned duration_=160;
public:
 void begin(std::uint64_t now,bool enabled,unsigned duration=160) noexcept{start_=now;running_=enabled;duration_=duration?duration:1;}
 void reset() noexcept{running_=false;}
 bool active() const noexcept{return running_;}
 float value(std::uint64_t now) noexcept{
  if(!running_)return 1.f;
  auto elapsed=now>=start_?now-start_:0;
  if(elapsed>=duration_){running_=false;return 1.f;}
  float t=static_cast<float>(elapsed)/duration_;return t*t*(3.f-2.f*t);
 }
};
class ScrollMotion {
 float from_=0,target_=0,value_=0,velocity_=0,slope_=0;
 unsigned duration_=150;
 std::uint64_t started_=0;
 bool active_=false;
public:
 float value()const noexcept{return value_;}
 bool active()const noexcept{return active_;}
 void reset(std::size_t first) noexcept{from_=target_=value_=static_cast<float>(first);velocity_=slope_=0;active_=false;}
 void update(std::uint64_t now) noexcept{
  if(!active_)return;
  auto elapsed=now>=started_?now-started_:0;
  if(elapsed>=duration_){value_=target_;velocity_=0;active_=false;return;}
  float t=static_cast<float>(elapsed)/duration_,t2=t*t,t3=t2*t;
  const float distance=target_-from_;
  value_=(std::max)((std::min)(from_,target_),(std::min)((std::max)(from_,target_),from_+distance*(3*t2-2*t3)+slope_*(t3-2*t2+t)));
  velocity_=(distance*(6*t-6*t2)+slope_*(3*t2-4*t+1))/duration_;
 }
 void retarget(std::size_t first,std::uint64_t now,bool enabled,unsigned duration=150) noexcept{
  update(now);float next=static_cast<float>(first);
  if(!enabled||std::abs(next-value_)>4.f){reset(first);return;}
  if(next==target_&&active_)return;
  if(next==value_){reset(first);return;}
  from_=value_;target_=next;started_=now;duration_=duration?duration:1;
  float distance=target_-from_;
  // Carry same-direction velocity across retargets, bounded for a monotonic cubic.
  slope_=distance*velocity_>0?distance*(std::min)(3.f,velocity_*duration_/distance):0.f;
  active_=true;
 }
 float x(std::size_t index,float inset,float step)const noexcept{return inset+(static_cast<float>(index)-value_)*step;}
 std::size_t firstDraw()const noexcept{return static_cast<std::size_t>((std::max)(0.f,std::floor(value_)));}
 std::size_t hit(float xPos,std::size_t count,float inset,float step,float width)const noexcept{
  constexpr auto none=static_cast<std::size_t>(-1);
  if(xPos<inset||step<=0||width<=0||!count)return none;
  float index=(xPos-inset)/step+value_;
  if(index<0||index>=static_cast<float>(count))return none;
  auto i=static_cast<std::size_t>(index);
  return xPos>=x(i,inset,step)&&xPos<x(i,inset,step)+width?i:none;
 }
};
}
