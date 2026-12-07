#pragma once
namespace dk {
// Bounded one-shot recovery; no timer is armed by a successful frame.
class FrameRecovery {
 unsigned attempts_=0;
 bool armed_=false;
public:
 static constexpr unsigned limit=5;
 unsigned attempts()const noexcept{return attempts_;}
 bool armed()const noexcept{return armed_;}
 unsigned failureDelay()noexcept{
  if(armed_||attempts_>=limit)return 0;
  const unsigned delay=50u<<attempts_;
  ++attempts_;armed_=true;return delay;
 }
 bool consume()noexcept{if(!armed_)return false;armed_=false;return true;}
 void cancel()noexcept{armed_=false;}
 void reset()noexcept{attempts_=0;armed_=false;}
};
}
