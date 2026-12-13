#include "AutoCaptureMailbox.h"
#include <cassert>
using namespace dk;
using namespace dk::sync;
int main(){
 AutoCaptureMailbox box;
 CaptureMailbox common;MailboxCaptureCommitPort port(common);
 auto lease=common.begin("profile",std::make_shared<std::atomic_bool>(false),{{"win32:notepad.exe"},{},false});assert(lease);
 ClipboardPayload p;assert(p.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
 assert(autoCaptureAllowed(L"NOTEPAD.EXE",p,false));
 LocalCaptureCommit record{LocalCommitKind::newLocal,port.observation(),"profile",1,3,{"win32:notepad.exe",false,true}};
 assert(port.permits(record.observation,record.source,p));
 for(auto kind:{LocalCommitKind::duplicate,LocalCommitKind::remoteImport,LocalCommitKind::failed}){record.kind=kind;assert(!port.committed(record,p)&&!common.take(lease));}
 record.kind=LocalCommitKind::newLocal;record.source.privacyExcluded=true;assert(!port.committed(record,p));record.source.privacyExcluded=false;
 record.source.nativeFormatsKnown=false;assert(!port.committed(record,p));record.source.nativeFormatsKnown=true;
 assert(port.committed(record,p));auto captured=common.take(lease);assert(captured&&captured->payload==p);
 common.invalidatePending();assert(!port.committed(record,p));common.end(lease);
 ClipboardPayload secret;std::vector<std::uint8_t> secretText;
 for(char c:std::string("Invitation: DASTE2|secret")){secretText.push_back(static_cast<std::uint8_t>(c));secretText.push_back(0);}
 secretText.insert(secretText.end(),{0,0});
 assert(secret.add(ClipboardFormatId::unicodeText,std::move(secretText))==ClipboardPayloadStatus::ok);
 assert(!projectAutoPayload(secret,false)&&!autoCaptureAllowed(L"notepad.exe",secret,false));
 assert(!autoCaptureAllowed(L"notepad.exe",p,true)&&!autoCaptureAllowed(L"keepass.exe",p,false));
 assert(!box.submit(0,L"db",1,3,L"notepad.exe",p));
 auto stop=std::make_shared<std::atomic_bool>(false);auto epoch=box.begin(L"db",stop);assert(epoch);
 assert(!box.submit(epoch,L"other",1,3,L"notepad.exe",p));
 assert(!box.submit(epoch,L"db",1,3,L"keepass.exe",p));
 for(int i=1;i<=32;++i)assert(box.submit(epoch,L"db",i,3,L"notepad.exe",p));
 assert(!box.submit(epoch,L"db",33,3,L"notepad.exe",p));
 auto item=box.take(epoch);assert(item&&item->id==1&&item->payload==p);
 stop->store(true);assert(!box.take(epoch)&&!box.submit(epoch,L"db",34,3,L"notepad.exe",p));
 box.end(epoch);auto next=box.begin(L"db",std::make_shared<std::atomic_bool>(false));assert(next&&next!=epoch);
 assert(!box.submit(epoch,L"db",1,3,L"notepad.exe",p)&&!box.take(next));
 box.end(next);
 AutoCapturePolicy policy{L"notepad.exe;paint.exe",L"notepad.exe",true};
 assert(autoPolicyValid(policy)&&autoOwnerAllowed(policy,L"PAINT.EXE")&&!autoOwnerAllowed(policy,L"notepad.exe"));
 assert(!autoPolicyValid({L"*.exe",L"",false}));
 AutoCapturePolicy allKnown{L"@all-known",L"excel.exe",true};assert(autoPolicyValid(allKnown));
 auto broad=windowsCapturePolicy(allKnown);assert(broad.allKnownApplications&&!broad.allLocalApplications);
 assert(sourceAllowed(broad,windowsCaptureSource(L"chrome.exe")));
 assert(!sourceAllowed(broad,windowsCaptureSource(L"excel.exe")));
 assert(!sourceAllowed(broad,windowsCaptureSource(L"keepass.exe")));
 auto uncertain=windowsCaptureSource(L"chrome.exe");uncertain.uncertainOwner=true;assert(!sourceAllowed(broad,uncertain));
 assert(!sourceAllowed(broad,windowsCaptureSource(L"chrome.exe",true)));
 ClipboardPayload mixed=p;
 assert(mixed.add(ClipboardFormatId::ansiText,{65,0})==ClipboardPayloadStatus::ok);
 assert(projectAutoPayload(mixed,false)==std::optional<ClipboardPayload>(p));
 ClipboardPayload office=mixed;
 assert(office.add(ClipboardFormatId::richText,{'{','r','t','f','}'})==ClipboardPayloadStatus::ok);
 assert(office.add(ClipboardFormatId::html,{'<','b','>','A','<','/','b','>'})==ClipboardPayloadStatus::ok);
 assert(projectAutoPayload(office,false)==std::optional<ClipboardPayload>(p));
 assert(office.formatCount()==4); // retain the original local formats
 ClipboardPayload richOnly;assert(richOnly.add(ClipboardFormatId::richText,{'{','r','t','f','}'})==ClipboardPayloadStatus::ok);
 assert(!projectAutoPayload(richOnly,true));
 auto secretWithRich=secret;assert(secretWithRich.add(ClipboardFormatId::richText,{'x'})==ClipboardPayloadStatus::ok);
 assert(!projectAutoPayload(secretWithRich,true));
 auto filesWithText=p;assert(filesWithText.add(ClipboardFormatId::fileDrop,{1,2,3})==ClipboardPayloadStatus::ok);
 assert(!projectAutoPayload(filesWithText,true));
 ClipboardPayload picture;assert(picture.add(ClipboardFormatId::dib,{1,2,3,4})==ClipboardPayloadStatus::ok);
 assert(!projectAutoPayload(picture,false)&&projectAutoPayload(picture,true));
 auto e=box.begin(L"db",std::make_shared<std::atomic_bool>(false),policy);assert(e);
 assert(box.allows(e,L"paint.exe",picture,false)&&!box.allows(e,L"paint.exe",picture,true));
 assert(box.submit(e,L"db",1,3,L"paint.exe",picture));
 assert(box.take(e)->payload==picture);box.end(e);
 dk::core::DeviceIdentity a{"a",std::string(64,'a')},b{"b",std::string(64,'b')};
 auto sa=std::make_shared<std::atomic_bool>(false),sb=std::make_shared<std::atomic_bool>(false);
 auto la=box.begin(L"db",sa,{L"notepad.exe",L"",false},a,"profile");
 auto lb=box.begin(L"db",sb,{L"notepad.exe;paint.exe",L"",true},b,"profile");
 assert(la&&lb&&la!=lb&&!box.submit(la,L"db",1,3,L"notepad.exe",p));
 auto ticket=box.epoch();assert(box.submit(ticket,L"db",1,3,L"notepad.exe",p));
 auto fanout=box.take(la);assert(fanout&&fanout->targets.size()==2&&!box.take(lb));
 assert(box.submit(ticket,L"db",2,4,L"paint.exe",picture));
 auto image=box.take(la);assert(image&&image->targets.size()==1&&image->targets[0]==b);
 sb->store(true);assert(!box.submit(ticket,L"db",3,4,L"paint.exe",picture));
 box.end(lb);box.end(la);
 // Preserve exact non-ASCII Windows profile names without lossy narrowing.
 auto unicode=box.begin(L"C:\\history\\\u4e2d\u6587.db",std::make_shared<std::atomic_bool>(false));assert(unicode);
 assert(!box.submit(unicode,L"C:\\history\\other.db",1,3,L"notepad.exe",p));
 assert(box.submit(unicode,L"C:\\history\\\u4e2d\u6587.db",1,3,L"NOTEPAD.EXE",p));
 assert(box.take(unicode));box.end(unicode);
 auto d=box.diagnostic();assert(d.accepted>0&&d.rejected>0);
 auto last=box.begin(L"db",std::make_shared<std::atomic_bool>(false));assert(last);
 auto before=box.epoch();assert(box.submit(before,L"db",9,9,L"notepad.exe",p));
 auto pending=box.take(last);assert(pending&&box.current(pending->generation));
 box.invalidatePending();assert(!box.current(pending->generation)&&!box.withCurrent(pending->generation,[]{return true;}));
 assert(!box.submit(before,L"db",10,10,L"notepad.exe",p));box.end(last);
}
