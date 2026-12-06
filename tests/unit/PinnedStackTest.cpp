#include "CardLayout.h"
#include <cassert>
#include <cmath>
int main(){
 dk::PinnedStack s;s.sync(3);
 constexpr float x=16,y=66,w=220,h=260;
 auto check=[&](){
  auto z=s.order();assert(z[2]==s.front());
  for(std::size_t i=0;i<3;++i){
   const auto p=s.pose(i,x,y,w,h);
   assert(p.width==w&&p.height==h&&p.scale>=.895f-.001f&&p.scale<=1.001f);
   assert(p.x>=x&&p.right()<=x+dk::pinSpan(3,w)+.01f);
   const auto exposed=s.exposed(i,x,y,w,h);assert(exposed.right>exposed.left);
   assert(s.hit((exposed.left+exposed.right)*.5f,y+h*.5f,x,y,w,h,14)==i);
   if(i>0)assert(s.pose(i-1,x,y,w,h).right()>p.x); // real occlusion
  }
  const auto front=s.pose(s.front(),x,y,w,h);
  assert(s.hit(front.x+front.scale*w*.5f,front.y+front.scale*h*.5f,x,y,w,h,14)==s.front());
 };
 assert(s.front()==0);check();assert(s.hit(16,66,x,y,w,h,14)==dk::noPin);
 assert(std::abs(s.pose(1,x,y,w,h).scale-.935f)<.001f);
 assert(std::abs(s.pose(2,x,y,w,h).scale-.915f)<.001f);
 dk::PinnedStack deep;deep.sync(dk::maxVisiblePins);
 for(std::size_t i=0;i<dk::maxVisiblePins;++i){
  const auto p=deep.pose(i,x,y,w,h);
  assert(p.scale>=.895f-.001f&&p.scale<=1.f&&p.right()<=x+dk::pinSpan(dk::maxVisiblePins,w)+.01f);
  if(i)assert(deep.pose(i-1,x,y,w,h).right()>p.x);
 }
 assert(std::abs(deep.pose(7,x,y,w,h).scale-.895f)<.001f);
 auto before=s.pose(2,x,y,w,h);
 s.retarget(2,100,true);assert(s.active()&&s.front()==0);check();
 s.advance(160);check();assert(s.pose(2,x,y,w,h).scale>before.scale&&s.front()==0);
 s.advance(245);check();assert(s.front()==2);
 auto middle=s.pose(1,x,y,w,h);s.retarget(1,245,true);
 auto unchanged=s.pose(1,x,y,w,h);assert(middle.x==unchanged.x&&middle.y==unchanged.y&&middle.scale==unchanged.scale);check();
 s.advance(500);check();s.advance(700);assert(!s.active()&&s.front()==1&&s.pose(1,x,y,w,h).scale==1);check();
 s.retarget(0,800,false);assert(!s.active()&&s.front()==0);check();
 s.sync(3,false,12.f);
 for(std::size_t i=0;i<3;++i){auto p=s.pose(i,x,y,w,h);assert(p.scale==1&&p.skew==0&&p.x==x+float(i)*232.f&&p.y==y);assert(s.hit(p.x+w/2,y+h/2,x,y,w,h,14)==i);}
 assert(s.hit(x+w+6,y+h/2,x,y,w,h)==dk::noPin);
 s.retarget(2,900,true);assert(!s.active());
 s.sync(1);auto single=s.pose(0,x,y,w,h);assert(single.scale==1&&single.skew==0&&single.x==x&&single.y==y);
 s.sync(0);assert(s.front()==dk::noPin&&s.hit(x,y,x,y,w,h)==dk::noPin);
 dk::CardLayout l;l.count=40;l.pinned=3;l.first=3;l.selected=3;
 assert(l.fixedVisible(1200)==3&&l.ordinaryLeft(1200)<16+3*l.stride());
 auto left=l.ordinaryLeft(1200);l.moveOrdinary(1,1200);assert(l.ordinaryLeft(1200)==left);
 assert(l.fixedVisible(400)==0&&l.ordinaryVisible(400)==1);
}
