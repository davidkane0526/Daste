#include "CardDrag.h"
#include <cassert>
int main(){
 dk::CardDrag d;
 for(float w:{500.f,1200.f}){
  dk::PanelGeometry g(w);auto b=g.tabs[1];auto s=g.tabs[2];
  auto bx=(b.left+b.right)/2,by=(b.top+b.bottom)/2,sx=(s.left+s.right)/2,sy=(s.top+s.bottom)/2;
  d.arm(100,200);d.move(104,204);assert(d.armed()&&!d.active());assert(d.release(g,bx,by)==dk::CardDrop::none);
  d.arm(100,200);d.move(110,200);assert(d.active());assert(d.target(g,bx,by)==dk::CardDrop::boards);
  assert(d.release(g,bx,by)==dk::CardDrop::boards&&!d.armed());
  d.arm(100,200);d.move(sx,sy);assert(d.release(g,sx,sy)==dk::CardDrop::favorites);
  d.arm(100,200);d.move(bx,by);d.cancel();assert(d.release(g,bx,by)==dk::CardDrop::none);
  d.arm(100,200);d.move(150,300);assert(d.release(g,150,300)==dk::CardDrop::none);
 }
}
