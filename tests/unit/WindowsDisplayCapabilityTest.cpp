#include "WindowsDisplayCapability.h"
#include <cassert>
#include <iostream>
int main(){
 using namespace dk::display;
 auto absent=query(nullptr);assert(!absent.capability.eligibleForHdr());
 POINT point{};auto monitor=MonitorFromPoint(point,MONITOR_DEFAULTTOPRIMARY);
 assert(monitor);
 auto s=query(monitor);
 // Headless/remote CI may not expose advanced-color info. Unknown is valid,
 // but must never claim calibrated HDR. Never change Windows display settings.
 if(s.capability.eligibleForHdr())assert(s.capability.hdrOutput()&&s.capability.whiteNits()>0);
 std::cout<<"Display query: topology="<<s.capability.topologyKnown<<" advanced="<<s.capability.advancedKnown<<" output="<<int(s.capability.color)<<" white-known="<<s.capability.whiteKnown<<" bpc="<<s.capability.bitsPerColor<<"\n";
}
