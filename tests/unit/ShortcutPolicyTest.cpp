#include "ShortcutPolicy.h"
#include <cassert>
int main(){
 using namespace dk;using S=ShortcutState;using A=PlatformAccess;using F=ShortcutFailure;
 assert(shortcutReport(false,false,false,F::denied,5).state==S::disabled);
 auto r=shortcutReport(true,false,false,F::denied,5);
 assert(r.state==S::permissionDenied&&r.access==A::denied&&r.nativeError==5&&!r.bound());
 r=shortcutReport(true,false,false,F::conflict,9);assert(r.state==S::conflict&&r.access==A::unknown);
 r=shortcutReport(true,false,false,F::unavailable,9);assert(r.state==S::unavailable&&r.access==A::unknown);
 r=shortcutReport(true,false,true,F::conflict,9);assert(r.state==S::physicalFallback&&r.bound()&&r.access==A::available);
 r=shortcutReport(true,true,true,F::other,0);assert(r.state==S::registered&&r.bound());
 unsigned desired=1,error=0,active=1,blocked=2;bool releaseFails=false,blockOld=false;
 int releases=0,attempts=0;
 auto release=[&]{++releases;if(releaseFails){error=7;return false;}active=0;error=0;return true;};
 auto retry=[&]{++attempts;if(desired==blocked||(blockOld&&desired==1)){error=9;return false;}active=desired;error=0;return true;};
 auto change=[&](unsigned next){return rebindShortcut(next,desired,error,release,retry);};
 auto result=change(2);assert(!result.applied&&result.failure==9&&result.previousRestored&&desired==1&&active==1&&releases==1&&attempts==2);
 blockOld=true;result=change(2);assert(!result.applied&&result.failure==9&&!result.previousRestored&&desired==1&&active==0);
 blockOld=false;assert(change(1).applied&&active==1);
 releaseFails=true;result=change(3);assert(!result.applied&&result.failure==7&&desired==1&&active==1);
 releaseFails=false;assert(change(3).applied&&desired==3&&active==3);
 assert(change(0).applied&&desired==0&&active==0);
 assert(change(0).applied);
 result=change(2);assert(!result.applied&&result.previousRestored&&desired==0&&active==0);
}
