#pragma once
#include "PanelGeometry.h"
#include <cmath>
namespace dk {
enum class CardDrop {none,boards,favorites};
class CardDrag {
 bool armed_=false,active_=false;
 float x_=0,y_=0;
public:
 bool armed()const noexcept{return armed_;}
 bool active()const noexcept{return active_;}
 void arm(float x,float y)noexcept{x_=x;y_=y;armed_=true;active_=false;}
 void cancel()noexcept{armed_=active_=false;}
 void move(float x,float y)noexcept{if(armed_&&!active_&&(std::abs(x-x_)>=8||std::abs(y-y_)>=8))active_=true;}
 CardDrop target(const PanelGeometry& g,float x,float y)const noexcept{
  if(!active_)return CardDrop::none;
  auto i=g.tabAt(x,y);return i==1?CardDrop::boards:i==2?CardDrop::favorites:CardDrop::none;
 }
 CardDrop release(const PanelGeometry& g,float x,float y)noexcept{auto d=target(g,x,y);cancel();return d;}
};
}
