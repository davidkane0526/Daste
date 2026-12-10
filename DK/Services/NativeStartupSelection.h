#pragma once
#include "BackendTrialPolicy.h"
#include "SettingsStore.h"
namespace dk::app {
// This choice is stored in the native profile only. The caller supplies
// freshly verified physical identities (not just paths) and readiness
// gates. A stored selection alone is never permission to capture.
enum class NativeStartupDecision { notSelected, denied, native, review };
class NativeStartupSelection {
 ISettingsStore& settings_;
 static constexpr auto key=u"DasteNativeStartupBindingV1";
 static constexpr auto reviewKey=u"DasteNativeReviewStartupBindingV1";
 static bool valid(std::u16string_view binding)noexcept{
  return !binding.empty()&&binding.size()<=4096&&binding.find(u'\0')==binding.npos;
 }
public:
 explicit NativeStartupSelection(ISettingsStore& settings):settings_(settings){}
 static bool reviewReady(const BackendTrialGates& g)noexcept{return g.sourcePreserved&&g.archiveVerified&&g.explicitConsent&&g.legacyStopped&&g.portsReady&&g.syncIsolated;}
 // A separately authorized review is not an accepted permanent cutover.
 bool selectReview(std::u16string_view binding,BackendTrialPhase phase,const BackendTrialGates& gates,bool confirmed){
  if(!confirmed||!valid(binding)||phase!=BackendTrialPhase::prepared||!reviewReady(gates))return false;
  return settings_.setText(reviewKey,binding);
 }
 bool clearReview(){return settings_.setText(reviewKey,u"");}
 NativeStartupDecision decideReview(std::u16string_view binding,BackendTrialPhase phase,const BackendTrialGates& gates){
  const auto saved=settings_.text(reviewKey,u"");
  if(saved.empty())return NativeStartupDecision::notSelected;
  if(!valid(binding)||saved!=binding||phase!=BackendTrialPhase::prepared||!reviewReady(gates))return NativeStartupDecision::denied;
  return NativeStartupDecision::review;
 }
 bool select(std::u16string_view binding,BackendTrialPhase phase,const BackendTrialGates& gates,bool confirmed){
  if(!confirmed||!valid(binding)||phase!=BackendTrialPhase::accepted||!backendTrialReady(gates))return false;
  return settings_.setText(key,binding);
 }
 bool clear(){return settings_.setText(key,u"");}
 NativeStartupDecision decide(std::u16string_view binding,BackendTrialPhase phase,const BackendTrialGates& gates){
  const auto saved=settings_.text(key,u"");
  if(saved.empty())return NativeStartupDecision::notSelected;
  if(!valid(binding)||saved!=binding||phase!=BackendTrialPhase::accepted||!backendTrialReady(gates))return NativeStartupDecision::denied;
  return NativeStartupDecision::native;
 }
};
}
