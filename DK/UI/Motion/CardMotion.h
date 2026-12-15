#pragma once
// Per-card motion keyed by the clip id, so hover fades, reflow offsets and
// entrance fades follow the record rather than its index. Every value is a
// critically damped spring: an interrupted move continues from its current
// position and velocity instead of restarting or jumping.
#include "MotionCurves.h"
#include <algorithm>
#include <cstdint>
#include <unordered_map>
namespace dk::motion {
struct CardMotionTiming {
 float hoverInMs=110.f,hoverOutMs=190.f,reflowMs=300.f,enterMs=240.f,enterRise=8.f,maxTravel=1600.f;
};
class CardMotion {
 struct Entry {Spring hover,dx,dy,alpha;bool live=false;};
 std::unordered_map<std::int64_t,Entry> cards_;
 std::int64_t hovered_=0;
 std::uint64_t last_=0;
 bool enabled_=true,active_=false;
 CardMotionTiming timing_;
 Entry& at(std::int64_t id){auto [it,added]=cards_.try_emplace(id);if(added)it->second.alpha.snap(1.f);return it->second;}
 const Entry* find(std::int64_t id) const{auto it=cards_.find(id);return it==cards_.end()?nullptr:&it->second;}
 static bool idle(const Entry& e) noexcept{return !e.live&&e.hover.value==0.f&&e.hover.target==0.f&&e.dx.value==0.f&&e.dy.value==0.f&&e.alpha.value==1.f&&e.dx.velocity==0.f&&e.dy.velocity==0.f&&e.alpha.velocity==0.f&&e.hover.velocity==0.f;}
 void wake(std::uint64_t now) noexcept{if(!active_)last_=now;active_=true;}
public:
 void configure(const CardMotionTiming& timing) noexcept{timing_=timing;}
 // Disabled motion snaps every value; hover then switches instantly.
 void enable(bool on) noexcept{enabled_=on;if(!on)settle();}
 bool enabled() const noexcept{return enabled_;}
 bool active() const noexcept{return active_;}
 std::int64_t hovered() const noexcept{return hovered_;}
 // Hover moves to one card (0 = none); the previous card fades out while
 // the next fades in, so the glow never cuts off.
 void hover(std::int64_t id,std::uint64_t now){
  if(id==hovered_)return;
  if(hovered_){auto& old=at(hovered_);old.live=false;old.hover.target=0.f;if(!enabled_)old.hover.snap(0.f);}
  hovered_=id;
  if(id){auto& e=at(id);e.live=true;e.hover.target=1.f;if(!enabled_)e.hover.snap(1.f);}
  if(enabled_)wake(now);
 }
 // FLIP: the card was drawn dx/dy away from its new layout slot. Its visual
 // position is kept, then it travels home. An offset that is still moving
 // is accumulated, not replaced, so rapid reorders chain smoothly.
 void displace(std::int64_t id,float dx,float dy,std::uint64_t now){
  if(!enabled_||!id||(std::fabs(dx)<.5f&&std::fabs(dy)<.5f))return;
  auto& e=at(id);
  e.dx.value=std::clamp(e.dx.value+dx,-timing_.maxTravel,timing_.maxTravel);e.dx.target=0.f;
  e.dy.value=std::clamp(e.dy.value+dy,-timing_.maxTravel,timing_.maxTravel);e.dy.target=0.f;
  wake(now);
 }
 // A card that newly appears in a region fades in with a short rise.
 void enter(std::int64_t id,std::uint64_t now){
  if(!enabled_||!id)return;
  auto& e=at(id);e.alpha.value=0.f;e.alpha.velocity=0.f;e.alpha.target=1.f;
  e.dx.snap(0.f);e.dy.value=timing_.enterRise;e.dy.velocity=0.f;e.dy.target=0.f;
  wake(now);
 }
 // Returns true while anything still moves. Idle entries are released.
 bool advance(std::uint64_t now){
  if(!active_)return false;
  float dt=now>last_?static_cast<float>(now-last_):0.f;last_=now;
  dt=(std::min)(dt,100.f);
  bool moving=false;
  for(auto it=cards_.begin();it!=cards_.end();){
   auto& e=it->second;
   const float hoverOmega=omegaForMs(e.hover.target>e.hover.value?timing_.hoverInMs:timing_.hoverOutMs);
   e.hover.step(dt,hoverOmega);e.hover.settleIf(.004f);e.hover.value=clamp01(e.hover.value);
   e.dx.step(dt,omegaForMs(timing_.reflowMs));e.dx.settleIf(.25f);
   e.dy.step(dt,omegaForMs(e.alpha.target>e.alpha.value?timing_.enterMs:timing_.reflowMs));e.dy.settleIf(.25f);
   e.alpha.step(dt,omegaForMs(timing_.enterMs));e.alpha.settleIf(.004f);e.alpha.value=clamp01(e.alpha.value);
   if(e.hover.value!=e.hover.target||e.dx.value!=0.f||e.dy.value!=0.f||e.alpha.value!=1.f)moving=true;
   if(idle(e))it=cards_.erase(it);else ++it;
  }
  active_=moving;return moving;
 }
 // Finish every motion at its destination (hidden panel, motion disabled).
 void settle() noexcept{
  for(auto it=cards_.begin();it!=cards_.end();){auto& e=it->second;e.hover.snap(e.live?1.f:0.f);e.dx.snap(0.f);e.dy.snap(0.f);e.alpha.snap(1.f);if(idle(e))it=cards_.erase(it);else ++it;}
  active_=false;
 }
 void reset() noexcept{cards_.clear();hovered_=0;active_=false;}
 float hoverWeight(std::int64_t id) const{auto* e=find(id);return e?e->hover.value:0.f;}
 float offsetX(std::int64_t id) const{auto* e=find(id);return e?e->dx.value:0.f;}
 float offsetY(std::int64_t id) const{auto* e=find(id);return e?e->dy.value:0.f;}
 float opacity(std::int64_t id) const{auto* e=find(id);return e?e->alpha.value:1.f;}
 // A card that is offset or fading must not take the post-SDR native HDR path.
 bool moving(std::int64_t id) const{auto* e=find(id);return e&&(e->dx.value!=0.f||e->dy.value!=0.f||e->alpha.value!=1.f);}
 std::size_t tracked() const noexcept{return cards_.size();}
};
}
