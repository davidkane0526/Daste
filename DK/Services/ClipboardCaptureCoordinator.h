#pragma once
#include "ClipboardCapturePort.h"
#include "../Core/ClipboardPayload.h"
#include "../Core/LocalNamedClipboard.h"
#include <atomic>
#include <cstdint>
#include <utility>
namespace dk {
enum class ClipboardPayloadReadStatus : std::uint8_t { ok,noFormats,unavailable,permissionDenied,unsupported,cancelled,stale,tooLarge,failed };
enum class ClipboardCaptureOutcome : std::uint8_t { captured,unavailable,permissionDenied,unsupported,cancelled,stale,invalidRequest,tooLarge,failed };
struct ClipboardPayloadReadResult { ClipboardPayloadReadStatus status=ClipboardPayloadReadStatus::failed; ClipboardPayload payload; LocalNamedFormats named; bool namedSyncEligible=false;bool localOnly=false;bool partial=false; };
class IClipboardPayloadReader {
public:
 virtual ~IClipboardPayloadReader()=default;
 virtual ClipboardPayloadReadResult read(IClipboardCapturePort&,const ClipboardCaptureToken&,const std::atomic_bool*) noexcept=0;
};
struct ClipboardCaptureResult { ClipboardCaptureOutcome outcome=ClipboardCaptureOutcome::failed; ClipboardPayload payload; LocalNamedFormats named; bool namedSyncEligible=false;bool localOnly=false;bool partial=false; bool captured()const noexcept{return outcome==ClipboardCaptureOutcome::captured;} };
class ClipboardCaptureCoordinator {
public:
 static ClipboardCaptureResult capture(IClipboardCapturePort& port,IClipboardPayloadReader& reader,const std::atomic_bool* cancellation=nullptr) noexcept {
  if(isCancelled(cancellation))return {ClipboardCaptureOutcome::cancelled,{}};
  const auto observation=port.observe();
  if(!observation.ready())return {mapPortStatus(observation.status,observation.token.valid()),{}};
  return captureObserved(port,reader,observation.token,cancellation);
 }
 // Bind a derived snapshot to the exact generation already observed by the native capture path.
 static ClipboardCaptureResult captureObserved(IClipboardCapturePort& port,IClipboardPayloadReader& reader,const ClipboardCaptureToken& token,const std::atomic_bool* cancellation=nullptr) noexcept {
  if(!token.valid())return {ClipboardCaptureOutcome::invalidRequest,{}};
  if(isCancelled(cancellation))return {ClipboardCaptureOutcome::cancelled,{}};
  const auto initial=port.validate(token);
  if(initial!=ClipboardCaptureStatus::observed)return {mapPortStatus(initial,token.valid()),{}};
  if(isCancelled(cancellation))return {ClipboardCaptureOutcome::cancelled,{}};
  auto read=reader.read(port,token,cancellation);
  if(read.status!=ClipboardPayloadReadStatus::ok)return {mapReadStatus(read.status),{}};
  if(isCancelled(cancellation))return {ClipboardCaptureOutcome::cancelled,{}};
  if(!read.payload.valid()||(read.payload.empty()&&read.named.empty())||(!read.named.empty()&&!validLocalNamedFormats(read.named)))return {ClipboardCaptureOutcome::failed,{}};
  const auto finalStatus=port.validate(token);
  if(finalStatus!=ClipboardCaptureStatus::observed)return {mapPortStatus(finalStatus,token.valid()),{}};
  if(isCancelled(cancellation))return {ClipboardCaptureOutcome::cancelled,{}};
  return {ClipboardCaptureOutcome::captured,std::move(read.payload),std::move(read.named),read.namedSyncEligible&&!read.partial,read.localOnly||read.partial,read.partial};
 }
private:
 static bool isCancelled(const std::atomic_bool* c)noexcept{return c&&c->load(std::memory_order_relaxed);}
 static ClipboardCaptureOutcome mapPortStatus(ClipboardCaptureStatus s,bool valid)noexcept{
  if(s==ClipboardCaptureStatus::observed&&!valid)return ClipboardCaptureOutcome::invalidRequest;
  switch(s){
  case ClipboardCaptureStatus::unavailable:return ClipboardCaptureOutcome::unavailable;
  case ClipboardCaptureStatus::permissionDenied:return ClipboardCaptureOutcome::permissionDenied;
  case ClipboardCaptureStatus::unsupported:return ClipboardCaptureOutcome::unsupported;
  case ClipboardCaptureStatus::cancelled:return ClipboardCaptureOutcome::cancelled;
  case ClipboardCaptureStatus::stale:return ClipboardCaptureOutcome::stale;
  case ClipboardCaptureStatus::invalidRequest:return ClipboardCaptureOutcome::invalidRequest;
  case ClipboardCaptureStatus::failed:return ClipboardCaptureOutcome::failed;
  case ClipboardCaptureStatus::observed:return ClipboardCaptureOutcome::failed;
  }return ClipboardCaptureOutcome::failed;
 }
 static ClipboardCaptureOutcome mapReadStatus(ClipboardPayloadReadStatus s)noexcept{
  switch(s){
  case ClipboardPayloadReadStatus::ok:return ClipboardCaptureOutcome::failed;
  case ClipboardPayloadReadStatus::noFormats:return ClipboardCaptureOutcome::unsupported;
  case ClipboardPayloadReadStatus::unavailable:return ClipboardCaptureOutcome::unavailable;
  case ClipboardPayloadReadStatus::permissionDenied:return ClipboardCaptureOutcome::permissionDenied;
  case ClipboardPayloadReadStatus::unsupported:return ClipboardCaptureOutcome::unsupported;
  case ClipboardPayloadReadStatus::cancelled:return ClipboardCaptureOutcome::cancelled;
  case ClipboardPayloadReadStatus::stale:return ClipboardCaptureOutcome::stale;
  case ClipboardPayloadReadStatus::tooLarge:return ClipboardCaptureOutcome::tooLarge;
  case ClipboardPayloadReadStatus::failed:return ClipboardCaptureOutcome::failed;
  }return ClipboardCaptureOutcome::failed;
 }
};
} // namespace dk
