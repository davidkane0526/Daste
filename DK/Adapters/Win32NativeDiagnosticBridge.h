#pragma once
#include "Win32McpHandoff.h"
#ifdef _WIN32
namespace dk::win32 {
namespace diagnostic_pipe {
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

// Owner sample only. No input bytes, dispatch, GUI callback or DB access.
class NativeDiagnosticBridge final:public diagnostic_pipe::Handoff {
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
      if(sent)receipt(local,peer.value,stop_.value);
     }
    }
   }catch(...){/* no peer-specific data or exceptions leave the worker */}
   // Disconnect discards unread bytes. Give a local reader a bounded grace
   // period; never FlushFileBuffers, which could block forever on a slow peer.
   if(!sent)WaitForSingleObject(stop_.value,15);
   DisconnectNamedPipe(pipe_.value);
  }
 }
public:
 NativeDiagnosticBridge()=default;
 NativeDiagnosticBridge(const NativeDiagnosticBridge&)=delete;
 NativeDiagnosticBridge& operator=(const NativeDiagnosticBridge&)=delete;
 ~NativeDiagnosticBridge(){stop();}
 bool running()const noexcept{return running_.load()&&diagnostic_pipe::Handoff::running();}
 bool start(bool optedIn,const app::NativeDiagnosticSnapshot& first)noexcept{
  if(!optedIn||worker_.joinable())return false;
  try{
   diagnostic_pipe::Identity self;
   if(!self.load(GetCurrentProcess()))return false;
   pipe_.reset(self.createServer());if(!pipe_)return false;
   stop_.reset(CreateEventW(nullptr,TRUE,FALSE,nullptr));
   if(!stop_){pipe_.reset();return false;}
   if(!diagnostic_pipe::Handoff::start(self,stop_.value)){stop();return false;}
   AcquireSRWLockExclusive(&lock_);
   sample_=first;tick_=GetTickCount64();
   ReleaseSRWLockExclusive(&lock_);
   running_=true;
   worker_=std::thread([this,local=std::move(self)]()mutable noexcept{serve(local);running_=false;});
   return true;
  }catch(...){stop();return false;}
 }
 app::NativeDiagnosticResult diagnostic()noexcept{
  if(!running()||!TryAcquireSRWLockShared(&lock_))return {};
  auto sample=sample_;const auto tick=tick_;
  ReleaseSRWLockShared(&lock_);
  diagnostic_pipe::addProcessCounters(sample);
  if(!running())return {};
  return app::diagnostic_wire::decode(app::diagnostic_wire::encode(sample,tick),GetTickCount64());
 }
 void publish(const app::NativeDiagnosticSnapshot& sample)noexcept{
  if(!worker_.joinable()||!TryAcquireSRWLockExclusive(&lock_))return;
  sample_=sample;tick_=GetTickCount64();
  ReleaseSRWLockExclusive(&lock_);
 }
 void stop()noexcept{
  running_=false;
  if(stop_)SetEvent(stop_.value);
  if(worker_.joinable())worker_.join();
  diagnostic_pipe::Handoff::stop();
  pipe_.reset();stop_.reset();
  AcquireSRWLockExclusive(&lock_);sample_={};tick_=0;ReleaseSRWLockExclusive(&lock_);
 }
};
inline app::NativeDiagnosticResult readNativeDiagnosticSnapshot(diagnostic_pipe::BrokerProof* proof=nullptr)noexcept{
 using namespace diagnostic_pipe;
 using Status=app::DiagnosticStatus;
 auto* owner=proof?proof->begin():nullptr;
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
  auto result=app::diagnostic_wire::decode(frame,GetTickCount64());
  if(owner&&result.status==Status::live){owner->reset(peer.release());proof->sampled(true);}
  return result;
 }catch(...){return {};}
}
}
#endif
