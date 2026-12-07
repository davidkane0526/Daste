#include "FrameRecovery.h"
#include <cassert>
int main(){
 dk::FrameRecovery r;
 assert(!r.armed()&&!r.consume());
 for(unsigned i=0;i<dk::FrameRecovery::limit;++i){
  assert(r.failureDelay()==(50u<<i));
  assert(r.armed()&&r.attempts()==i+1&&r.failureDelay()==0);
  assert(r.consume()&&!r.consume());
 }
 assert(r.failureDelay()==0&&!r.armed());
 r.reset();assert(r.attempts()==0&&r.failureDelay()==50);
 r.cancel();assert(!r.consume()&&r.failureDelay()==100);
 r.reset();assert(!r.armed()&&r.attempts()==0);
}
