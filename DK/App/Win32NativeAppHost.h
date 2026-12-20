#pragma once
#include "Win32NativePlatform.h"
#include "NativeDiagnostics.h"
#ifdef DASTE_NATIVE_BACKEND_ONLY
#include "../Adapters/Win32NativeTools.h"
#endif
#include "../Services/NativeApplicationLifecycle.h"
#include "../Services/NativeStartupSelection.h"
#include "../Storage/NativeTrialJournal.h"
#include "../Adapters/WindowsTextHistory.h"
#include "../Adapters/Win32NativeHostGuard.h"
#include "../Adapters/Win32NativeDiagnosticBridge.h"
#include "../Adapters/Win32StandaloneProfile.h"
#include "../Services/HistoryCommitted.h"
#include "../Services/NativeMcpSession.h"
#include "../Adapters/McpHttpServer.h"
#include "../Services/AutoCaptureMailbox.h"
namespace dk::app {
class INativeApplicationUi {
public:
 virtual ~INativeApplicationUi()=default;
 virtual bool open(IApplicationBackend&)=0;
 virtual void activate(bool menu)noexcept=0;
 virtual void captureReady()noexcept{}
 virtual void bindMcpSession(IMcpSession*)noexcept{}
 virtual mcp::KernelInvoke buildMcpKernel(IApplicationBackend&,IMcpSession&,std::uint64_t)noexcept{return {};}
 virtual DiagnosticSyncStats diagnosticSync()const noexcept{return {};}
 // Owner thread, from the host monitor tick: log state changes only.
 virtual void diagnosticTick()noexcept{}
 virtual void shortcut(ShortcutSlot)noexcept{}
 virtual void historyShortcut(HistoryShortcut)noexcept{}
 virtual void bindManualSave(bool(*)(void*)noexcept,void*)noexcept{}
 virtual void bindClipboardWriter(win32::Win32ClipboardPayloadWriter*)noexcept{}
 virtual void bindBufferCapture(Win32NativeRuntime*)noexcept{}
 virtual void bindNativeShell(win32::NativeShell*)noexcept{}
 virtual void close()noexcept=0;
};
// Native app owns its message loop, shell, capture worker and provider.
// Both files remain physically pinned throughout its lifetime.
class Win32NativeAppHost final:private INativeApplicationParts {
 INativeApplicationUi& ui_;
 DWORD owner_=GetCurrentThreadId();
 HICON icon_;
 sync::win::HistoryFile source_,candidate_;
 sync::CapturePolicy policy_;
 std::unique_ptr<win32::NativeHostLease> lease_;
 std::unique_ptr<Win32NativePlatform> platform_;
 std::unique_ptr<Win32NativeRuntime> runtime_;
 NativeApplicationLifecycle lifecycle_;
 bool review_=false,uiOle_=false,namedCapture_=false;
 ILocalTextSyncSink* mobile_=nullptr;
 const std::atomic_bool* mobileIncludePrivacy_=nullptr;
 static void action(void* context,bool menu)noexcept{static_cast<Win32NativeAppHost*>(context)->ui_.activate(menu);}
 static void committed(void*,std::int64_t id)noexcept{
  diagnostics::debug("capture_committed","clip=%lld",static_cast<long long>(id));
  dk::historyCommitted();
#ifdef DASTE_NATIVE_BACKEND_ONLY
  win32::tools::feedback.committed();
#endif
 }
 static bool manualSave(void* context)noexcept{auto& h=*static_cast<Win32NativeAppHost*>(context);return h.runtime_&&h.runtime_->requestSaveCurrent();}
 static void command(void* context,ShortcutSlot slot)noexcept{auto& host=*static_cast<Win32NativeAppHost*>(context);if(slot.group==ShortcutGroup::save&&slot.index==0){if(host.runtime_)host.runtime_->requestSaveCurrent();}else host.ui_.shortcut(slot);}
 static void historyCommand(void* context,HistoryShortcut shortcut)noexcept{static_cast<Win32NativeAppHost*>(context)->ui_.historyShortcut(shortcut);}
 bool openUi()override{
  // The shell owns its own OLE reference; keep a separate UI reference
  // until panel destruction, even when shell startup or capture fails.
  if(FAILED(OleInitialize(nullptr)))return false;
  uiOle_=true;ui_.bindManualSave(manualSave,this);ui_.bindClipboardWriter(&runtime_->clipboardWriter());ui_.bindBufferCapture(runtime_.get());ui_.bindNativeShell(&platform_->shell());return ui_.open(runtime_->backend());
 }
 bool openShell()override{return platform_->shell().start(true,icon_,action,this,command,historyCommand);}
 bool openCapture()override{
  platform_->captureStatus().setRequested(true);
  const bool started=runtime_->start(true,true);
  platform_->captureStatus().connected(started);return started;
 }
 void closeCapture()noexcept override{runtime_->stop();platform_->captureStatus().connected(false);platform_->captureStatus().setRequested(false);}
 void closeShell()noexcept override{platform_->shell().stop();}
 void closeUi()noexcept override{ui_.bindManualSave(nullptr,nullptr);ui_.close();ui_.bindNativeShell(nullptr);ui_.bindClipboardWriter(nullptr);ui_.bindBufferCapture(nullptr);if(uiOle_){OleUninitialize();uiOle_=false;}}
 static std::u16string nativePath(const std::string& path){
  const int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path.data(),static_cast<int>(path.size()),nullptr,0);
  if(length<=0)throw std::invalid_argument("native path");
  std::wstring wide(length,L'\0');
  if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path.data(),static_cast<int>(path.size()),wide.data(),length)!=length)throw std::invalid_argument("native path");
  return {wide.begin(),wide.end()};
 }
 std::u16string binding(bool review)const{
  auto value=source_.identity()+":"+candidate_.identity();
  if(review){
   value+=policy_.images?":images:":":text:";
   for(const auto* list:{&policy_.allowed,&policy_.excluded}){
    value+=std::to_string(list->size())+":";
    for(const auto& name:*list)value+=std::to_string(name.size())+":"+name;
   }
  }
  return {value.begin(),value.end()};
 }
 bool startStandaloneImpl(const sync::AutoCapturePolicy& approved,bool newlyConfirmed,bool remember)noexcept{
  if(GetCurrentThreadId()!=owner_||lifecycle_.state()!=NativeApplicationState::cold||source_||!candidate_||!icon_||!sync::standalonePolicyValid(approved)||!sync::localPolicyHasSources(policy_)||(namedCapture_&&!approved.images))return false;
  try{
   const auto exact=sync::windowsStandaloneCapturePolicy(approved);
   if(exact.allowed!=policy_.allowed||exact.excluded!=policy_.excluded||exact.images!=policy_.images||exact.allLocalApplications!=policy_.allLocalApplications||exact.localPatterns!=policy_.localPatterns)return false;
   lease_=std::make_unique<win32::NativeHostLease>();
   if(!*lease_||win32::otherClipboardHostRunning()||!win32::standaloneIdentity(candidate_)){lease_.reset();return false;}
   const auto saved=win32::loadStandalonePolicy(candidate_);
   if(!newlyConfirmed&&(!saved||win32::standalonePolicyBinding(candidate_,*saved)!=win32::standalonePolicyBinding(candidate_,approved))){lease_.reset();return false;}
   if(!newlyConfirmed&&namedCapture_&&!win32::loadStandaloneNamedConsent(candidate_,approved)){lease_.reset();return false;}
   NativeSettingsStore settings(candidate_.path());
   if(settings.integer(u"DastePrimaryHotkey",-1)==-1&&!settings.setInteger(u"DastePrimaryHotkey",MAKEWORD(VK_OEM_3,HOTKEYF_CONTROL))){lease_.reset();return false;}
   platform_=std::make_unique<Win32NativePlatform>(candidate_.path(),nativePath(candidate_.path()));
   runtime_=std::make_unique<Win32NativeRuntime>(candidate_.path(),platform_->ports(),policy_,committed,nullptr,&sync::autoCaptureMailbox.commitPort(),namedCapture_,platform_->captureStatus().captureEnabled(),mobile_,mobileIncludePrivacy_);
   if(lifecycle_.start(true,true)){
    if(remember&&(!win32::saveStandaloneNamedConsent(candidate_,approved,namedCapture_)||!win32::saveStandalonePolicy(candidate_,approved))){stop();return false;}
    ui_.captureReady();
    return true;
   }
  }catch(...){if(lifecycle_.state()==NativeApplicationState::running)stop();}
  runtime_.reset();platform_.reset();lease_.reset();return false;
 }
 bool startImpl(const BackendTrialGates& gates,bool legacyStopped,bool review,bool newlyConfirmed)noexcept{
  if(GetCurrentThreadId()!=owner_||lifecycle_.state()!=NativeApplicationState::cold||!legacyStopped||!(review?NativeStartupSelection::reviewReady(gates):backendTrialReady(gates))||!icon_||!source_||!candidate_||source_.identity()==candidate_.identity()||policy_.allowed.empty()||!sync::capturePolicyValid(policy_))return false;
  try{
   lease_=std::make_unique<win32::NativeHostLease>();
   if(!*lease_||win32::otherClipboardHostRunning()){lease_.reset();return false;}
   NativeHistoryStore verify(candidate_.path(),false,true);
   NativeTrialJournal journal(candidate_.path(),source_.identity());
   if(!journal.recoverInterrupted()){lease_.reset();return false;}
   const auto phase=journal.phase();
   if(phase!=(review?BackendTrialPhase::prepared:BackendTrialPhase::accepted)){lease_.reset();return false;}
   NativeSettingsStore settings(candidate_.path());NativeStartupSelection choice(settings);
   if(review){
    if(!newlyConfirmed&&choice.decideReview(binding(true),phase,gates)!=NativeStartupDecision::review){lease_.reset();return false;}
   }else if(choice.decide(binding(false),phase,gates)!=NativeStartupDecision::native){lease_.reset();return false;}
   // Initialize an unset primary shortcut, never overwrite a prior choice.
   if(settings.integer(u"DastePrimaryHotkey",-1)==-1)settings.setInteger(u"DastePrimaryHotkey",MAKEWORD(VK_OEM_3,HOTKEYF_CONTROL));
   platform_=std::make_unique<Win32NativePlatform>(candidate_.path(),nativePath(candidate_.path()));
   runtime_=std::make_unique<Win32NativeRuntime>(candidate_.path(),platform_->ports(),policy_,committed,nullptr,&sync::autoCaptureMailbox.commitPort());
   if(lifecycle_.start(true,true)){review_=review;return true;}
  }catch(...){}
  runtime_.reset();platform_.reset();lease_.reset();return false;
 }
public:
 Win32NativeAppHost(const std::wstring& source,const std::wstring& candidate,INativeApplicationUi& ui,HICON icon,sync::CapturePolicy policy,bool namedCapture=false,ILocalTextSyncSink* mobile=nullptr,const std::atomic_bool* mobileIncludePrivacy=nullptr)
 :ui_(ui),icon_(icon),source_(source),candidate_(candidate),policy_(std::move(policy)),lifecycle_(*this),namedCapture_(namedCapture),mobile_(mobile),mobileIncludePrivacy_(mobileIncludePrivacy){}
 ~Win32NativeAppHost(){stop();}
 Win32NativeAppHost(const Win32NativeAppHost&)=delete;
 Win32NativeAppHost& operator=(const Win32NativeAppHost&)=delete;
 bool start(const BackendTrialGates& gates,bool legacyStopped)noexcept{return startImpl(gates,legacyStopped,false,false);}
 bool startReview(const BackendTrialGates& gates,bool legacyStopped,bool newlyConfirmed)noexcept{return startImpl(gates,legacyStopped,true,newlyConfirmed);}
 bool startStandalone(const sync::AutoCapturePolicy& approved,bool newlyConfirmed,bool remember)noexcept{return startStandaloneImpl(approved,newlyConfirmed,remember);}
 bool rememberReview(const BackendTrialGates& gates,bool explicitlyConfirmed)noexcept{
  if(GetCurrentThreadId()!=owner_||!review_||!runtime_||!runtime_->running()||lifecycle_.state()!=NativeApplicationState::running||win32::otherClipboardHostRunning())return false;
  try{NativeTrialJournal journal(candidate_.path(),source_.identity());NativeStartupSelection choice(runtime_->backend().settings());return choice.selectReview(binding(true),journal.phase(),gates,explicitlyConfirmed);}catch(...){return false;}
 }
 bool trayRecoverySelfTest()noexcept{return GetCurrentThreadId()==owner_&&platform_&&platform_->shell().trayRecoverySelfTest();}
 bool forgetReview()noexcept{try{return runtime_&&NativeStartupSelection(runtime_->backend().settings()).clearReview();}catch(...){return false;}}
 int run(McpLaunch diagnosticsMode=McpLaunch::restricted)noexcept{
  if(GetCurrentThreadId()!=owner_||lifecycle_.state()!=NativeApplicationState::running)return 1;
  const UINT_PTR monitor=SetTimer(nullptr,0,500,nullptr);
  if(!monitor){diagnostics::line("host_monitor_timer_failed",GetLastError());stop();return 1;}
  diagnostics::line("host_running");
  diagnostics::info("host_mode","standalone=%d review=%d isolated=%d mcp_mode=%d named_capture=%d",source_?0:1,review_?1:0,win32::isolatedHostScope()?1:0,static_cast<int>(diagnosticsMode),namedCapture_?1:0);
  // Session-only opt-in. Sample on the owner thread on the existing monitor
  // tick; the IPC worker never dereferences UI, runtime or storage objects.
  win32::NativeDiagnosticBridge bridge;
  const auto started=GetTickCount64();
  std::uint32_t restarts=0;
  auto sample=[&]()noexcept{
   NativeDiagnosticSnapshot s{};
#ifdef DASTE_STANDALONE_VERSION
   s.version=DASTE_STANDALONE_VERSION;
#endif
   s.uptimeSeconds=diagnostic_wire::bounded((GetTickCount64()-started)/1000);
   s.host=HostState::running;
   auto& capture=platform_->captureStatus();
   s.listener=diagnosticListener(runtime_->running(),capture.requested(),capture.connected());
   s.listenerRestarts=restarts;s.trayVisible=platform_->shell().trayVisible();
   const auto stats=ui_.diagnosticSync();
   s.syncKnown=stats.known;s.syncEnabled=stats.enabled;s.syncFault=stats.fault;
   s.syncWorkers=stats.workers;s.syncOnline=stats.online;
   return s;
  };
  const auto mode=source_||review_||win32::isolatedHostScope()?McpLaunch::restricted:diagnosticsMode;
  NativeMcpSession sharing(bridge,sample,mode);
  McpHttpServer http{sharing};sharing.bindHttp(&http);
  sharing.bindKernel(ui_.buildMcpKernel(runtime_->backend(),sharing,started));
  ui_.bindMcpSession(&sharing);
  if(mode==McpLaunch::commandLine&&sharing.state()!=McpSharing::live)diagnostics::line("mcp_bridge_unavailable");
  MSG msg{};int result=0;bool lost=false;DWORD previousPid=0;unsigned consecutive=0,ticks=0,scanWait=0;bool scanUnknown=false;
  while((result=GetMessageW(&msg,nullptr,0,0))>0){
   if(!msg.hwnd&&msg.message==WM_TIMER&&msg.wParam==monitor){
    if(++ticks%20==0)diagnostics::ensureExceptionFilter();
    ui_.diagnosticTick();
    if(!platform_->shell().retryTrayRecovery())diagnostics::line("tray_recovery_exhausted");
    if(sharing.refresh())ui_.bindMcpSession(&sharing);
    // A whole-system process snapshot is the costliest part of this tick
    // (about a megabyte of page faults per scan on a busy desktop). Another
    // Daste cannot start past the host mutex, and installed Ditto announces
    // itself with its own mutex, checked on every tick. The full scan, for
    // portable Ditto and older Daste builds, runs once a minute while nothing
    // competes; an unknown or competing result is rechecked on every tick,
    // so the six-scan confirmation is unchanged.
    const bool running=runtime_->running();
    if(running&&scanWait&&!win32::dittoMutexPresent()){--scanWait;continue;}
    DWORD pid=0;const auto state=win32::otherClipboardHostState(&pid,true);
    if(!running){
     platform_->captureStatus().connected(false);
     if(!source_&&!review_&&lease_&&*lease_&&runtime_->recoverLostListener(state==win32::OtherHostState::absent)){
      platform_->captureStatus().connected(true);ui_.captureReady();
      ++restarts;if(sharing.refresh())ui_.bindMcpSession(&sharing);
      previousPid=0;consecutive=0;scanUnknown=false;continue;
     }
     diagnostics::lineAt(diagnostics::Level::error,"capture_runtime_stopped");lost=true;break;
    }
    if(state==win32::OtherHostState::unknown){if(!scanUnknown)diagnostics::line("host_scan_unknown");scanUnknown=true;consecutive=0;previousPid=0;continue;}
    scanUnknown=false;
    if(state==win32::OtherHostState::present){
     consecutive=pid==previousPid?consecutive+1:1;previousPid=pid;
     if(consecutive>=6){diagnostics::lineAt(diagnostics::Level::error,"confirmed_competing_host",pid);lost=true;break;}
    }else{consecutive=0;previousPid=0;scanWait=119;}
    continue;
   }
   diagnostics::noteMessage(msg.message);TranslateMessage(&msg);DispatchMessageW(&msg);
  }
  if(result<0)diagnostics::line("get_message_failed",GetLastError());
  else if(!lost)diagnostics::line("message_loop_quit",static_cast<DWORD>(msg.wParam));
  KillTimer(nullptr,monitor);ui_.bindMcpSession(nullptr);sharing.disable();sharing.bindHttp(nullptr);stop();diagnostics::line("host_stopped",result<0||lost?1:0);return result<0||lost?1:static_cast<int>(msg.wParam);
 }
 bool stop()noexcept{
  if(GetCurrentThreadId()!=owner_||!lifecycle_.stop())return false;
  runtime_.reset();platform_.reset();lease_.reset();return true;
 }
};
}
