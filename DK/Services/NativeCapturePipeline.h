#pragma once
#include "ClipboardCaptureCoordinator.h"
#include "CaptureSourcePolicy.h"
#include <string>
namespace dk {
enum class LocalSaveStatus{inserted,duplicate,rejected,failed};
struct LocalSaveResult{LocalSaveStatus status=LocalSaveStatus::failed;std::int64_t id=0;};
struct LocalClipboardRecord{
 ClipboardPayload payload;
 std::string source;
 std::uint64_t capturedAt=0;
};
class ILocalClipboardStore{
public:
 virtual ~ILocalClipboardStore()=default;
 // Atomic exact-byte deduplication and insert; no OS data or handles.
 virtual LocalSaveResult saveLocal(const LocalClipboardRecord&)=0;
};
class ICaptureAdmission{
public:
 virtual ~ICaptureAdmission()=default;
 virtual sync::CaptureSource source(const ClipboardCaptureToken&)=0;
};
// Owner-thread snapshot/read; store and notification may run on a dedicated
// capture worker. No window, Ditto, or database API in this coordinator.
// Not activated beside the production legacy capture listener.
class NativeCapturePipeline{
 IClipboardCapturePort& port_;IClipboardPayloadReader& reader_;ICaptureAdmission& admission_;
 ILocalClipboardStore& store_;sync::CapturePolicy policy_;
 ClipboardCaptureToken last_{};
public:
 NativeCapturePipeline(IClipboardCapturePort& p,IClipboardPayloadReader& r,ICaptureAdmission& a,ILocalClipboardStore& s,sync::CapturePolicy policy)
 :port_(p),reader_(r),admission_(a),store_(s),policy_(std::move(policy)){}
 template<class Notify> LocalSaveResult capture(Notify&& notify,const std::atomic_bool* cancel=nullptr)noexcept{
  using S=LocalSaveStatus;
  try{
   if(cancel&&cancel->load())return {S::rejected};
   auto observed=port_.observe();
   if(!observed.ready()||last_.matches(observed.token))return {S::rejected};
   auto source=admission_.source(observed.token);
   if(!sync::sourceAllowed(policy_,source))return {S::rejected};
   auto snapshot=ClipboardCaptureCoordinator::captureObserved(port_,reader_,observed.token,cancel);
   if(!snapshot.captured()||(!policy_.images&&(snapshot.payload.contains(ClipboardFormatId::png)||snapshot.payload.contains(ClipboardFormatId::dib)||snapshot.payload.contains(ClipboardFormatId::dibV5))))return {S::rejected};
   auto finalSource=admission_.source(observed.token);
   if(finalSource.id!=source.id||!sync::sourceAllowed(policy_,finalSource)||port_.validate(observed.token)!=ClipboardCaptureStatus::observed||(cancel&&cancel->load()))return {S::rejected};
   auto result=store_.saveLocal({std::move(snapshot.payload),source.id,observed.observedAtUnixMs});
   if(result.status==S::inserted||result.status==S::duplicate){
    last_=observed.token;
    if(result.status==S::inserted){try{notify(result.id);}catch(...){}}
   }
   return result;
  }catch(...){return {S::failed};}
 }
};
}
