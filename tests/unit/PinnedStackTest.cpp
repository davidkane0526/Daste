#include "CardLayout.h"
#include <cassert>
#include <cmath>
int main(){
 dk::PinnedStack s;s.sync(3);
 auto check=[&](){
  float end=16.f;
  for(std::size_t i=0;i<3;++i){
   auto r=s.slice(i,16.f,220.f);
   assert(std::abs(r.x-end)<.01f&&r.width>=dk::pinPeek(220.f)-.01f&&r.width<=220.01f);
   assert(s.hit(r.x+r.width*.5f,16.f,220.f)==i);
   end=r.x+r.width+dk::pinGap;
   if(i<2)assert(s.hit(end-dk::pinGap*.5f,16.f,220.f)==dk::noPin);
  }
  assert(std::abs(end-dk::pinGap-16.f-dk::pinSpan(3,220.f))<.02f);
 };
 assert(s.front()==0&&s.slice(0,16.f,220.f).width==220.f);check();
 auto before=s.slice(2,16.f,220.f);
 s.retarget(2,100,true);assert(s.active()&&s.front()==2);check();
 assert(s.hit(before.x+before.width*.5f,16.f,220.f)==2);
 s.advance(190);check();assert(s.slice(2,16.f,220.f).width>before.width);
 const auto middle=s.slice(1,16.f,220.f);s.retarget(1,190,true);
 assert(s.slice(1,16.f,220.f).x==middle.x&&s.slice(1,16.f,220.f).width==middle.width);check();
 s.advance(370);assert(!s.active()&&s.slice(1,16.f,220.f).width==220.f);check();
 s.retarget(0,400,false);assert(!s.active()&&s.front()==0);check();
 s.sync(1);assert(s.slice(0,16.f,220.f).width==220.f&&!s.active());
 s.sync(0);assert(s.front()==dk::noPin&&s.hit(16,16,220)==dk::noPin);
 dk::CardLayout l;l.count=40;l.pinned=3;l.first=3;l.selected=3;
 assert(l.fixedVisible(1200)==3&&l.ordinaryLeft(1200)<16+3*l.stride());
 auto left=l.ordinaryLeft(1200);l.moveOrdinary(1,1200);assert(l.ordinaryLeft(1200)==left);
 assert(l.fixedVisible(400)==0&&l.ordinaryVisible(400)==1);
}
