#define DASTE_DIAGNOSTIC_BRIDGE_TEST 1
#include "../../DK/Adapters/Win32NativeDiagnosticBridge.h"
#include <iostream>
#include <string_view>

using namespace dk::app;
#define CHECK(expr) do{if(!(expr)){std::cerr<<"diagnostic check failed at "<<__LINE__<<": "<<#expr<<'\n';return 1;}}while(false)

static NativeDiagnosticSnapshot fixture(){
 NativeDiagnosticSnapshot s{};
 s.version=191;s.uptimeSeconds=721;s.host=HostState::running;s.listener=ListenerState::running;
 s.listenerRestarts=1;s.syncKnown=true;s.syncEnabled=true;s.syncWorkers=8;
 s.syncOnline=3;s.syncFault=true;s.trayVisible=true;
 return s;
}
static int portable(){
 using namespace diagnostic_wire;
 CHECK(diagnosticListener(false,false,false)==ListenerState::stopped);
 CHECK(diagnosticListener(true,false,true)==ListenerState::paused);
 CHECK(diagnosticListener(true,true,false)==ListenerState::unknown);
 CHECK(diagnosticListener(true,true,true)==ListenerState::running);
 CHECK(bounded(0x100000000ULL)==0xffffffffu);
 constexpr auto tick=0x100000001ULL;
 auto s=fixture();s.processKnown=true;s.handles=233;s.workingSetMiB=117;
 const auto f=encode(s,tick);
 const auto result=decode(f,tick+maxAgeMs);
 const auto& value=result.snapshot;
 CHECK(result.status==DiagnosticStatus::live&&value.ageMs==maxAgeMs);
 CHECK(value.version==191&&value.uptimeSeconds==721&&value.host==HostState::running);
 CHECK(value.listener==ListenerState::running&&value.listenerRestarts==1&&value.trayVisible);
 CHECK(value.syncKnown&&value.syncEnabled&&value.syncFault&&value.syncWorkers==8&&value.syncOnline==3);
 CHECK(value.processKnown&&value.handles==233&&value.workingSetMiB==117);
 const auto old=decode(f,tick+maxAgeMs+1);
 CHECK(old.status==DiagnosticStatus::stale&&!old.snapshot.version&&!old.snapshot.syncKnown&&!old.snapshot.processKnown);
 CHECK(decode(f,tick-1).status==DiagnosticStatus::invalid);
 CHECK(decode(encode(s,0),tick).status==DiagnosticStatus::invalid);
 auto rejects=[&](unsigned index,std::uint32_t replacement){
  auto malformed=f;malformed[index]=replacement;
  const auto bad=decode(malformed,tick);
  return bad.status==DiagnosticStatus::invalid&&!bad.snapshot.version&&!bad.snapshot.syncKnown&&!bad.snapshot.processKnown;
 };
 CHECK(rejects(0,0)&&rejects(1,2)&&rejects(2,0)&&rejects(2,1000001));
 CHECK(rejects(6,0)&&rejects(6,3)&&rejects(7,4)&&rejects(8,2));
 CHECK(rejects(9,9)&&rejects(10,9)&&rejects(11,32));
 CHECK(rejects(11,30)&&rejects(11,29)&&rejects(11,15));
 NativeDiagnosticSnapshot minimal{};minimal.host=HostState::running;minimal.version=191;
 CHECK(decode(encode(minimal,tick),tick).status==DiagnosticStatus::live);
 minimal.syncKnown=true;minimal.syncEnabled=true;
 CHECK(decode(encode(minimal,tick),tick).status==DiagnosticStatus::invalid);
 return 0;
}

#ifdef _WIN32
using namespace dk::win32;
using namespace dk::win32::diagnostic_pipe;
static int client(std::string_view mode){
 if(mode=="--ignore"){
  Identity local;CHECK(local.load(GetCurrentProcess()));
  const auto name=local.name();
  CHECK(WaitNamedPipeW(name.c_str(),800));
  Handle pipe(CreateFileW(name.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,
    SECURITY_SQOS_PRESENT|SECURITY_ANONYMOUS|FILE_FLAG_OVERLAPPED,nullptr));
  CHECK(pipe);
  // A peer which never reads must be detached rather than blocking service.
  Sleep(750);Frame f{};Operation op;CHECK(op.event);
  const BOOL done=ReadFile(pipe.value,f.data(),sizeof(f),nullptr,&op.io);
  CHECK(!op.finish(pipe.value,done,nullptr,300));
  return 0;
 }
 const auto result=readNativeDiagnosticSnapshot();
 if(mode=="--stale"){CHECK(result.status==DiagnosticStatus::stale&&!result.snapshot.version);return 0;}
 if(mode=="--timeout"){CHECK(result.status==DiagnosticStatus::unavailable&&!result.snapshot.version);return 0;}
 const auto& s=result.snapshot;
 CHECK(result.status==DiagnosticStatus::live&&s.host==HostState::running&&s.version==191);
 CHECK(s.listener==(mode=="--paused"?ListenerState::paused:ListenerState::running));
 CHECK(s.syncKnown&&s.syncWorkers==8&&s.syncOnline==3&&s.syncEnabled&&s.syncFault&&s.trayVisible);
 CHECK(s.processKnown&&s.handles);
 return 0;
}
static int child(const wchar_t* option,NativeDiagnosticBridge* owner=nullptr,const NativeDiagnosticSnapshot* sample=nullptr){
 std::wstring exe(32768,L'\0');
 const DWORD n=GetModuleFileNameW(nullptr,exe.data(),static_cast<DWORD>(exe.size()));
 CHECK(n&&n<exe.size());exe.resize(n);
 std::wstring command=L"\""+exe+L"\" "+option;
 STARTUPINFOW startup{};startup.cb=sizeof(startup);
 PROCESS_INFORMATION info{};
 CHECK(CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&info));
 Handle thread(info.hThread),process(info.hProcess);
 const auto start=GetTickCount64();
 while(WaitForSingleObject(process.value,80)==WAIT_TIMEOUT){
  CHECK(GetTickCount64()-start<6500);
  if(owner&&sample)owner->publish(*sample);
 }
 DWORD code=0;CHECK(GetExitCodeProcess(process.value,&code)&&code==0);
 return 0;
}
static int windows(){
 Identity self;CHECK(self.load(GetCurrentProcess()));
 auto other=self;CHECK(self.matches(other));
 other.session^=1;CHECK(!self.matches(other));
 other=self;other.authentication.HighPart^=1;CHECK(!self.matches(other));
 other=self;other.image+=L".different";CHECK(!self.matches(other));
 other=self;
 for(auto* sid:{other.account,other.logon,other.integrity}){
  DWORD size=SECURITY_MAX_SID_SIZE;
  CHECK(CreateWellKnownSid(WinNullSid,nullptr,sid,&size)&&!self.matches(other));
  other=self;
 }
 auto sample=fixture();
 NativeDiagnosticBridge host;
 CHECK(!host.start(false,sample));
 CHECK(readNativeDiagnosticSnapshot().status==DiagnosticStatus::unavailable);
 {
  // Separate test namespace, no connection to an installed Daste.
  Handle existing(self.createServer());CHECK(existing);
  CHECK(!host.start(true,sample)); // reject a pre-existing name
  Handle writer(CreateFileW(self.name().c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr));
  CHECK(!writer);
  CHECK(readNativeDiagnosticSnapshot().status==DiagnosticStatus::denied); // same PID
 }
 {
  Handle silent(self.createServer());CHECK(silent);
  Operation op;CHECK(op.event);
  const BOOL connected=ConnectNamedPipe(silent.value,&op.io);
  CHECK(!connected&&GetLastError()==ERROR_IO_PENDING);
  const int rc=child(L"--timeout"); // legitimate same-image peer, no frame sent
  SetLastError(ERROR_IO_PENDING);
  CHECK(op.finish(silent.value,connected,nullptr,300,true));
  CHECK(!rc);
 }
 CHECK(host.start(true,sample));
 CHECK(!child(L"--live",&host,&sample));
 CHECK(!child(L"--ignore",&host,&sample));
 sample.listener=ListenerState::paused;host.publish(sample);
 CHECK(!child(L"--paused",&host,&sample));
 Sleep(diagnostic_wire::maxAgeMs+100);
 CHECK(!child(L"--stale"));
 const auto then=GetTickCount64();
 host.stop();host.stop();
 CHECK(GetTickCount64()-then<2000);
 CHECK(readNativeDiagnosticSnapshot().status==DiagnosticStatus::unavailable);
 try{NativeDiagnosticBridge owner;CHECK(owner.start(true,sample));throw 1;}catch(int){}
 CHECK(readNativeDiagnosticSnapshot().status==DiagnosticStatus::unavailable);
 return 0;
}
int main(int argc,char** argv){
 if(argc==2)return client(argv[1]);
 CHECK(!portable());
 return windows();
}
#else
int main(){return portable();}
#endif
