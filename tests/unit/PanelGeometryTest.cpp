#include "PanelGeometry.h"
#include <cassert>
int main(){
 for(float w:{360.f,640.f,929.f,930.f,1280.f,1920.f}){
  dk::PanelGeometry g(w);assert(g.compact==(w<930));assert(g.search.right<=w);assert(g.cardTop>g.divider);
  for(std::size_t i=0;i<g.tabs.size();++i){auto r=g.tabs[i];assert(r.right<=w&&r.right>r.left&&r.bottom<g.cardTop);assert(g.tabAt((r.left+r.right)/2,(r.top+r.bottom)/2)==int(i));assert(!g.search.contains((r.left+r.right)/2,(r.top+r.bottom)/2));}
 }
 for(float h:{386.f,440.f,500.f}){dk::PanelGeometry g(720,h);assert(g.cardBottom==h-76&&g.footerTop==h-60&&g.cardTop==104);}
 dk::ScrollMotion m;m.reset(0);assert(m.hit(16,10,16,232,220)==0);assert(m.hit(240,10,16,232,220)==std::size_t(-1));
 m.retarget(1,100,true);assert(m.active());m.update(175);assert(m.value()>0&&m.value()<1);auto x=m.x(1,16,232);assert(m.hit(x+8,10,16,232,220)==1);
 m.retarget(2,175,true);m.update(325);assert(!m.active()&&m.value()==2&&m.firstDraw()==2);assert(m.x(2,16,232)==16);
 m.retarget(1,400,true);m.update(450);assert(m.value()<2&&m.value()>1);m.retarget(0,450,false);assert(m.value()==0&&!m.active());
 m.retarget(40,500,true);assert(m.value()==40&&!m.active());assert(m.hit(16,40,16,232,220)==std::size_t(-1));
}
