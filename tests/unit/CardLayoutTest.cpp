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
}
