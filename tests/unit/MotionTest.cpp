#include "MotionCurves.h"
#include "CardMotion.h"
#include "FramePacer.h"
#include <cassert>
#include <cmath>
using namespace dk::motion;
static bool near(float a,float b,float e=1e-3f){return std::fabs(a-b)<e;}
int main(){
 // Curves start at 0, end at 1, are monotonic and match their character.
 for(auto c:{standard,decelerate,accelerate}){
  assert(c(0.f)==0.f&&c(1.f)==1.f&&c(-1.f)==0.f&&c(2.f)==1.f);
  float last=0.f;for(int i=1;i<=100;++i){float v=c(i/100.f);assert(v+1e-4f>=last);last=v;}
 }
 assert(decelerate(.5f)>.85f);assert(accelerate(.5f)<.3f);assert(standard(.5f)>.7f&&standard(.5f)<.95f);
 CubicBezier linear{0.f,0.f,1.f,1.f};assert(near(linear(.3f),.3f));
 // Tween: bounded, demand driven, and inert when disabled.
 Tween t;t.begin(100,true,200,decelerate);assert(t.active()&&t.value(100)==0.f);assert(t.value(200)>.8f);assert(t.value(300)==1.f&&!t.active());
 t.begin(100,false,200);assert(!t.active()&&t.value(100)==1.f);
 // Critically damped spring never overshoots and settles in the stated time.
 Spring s;s.value=0.f;s.target=1.f;float peak=0.f;for(int i=0;i<40;++i){s.step(7.f,omegaForMs(200.f));peak=(std::max)(peak,s.value);}
 assert(peak<=1.f+1e-5f&&s.settled(.01f));
 // Retarget keeps velocity: a reversal does not jump.
 Spring r;r.value=0.f;r.target=100.f;for(int i=0;i<5;++i)r.step(8.f,omegaForMs(300.f));const float before=r.value,v=r.velocity;assert(v>0.f);
 r.target=0.f;r.step(1.f,omegaForMs(300.f));assert(std::fabs(r.value-before)<v*1.5f+.5f);
 // Hover cross-fade: previous card fades out while the next fades in.
 CardMotion m;m.hover(1,1000);for(std::uint64_t now=1000;now<=1200;now+=7)m.advance(now);assert(near(m.hoverWeight(1),1.f));
 m.hover(2,1200);m.advance(1230);assert(m.hoverWeight(1)>.2f&&m.hoverWeight(1)<1.f&&m.hoverWeight(2)>0.f&&m.hoverWeight(2)<1.f);
 m.hover(1,1240);m.advance(1250);assert(m.hoverWeight(1)>.2f); // interrupted fade reverses in place
 for(std::uint64_t now=1250;now<=1800;now+=7)m.advance(now);assert(near(m.hoverWeight(1),1.f)&&m.hoverWeight(2)==0.f&&!m.active());
 m.hover(0,1800);for(std::uint64_t now=1800;now<=2300;now+=7)m.advance(now);assert(m.tracked()==0&&!m.active());
 // FLIP offsets accumulate, travel home without overshoot, and release.
 m.displace(7,-240.f,0.f,3000);assert(m.offsetX(7)==-240.f&&m.moving(7));m.advance(3050);const float mid=m.offsetX(7);assert(mid<0.f&&mid>-240.f);
 m.displace(7,-240.f,0.f,3050);assert(near(m.offsetX(7),mid-240.f));
 float minX=m.offsetX(7);for(std::uint64_t now=3050;now<=3800;now+=7){m.advance(now);assert(m.offsetX(7)<=0.f);minX=(std::min)(minX,m.offsetX(7));}
 assert(m.offsetX(7)==0.f&&!m.moving(7)&&m.tracked()==0&&!m.active());
 m.displace(8,1e6f,0.f,4000);assert(m.offsetX(8)<=1600.f);
 // Entrance: opacity rises from zero with a short settle.
 m.enter(9,5000);assert(m.opacity(9)==0.f&&m.offsetY(9)>0.f);m.advance(5120);assert(m.opacity(9)>.5f&&m.opacity(9)<1.f);
 for(std::uint64_t now=5120;now<=5800;now+=7)m.advance(now);assert(m.opacity(9)==1.f&&m.offsetY(9)==0.f);
 // Speed-scaled clock: continuous across speed changes and clamped.
 ScaledClock k;assert(k.percent()==100&&k.at(5000)==5000);
 k.setPercent(1000,200);assert(k.at(1000)==1000&&k.at(1100)==1200);
 k.setPercent(1100,50);assert(k.at(1100)==1200&&k.at(1300)==1300);
 std::uint64_t lastTime=0;for(std::uint64_t raw=1300;raw<2000;raw+=3){const auto v=k.at(raw);assert(v>=lastTime);lastTime=v;}
 k.setPercent(2000,1);assert(k.percent()==ScaledClock::minPercent);k.setPercent(2000,10000);assert(k.percent()==ScaledClock::maxPercent);
 // A 300 ms tween on a half-speed clock takes 600 ms of wall time.
 ScaledClock slow;slow.setPercent(0,50);Tween h;h.begin(slow.at(0),true,300);assert(h.value(slow.at(590))<1.f);assert(h.value(slow.at(600))==1.f);
 // Disabled motion snaps: no frame is ever requested.
 CardMotion off;off.enable(false);off.hover(3,0);assert(off.hoverWeight(3)==1.f&&!off.active());off.displace(3,100.f,0.f,0);assert(off.offsetX(3)==0.f);off.enter(4,0);assert(off.opacity(4)==1.f&&!off.active());
 off.hover(4,0);assert(off.hoverWeight(3)==0.f&&off.hoverWeight(4)==1.f);
 // A long stall (window hidden, debugger) finishes instead of exploding.
 CardMotion stall;stall.displace(1,500.f,0.f,0);stall.advance(10000);stall.advance(20000);assert(stall.offsetX(1)>=0.f&&stall.offsetX(1)<500.f);
 // Dynamic refresh rate of software drawing. Cheap frames keep the display rate.
 const double fast=1000./144.;auto painted=[](FramePacer& p,double period,double moved){int n=0;for(int i=0;i<288;++i)n+=p.due(1000.+i*period,period,moved,false);return n;};
 FramePacer cheap;cheap.cost(3.);assert(painted(cheap,fast,20.)==288);
 // A frame that costs more than a core at 144 Hz is painted at 72, never below 60.
 FramePacer dear;dear.cost(19.);assert(dear.divisor(fast)==2&&painted(dear,fast,20.)==144);
 FramePacer sixty;sixty.cost(19.);assert(sixty.divisor(1000./60.)==1&&painted(sixty,1000./60.,20.)==288);
 // Movement below a pixel is painted about 30 times a second; other animations are not held back.
 FramePacer slowScroll;slowScroll.cost(3.);const int calm=painted(slowScroll,1000./60.,.2);assert(calm>=140&&calm<=148);
 FramePacer hover;hover.cost(3.);assert(painted(hover,1000./60.,-1.)==288);
 // The final state is always painted, and so is the first frame after a rest.
 FramePacer last;last.cost(50.);assert(last.due(0.,fast,20.,false)&&!last.due(1.,fast,20.,false)&&last.due(2.,fast,0.,true));assert(last.due(500.,fast,0.,false));
 // Going back to the full rate needs room to spare.
 FramePacer edge;edge.cost(8.);assert(edge.divisor(fast)==2);for(int i=0;i<40;++i)edge.cost(6.);assert(edge.divisor(fast)==2);for(int i=0;i<40;++i)edge.cost(5.);assert(edge.divisor(fast)==1);
}
