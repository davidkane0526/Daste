#include "CardLayout.h"
#include <cassert>
int main(){
    dk::CardLayout a; a.normalize(500); assert(a.first==0 && a.selected==0);
    a.count=10; assert(a.visible(500)==2); a.move(1,500); assert(a.first==0 && a.selected==1);
    a.move(1,500); assert(a.first==1 && a.selected==2); assert(a.x(1)==16);
    a.selected=99; a.normalize(500); assert(a.selected==9 && a.first==8);
    a.count=1; a.normalize(500); assert(a.selected==0 && a.first==0);
    a.count=10; a.selected=8; a.normalize(0); assert(a.first==8);
    a.normalize(5000); assert(a.first==0);
    a.cardWidth=184; assert(a.visible(620)==3);a.cardWidth=268;assert(a.visible(620)==2);a.selected=9;a.normalize(620);assert(a.first==8&&a.x(7)==16-a.stride());
    dk::CardLayout b;b.count=50;b.pinned=2;assert(b.newest()==2);b.first=2;b.selected=0;b.normalize(1200);
    assert(b.fixedVisible(1200)==2&&b.fixedX(0)==16&&b.ordinaryLeft(1200)>315&&b.ordinaryLeft(1200)<320&&b.ordinaryVisible(1200)==3);
    b.selected=20;b.normalize(1200);auto first=b.first;assert(first==18);b.selected=1;b.normalize(1200);assert(b.first==first&&b.fixedX(1)==86);
    assert(b.slotIndex(0,1200)==0&&b.slotIndex(2,1200)==18&&b.slotOf(18,1200)==2);
    b.moveOrdinary(1,1200);assert(b.selected==18&&b.first==18);
    b.stackPins=false;assert(b.ordinaryLeft(1200)==480&&b.fixedX(1)==248&&b.fixedSpan(1200)==452);
    b.stackPins=true;
    // Favorites with the depth preference enabled still expose independent,
    // full-size cards in the same geometry used for drawing and hit tests.
    b.favoritesView=true;
    assert(b.stackPins&&!b.depthStack());
    assert(b.fixedX(1)==248&&b.fixedSpan(1200)==452&&b.ordinaryLeft(1200)==480);
    dk::PinnedStack pins; pins.sync(b.fixedVisible(1200),b.depthStack(),b.cardGap);
    assert(!pins.stacked()&&pins.pose(1,b.outerInset,60,b.cardWidth,200).scale==1.f);
    assert(pins.hit(260,100,b.outerInset,60,b.cardWidth,200,12)==1);
    pins.retarget(1,100,true);assert(!pins.active());
    b.favoritesView=false;
    assert(b.depthStack()&&b.fixedX(1)==86);
    b.stackPins=false;b.favoritesView=true;assert(!b.depthStack());
    b.favoritesView=false;assert(!b.depthStack());
    b.stackPins=true;
    assert(b.fixedVisible(400)==0&&b.home(400)==2);b.count=2;b.normalize(400);assert(b.fixedVisible(400)==1);
    // Side panel: same layout along the vertical axis, pinned clips as rows.
    dk::CardLayout v;v.vertical=true;v.outerInset=0;v.cardGap=8;v.cardWidth=112;v.count=50;v.pinned=2;v.first=2;v.selected=2;
    assert(!v.depthStack()&&v.fixedVisible(688)==2&&v.fixedSpan(688)==80&&v.fixedX(1)==40&&v.ordinaryLeft(688)==88);
    assert(v.ordinaryVisible(688)==5&&v.visible(688)==7);
    for(int i=0;i<5;++i)v.move(1,688);
    assert(v.selected==7&&v.first==3&&v.slotOf(7,688)==6);
    v.pinned=30;v.normalize(688);assert(v.fixedVisible(688)==4&&v.fixedVisible(300)==1&&v.fixedVisible(200)==0);
}
