#include "VisualMetrics.h"
#include <cassert>
int main(){
 assert(dk::searchHitPosition(5,2,2,false)==2&&dk::searchHitPosition(5,2,2,true)==4);
 assert(dk::searchHitPosition(5,4,2,true)==5&&dk::searchHitPosition(5,99,2,true)==5);
 assert(dk::searchHitPosition(0,0,1,true)==0&&dk::searchHitPosition(5,2,0xffffffffu,true)==5);
 assert(dk::tintPercent(0)==0&&dk::tintPercent(63)==63&&dk::tintPercent(110)==100&&dk::tintPercent(-1)==0&&dk::tintPercent(40)==40&&dk::tintPercent(86)==86);assert(dk::hoverEase(0)==0&&dk::hoverEase(120)==1&&dk::hoverEase(60)>.5f);assert(dk::blendRgb(0,0xffffff,.5f)==0x808080);
 auto wide=dk::aspectFit({0,0,200,140},1920,440);assert(wide.left==0&&wide.right==200&&wide.top>40&&wide.bottom<100);
 auto tall=dk::aspectFit({10,20,210,160},100,400);assert(tall.top==20&&tall.bottom==160&&tall.left>90&&tall.right<130);
 auto empty=dk::aspectFit({0,0,10,10},0,2);assert(empty.right==0);
 assert(dk::displayOwner(L"claude.exe")==L"claude");assert(dk::displayOwner(L"Snipaste.EXE")==L"Snipaste");assert(dk::displayOwner(L"app.exe.bak")==L"app.exe.bak");assert(dk::displayOwner(L".exe")==L".exe");
 assert(dk::sizeLabel(0)==L"0 B"&&dk::sizeLabel(1024)==L"1.0 KiB"&&dk::sizeLabel(1572864)==L"1.5 MiB");
}
