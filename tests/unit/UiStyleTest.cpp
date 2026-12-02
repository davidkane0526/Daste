#include "UiStyle.h"
#include "CardLayout.h"
#include "PanelGeometry.h"
#include "PanelTransition.h"
#include "VisualMetrics.h"
#include <cassert>
#include <string>
int main(){
 dk::UiStyle s;
 assert(dk::UiStyle{}.dark.selection==0xff9f0a&&dk::UiStyle{}.light.selection==0xff9f0a);
 assert(dk::parseUiStyle(R"({"version":1,"light.bg":"#ddeeff","dark.ink":"#aAbBcC","card.gap":20,"card.inset":24,"card.radius":18,"motion.scrollMs":300,"settings.rowHeight":54,"material.tint":63})",s));
 assert(s.light.bg==0xddeeff&&s.dark.ink==0xaabbcc&&s.cardGap==20&&s.cardInset==24&&s.cardRadius==18&&s.scrollMs==300&&s.materialTint==63);
 const char* bad[]={"","[1]","{} trailing","{\"card.gap\":5}","{\"card.gap\":12,\"card.gap\":13}","{\"card.gap\":12,}","{\"version\":2}","{\"unknown\":0}","{\"card.gap\":1.2}","{\"card.gap\":012}","{\"material.tint\":101}","{\"light.bg\":\"#xxxxx0\"}","{\"light.bg\":123}","{\"font.body\":99999}","{\"card.gap\":null}","{\"menu.rowHeight\":true}"};
 for(auto value:bad){assert(!dk::parseUiStyle(value,s));assert(s.cardGap==20&&s.light.bg==0xddeeff);}
 assert(!dk::parseUiStyle(std::string(dk::uiConfigMaxBytes+1,' '),s));assert(s.cardGap==20);
 dk::CardLayout layout;layout.count=10;layout.cardGap=float(s.cardGap);layout.outerInset=float(s.cardInset);
 assert(layout.stride()==240&&layout.x(0)==24&&layout.visible(1000)==4);
 dk::SettingsGeometry settings(1600,1100,float(s.settingsHeight),float(s.settingsGap));assert(settings.tile(0).bottom-settings.tile(0).top==54);
 dk::SettingsGeometry appearance(1600,1100,float(s.settingsHeight),float(s.settingsGap),386,4);assert(appearance.tile(6).bottom<=386&&appearance.tile(6).top>appearance.tile(4).top);
 dk::ScrollMotion scroll;scroll.retarget(2,100,true,s.scrollMs);scroll.update(250);assert(scroll.active());scroll.update(400);assert(!scroll.active()&&scroll.value()==2);
 dk::PanelTransition t;t.begin(32,0,false,true,300,150);t.offset(200);assert(t.active());assert(t.offset(300)==0&&!t.active());
 assert(dk::hoverEase(120,240)<1.f&&dk::hoverEase(240,240)==1.f);
 assert(dk::parseUiStyle("\xef\xbb\xbf{}",s)&&s.cardGap==12&&s.cardRadius==14&&s.light.bg==dk::lightPanel.bg&&s.materialTint==-1);
}
