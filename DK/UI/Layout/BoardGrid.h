#pragma once
#include "PanelGeometry.h"
namespace dk {
struct BoardGrid {
 float width,height;
 std::size_t columns,rows=2;
 bool vertical=false;
 explicit BoardGrid(float w,float h=386.f,bool side=false)noexcept:width((std::max)(w,320.f)),height((std::max)(h,320.f)),columns(w>=1150?5:w>=850?4:w>=610?3:2),vertical(side){
  // A docked side panel lists boards in one column of 76 DIP rows.
  if(vertical){columns=1;rows=static_cast<std::size_t>((std::max)(1.f,(height-divider()-48-52)/76.f));}
 }
 float divider()const noexcept{return vertical?PanelGeometry::side(0,width,height).divider:PanelGeometry(width,height).divider;}
 std::size_t capacity()const noexcept{return columns*rows;}
 PanelRect toolbar(std::size_t i)const noexcept{
   if(vertical){const float x=PanelGeometry::sideInset,step=(width-2*x+6)/5,y=divider()+8;return {x+i*step,y,x+(i+1)*step-6,y+32};}
   float step=(std::min)(110.f,(width-32)/5);float top=divider()+8;return {16+i*step,top,16+(i+1)*step-6,top+32};
 }
 PanelRect tile(std::size_t slot)const noexcept{
   if(vertical){const float y=divider()+48+float(slot)*76;return {PanelGeometry::sideInset,y,width-PanelGeometry::sideInset,y+68};}
   float step=(width-32)/columns;float top=divider()+48;float rowHeight=(height-top-52)/2;float x=16+(slot%columns)*step,y=top+(slot/columns)*rowHeight;
   return {x,y,x+step-10,y+rowHeight-10};
 }
 PanelRect prev()const noexcept{return {width-108,height-40,width-64,height-16};}
 PanelRect next()const noexcept{return {width-58,height-40,width-14,height-16};}
 std::size_t first(std::size_t selected)const noexcept{return selected/capacity()*capacity();}
 std::size_t step(std::size_t selected,int delta,std::size_t count)const noexcept{
   if(!count)return 0;
   auto n=static_cast<long long>((std::min)(selected,count-1))+delta;
   return static_cast<std::size_t>((std::max)(0LL,(std::min)(n,static_cast<long long>(count-1))));
 }
};
}
