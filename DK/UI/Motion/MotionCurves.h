#pragma once
// Portable motion primitives shared by every Daste surface.
// No Win32 here: the frame source and the clock live in FrameClock.h.
#include <cmath>
#include <cstdint>
namespace dk::motion {
inline float clamp01(float t) noexcept{return t<0.f?0.f:t>1.f?1.f:t;}
// CSS/Fluent style cubic-bezier(x1,y1,x2,y2). Solves x(s)=t by Newton
// iteration with a bisection fallback, then returns y(s).
struct CubicBezier {
 float x1,y1,x2,y2;
 static float sample(float a,float b,float s) noexcept{const float u=1.f-s;return 3.f*u*u*s*a+3.f*u*s*s*b+s*s*s;}
 static float slope(float a,float b,float s) noexcept{const float u=1.f-s;return 3.f*u*u*a+6.f*u*s*(b-a)+3.f*s*s*(1.f-b);}
 float operator()(float t) const noexcept{
  t=clamp01(t);if(t<=0.f||t>=1.f)return t;
  float s=t;
  for(int i=0;i<6;++i){const float x=sample(x1,x2,s)-t,d=slope(x1,x2,s);if(std::fabs(x)<1e-5f)return sample(y1,y2,s);if(std::fabs(d)<1e-6f)break;s-=x/d;if(s<0.f||s>1.f)break;}
  float lo=0.f,hi=1.f;s=t;
  for(int i=0;i<24;++i){const float x=sample(x1,x2,s);if(std::fabs(x-t)<1e-5f)break;if(x<t)lo=s;else hi=s;s=(lo+hi)*.5f;}
  return sample(y1,y2,s);
 }
};
// Windows Fluent motion curves. Entering content decelerates, leaving
// content accelerates, and content moving on screen uses the standard curve.
inline constexpr CubicBezier standard{.2f,0.f,0.f,1.f};
inline constexpr CubicBezier decelerate{.1f,.9f,.2f,1.f};
inline constexpr CubicBezier accelerate{.7f,0.f,1.f,.5f};
// Short bounded tween on a caller supplied millisecond clock.
class Tween {
 std::uint64_t start_=0;unsigned duration_=1;bool running_=false;CubicBezier curve_=standard;
public:
 void begin(std::uint64_t now,bool enabled,unsigned duration,CubicBezier curve=standard) noexcept{start_=now;duration_=duration?duration:1;running_=enabled;curve_=curve;}
 void reset() noexcept{running_=false;}
 bool active() const noexcept{return running_;}
 float value(std::uint64_t now) noexcept{
  if(!running_)return 1.f;
  const auto elapsed=now>=start_?now-start_:0;
  if(elapsed>=duration_){running_=false;return 1.f;}
  return curve_(static_cast<float>(elapsed)/static_cast<float>(duration_));
 }
};
// Critically damped spring: no overshoot, no bounce, and retargeting keeps
// the current velocity, so any interruption continues from where the
// value really is. omega is in 1/ms; the value is within 1% after about
// 6.6/omega milliseconds.
struct Spring {
 float value=0.f,velocity=0.f,target=0.f;
 void snap(float v) noexcept{value=target=v;velocity=0.f;}
 void step(float dtMs,float omega) noexcept{
  if(dtMs<=0.f)return;
  const float d=value-target,k=velocity+omega*d,e=std::exp(-omega*dtMs);
  value=target+(d+k*dtMs)*e;
  velocity=(velocity-omega*k*dtMs)*e;
 }
 bool settled(float epsilon) const noexcept{return std::fabs(value-target)<epsilon&&std::fabs(velocity)*16.f<epsilon;}
 void settleIf(float epsilon) noexcept{if(settled(epsilon))snap(target);}
};
inline constexpr float omegaForMs(float settleMs) noexcept{return settleMs>0.f?6.64f/settleMs:1.f;}
// Animation time that may run faster or slower than wall time, so one
// user speed setting scales every duration, spring and frame step at once.
// Changing the speed rebases the clock: it never jumps or runs backwards,
// and animations already running simply continue at the new pace.
class ScaledClock {
 std::uint64_t rawBase_=0,scaledBase_=0;int percent_=100;
public:
 static constexpr int minPercent=25,maxPercent=400;
 static constexpr int clampPercent(int percent) noexcept{return percent<minPercent?minPercent:percent>maxPercent?maxPercent:percent;}
 std::uint64_t at(std::uint64_t raw) const noexcept{
  const std::uint64_t elapsed=raw>rawBase_?raw-rawBase_:0;
  return scaledBase_+elapsed*static_cast<std::uint64_t>(percent_)/100u;
 }
 void setPercent(std::uint64_t raw,int percent) noexcept{
  scaledBase_=at(raw);if(raw>rawBase_)rawBase_=raw;percent_=clampPercent(percent);
 }
 int percent() const noexcept{return percent_;}
};
}
