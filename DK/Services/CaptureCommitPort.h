#pragma once
#include "CaptureMailbox.h"
namespace dk::sync {
enum class LocalCommitKind{newLocal,duplicate,remoteImport,failed};
struct LocalCaptureCommit{
 LocalCommitKind kind=LocalCommitKind::failed;
 std::uint64_t observation=0;
 std::string profile;
 std::int64_t id=0,crc=0;
 CaptureSource source;
};
// Capture authorization is sampled at observation, not reconstructed at
// commit. Only a successfully inserted local clip can enter the outbox.
class ICaptureCommitPort{
public:
 virtual ~ICaptureCommitPort()=default;
 virtual std::uint64_t observation()const noexcept=0;
 virtual bool permits(std::uint64_t ticket,const CaptureSource&,const ClipboardPayload&)noexcept=0;
 virtual bool committed(const LocalCaptureCommit&,const ClipboardPayload&)noexcept=0;
};
class MailboxCaptureCommitPort final:public ICaptureCommitPort{
 CaptureMailbox& mailbox_;
public:
 explicit MailboxCaptureCommitPort(CaptureMailbox& mailbox):mailbox_(mailbox){}
 std::uint64_t observation()const noexcept override{return mailbox_.epoch();}
 bool permits(std::uint64_t ticket,const CaptureSource& source,const ClipboardPayload& payload)noexcept override{return mailbox_.allows(ticket,source,payload);}
 bool committed(const LocalCaptureCommit& record,const ClipboardPayload& payload)noexcept override{
  if(record.kind!=LocalCommitKind::newLocal||!record.observation||record.id<=0||record.profile.empty())return false;
  if(record.source.privacyExcluded||!record.source.nativeFormatsKnown)return false;
  return mailbox_.submit(record.observation,record.profile,record.id,record.crc,record.source,payload);
 }
};
}
