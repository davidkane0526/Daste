#pragma once
#include "AutoCapturePolicy.h"
#include "CaptureMailbox.h"
#include "CaptureCommitPort.h"
namespace dk::sync {
inline bool autoCaptureAllowed(std::wstring_view owner,const ClipboardPayload& p,bool excluded){
 return !excluded&&autoOwnerAllowed({},owner)&&projectAutoPayload(p,false).has_value();
}
// Legacy host facade: original callers and profile serialization are preserved.
class AutoCaptureMailbox{
 CaptureMailbox core_;
 MailboxCaptureCommitPort commit_{core_};
public:
 CaptureMailbox& core()noexcept{return core_;}
 ICaptureCommitPort& commitPort()noexcept{return commit_;}
 std::uint64_t begin(std::wstring path,std::shared_ptr<const std::atomic_bool> stop,const AutoCapturePolicy& policy={},core::DeviceIdentity peer={},std::string scope={}){
  auto profile=host::hostUtf8(path);if(!profile||!autoPolicyValid(policy))return 0;
  return core_.begin(std::move(*profile),std::move(stop),windowsCapturePolicy(policy),std::move(peer),std::move(scope));
 }
 std::uint64_t epoch()const noexcept{return commit_.observation();}
 CaptureDiagnostic diagnostic()const noexcept{return core_.diagnostic();}
 void record(CaptureIssue issue)noexcept{core_.record(issue);}
 void invalidatePending(){core_.invalidatePending();}
 bool current(std::uint64_t g)const noexcept{return core_.current(g);}
 template<class Commit> bool withCurrent(std::uint64_t g,Commit c){return core_.withCurrent(g,std::move(c));}
 template<class Commit> bool serializeCommit(Commit c){return core_.serializeCommit(std::move(c));}
 void end(std::uint64_t id){core_.end(id);}
 bool allows(std::uint64_t ticket,std::wstring_view owner,const ClipboardPayload& p,bool excluded,bool known=true)noexcept{
  try{return commit_.permits(ticket,windowsCaptureSource(owner,excluded,known),p);}
  catch(...){core_.record(CaptureIssue::storageRejected);return false;}
 }
 bool submit(std::uint64_t ticket,std::wstring_view path,std::int64_t id,std::int64_t crc,std::wstring_view owner,const ClipboardPayload& payload,LocalCommitKind kind=LocalCommitKind::newLocal)noexcept{
  try{auto profile=host::hostUtf8(path);return profile&&commit_.committed({kind,ticket,*profile,id,crc,windowsCaptureSource(owner)},payload);}
  catch(...){core_.record(CaptureIssue::storageRejected);return false;}
 }
 std::optional<AutoCaptureItem> take(std::uint64_t lease){return core_.take(lease);}
};
inline AutoCaptureMailbox autoCaptureMailbox;
}
