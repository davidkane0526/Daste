#include "PopupMaterialPolicy.h"
#include "PopupGlassEdge.h"
#include "GlassStyleSetting.h"
using namespace dk;
static_assert(popupMaterialMode(false,3)==0);
static_assert(popupMaterialMode(true,0)==0);
static_assert(popupMaterialMode(true,1)==8);
static_assert(popupMaterialMode(true,2)==8);
static_assert(popupMaterialMode(true,3)==8);
static_assert(popupMaterialMode(true,4)==8);
static_assert(popupMaterialMode(true,5)==0);
static_assert(popupMaterialMode(true,6)==8);
static_assert(popupMaterialMode(true,7)==8);
static_assert(popupMaterialMode(true,8)==8);
static_assert(popupMaterialMode(true,9)==0);
static_assert(popupSystemBackdrop(0)==1&&popupSystemBackdrop(1)==2&&popupSystemBackdrop(2)==4&&popupSystemBackdrop(3)==3);
static_assert(popupOverlayAlpha(-1)==77&&popupOverlayAlpha(30)==77&&popupOverlayAlpha(50)==128&&popupOverlayAlpha(100)==217);
// Light menus keep a dense white surface so dark text stays legible.
static_assert(popupOverlayAlpha(12,false)==194&&popupOverlayAlpha(80,false)==204&&popupOverlayAlpha(100,false)==217&&popupOverlayAlpha(12,true)==77);
// On the styled glass a menu is only slightly denser than the panel, in both themes.
static_assert(popupStyledOverlayAlpha>0&&popupStyledOverlayAlpha<popupOverlayAlpha(0,true)&&popupStyledOverlayAlpha<popupOverlayAlpha(0,false));
int main(){
 PopupGlassEdge edge;edge.thickness=99;edge.light=-45;edge.intensity=-1;edge.normalize();
 if(edge.thickness!=16||edge.light!=315||edge.intensity!=0)return 1;
 GlassStyleSetting style;
 if(style.thickness!=67||style.accent!=0||style.fill!=0)return 2;
 style.thickness=-5;style.accent=101;style.fill=300;style.normalize();
 if(style.thickness!=0||style.accent!=100||style.fill!=100||style==GlassStyleSetting{})return 3;
 return 0;
}
