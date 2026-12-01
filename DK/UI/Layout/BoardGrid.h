#pragma once
#include "PanelGeometry.h"
namespace dk {
struct BoardGrid {
 float width;
 std::size_t columns;
 explicit BoardGrid(float w)noexcept:width((std::max)(w,320.f)),columns(w>=1150?5:w>=850?4:w>=610?3:2){}
 std::size_t capacity()const noexcept{return columns*2;}
 PanelRect toolbar(std::size_t i)const noexcept{
   float step=(width-32)/5;return {16+i*step,12,16+(i+1)*step-6,48};
 }
 PanelRect tile(std::size_t slot)const noexcept{
   float step=(width-32)/columns;float x=16+(slot%columns)*step,y=78+(slot/columns)*112;
   return {x,y,x+step-10,y+102};
 }
 PanelRect prev()const noexcept{return {width-120,326,width-70,350};}
 PanelRect next()const noexcept{return {width-66,326,width-16,350};}
 std::size_t first(std::size_t selected)const noexcept{return selected/capacity()*capacity();}
 std::size_t step(std::size_t selected,int delta,std::size_t count)const noexcept{
   if(!count)return 0;
   auto n=static_cast<long long>((std::min)(selected,count-1))+delta;
   return static_cast<std::size_t>((std::max)(0LL,(std::min)(n,static_cast<long long>(count-1))));
 }
};
}
