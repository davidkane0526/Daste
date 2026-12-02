#include "PanelGeometry.h"
#include <cassert>
int main(){
 for(float w:{360.f,640.f,929.f,930.f,1280.f,1920.f}){
  dk::PanelGeometry g(w);assert(g.compact==(w<930));assert(g.search.right<=w);assert(g.cardTop>g.divider);assert(g.footerStatus.right<=g.prev.left&&g.prev.right<g.next.left&&g.next.right<=w&&g.next.bottom<=386);if(g.showTarget){assert(g.footerStatus.right<g.footerTarget.left&&g.footerTarget.right<g.prev.left);}
  for(std::size_t i=0;i<g.tabs.size();++i){auto r=g.tabs[i];assert(r.right<=w&&r.right>r.left&&r.bottom<g.cardTop);assert(g.tabAt((r.left+r.right)/2,(r.top+r.bottom)/2)==int(i));assert(!g.search.contains((r.left+r.right)/2,(r.top+r.bottom)/2));}
 }
 for(float h:{386.f,440.f,500.f}){dk::PanelGeometry g(720,h);assert(g.cardBottom==h-52&&g.footerTop==h-36&&g.cardTop==104);assert((g.prev.top+g.prev.bottom)/2==(g.cardBottom+6+h)/2);assert(g.footerStatus.top==g.prev.top&&g.footerStatus.bottom==g.prev.bottom);}
 for(float w:{360.f,983.f,1920.f,2560.f}){dk::SettingsGeometry g(w);assert(g.usable==w-32&&g.edge==16);assert(g.columns==2);assert(g.sidebar==(w>=930&&g.usable>=820));for(int i=0;i<6;++i){auto r=g.tile(i);assert(r.right>r.left&&r.left>=g.edge&&r.right<=w-g.edge&&r.bottom<345);assert(r.contains((r.left+r.right)/2,(r.top+r.bottom)/2));}for(int i=0;i<4;++i){auto r=g.tab(i);assert(r.left>=g.edge&&r.right<=w-g.edge);if(g.sidebar)assert(r.right<g.contentLeft);else assert(r.bottom<g.top);}}
 assert(dk::panelHeightPixels(1040,1080,96,0)==360);assert(dk::panelHeightPixels(1040,1080,120,0)==360);assert(dk::panelHeightPixels(1040,1080,120,360)==450);assert(dk::panelHeightPixels(1040,1080,96,240)==240);
 auto sr=dk::PanelGeometry(1280).search;auto small=dk::searchBounds(sr,0);assert(small.right==sr.right&&small.right-small.left==92);assert(dk::searchBounds(sr,1).left==sr.left);
 dk::WheelSteps wheel;assert(wheel.feed(60)==0&&wheel.feed(60)==1);assert(wheel.feed(-30)==0&&wheel.feed(30)==0);assert(wheel.feed(-240)==-2);assert(wheel.feed(2400)==8);wheel.feed(60);wheel.reset();assert(wheel.feed(60)==0);
 dk::VisualProgress pulse;pulse.begin(100,true);assert(pulse.value(100)==0&&pulse.value(180)==.5f&&pulse.active());assert(pulse.value(260)==1&&!pulse.active());pulse.begin(300,false);assert(pulse.value(300)==1);
 dk::ScrollMotion m;m.reset(0);assert(m.hit(16,10,16,232,220)==0);assert(m.hit(240,10,16,232,220)==std::size_t(-1));
 m.retarget(1,100,true);assert(m.active());m.update(175);assert(m.value()>0&&m.value()<1);auto x=m.x(1,16,232);assert(m.hit(x+8,10,16,232,220)==1);
 m.retarget(2,175,true);m.update(325);assert(!m.active()&&m.value()==2&&m.firstDraw()==2);assert(m.x(2,16,232)==16);
 m.retarget(1,400,true);m.update(450);assert(m.value()<2&&m.value()>1);m.retarget(0,450,false);assert(m.value()==0&&!m.active());
 m.reset(0);m.retarget(1,1000,true);m.update(1075);auto before=m.value();m.retarget(2,1075,true);assert(m.value()==before);float last=before;for(unsigned i=1076;i<=1225;++i){m.update(i);assert(m.value()+1e-6f>=last&&m.value()<=2);last=m.value();}assert(!m.active()&&m.value()==2);
 m.retarget(1,1300,true);m.update(1350);m.retarget(2,1350,true);last=m.value();for(unsigned i=1351;i<=1500;++i){m.update(i);assert(m.value()+1e-6f>=last&&m.value()<=2);last=m.value();}
 m.retarget(40,500,true);assert(m.value()==40&&!m.active());assert(m.hit(16,40,16,232,220)==std::size_t(-1));
}
