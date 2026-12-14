#pragma once
#include "../Services/NativeDiagnosticSnapshot.h"
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#include <sddl.h>
#include <string>
#include <thread>
#include <atomic>
#include <utility>

namespace dk::win32 {
namespace diagnostic_pipe {
using Frame=app::diagnostic_wire::Frame;
struct Handle {
 HANDLE value=nullptr;
 explicit Handle(HANDLE h=nullptr)noexcept:value(h){}
 Handle(const Handle&)=delete;
 Handle& operator=(const Handle&)=delete;
 explicit operator bool()const noexcept{return value&&value!=INVALID_HANDLE_VALUE;}
 void reset(HANDLE h=nullptr)noexcept{if(*this)CloseHandle(value);value=h;}
 ~Handle(){reset();}
};
template<class T> struct Local {
 T value=nullptr;
 ~Local(){if(value)LocalFree(value);}
};
struct Identity {
 alignas(SID) BYTE account[SECURITY_MAX_SID_SIZE]{};
 alignas(SID) BYTE logon[SECURITY_MAX_SID_SIZE]{};
 alignas(SID) BYTE integrity[SECURITY_MAX_SID_SIZE]{};
 DWORD session{};
 LUID authentication{};
 std::wstring image;
 bool load(HANDLE process){
  Handle token;
  if(!OpenProcessToken(process,TOKEN_QUERY,&token.value))return false;
  DWORD bytes=0,container=0;
  TOKEN_STATISTICS stats{};
  alignas(TOKEN_GROUPS) BYTE buffer[sizeof(TOKEN_GROUPS)+SECURITY_MAX_SID_SIZE+sizeof(void*)]{};
  auto query=[&](TOKEN_INFORMATION_CLASS kind,void* out,DWORD n){
   return GetTokenInformation(token.value,kind,out,n,&bytes)!=FALSE;
  };
  if(!query(TokenIsAppContainer,&container,sizeof(container))||container||
     !query(TokenSessionId,&session,sizeof(session))||
     !query(TokenStatistics,&stats,sizeof(stats)))return false;
  authentication=stats.AuthenticationId;
  if(!query(TokenUser,buffer,sizeof(buffer))||
     !CopySid(sizeof(account),account,reinterpret_cast<TOKEN_USER*>(buffer)->User.Sid)||
     !query(TokenIntegrityLevel,buffer,sizeof(buffer))||
     !CopySid(sizeof(integrity),integrity,reinterpret_cast<TOKEN_MANDATORY_LABEL*>(buffer)->Label.Sid)||
     !query(TokenLogonSid,buffer,sizeof(buffer)))return false;
  const auto groups=reinterpret_cast<TOKEN_GROUPS*>(buffer);
  if(groups->GroupCount!=1||!CopySid(sizeof(logon),logon,groups->Groups[0].Sid))return false;
  DWORD size=32768;image.resize(size);
  if(!QueryFullProcessImageNameW(process,PROCESS_NAME_NATIVE,image.data(),&size)||!size)return false;
  image.resize(size);return true;
 }
 std::wstring name()const{
#ifdef DASTE_DIAGNOSTIC_BRIDGE_TEST
  constexpr auto prefix=LR"(\\.\pipe\Daste.UnitTest.Diagnostics.v1.)";
#else
  constexpr auto prefix=LR"(\\.\pipe\Daste.NativeDiagnostics.v1.)";
#endif
  return prefix+std::to_wstring(session)+L"."+std::to_wstring(authentication.HighPart)+L"."+std::to_wstring(authentication.LowPart);
 }
 bool matches(Identity& other)noexcept{
  // Same installed image is hygiene, not authentication against a malicious
  // program with control of this user's writable executable directory.
  return session==other.session&&authentication.LowPart==other.authentication.LowPart&&
   authentication.HighPart==other.authentication.HighPart&&EqualSid(account,other.account)&&
   EqualSid(logon,other.logon)&&EqualSid(integrity,other.integrity)&&image==other.image;
 }
 bool verify(HANDLE pipe,bool server,Handle& peer){
  ULONG pid=0,id=0;
  if(!(server?GetNamedPipeClientProcessId(pipe,&pid):GetNamedPipeServerProcessId(pipe,&pid))||
     !pid||pid==GetCurrentProcessId()||
     !(server?GetNamedPipeClientSessionId(pipe,&id):GetNamedPipeServerSessionId(pipe,&id))||
     id!=session)return false;
  peer.reset(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid));
  Identity other;
  return peer&&other.load(peer.value)&&matches(other)&&WaitForSingleObject(peer.value,0)==WAIT_TIMEOUT;
 }
 HANDLE createServer(){
  Local<LPWSTR> sid;Local<PSECURITY_DESCRIPTOR> descriptor;
  if(!ConvertSidToStringSidW(logon,&sid.value))return nullptr;
  // Only this logon receives read access. No create-instance or write grant;
  // suppress implicit owner WRITE_DAC even across logons of the same account.
  const auto acl=std::wstring(L"D:P(D;;WDWO;;;OW)(A;;GR;;;")+sid.value+L")";
  if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(acl.c_str(),SDDL_REVISION_1,&descriptor.value,nullptr))return nullptr;
  SECURITY_ATTRIBUTES sa{sizeof(sa),descriptor.value,FALSE};
  return CreateNamedPipeW(name().c_str(),PIPE_ACCESS_OUTBOUND|FILE_FLAG_FIRST_PIPE_INSTANCE|FILE_FLAG_OVERLAPPED,
    PIPE_TYPE_BYTE|PIPE_READMODE_BYTE|PIPE_WAIT|PIPE_REJECT_REMOTE_CLIENTS,1,sizeof(Frame),0,200,&sa);
 }
};
struct Operation {
 Handle event{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
 OVERLAPPED io{};
 Operation()noexcept{io.hEvent=event.value;}
 bool finish(HANDLE pipe,BOOL done,HANDLE stop,DWORD timeout,bool connect=false)noexcept{
  DWORD count=0;
  if(!done){
   const DWORD error=GetLastError();
   if(connect&&error==ERROR_PIPE_CONNECTED)return true;
   if(error!=ERROR_IO_PENDING)return false;
   const HANDLE events[]={event.value,stop};
   if(WaitForMultipleObjects(stop?2:1,events,FALSE,timeout)!=WAIT_OBJECT_0){
    CancelIoEx(pipe,&io);
    GetOverlappedResult(pipe,&io,&count,TRUE); // join cancellation before releasing OVERLAPPED
    return false;
   }
  }
  return GetOverlappedResult(pipe,&io,&count,FALSE)&&(connect||count==sizeof(Frame));
 }
};
inline void addProcessCounters(app::NativeDiagnosticSnapshot& sample)noexcept{
 DWORD handles=0;
 PROCESS_MEMORY_COUNTERS usage{};usage.cb=sizeof(usage);
 if(GetProcessHandleCount(GetCurrentProcess(),&handles)&&
    GetProcessMemoryInfo(GetCurrentProcess(),&usage,sizeof(usage))){
  sample.processKnown=true;sample.handles=handles;
  sample.workingSetMiB=app::diagnostic_wire::bounded(usage.WorkingSetSize/(1024*1024));
 }
}
}

// No messages or requests go into the host. A peer can only consume the
// last owner-thread sample, never run a callback on the UI or access a DB.
class NativeDiagnosticBridge {
 diagnostic_pipe::Handle pipe_,stop_;
 std::thread worker_;
 std::atomic_bool running_{false};
 SRWLOCK lock_=SRWLOCK_INIT;
 app::NativeDiagnosticSnapshot sample_{};
 ULONGLONG tick_{};
 void serve(diagnostic_pipe::Identity& local)noexcept{
  using namespace diagnostic_pipe;
  while(WaitForSingleObject(stop_.value,0)==WAIT_TIMEOUT){
   Operation connect;
   if(!connect.event)break;
   const BOOL accepted=ConnectNamedPipe(pipe_.value,&connect.io);
   bool sent=false;
   if(connect.finish(pipe_.value,accepted,stop_.value,INFINITE,true))try{
    Handle peer;
    if(local.verify(pipe_.value,true,peer)){
     AcquireSRWLockShared(&lock_);
     auto sample=sample_;const auto tick=tick_;
     ReleaseSRWLockShared(&lock_);
     addProcessCounters(sample);
     const auto frame=app::diagnostic_wire::encode(sample,tick);
     Operation write;
     if(write.event&&running()&&WaitForSingleObject(peer.value,0)==WAIT_TIMEOUT){
      const BOOL ready=WriteFile(pipe_.value,frame.data(),sizeof(frame),nullptr,&write.io);
      sent=write.finish(pipe_.value,ready,stop_.value,200);
     }
    }
   }catch(...){/* no peer-specific data or exceptions leave the worker */}
   // Disconnect discards unread bytes. Give a local reader a bounded grace
   // period; never FlushFileBuffers, which could block forever on a slow peer.
   WaitForSingleObject(stop_.value,sent?150:15);
   DisconnectNamedPipe(pipe_.value);
  }
 }
public:
 NativeDiagnosticBridge()=default;
 NativeDiagnosticBridge(const NativeDiagnosticBridge&)=delete;
 NativeDiagnosticBridge& operator=(const NativeDiagnosticBridge&)=delete;
 ~NativeDiagnosticBridge(){stop();}
 bool running()const noexcept{return running_.load();}
 bool start(bool optedIn,const app::NativeDiagnosticSnapshot& first)noexcept{
  if(!optedIn||worker_.joinable())return false;
  try{
   diagnostic_pipe::Identity self;
   if(!self.load(GetCurrentProcess()))return false;
   pipe_.reset(self.createServer());if(!pipe_)return false;
   stop_.reset(CreateEventW(nullptr,TRUE,FALSE,nullptr));
   if(!stop_){pipe_.reset();return false;}
   sample_=first;tick_=GetTickCount64();
   running_=true;
   worker_=std::thread([this,local=std::move(self)]()mutable noexcept{serve(local);running_=false;});
   return true;
  }catch(...){stop();return false;}
 }
 void publish(const app::NativeDiagnosticSnapshot& sample)noexcept{
  if(!worker_.joinable()||!TryAcquireSRWLockExclusive(&lock_))return;
  sample_=sample;tick_=GetTickCount64();
  ReleaseSRWLockExclusive(&lock_);
 }
 void stop()noexcept{
  running_=false;
  if(worker_.joinable()){SetEvent(stop_.value);worker_.join();}
  pipe_.reset();stop_.reset();sample_={};tick_=0;
 }
};
inline app::NativeDiagnosticResult readNativeDiagnosticSnapshot()noexcept{
 using namespace diagnostic_pipe;
 using Status=app::DiagnosticStatus;
 try{
  Identity self;
  if(!self.load(GetCurrentProcess()))return {Status::denied,{}};
  const auto name=self.name();
  Handle pipe;
  for(int i=0;i<2;++i){
   pipe.reset(CreateFileW(name.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,
     FILE_FLAG_OVERLAPPED|SECURITY_SQOS_PRESENT|SECURITY_ANONYMOUS,nullptr));
   if(pipe)break;
   const auto error=GetLastError();
   if(error==ERROR_ACCESS_DENIED)return {Status::denied,{}};
   if(i||error!=ERROR_PIPE_BUSY||!WaitNamedPipeW(name.c_str(),350))return {};
  }
  Handle peer;
  if(!self.verify(pipe.value,false,peer))return {Status::denied,{}};
  Frame frame{};Operation read;if(!read.event)return {};
  const BOOL done=ReadFile(pipe.value,frame.data(),sizeof(frame),nullptr,&read.io);
  if(!read.finish(pipe.value,done,nullptr,350)||WaitForSingleObject(peer.value,0)!=WAIT_TIMEOUT)return {};
  return app::diagnostic_wire::decode(frame,GetTickCount64());
 }catch(...){return {};}
}
}
#endif
