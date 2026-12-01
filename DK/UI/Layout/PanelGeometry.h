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
 float cardTop=66,cardBottom=310,footerTop=326,divider=55;
 PanelRect logo,search;
 std::array<PanelRect,5> tabs{};
 explicit PanelGeometry(float width,float height=386.f) noexcept {
  width=(std::max)(0.f,width);compact=width<930.f;
  cardBottom=(std::max)(130.f,height-76.f);footerTop=cardBottom+16.f;
  logo={16,12,105,46};
  if(!compact){
   constexpr float x[]={112,202,320,420,553,643};
   for(std::size_t i=0;i<tabs.size();++i)tabs[i]={x[i],12,x[i+1]-6,46};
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
class ScrollMotion {
 float from_=0,target_=0,value_=0;
 std::uint64_t started_=0;
 bool active_=false;
public:
 float value()const noexcept{return value_;}
 bool active()const noexcept{return active_;}
 void reset(std::size_t first) noexcept{from_=target_=value_=static_cast<float>(first);active_=false;}
 void update(std::uint64_t now) noexcept{
  if(!active_)return;
  auto elapsed=now>=started_?now-started_:0;
  if(elapsed>=150){value_=target_;active_=false;return;}
  float t=static_cast<float>(elapsed)/150.f;float rest=1-t;
  value_=from_+(target_-from_)*(1-rest*rest*rest);
 }
 void retarget(std::size_t first,std::uint64_t now,bool enabled) noexcept{
  update(now);float next=static_cast<float>(first);
  if(!enabled||std::abs(next-value_)>4.f){reset(first);return;}
  if(next==target_&&active_)return;
  if(next==value_){reset(first);return;}
  from_=value_;target_=next;started_=now;active_=true;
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
