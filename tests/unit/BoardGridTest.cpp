#include "BoardGrid.h"
#include <cassert>
int main(){
 for(float w:{320.f,360.f,609.f,610.f,849.f,850.f,1149.f,1150.f,1920.f}){
  dk::BoardGrid g(w);assert(g.capacity()==2*g.columns);
  for(std::size_t i=0;i<g.capacity();++i){auto r=g.tile(i);assert(r.left>=16&&r.right<=w-16&&r.bottom<326);assert(r.contains((r.left+r.right)/2,(r.top+r.bottom)/2));}
  for(std::size_t i=0;i<5;++i){auto r=g.toolbar(i);assert(r.right<=w-16&&r.bottom<g.tile(0).top);}
  assert(dk::BoardGrid(w,500).tile(g.columns).bottom<440);
  assert(g.first(g.capacity())==g.capacity()&&g.first(g.capacity()-1)==0);
  assert(g.step(0,-1,101)==0&&g.step(100,1,101)==100&&g.step(0,static_cast<int>(g.capacity()),101)==g.capacity());
 }
}
