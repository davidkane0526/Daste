#pragma once
#include "DisplayCapability.h"
namespace dk::display {
inline constexpr bool hdrMaterial(int mode)noexcept{return mode>=1&&mode<=8&&mode!=5;}
inline constexpr bool validWhiteLevel(std::uint32_t level)noexcept{return level>=1000&&level<=10000;}
inline std::uint32_t calibratedWhite(const Capability& c)noexcept{
 return c.eligibleForHdr()&&validWhiteLevel(c.whiteLevel)?c.whiteLevel:0;
}
class HdrPolicy {
 bool requested_=false,blocked_=false,resetPending_=false;
 HdrSignal signal_=HdrSignal::Unknown;
 std::uintptr_t monitor_=0;
 std::uint32_t white_=0;
public:
 bool requested()const noexcept{return requested_;}
 bool blocked()const noexcept{return blocked_;}
 std::uintptr_t monitor()const noexcept{return monitor_;}
 HdrSignal signal()const noexcept{return signal_;}
 // Reconnect and resume can reuse an HMONITOR and white level after device
 // loss. Consume one reset at the next guarded probe; focus/paint cannot
 // lift the failure latch and a burst of notifications queues no extra work.
 void displayReset()noexcept{resetPending_=requested_;}
 bool request(bool enabled)noexcept{
  if(requested_==enabled)return false;
  requested_=enabled;blocked_=resetPending_=false;monitor_=0;white_=0;signal_=HdrSignal::Unknown;return true;
 }
 bool update(std::uintptr_t monitor,const Capability& c)noexcept{
  const auto white=monitor?calibratedWhite(c):0;
  signal_=monitor?c.signal:HdrSignal::Unknown;
  const bool renew=resetPending_&&white!=0;resetPending_=false;
  if(!renew&&monitor_==monitor&&white_==white)return false;
  monitor_=monitor;white_=white;blocked_=false;return true;
 }
 std::uint32_t desired(bool materialEnabled,int mode)const noexcept{
  return requested_&&materialEnabled&&hdrMaterial(mode)&&!blocked_?white_:0;
 }
 void fail()noexcept{blocked_=true;}
};
}
