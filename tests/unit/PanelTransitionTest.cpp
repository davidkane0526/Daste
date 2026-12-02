#include "PanelTransition.h"
#include <cassert>
int main(){
 dk::PanelTransition a;a.begin(32,100,false,true);assert(a.active()&&!a.closing()&&a.offset(100)==32);assert(a.offset(200)==4);assert(a.offset(300)==0&&!a.active());
 a.begin(32,300,true,true);assert(a.active()&&a.closing()&&a.offset(300)==0);assert(a.offset(375)==8);assert(a.offset(450)==32&&!a.active());
 a.begin(32,500,false,false);assert(!a.active()&&a.offset(500)==0);a.begin(32,500,true,false);assert(!a.active()&&a.offset(500)==32);
 a.begin(22,100,true,true,165,90);assert(a.offset(145)==6);assert(a.offset(190)==22&&!a.active());
 a.begin(-1,100,false,true);assert(!a.active());a.begin(32,100,false,true);assert(a.offset(99)==32);a.cancel();assert(!a.active()&&!a.closing()&&a.offset(500)==0);
}
