#pragma once
#include <cstdint>
namespace dk {
// Platform-neutral timing and safety policy. Platform adapters still own
// foreground inspection, clipboard sequence and native input injection.
enum class PasteDecision { wait, restoreTarget, send, targetInvalid, clipboardChanged, timedOut };
enum class PasteOutcome : int { sent=1, targetInvalid=2, clipboardChanged=3, timedOut=4, sendFailed=5 };
struct PasteObservation {
 bool targetValid=false,clipboardIntact=false,inputReleased=false,targetFocused=false;
 std::uint64_t now=0;
};
class FocusPastePolicy {
 std::uint64_t started_=0,focusedSince_=0,activeSettleMs_=settleMs;
 bool focused_=false;
public:
 static constexpr std::uint64_t timeoutMs=2500,settleMs=45,maxSettleMs=5000;
 void setSettleMs(std::uint64_t ms)noexcept{activeSettleMs_=ms>maxSettleMs?maxSettleMs:ms;}
 std::uint64_t configuredSettleMs()const noexcept{return activeSettleMs_;}
 void begin(std::uint64_t now)noexcept{started_=now;focusedSince_=0;focused_=false;}
 void begin(std::uint64_t now,std::uint64_t customSettleMs)noexcept{setSettleMs(customSettleMs);begin(now);}
 static bool mayHidePanel(bool targetValid,bool clipboardIntact,bool inputReleased)noexcept{
  return targetValid&&clipboardIntact&&inputReleased;
 }
 PasteDecision observe(const PasteObservation& o)noexcept{
  if(!o.targetValid){focused_=false;return PasteDecision::targetInvalid;}
  if(!o.clipboardIntact){focused_=false;return PasteDecision::clipboardChanged;}
  // Hard deadline scales with any user-configured activation delay.
  const std::uint64_t deadline=activeSettleMs_+2000>timeoutMs?activeSettleMs_+2000:timeoutMs;
  if(o.now-started_>=deadline){focused_=false;return PasteDecision::timedOut;}
  if(!o.inputReleased){focused_=false;return PasteDecision::wait;}
  if(!o.targetFocused){focused_=false;return PasteDecision::restoreTarget;}
  if(!focused_){focused_=true;focusedSince_=o.now;if(!activeSettleMs_)return PasteDecision::send;return PasteDecision::wait;}
  return o.now-focusedSince_>=activeSettleMs_?PasteDecision::send:PasteDecision::wait;
 }
};
}
