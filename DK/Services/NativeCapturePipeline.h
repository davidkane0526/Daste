#pragma once
#include "CaptureWriter.h"
#include "CaptureSourcePolicy.h"
#include "CaptureCommitPort.h"
#include <string>
#include <optional>
namespace dk {
class ICaptureAdmission{
public:
 virtual ~ICaptureAdmission()=default;
 virtual sync::CaptureSource source(const ClipboardCaptureToken&)=0;
 virtual bool syncAllowed(const ClipboardCaptureToken&){return true;}
 virtual std::vector<std::uint8_t> icon(const ClipboardCaptureToken&){return {};}
 // Friendly UTF-8 application name for display only; never synced or matched.
 virtual std::string displayName(const ClipboardCaptureToken&){return {};}
};
// Owner-thread snapshot/read; store and notification may run on a dedicated
// capture worker. No window, Ditto, or database API in this coordinator.
// Not activated beside the production legacy capture listener.
class NativeCapturePipeline{
 IClipboardCapturePort& port_;IClipboardPayloadReader& reader_;ICaptureAdmission& admission_;
 ILocalClipboardStore& store_;sync::CapturePolicy policy_;
 ClipboardCaptureToken last_{};LocalSaveResult lastResult_{};
 sync::ICaptureCommitPort* syncCommit_=nullptr;std::string profile_;
 std::unique_ptr<CaptureWriter> writer_;
 struct Pending {
  ClipboardCaptureToken token;
  std::uint64_t ticket;
  bool permitted;
  sync::CaptureSource source;
  std::shared_ptr<const LocalClipboardRecord> record;
  std::future<LocalSaveResult> saved;
 };
 std::optional<Pending> pending_;
 template<class Notify> void publish(LocalSaveResult result,const ClipboardCaptureToken& token,std::uint64_t ticket,bool permitted,
   const sync::CaptureSource& source,const LocalClipboardRecord& record,Notify& notify){
   using S=LocalSaveStatus;
   if(result.status==S::inserted||result.status==S::duplicate){
    last_=token;lastResult_=result;
    if(result.status==S::inserted){
     if(permitted)syncCommit_->committed({sync::LocalCommitKind::newLocal,ticket,profile_,result.id,result.revision,source},record.payload);
     try{notify(result.id);}catch(...){}
    }else if(result.revision){try{notify(result.id);}catch(...){}}
   }
 }
public:
 void startWriter(CaptureWriter::Factory open){
  if(writer_)throw std::logic_error("Capture writer already started");
  writer_=std::make_unique<CaptureWriter>(std::move(open));
 }
 template<class Notify> std::optional<LocalSaveResult> complete(Notify&& notify,bool wait)noexcept{
  if(!pending_||(!wait&&pending_->saved.wait_for(std::chrono::seconds(0))!=std::future_status::ready))return {};
  auto item=std::move(*pending_);pending_.reset();
  try{
   auto result=item.saved.get();
   publish(result,item.token,item.ticket,item.permitted,item.source,*item.record,notify);
   return result;
  }catch(...){return LocalSaveResult{LocalSaveStatus::failed};}
 }
 NativeCapturePipeline(IClipboardCapturePort& p,IClipboardPayloadReader& r,ICaptureAdmission& a,ILocalClipboardStore& s,sync::CapturePolicy policy,sync::ICaptureCommitPort* syncCommit=nullptr,std::string profile={})
 :port_(p),reader_(r),admission_(a),store_(s),policy_(std::move(policy)),syncCommit_(syncCommit),profile_(std::move(profile)){}
 // Selection shortcuts reuse a committed exact observation; explicit
 // manual saves retain their separate behavior.
 LocalSaveResult committedSelection(const ClipboardCaptureToken& token)const noexcept{return last_.matches(token)?lastResult_:LocalSaveResult{LocalSaveStatus::rejected};}
 template<class Notify> LocalSaveResult capture(Notify&& notify,const std::atomic_bool* cancel=nullptr,bool manual=false,std::uint64_t expectedGeneration=0,std::int64_t group=0,const ClipboardCaptureToken* exact=nullptr)noexcept{
  using S=LocalSaveStatus;
  try{
   if(cancel&&cancel->load())return {S::rejected};
   complete(notify,manual);
   const auto ticket=syncCommit_&&!manual?syncCommit_->observation():0;
   auto observed=port_.observe();
   if(!observed.ready()||(expectedGeneration&&observed.token.generation!=expectedGeneration)||(exact&&!exact->matches(observed.token))||(!manual&&last_.matches(observed.token))||group<0||(group&&!manual))return {S::rejected};
   if(pending_&&pending_->token.matches(observed.token))return {S::queued};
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
   // Take ownership of the new observation BEFORE waiting on slow storage.
   // Preserve order and avoid racing a read against our own SQLite commit.
   complete(notify,true);
   if(!store_.prepareLocal(record))return {S::rejected};
   try{if(port_.validate(observed.token)==ClipboardCaptureStatus::observed){record.sourceIcon=admission_.icon(observed.token);record.sourceName=admission_.displayName(observed.token);}}catch(...){}
   if(cancel&&cancel->load())return {S::rejected};
   const bool permitted=!record.localOnly&&(record.named.empty()||record.namedSyncEligible)&&!record.payload.empty()&&ticket&&!profile_.empty()&&syncCommit_->permits(ticket,source,record.payload);
   if(writer_&&!manual&&!cancel){
    std::size_t bytes=0;
    for(const auto& item:record.named)bytes+=item.bytes.size();
    if(bytes<=ClipboardPayload::maxBytes){
     auto owned=std::make_shared<const LocalClipboardRecord>(std::move(record));
     pending_.emplace(Pending{observed.token,ticket,permitted,std::move(source),owned,writer_->submit(owned)});
     return {S::queued};
    }
   }
   auto result=store_.saveLocal(record);
   publish(result,observed.token,ticket,permitted,source,record,notify);
   return result;
  }catch(...){return {S::failed};}
 }
};
}
