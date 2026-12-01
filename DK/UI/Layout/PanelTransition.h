#pragma once
#include <cstdint>
namespace dk {
class PanelTransition {
 int distance_=0;
 std::uint64_t start_=0;
 bool running_=false,closing_=false;unsigned duration_=200;
public:
 void begin(int distance,std::uint64_t now,bool closing,bool enabled,unsigned openMs=200,unsigned closeMs=150) noexcept{
  distance_=distance>0?distance:0;start_=now;closing_=closing;running_=enabled&&distance_>0;duration_=closing?closeMs:openMs;if(!duration_)duration_=1;
 }
 bool active()const noexcept{return running_;}
 bool closing()const noexcept{return closing_;}
 void cancel()noexcept{running_=false;closing_=false;distance_=0;}
 int offset(std::uint64_t now)noexcept{
  const auto duration=duration_;
  if(!running_)return closing_?distance_:0;
  auto elapsed=now>=start_?now-start_:0;
  if(elapsed>=duration){running_=false;return closing_?distance_:0;}
  float t=static_cast<float>(elapsed)/duration;
  float q=1.f-t;
  return static_cast<int>(distance_*(closing_?t*t*(3.f-2.f*t):q*q*q)+0.5f);
 }
};
}
