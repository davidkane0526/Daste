#include "VisualMetrics.h"
#include "../../DK/UI/Localization.h"
#include <cassert>
int main(){
 assert(std::wcscmp(dk::translate(L"Use theme background color",true),L"\u4f7f\u7528\u4e3b\u9898\u80cc\u666f\u8272")==0);
 assert(std::wcscmp(dk::translate(L"Background color...",true),L"\u80cc\u666f\u989c\u8272\u2026")==0);
 // Material and parameter names shared with DKMaterial (docs/backend-matrix.md there).
 assert(std::wcscmp(dk::translate(L"Mica",true),L"\u4e91\u6bcd")==0);
 assert(std::wcscmp(dk::translate(L"Mica Alt",true),L"\u4e91\u6bcd Alt")==0);
 assert(std::wcscmp(dk::translate(L"Desktop acrylic",true),L"\u684c\u9762\u4e9a\u514b\u529b")==0);
 assert(std::wcscmp(dk::translate(L"Aero glass",true),L"Aero \u73bb\u7483")==0);
 assert(std::wcscmp(dk::translate(L"Liquid glass",true),L"\u6db2\u6001\u73bb\u7483")==0);
 assert(std::wcscmp(dk::translate(L"Transparent",true),L"\u7eaf\u900f\u660e")==0);
 assert(std::wcscmp(dk::translate(L"Persistent acrylic",true),L"\u5e38\u9a7b\u4e9a\u514b\u529b")==0);
 assert(std::wcscmp(dk::translate(L"Surface color strength",true),L"\u5e95\u8272\u6d53\u5ea6")==0);
 // Every entry of the "Paste transformed" submenu has a Chinese name.
 for(auto* name:{L"Paste transformed",L"UPPERCASE",L"lowercase",L"Title Case",L"Trim whitespace",L"Collapse to single line",L"Slugify (kebab-case)",L"Windows path -> POSIX slashes",L"Append current timestamp"})
  assert(std::wcscmp(dk::translate(name,true),name)!=0);
 assert(dk::searchHitPosition(5,2,2,false)==2&&dk::searchHitPosition(5,2,2,true)==4);
 assert(dk::searchHitPosition(5,4,2,true)==5&&dk::searchHitPosition(5,99,2,true)==5);
 assert(dk::searchHitPosition(0,0,1,true)==0&&dk::searchHitPosition(5,2,0xffffffffu,true)==5);
 assert(dk::tintPercent(0)==0&&dk::tintPercent(63)==63&&dk::tintPercent(110)==100&&dk::tintPercent(-1)==0&&dk::tintPercent(40)==40&&dk::tintPercent(86)==86);assert(dk::hoverEase(0)==0&&dk::hoverEase(120)==1&&dk::hoverEase(60)>.5f);assert(dk::blendRgb(0,0xffffff,.5f)==0x808080);
 auto wide=dk::aspectFit({0,0,200,140},1920,440);assert(wide.left==0&&wide.right==200&&wide.top>40&&wide.bottom<100);
 auto tall=dk::aspectFit({10,20,210,160},100,400);assert(tall.top==20&&tall.bottom==160&&tall.left>90&&tall.right<130);
 auto empty=dk::aspectFit({0,0,10,10},0,2);assert(empty.right==0);
 assert(dk::displayOwner(L"claude.exe")==L"Claude");assert(dk::displayOwner(L"chrome")==L"Chrome");assert(dk::displayOwner(L"\u4e07\u5174PDF.exe")==L"\u4e07\u5174PDF");assert(dk::displayOwner(L"Snipaste.EXE")==L"Snipaste");assert(dk::displayOwner(L"app.exe.bak")==L"App.exe.bak");assert(dk::displayOwner(L".exe")==L".exe");
 assert(dk::sizeLabel(0)==L"0 B"&&dk::sizeLabel(1024)==L"1.0 KiB"&&dk::sizeLabel(1572864)==L"1.5 MiB");
}
