#pragma once
#include "Win32NativePlatform.h"
#include "../Services/NativeApplicationLifecycle.h"
#include "../Services/NativeStartupSelection.h"
#include "../Storage/NativeTrialJournal.h"
#include "../Adapters/WindowsTextHistory.h"
namespace dk::app {
// Frontend owns all windows and drains its readers before close returns.
class INativeApplicationUi {
public:
 virtual ~INativeApplicationUi()=default;
 virtual bool open(IApplicationBackend&)=0;
 virtual void activate(bool menu)noexcept=0;
 virtual void close()noexcept=0;
};
// Independent owner-thread application host. No vendor window or message
// loop. The executable must supply a frontend and fresh readiness checks.
// The two pinned ordinary files cannot be deleted/replaced during its life.
class Win32NativeAppHost final:private INativeApplicationParts {
 INativeApplicationUi& ui_;
 DWORD owner_=GetCurrentThreadId();
 HICON icon_;
 sync::win::HistoryFile source_,candidate_;
 sync::CapturePolicy policy_;
 std::unique_ptr<Win32NativePlatform> platform_;
 std::unique_ptr<Win32NativeRuntime> runtime_;
 NativeApplicationLifecycle lifecycle_;
 static void action(void* context,bool menu)noexcept{static_cast<Win32NativeAppHost*>(context)->ui_.activate(menu);}
 bool openUi()override{return ui_.open(runtime_->backend());}
 bool openShell()override{return platform_->shell().start(true,icon_,action,this);}
 bool openCapture()override{
  platform_->captureStatus().setRequested(true);
  const bool started=runtime_->start(true,true);
  platform_->captureStatus().connected(started);return started;
 }
 void closeCapture()noexcept override{runtime_->stop();platform_->captureStatus().connected(false);platform_->captureStatus().setRequested(false);}
 void closeShell()noexcept override{platform_->shell().stop();}
 void closeUi()noexcept override{ui_.close();}
 static std::u16string nativePath(const std::string& path){
  const int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path.data(),static_cast<int>(path.size()),nullptr,0);
  if(length<=0)throw std::invalid_argument("native path");
  std::wstring wide(length,L'\0');
  if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path.data(),static_cast<int>(path.size()),wide.data(),length)!=length)throw std::invalid_argument("native path");
  return {wide.begin(),wide.end()};
 }
public:
 Win32NativeAppHost(const std::wstring& source,const std::wstring& candidate,INativeApplicationUi& ui,HICON icon,sync::CapturePolicy policy)
 :ui_(ui),icon_(icon),source_(source),candidate_(candidate),policy_(std::move(policy)),lifecycle_(*this){}
 ~Win32NativeAppHost(){stop();}
 Win32NativeAppHost(const Win32NativeAppHost&)=delete;
 Win32NativeAppHost& operator=(const Win32NativeAppHost&)=delete;
 bool start(const BackendTrialGates& gates,bool legacyStopped)noexcept{
  if(GetCurrentThreadId()!=owner_||lifecycle_.state()!=NativeApplicationState::cold||!legacyStopped||!backendTrialReady(gates)||!icon_||!source_||!candidate_||source_.identity()==candidate_.identity()||policy_.allowed.empty()||!sync::capturePolicyValid(policy_))return false;
  try{
   NativeHistoryStore verify(candidate_.path(),false,true);
   NativeTrialJournal journal(candidate_.path(),source_.identity());
   if(!journal.recoverInterrupted()||journal.phase()!=BackendTrialPhase::accepted)return false;
   const auto binding=source_.identity()+":"+candidate_.identity();
   NativeSettingsStore settings(candidate_.path());NativeStartupSelection choice(settings);
   if(choice.decide(std::u16string(binding.begin(),binding.end()),journal.phase(),gates)!=NativeStartupDecision::native)return false;
   platform_=std::make_unique<Win32NativePlatform>(candidate_.path(),nativePath(candidate_.path()));
   runtime_=std::make_unique<Win32NativeRuntime>(candidate_.path(),platform_->ports(),policy_);
   if(lifecycle_.start(true,true))return true;
  }catch(...){}
  runtime_.reset();platform_.reset();return false;
 }
 int run()noexcept{
  if(GetCurrentThreadId()!=owner_||lifecycle_.state()!=NativeApplicationState::running)return 1;
  MSG msg{};int result;
  while((result=GetMessageW(&msg,nullptr,0,0))>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
  stop();return result<0?1:static_cast<int>(msg.wParam);
 }
 bool stop()noexcept{
  if(GetCurrentThreadId()!=owner_||!lifecycle_.stop())return false;
  runtime_.reset();platform_.reset();return true;
 }
};
}
