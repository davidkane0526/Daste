#pragma once
#include "PanelGeometry.h"
namespace dk {
struct BoardGrid {
 float width,height;
 std::size_t columns;
 explicit BoardGrid(float w,float h=386.f)noexcept:width((std::max)(w,320.f)),height((std::max)(h,320.f)),columns(w>=1150?5:w>=850?4:w>=610?3:2){}
 std::size_t capacity()const noexcept{return columns*2;}
 PanelRect toolbar(std::size_t i)const noexcept{
   float step=(std::min)(110.f,(width-32)/5);float top=PanelGeometry(width,height).divider+8;return {16+i*step,top,16+(i+1)*step-6,top+32};
 }
 PanelRect tile(std::size_t slot)const noexcept{
   float step=(width-32)/columns;float top=PanelGeometry(width,height).divider+48;float rowHeight=(height-top-52)/2;float x=16+(slot%columns)*step,y=top+(slot/columns)*rowHeight;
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
