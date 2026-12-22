#pragma once
#include "CaptureWriter.h"
#include "CaptureSourcePolicy.h"
#include "CaptureCommitPort.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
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
class ILocalTextSyncSink {
public:
 virtual ~ILocalTextSyncSink()=default;
 virtual void publish(const sync::CaptureSource&,const ClipboardPayload&)noexcept=0;
};
// Owner-thread snapshot/read; store and notification may run on a dedicated
// capture worker. No window, Ditto, or database API in this coordinator.
// Not activated beside the production legacy capture listener.
class NativeCapturePipeline{
 IClipboardCapturePort& port_;IClipboardPayloadReader& reader_;ICaptureAdmission& admission_;
 ILocalClipboardStore& store_;sync::CapturePolicy policy_;
 ClipboardCaptureToken last_{};LocalSaveResult lastResult_{};
 sync::ICaptureCommitPort* syncCommit_=nullptr;std::string profile_;
 ILocalTextSyncSink* mobile_=nullptr;
 const std::atomic_bool* mobileIncludePrivacy_=nullptr;
 std::unique_ptr<CaptureWriter> writer_;
 struct Pending {
  ClipboardCaptureToken token;
  std::uint64_t ticket;
  bool permitted;
  bool mobilePermitted;
  sync::CaptureSource source;
  std::shared_ptr<const LocalClipboardRecord> record;
  std::future<LocalSaveResult> saved;
 };
 std::optional<Pending> pending_;
 template<class Notify> void publish(LocalSaveResult result,const ClipboardCaptureToken& token,std::uint64_t ticket,bool permitted,bool mobilePermitted,
   const sync::CaptureSource& source,const LocalClipboardRecord& record,Notify& notify){
   using S=LocalSaveStatus;
   if(result.status==S::inserted||result.status==S::duplicate){
    last_=token;lastResult_=result;
    if(mobilePermitted)mobile_->publish(source,record.payload);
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
   publish(result,item.token,item.ticket,item.permitted,item.mobilePermitted,item.source,*item.record,notify);
   return result;
  }catch(...){return LocalSaveResult{LocalSaveStatus::failed};}
 }
 NativeCapturePipeline(IClipboardCapturePort& p,IClipboardPayloadReader& r,ICaptureAdmission& a,ILocalClipboardStore& s,sync::CapturePolicy policy,sync::ICaptureCommitPort* syncCommit=nullptr,std::string profile={},ILocalTextSyncSink* mobile=nullptr,const std::atomic_bool* mobileIncludePrivacy=nullptr)
 :port_(p),reader_(r),admission_(a),store_(s),policy_(std::move(policy)),syncCommit_(syncCommit),profile_(std::move(profile)),mobile_(mobile),mobileIncludePrivacy_(mobileIncludePrivacy){}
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
   if(!sync::sourceAllowed(policy_,source)){
    const bool allowPrivacyText=!mobileIncludePrivacy_||mobileIncludePrivacy_->load(std::memory_order_acquire);
    if(mobile_&&!manual&&source.privacyExcluded&&!source.uncertainOwner&&sync::sourceIdValid(source.id)&&allowPrivacyText){
     auto snapshot=ClipboardCaptureCoordinator::captureObserved(port_,reader_,observed.token,cancel);
     auto finalSource=admission_.source(observed.token);
     if(snapshot.captured()&&finalSource.id==source.id&&finalSource.privacyExcluded&&!finalSource.uncertainOwner&&
        port_.validate(observed.token)==ClipboardCaptureStatus::observed&&!(cancel&&cancel->load())){
      last_=observed.token;
      if(snapshot.payload.contains(ClipboardFormatId::unicodeText))mobile_->publish(source,snapshot.payload);
     }
    }
    return {S::rejected};
   }
   auto snapshot=ClipboardCaptureCoordinator::captureObserved(port_,reader_,observed.token,cancel);
   if(!snapshot.captured()||(!policy_.images&&(!snapshot.named.empty()||snapshot.payload.contains(ClipboardFormatId::png)||snapshot.payload.contains(ClipboardFormatId::dib)||snapshot.payload.contains(ClipboardFormatId::dibV5))))return {S::rejected};
   auto finalSource=admission_.source(observed.token);
   if(finalSource.id!=source.id||!sync::sourceAllowed(policy_,finalSource)||port_.validate(observed.token)!=ClipboardCaptureStatus::observed||(cancel&&cancel->load()))return {S::rejected};
   LocalClipboardRecord record{std::move(snapshot.payload),source.id,observed.observedAtUnixMs,std::move(snapshot.named),snapshot.namedSyncEligible&&!snapshot.localOnly,snapshot.localOnly};
   record.destinationGroup=group;record.partial=snapshot.partial;record.uncertainSource=source.uncertainOwner;
   const bool privacyAllowsSync=!source.uncertainOwner&&!source.privacyExcluded&&admission_.syncAllowed(observed.token);
   if(!privacyAllowsSync){record.localOnly=true;record.namedSyncEligible=false;}
   // Plain-text phone sync (iPhone CoreDevice) only ever receives the UTF-16LE projection,
   // so an incomplete read of unrelated rich or app-private formats must not block it.
   // Uncertain owners and manual saves always remain blocked; password-manager privacy
   // markers may optionally still project plain text to iPhone when enabled by the user
   // while staying excluded from local history/multi-PC sync (record.localOnly = true).
   const bool allowPrivacyText=!mobileIncludePrivacy_||mobileIncludePrivacy_->load(std::memory_order_acquire);
   const bool mobilePrivacyAllows=!source.uncertainOwner&&((!source.privacyExcluded&&admission_.syncAllowed(observed.token))||allowPrivacyText);
   const bool textSinkEligible=mobilePrivacyAllows&&record.payload.contains(ClipboardFormatId::unicodeText);
   // Images go to the phone too, but only from ordinary sources: never from a
   // privacy-marked owner (password manager) or an owner that is not certain.
   const bool imageSinkEligible=!source.uncertainOwner&&!source.privacyExcluded&&admission_.syncAllowed(observed.token)&&
    (record.payload.contains(ClipboardFormatId::png)||record.payload.contains(ClipboardFormatId::dib)||record.payload.contains(ClipboardFormatId::dibV5));
   // Privacy and data must agree at the end of the snapshot. Later clipboard
   // changes do not invalidate bytes already copied into our own memory.
   if(port_.validate(observed.token)!=ClipboardCaptureStatus::observed||(cancel&&cancel->load()))return {S::rejected};
   // Take ownership of the new observation BEFORE waiting on slow storage.
   // Preserve order and avoid racing a read against our own SQLite commit.
   complete(notify,true);
   if(!store_.prepareLocal(record))return {S::rejected};
   // The foreground fallback is useful for exclusion checks, but it is
   // not proof of authorship. Keep the bytes local and never persist
   // the foreground application's name, ID or icon for ownerless data.
   if(record.uncertainSource){
    record.source="local:unknown";
    record.sourceName="来源未知";
    record.sourceIcon.clear();
   }else try{if(port_.validate(observed.token)==ClipboardCaptureStatus::observed){record.sourceIcon=admission_.icon(observed.token);record.sourceName=admission_.displayName(observed.token);}}catch(...){}
   if(cancel&&cancel->load())return {S::rejected};
   const bool permitted=!record.localOnly&&(record.named.empty()||record.namedSyncEligible)&&!record.payload.empty()&&ticket&&!profile_.empty()&&syncCommit_->permits(ticket,source,record.payload);
   const bool mobilePermitted=mobile_&&!manual&&(textSinkEligible||imageSinkEligible);
   if(mobile_){
    if(const char* t=std::getenv("DASTE_CI_CAPTURE_TRACE");t&&t[0]=='1'&&!t[1])
     std::fprintf(stderr,"Mobile admission: permitted=%d manual=%d privacyAllows=%d hasText=%d localOnly=%d partial=%d named=%zu\n",
      int(mobilePermitted),int(manual),int(privacyAllowsSync),int(record.payload.contains(ClipboardFormatId::unicodeText)),int(record.localOnly),int(record.partial),record.named.size());
   }
   if(writer_&&!manual&&!cancel){
    std::size_t bytes=0;
    for(const auto& item:record.named)bytes+=item.bytes.size();
    if(bytes<=ClipboardPayload::maxBytes){
     auto owned=std::make_shared<const LocalClipboardRecord>(std::move(record));
     pending_.emplace(Pending{observed.token,ticket,permitted,mobilePermitted,std::move(source),owned,writer_->submit(owned)});
     return {S::queued};
    }
   }
   auto result=store_.saveLocal(record);
   publish(result,observed.token,ticket,permitted,mobilePermitted,source,record,notify);
   return result;
  }catch(...){return {S::failed};}
 }
};
}
