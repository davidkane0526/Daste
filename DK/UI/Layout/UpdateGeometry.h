#pragma once
#include "PanelGeometry.h"
#include <array>
namespace dk {
// Software update page. Paint, pointer dispatch and accessibility share these bounds.
// Actions: 0 back, 1 check, 2 download, 3 automatic UI updates, 4 restore UI, 5 releases,
// 6 channel selector.
// `widths` are content-measured button widths (ink + derived padding,
// floored at the design bases 76/148/148 and the legacy row shares);
// zero entries keep the legacy geometry. Full-width rows distribute any
// surplus equally so the row stays flush (通栏) while no button is
// narrower than its measured content; when content does not fit, widths
// shrink proportionally and labels trim, as before.
struct UpdateGeometry {
 static constexpr float header=28.f,gap=10.f,pad=16.f,primaryWidth=148.f,channelWidth=120.f,backWidth=76.f;
 bool wide=false;
 float left=0,right=0,top=0,cardTop=0,cardBottom=0,buttonTop=0,row=0,textRight=0;
 std::array<float,7> widths{};
 UpdateGeometry(float w,float h,bool side=false,std::array<float,7> measured={})noexcept:widths(measured){
  left=(std::max)(16.f,(w-720.f)/2);right=(std::max)(left,w-left);
  // Wide panels keep the primary actions inside the version card.
  wide=right-left>=600.f;
  const float base=side?PanelGeometry::side(0,w,h).cardTop:PanelGeometry(w,h).cardTop,available=(std::max)(0.f,h-base-14.f);
  const int rows=wide?1:2;
  const float body=available-header-gap*(1+rows);
  row=(std::max)(20.f,(std::min)(36.f,body*.28f));
  const float card=(std::max)(44.f,(std::min)(84.f,body-row*rows));
  const float used=header+gap*(1+rows)+card+row*rows;
  top=base+(std::max)(0.f,(std::min)(40.f,(available-used)/3));
  cardTop=top+header+gap;cardBottom=cardTop+card;buttonTop=cardBottom+gap;
  textRight=wide?right-pad-(primary(1)+primary(2)+8.f)-pad:right-pad;
 }
 float primary(int i)const noexcept{return widths[i]>0.f?widths[i]:primaryWidth;}
 // One full-width row of `count` actions starting at `first`, flush to
 // both edges: content widths plus an equal share of the surplus.
 PanelRect rowAction(int first,int count,int index,float y)const noexcept{
  const float available=right-left-8.f*(count-1);
  float desired[3]={},total=0.f;
  for(int i=0;i<count;++i){
   desired[i]=widths[first+i]>0.f?widths[first+i]:available/count;
   total+=desired[i];
  }
  float x=left;
  for(int i=0;i<count;++i){
   float width=desired[i];
   if(total<available)width+=(available-total)/count;
   else if(total>available)width*=available/total;
   if(i==index)return {x,y,x+width,y+row};
   x+=width+8.f;
  }
  return {};
 }
 PanelRect action(int i)const noexcept{
  const float back=widths[0]>0.f?widths[0]:backWidth;
  if(i==0)return {right-back,top,right,top+header};
  // Channel selector sits beside Back, in the header, at every width.
  const float channel=widths[6]>0.f?widths[6]:channelWidth;
  if(i==6)return {right-back-8-channel,top,right-back-8,top+header};
  if(wide&&i<=2){
   const float height=(std::min)(34.f,cardBottom-cardTop-14),y=(cardTop+cardBottom-height)/2;
   const float width=primary(i);
   const float x=i==2?right-pad-width:right-pad-primary(2)-8.f-width;
   return {x,y,x+width,y+height};
  }
  if(i<=2)return rowAction(1,2,i-1,buttonTop);
  return rowAction(3,3,i-3,buttonTop+(wide?0:row+gap));
 }
};
}
