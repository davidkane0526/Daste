#pragma once
#include "ClipboardCaptureCoordinator.h"
#include "CaptureSourcePolicy.h"
#include "CaptureCommitPort.h"
#include <string>
namespace dk {
enum class LocalSaveStatus{inserted,duplicate,rejected,failed};
struct LocalSaveResult{LocalSaveStatus status=LocalSaveStatus::failed;std::int64_t id=0,revision=0;};
struct LocalClipboardRecord{
 ClipboardPayload payload;
 std::string source;
 std::uint64_t capturedAt=0;
 LocalNamedFormats named;
 bool namedSyncEligible=false;bool localOnly=false;
 std::vector<std::uint8_t> sourceIcon;
 std::int64_t destinationGroup=0; // Explicit copy-to-group; never deduplicate against existing clips.
 bool partial=false,uncertainSource=false;
};
class ILocalClipboardStore{
public:
 virtual ~ILocalClipboardStore()=default;
 // Atomic exact-byte deduplication and insert; no OS data or handles.
 virtual bool prepareLocal(LocalClipboardRecord&){return true;}
 virtual LocalSaveResult saveLocal(const LocalClipboardRecord&)=0;
};
class ICaptureAdmission{
public:
 virtual ~ICaptureAdmission()=default;
 virtual sync::CaptureSource source(const ClipboardCaptureToken&)=0;
 virtual bool syncAllowed(const ClipboardCaptureToken&){return true;}
 virtual std::vector<std::uint8_t> icon(const ClipboardCaptureToken&){return {};}
};
// Owner-thread snapshot/read; store and notification may run on a dedicated
// capture worker. No window, Ditto, or database API in this coordinator.
// Not activated beside the production legacy capture listener.
class NativeCapturePipeline{
 IClipboardCapturePort& port_;IClipboardPayloadReader& reader_;ICaptureAdmission& admission_;
 ILocalClipboardStore& store_;sync::CapturePolicy policy_;
 ClipboardCaptureToken last_{};LocalSaveResult lastResult_{};
 sync::ICaptureCommitPort* syncCommit_=nullptr;std::string profile_;
public:
 NativeCapturePipeline(IClipboardCapturePort& p,IClipboardPayloadReader& r,ICaptureAdmission& a,ILocalClipboardStore& s,sync::CapturePolicy policy,sync::ICaptureCommitPort* syncCommit=nullptr,std::string profile={})
 :port_(p),reader_(r),admission_(a),store_(s),policy_(std::move(policy)),syncCommit_(syncCommit),profile_(std::move(profile)){}
 // Selection shortcuts reuse a committed exact observation; explicit
 // manual saves retain their separate behavior.
 LocalSaveResult committedSelection(const ClipboardCaptureToken& token)const noexcept{return last_.matches(token)?lastResult_:LocalSaveResult{LocalSaveStatus::rejected};}
 template<class Notify> LocalSaveResult capture(Notify&& notify,const std::atomic_bool* cancel=nullptr,bool manual=false,std::uint64_t expectedGeneration=0,std::int64_t group=0,const ClipboardCaptureToken* exact=nullptr)noexcept{
  using S=LocalSaveStatus;
  try{
   if(cancel&&cancel->load())return {S::rejected};
   const auto ticket=syncCommit_&&!manual?syncCommit_->observation():0;
   auto observed=port_.observe();
   if(!observed.ready()||(expectedGeneration&&observed.token.generation!=expectedGeneration)||(exact&&!exact->matches(observed.token))||(!manual&&last_.matches(observed.token))||group<0||(group&&!manual))return {S::rejected};
   auto source=admission_.source(observed.token);
   if(!sync::sourceAllowed(policy_,source))return {S::rejected};
   auto snapshot=ClipboardCaptureCoordinator::captureObserved(port_,reader_,observed.token,cancel);
   if(!snapshot.captured()||(!policy_.images&&(!snapshot.named.empty()||snapshot.payload.contains(ClipboardFormatId::png)||snapshot.payload.contains(ClipboardFormatId::dib)||snapshot.payload.contains(ClipboardFormatId::dibV5))))return {S::rejected};
   auto finalSource=admission_.source(observed.token);
   if(finalSource.id!=source.id||!sync::sourceAllowed(policy_,finalSource)||port_.validate(observed.token)!=ClipboardCaptureStatus::observed||(cancel&&cancel->load()))return {S::rejected};
   LocalClipboardRecord record{std::move(snapshot.payload),source.id,observed.observedAtUnixMs,std::move(snapshot.named),snapshot.namedSyncEligible&&!snapshot.localOnly,snapshot.localOnly};
   record.destinationGroup=group;record.partial=snapshot.partial;record.uncertainSource=source.uncertainOwner;
   if(source.uncertainOwner||!admission_.syncAllowed(observed.token)){record.localOnly=true;record.namedSyncEligible=false;}
   // Privacy and data must agree at the end of the snapshot. Later clipboard
   // changes do not invalidate bytes already copied into our own memory.
   if(port_.validate(observed.token)!=ClipboardCaptureStatus::observed||(cancel&&cancel->load()))return {S::rejected};
   if(!store_.prepareLocal(record))return {S::rejected};
   try{if(port_.validate(observed.token)==ClipboardCaptureStatus::observed)record.sourceIcon=admission_.icon(observed.token);}catch(...){}
   if(cancel&&cancel->load())return {S::rejected};
   const bool permitted=!record.localOnly&&(record.named.empty()||record.namedSyncEligible)&&!record.payload.empty()&&ticket&&!profile_.empty()&&syncCommit_->permits(ticket,source,record.payload);
   auto result=store_.saveLocal(record);
   if(result.status==S::inserted||result.status==S::duplicate){
    last_=observed.token;lastResult_=result;
    if(result.status==S::inserted){
     if(permitted)syncCommit_->committed({sync::LocalCommitKind::newLocal,ticket,profile_,result.id,result.revision,source},record.payload);
     try{notify(result.id);}catch(...){}
    }else if(result.revision){try{notify(result.id);}catch(...){}}
   }
   return result;
  }catch(...){return {S::failed};}
 }
};
}
