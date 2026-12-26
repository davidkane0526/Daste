#pragma once
#include "PanelGeometry.h"
namespace dk {
// Software update page. Paint, pointer dispatch and accessibility share these bounds.
// Actions: 0 back, 1 check, 2 download, 3 automatic UI updates, 4 restore UI, 5 releases.
struct UpdateGeometry {
 static constexpr float header=28.f,gap=10.f,pad=16.f,primaryWidth=148.f,channelWidth=120.f;
 bool wide=false;
 float left=0,right=0,top=0,cardTop=0,cardBottom=0,buttonTop=0,row=0,textRight=0;
 UpdateGeometry(float w,float h,bool side=false)noexcept{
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
  textRight=wide?right-pad*2-primaryWidth*2-8:right-pad;
 }
 PanelRect action(int i)const noexcept{
  if(i==0)return {right-76,top,right,top+header};
  // Channel selector sits beside Back, in the header, at every width.
  if(i==6)return {right-84-channelWidth,top,right-84,top+header};
  if(wide&&i<=2){
   const float height=(std::min)(34.f,cardBottom-cardTop-14),y=(cardTop+cardBottom-height)/2;
   const float x=right-pad-primaryWidth*(3-i)-8*(2-i);
   return {x,y,x+primaryWidth,y+height};
  }
  const int columns=i<=2?2:3,index=i<=2?i-1:i-3;
  const float width=(right-left-8*(columns-1))/columns;
  const float x=left+index*(width+8),y=buttonTop+(wide||i<=2?0:row+gap);
  return {x,y,x+width,y+row};
 }
};
}
