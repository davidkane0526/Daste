#include "PageSelection.h"
#include <cassert>
int main(){
 dk::PageSelection s;s.reset(0);s.click(0);assert(!s.size());s.reset(8);assert(s.size()==1&&s.contains(0));
 s.click(2);s.click(5,true);assert(s.size()==2&&s.contains(2)&&s.contains(5));
 s.click(3,false,true);assert(s.size()==3&&s.contains(3)&&s.contains(4)&&s.contains(5));
 s.click(0,true,true);assert(s.size()==6);s.click(99);assert(s.size()==6);s.all();assert(s.size()==8);
 s.reset(3);assert(s.size()==1&&!s.contains(5));s.click(0,true);assert(s.size()==1&&s.contains(0));
 s.reset(100);s.all();assert(s.size()==48&&!s.contains(48));
 s.reset(248);s.click(247);assert(s.size()==1&&s.contains(247));s.all(200);assert(s.size()==48&&s.contains(247)&&!s.contains(199));s.click(0,true);assert(s.size()==48&&!s.contains(0));s.click(0);s.click(247,false,true);assert(s.size()==48&&s.contains(47));
}
