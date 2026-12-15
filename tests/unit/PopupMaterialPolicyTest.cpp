#include "PopupMaterialPolicy.h"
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
int main(){return 0;}
