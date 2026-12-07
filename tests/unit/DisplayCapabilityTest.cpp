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
}
