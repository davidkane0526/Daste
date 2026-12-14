#include "DisplayCapability.h"
#include <cassert>
#include <cmath>
int main(){
 using namespace dk::display;
 Capability c;
 assert(!c.eligibleForHdr()&&!c.hdrOutput()&&c.whiteNits()==0);
 c.topologyKnown=c.advancedKnown=c.advancedSupported=c.advancedEnabled=true;
 c.whiteKnown=true;c.whiteLevel=1000;c.bitsPerColor=10;
 assert(std::abs(c.whiteNits()-80.f)<0.001f&&!c.eligibleForHdr());
 c.color=OutputColor::HDR10;assert(c.eligibleForHdr()&&c.hdrOutput());
 c.whiteLevel=2000;assert(std::abs(c.whiteNits()-160.f)<0.001f);
 c.whiteKnown=false;assert(!c.eligibleForHdr());c.whiteKnown=true;
 c.advancedEnabled=false;assert(!c.eligibleForHdr());c.advancedEnabled=true;
 c.topologyKnown=false;assert(!c.eligibleForHdr());c.topologyKnown=true;
 c.bitsPerColor=8;assert(!c.eligibleForHdr());c.bitsPerColor=10;
 c.color=OutputColor::Other;assert(!c.eligibleForHdr());

 // Actual WCG-only CCD report: Advanced Color supported but not HDR.
 c.color=OutputColor::SDR;c.bitsPerColor=8;c.whiteLevel=1000;
 c.advancedColor2(0x41,0);
 assert(c.advancedKnown&&c.advancedSupported&&!c.advancedEnabled&&c.signal==HdrSignal::WideOnly&&!c.eligibleForHdr());
 // A stale DXGI PQ reading must not override a newer CCD transition.
 c.color=OutputColor::HDR10;c.bitsPerColor=10;
 c.advancedColor2(0x43,1);assert(c.advancedEnabled&&c.signal==HdrSignal::WideOnly&&!c.eligibleForHdr());
 c.advancedColor2(0,0);assert(c.signal==HdrSignal::Unsupported&&!c.eligibleForHdr());
 c.advancedColor2(0x11,0);assert(c.signal==HdrSignal::Off&&!c.eligibleForHdr());
 c.advancedColor2(0x39,0);assert(c.signal==HdrSignal::Limited&&!c.eligibleForHdr());
 c.advancedColor2(0x33,1);assert(c.signal==HdrSignal::Inactive&&!c.eligibleForHdr());
 c.advancedColor2(0x31,2);assert(c.signal==HdrSignal::Inactive&&!c.eligibleForHdr());
 c.advancedColor2(0x33,3);assert(c.signal==HdrSignal::Inactive&&!c.eligibleForHdr());
 c.advancedColor2(0x33,2);assert(c.signal==HdrSignal::Active&&c.eligibleForHdr());
 c.color=OutputColor::SDR;assert(!c.eligibleForHdr());
 c.color=OutputColor::HDR10;c.whiteKnown=false;assert(!c.eligibleForHdr());
}
