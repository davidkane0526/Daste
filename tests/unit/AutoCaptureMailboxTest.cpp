#include "AutoCaptureMailbox.h"
#include <cassert>
using namespace dk;
using namespace dk::sync;
int main(){
 AutoCaptureMailbox box;
 ClipboardPayload p;assert(p.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
 assert(autoCaptureAllowed(L"NOTEPAD.EXE",p,false));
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
}
