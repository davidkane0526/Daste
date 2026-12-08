#pragma once
#include <cstdint>
namespace dk {
// Observed access is specific to this operation, not blanket OS permission.
enum class PlatformAccess { unknown, available, denied, unsupported };
enum class ShortcutState { disabled, registered, physicalFallback, conflict, permissionDenied, unavailable, failed };
enum class ShortcutFailure { conflict, denied, unavailable, other };
struct ShortcutReport {
 ShortcutState state=ShortcutState::disabled;
 PlatformAccess access=PlatformAccess::unknown;
 std::uint32_t nativeError=0;
 bool bound()const noexcept{return state==ShortcutState::registered||state==ShortcutState::physicalFallback;}
};
inline ShortcutReport shortcutReport(bool configured,bool registered,bool physical,ShortcutFailure failure,std::uint32_t error)noexcept{
 if(!configured)return {};
 if(registered)return {ShortcutState::registered,PlatformAccess::available,error};
 if(physical)return {ShortcutState::physicalFallback,PlatformAccess::available,error};
 switch(failure){
 case ShortcutFailure::conflict:return {ShortcutState::conflict,PlatformAccess::unknown,error};
 case ShortcutFailure::denied:return {ShortcutState::permissionDenied,PlatformAccess::denied,error};
 case ShortcutFailure::unavailable:return {ShortcutState::unavailable,PlatformAccess::unknown,error};
 default:return {ShortcutState::failed,PlatformAccess::unknown,error};
 }
}
// Owner-thread policy over opaque native binding codes. Retain the previous
// configuration on failure, even if reacquiring it is temporarily impossible.
template<class Code> struct ShortcutChange {
 bool applied=false;
 Code failure{};
 bool previousRestored=false;
};
template<class Code,class Release,class Retry>
ShortcutChange<Code> rebindShortcut(Code proposed,Code& desired,Code& error,Release release,Retry retry){
 if(proposed==desired){
  if(!proposed||retry())return {true,0,true};
  return {false,error,false};
 }
 const Code old=desired;
 if(!release())return {false,error,false};
 desired=proposed;error=0;
 if(!desired||retry())return {true,0,false};
 const Code failure=error;
 desired=old;error=0;
 const bool restored=!desired||retry();
 return {false,failure,restored};
}
}
