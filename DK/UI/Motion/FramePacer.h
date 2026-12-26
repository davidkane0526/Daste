#pragma once
// Chooses which display frames a software-drawn surface really paints.
// Portable: the caller supplies the times, the measured cost and the distance.
#include <cmath>
namespace dk::motion {
// The refresh rate of an animation drawn on the processor follows two things:
//  - cost: every display frame while one core can keep up, otherwise the
//    whole fraction of the display rate that is still at least about 60 Hz;
//  - movement: a scroll that has not travelled a whole pixel since the last
//    painted frame waits for the next one, down to about 30 frames a second.
class FramePacer {
 double last_=-1e9,cost_=0;int divisor_=1;
 static constexpr double slowest_=33.4; // ms between frames of a slow movement
public:
 // Processor milliseconds one painted frame took, all threads added together.
 void cost(double ms) noexcept{if(ms>=0&&ms<1000)cost_=cost_>0?cost_*.8+ms*.2:ms;}
 double cost() const noexcept{return cost_;}
 int divisor(double periodMs) noexcept{
  if(!(periodMs>0))return divisor_=1;
  // Slower as soon as a core is full, faster only with room to spare.
  if(cost_<=periodMs*(divisor_>1?.8:1.)){return divisor_=1;}
  const int most=static_cast<int>(std::floor(17.6/periodMs));
  return divisor_=most>1?most:1;
 }
 // `moved`: pixels since the last painted frame, or negative when something
 // other than scrolling animates. `settled`: this frame shows the final state.
 bool due(double nowMs,double periodMs,double moved,bool settled) noexcept{
  const int every=divisor(periodMs);const double elapsed=nowMs-last_;
  if(!settled){
   // Half a period of tolerance: frame times jitter around the refresh.
   if(elapsed<(every-.5)*periodMs)return false;
   if(moved>=0&&moved<1.&&elapsed<slowest_-periodMs*.5)return false;
  }
  last_=nowMs;return true;
 }
};
}
