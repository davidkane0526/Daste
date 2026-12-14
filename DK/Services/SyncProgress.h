#pragma once
#include "SyncRuntimeTypes.h"

namespace dk::sync {
// Presentation-independent and content-free. A handshake or a non-empty
// outbox is not delivery. Only receivedClips or final Applied ACKs count.
enum class SyncState {
 off, starting, listening, connecting, authenticating, unreachable, bindFailed,
 addressMissing, portBusy, handshake, trust, configuration, certificate, profile,
 captureUnavailable, storage, stopped, connectedOnly, queueOnly, capturePaused,
 waitingForCopy, filtered, pending, sourceChanged, queueRejected, unsupported,
 quarantined, transferred, firstSent, firstReceived, firstBoth, saveFailed, inviteExpired, inviteFailed
};
inline SyncState faultState(SyncFault f)noexcept{
 using F=SyncFault;using S=SyncState;
 switch(f){
 case F::bindFailed:return S::bindFailed;
 case F::addressMissing:return S::addressMissing;
 case F::portBusy:return S::portBusy;
 case F::transport:return S::unreachable;
 case F::handshake:return S::handshake;
 case F::trust:return S::trust;
 case F::configuration:return S::configuration;
 case F::certificate:return S::certificate;
 case F::profile:return S::profile;
 case F::capture:return S::captureUnavailable;
 case F::storage:return S::storage;
 default:return S::off;
 }
}
struct SyncSample{
 SyncServicePhase phase=SyncServicePhase::idle;
 SyncFault fault=SyncFault::none;
 SyncIssue issue=SyncIssue::none;
 std::uint64_t sent=0,received=0,pending=0;
 bool queue=false,automatic=false,captureEnabled=true,filtered=false;
};
inline SyncState syncState(const SyncSample& s)noexcept{
 using S=SyncState;using P=SyncServicePhase;
 if(s.phase==P::stopping||s.phase==P::stopped)return S::stopped;
 if(s.phase!=P::online&&s.fault!=SyncFault::none)return faultState(s.fault);
 if(s.phase==P::backoff&&s.issue==SyncIssue::storageError)return S::storage;
 switch(s.phase){
 case P::idle:case P::starting:return S::starting;
 case P::listening:return S::listening;
 case P::connecting:return S::connecting;
 case P::authenticating:return S::authenticating;
 case P::backoff:return S::unreachable;
 case P::denied:return S::trust;
 case P::failed:return S::configuration;
 default:break;
 }
 if(!s.automatic)return s.queue?S::queueOnly:S::connectedOnly;
 switch(s.issue){
 case SyncIssue::storageError:return S::storage;
 case SyncIssue::quarantined:return S::quarantined;
 case SyncIssue::sourceChanged:return S::sourceChanged;
 case SyncIssue::queueRejected:return S::queueRejected;
 case SyncIssue::unsupportedFormat:return S::unsupported;
 default:break;
 }
 if(s.pending)return S::pending;
 if(s.queue&&!s.captureEnabled)return S::capturePaused;
 if(s.filtered)return S::filtered;
 return s.sent||s.received?S::transferred:S::waitingForCopy;
}
// One worker lifetime, monotonic milliseconds. Do not repeat toasts on the
// 250 ms UI timer, each heartbeat, each failed attempt or a replayed ACK.
class SyncProgress {
 std::uint64_t began_,onlineSince_=0;
 bool interactive_,wasOnline_=false,first_=false,advised_=false,warned_=false,filtered_=false;
public:
 explicit SyncProgress(std::uint64_t now=0,bool interactive=true)noexcept:began_(now),interactive_(interactive){}
 SyncState observe(const SyncSample& s,std::uint64_t now)noexcept{
  using S=SyncState;using P=SyncServicePhase;
  if(s.phase==P::stopping||s.phase==P::stopped||s.phase==P::denied||s.phase==P::failed||!s.automatic)return S::off;
  if(!first_&&(s.sent||s.received)){
   first_=true;
   if(interactive_)return s.sent&&s.received?S::firstBoth:s.sent?S::firstSent:S::firstReceived;
  }
  const auto state=syncState(s);
  if(s.phase==P::online){
   if(!wasOnline_){wasOnline_=true;onlineSince_=now;}
   if(interactive_&&!first_&&!filtered_&&state==S::filtered){
    filtered_=advised_=true;return state;
   }
   if(interactive_&&!first_&&!advised_&&now-onlineSince_>=3000){
    advised_=true;
    return state;
   }
  }else{
   if(wasOnline_){wasOnline_=false;began_=now;}
   if(!warned_&&now-began_>=(interactive_?8000u:30000u)){
    warned_=true;return state;
   }
  }
  return S::off;
 }
};
}
