#include "HdrPolicy.h"
#include <cassert>
#include <initializer_list>
using namespace dk::display;
int main(){
 HdrPolicy p;Capability good{};
 good.topologyKnown=good.advancedKnown=good.advancedSupported=good.advancedEnabled=good.whiteKnown=true;
 good.color=OutputColor::HDR10;good.bitsPerColor=10;good.whiteLevel=2500;
 assert(p.update(1,good)&&p.desired(true,8)==0);
 assert(p.request(true)&&p.update(1,good));
 assert(p.desired(true,7)==2500&&p.desired(true,8)==2500);
 for(int mode:{1,2,3,4,6,7,8})assert(p.desired(true,mode)==2500);
 for(int mode:{0,5,9})assert(p.desired(true,mode)==0);
 assert(p.desired(false,8)==0);
 p.fail();assert(p.blocked()&&p.desired(true,8)==0);
 assert(!p.update(1,good)&&!p.request(true)&&p.desired(true,7)==0);
 assert(p.update(2,good)&&!p.blocked()&&p.desired(true,8)==2500);
 Capability sdr=good;sdr.color=OutputColor::SDR;
 assert(p.update(3,sdr)&&p.desired(true,8)==0);
 assert(p.update(2,good)&&p.desired(true,8)==2500);
 p.fail();good.whiteLevel=3000;assert(p.update(2,good)&&p.desired(true,8)==3000);
 good.whiteLevel=10001;assert(p.update(2,good)&&p.desired(true,8)==0);
 good.whiteLevel=1000;good.topologyKnown=false;assert(!p.update(2,good)&&p.desired(true,8)==0);
 good.topologyKnown=true;assert(p.update(2,good)&&p.desired(true,8)==1000);
 assert(p.update(0,good)&&p.desired(true,8)==0);
 p.fail();assert(p.request(false)&&p.desired(true,8)==0);
 assert(p.request(true)&&p.update(2,good)&&p.desired(true,8)==1000);

 good.advancedColor2(0x33,2);
 auto wide=good;wide.advancedColor2(0x43,1);
 assert(!p.update(2,good)&&p.signal()==HdrSignal::Active);
 // Simulate a resume with the same monitor, white level and recycled handle.
 // Only an actual reset releases the failure latch. Repeated paints and shows
 // remain on SDR, and duplicate notifications cause only one new attempt.
 for(unsigned i=0;i<100000;++i){
  p.fail();assert(p.blocked()&&!p.update(2,good)&&p.desired(true,8)==0);
  p.displayReset();p.displayReset();assert(p.blocked()&&p.desired(true,8)==0);
  assert(p.update(2,good)&&!p.blocked()&&p.desired(true,8)==1000);
  assert(!p.update(2,good));
  p.fail();assert(!p.update(2,good)&&p.desired(true,8)==0);
  p.displayReset();assert(p.update(2,wide)&&p.signal()==HdrSignal::WideOnly&&p.desired(true,8)==0);
  p.displayReset();assert(!p.update(2,wide)&&p.desired(true,8)==0);
  assert(p.update(0,good)&&p.signal()==HdrSignal::Unknown&&p.desired(true,8)==0);
  assert(p.update(3,good)&&p.desired(true,8)==1000);
  assert(p.update(2,good)&&p.desired(true,8)==1000);
 }
 p.displayReset();assert(p.request(false)&&p.signal()==HdrSignal::Unknown&&p.desired(true,8)==0);
 assert(p.request(true)&&p.update(2,good)&&!p.update(2,good));
}
