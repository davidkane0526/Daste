#include "WindowsDisplayCapability.h"
#include <cassert>
#include <iostream>
int main(){
 using namespace dk::display;
 auto absent=query(nullptr);assert(!absent.capability.eligibleForHdr());
 POINT point{};auto monitor=MonitorFromPoint(point,MONITOR_DEFAULTTOPRIMARY);
 assert(monitor);
 auto s=query(monitor);
 // Read-only smoke test; no monitor name, EDID or persistent identifiers.
 for(int i=0;i<8;++i){
  const auto c=query(monitor).capability;
  if(c.signal!=HdrSignal::Unknown&&c.signal!=HdrSignal::Active)assert(!c.eligibleForHdr());
  if(c.signal==HdrSignal::Active)assert(c.advancedKnown&&c.advancedSupported&&c.advancedEnabled);
 }
 // Headless/remote CI may not expose advanced-color info. Unknown is valid,
 // but must never claim calibrated HDR. Never change Windows display settings.
 if(s.capability.eligibleForHdr())assert(s.capability.hdrOutput()&&s.capability.whiteNits()>0);
 std::cout<<"Display query: topology="<<s.capability.topologyKnown<<" advanced="<<s.capability.advancedKnown<<" hdr-state="<<int(s.capability.signal)<<" output="<<int(s.capability.color)<<" white-known="<<s.capability.whiteKnown<<" bpc="<<s.capability.bitsPerColor<<"\n";
}
