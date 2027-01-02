// Native candidate uses the SAME card panel, not UiProbe/sample data.
// The independent executable does not inherit the legacy MFC manifest.
// EmbeddedHistory imports the Common Controls subclassing API. Select v6
// at process load time, before wWinMain or any panel/control initialization.
#ifdef _MSC_VER
#pragma comment(linker,"\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <wtsapi32.h>
#include <sqlite3.h>
#include <shellapi.h>
#include <commdlg.h>
#include <filesystem>
#include "NativeDiagnostics.h"
#include "../Adapters/Win32McpStdio.h"
#include "Win32NativeAppHost.h"
#include "../Adapters/Win32NativeStartupChoice.h"
#include "../Adapters/Win32ClipboardSnapshot.h"
#include "../Adapters/Win32LegacyPreferences.h"
#include "../Services/WindowsIPhoneClipboard.h"
#include "../Services/WindowsAndroidClipboard.h"
#include "../Services/PhoneTextSinks.h"
#include "../Services/WindowsIPhoneProbe.h"
#include "../Services/WindowsMcpKernel.h"
#include "PanelHostServices.h"
#include "EmbeddedPanelApi.h"
#include "../UI/Renderer/NativeMenu.h"
#include "../UI/Renderer/NativePrompt.h"
#include "../UI/Layout/UiStyle.h"
#include "../UI/Layout/UiRemoteContract.h"
#include "../Adapters/Win32PasteTarget.h"
#include "../Services/BackgroundTask.h"
#include "../Services/SyncProgress.h"
#include "../Services/SyncServiceFleet.h"
#include "../Storage/HistoryViewRepository.h"
#include <algorithm>
#include <future>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>
namespace {
class NativePanelFrontend final:public dk::app::INativeApplicationUi,public dk::panel::IPanelHostServices{
 dk::IApplicationBackend* backend_=nullptr;
 HWND owner_=nullptr,lastRoot_=nullptr,lastFocus_=nullptr;
 DWORD lastPid_=0,lastTid_=0;
 HWINEVENTHOOK foreground_=nullptr;
 inline static NativePanelFrontend* instance_=nullptr;
 bool persistentSync_=false,syncInitialized_=false;
 bool autoStartMcpHttp_=false;unsigned autoStartMcpPort_=38473;
 dk::app::IMcpSession* mcpSession_=nullptr;
 dk::win32::WindowsIPhoneClipboard* iphone_=nullptr;
 dk::win32::WindowsAndroidClipboard* android_=nullptr;
 dk::PhoneTextSinks* phones_=nullptr;
 dk::win32::AndroidSyncPhase lastAndroidPhase_=dk::win32::AndroidSyncPhase::stopped;
 std::uint64_t lastAndroidCounts_=0;
 mutable dk::win32::McpSyncSnapshotCache syncSnapshotCache_;
 HANDLE netChangeHandle_=nullptr;
 ULONGLONG lastLiveConnectedAtMs_=0;
 bool everLiveConnected_=false;
 dk::win32::IPhoneSyncPhase lastPolledPhase_=dk::win32::IPhoneSyncPhase::stopped;
 std::uint64_t lastPolledCounts_=0;
 bool(*manualSave_)(void*)noexcept=nullptr;void* manualSaveContext_=nullptr;
 dk::win32::PasteTarget quickTarget_;std::int64_t quickId_=0;DWORD quickSequence_=0;ULONGLONG quickDeadline_=0;
 dk::win32::ClipboardSnapshot bufferClipboard_;
 dk::win32::Win32ClipboardPayloadWriter* bufferWriter_=nullptr;
 dk::app::Win32NativeRuntime* bufferCapture_=nullptr;
 dk::win32::NativeShell* shell_=nullptr;
 enum class BufferCopyPhase{idle,releaseKeys,awaitClipboard,awaitCommit};
 BufferCopyPhase bufferCopy_=BufferCopyPhase::idle;
 unsigned copySlot_=0;std::int64_t copyGroup_=0;DWORD groupSequence_=0;bool cut_=false,copyRestore_=false,copySaveOnly_=false,quickUpdateOrder_=false;ULONGLONG copyDeadline_=0,copyReadyAt_=0;DWORD delayedGeneration_=0;
 dk::ShortcutSlot lastPositionSlot_{};ULONGLONG lastPositionTick_=0;
 ULONGLONG restoreAt_=0,restoreDeadline_=0;
 static constexpr UINT_PTR quickTimer=9031,importTimer=9032,restoreTimer=9033,copyTimer=9034,iphoneTimer=9035;
 std::future<dk::NativeHistoryStore::ImportReport> importTask_;bool resumeCapture_=false;HWND importOwner_=nullptr;
 UINT_PTR trayDispatchSerial_=0;
 static bool external(HWND hwnd)noexcept{
  DWORD pid=0;if(!hwnd||!IsWindow(hwnd)||!GetWindowThreadProcessId(hwnd,&pid)||pid==GetCurrentProcessId())return false;
  wchar_t name[128]{};GetClassNameW(hwnd,name,128);
  return _wcsicmp(name,L"Shell_TrayWnd")&&_wcsicmp(name,L"Shell_SecondaryTrayWnd")&&_wcsicmp(name,L"Progman")&&_wcsicmp(name,L"WorkerW");
 }
 void remember(HWND root)noexcept{
  if(!external(root))return;
  DWORD pid=0;const DWORD tid=GetWindowThreadProcessId(root,&pid);
  GUITHREADINFO info{sizeof(info)};
  HWND focus=tid&&GetGUIThreadInfo(tid,&info)?info.hwndFocus:nullptr;
  if(!focus||GetAncestor(focus,GA_ROOT)!=root)focus=root;
  lastRoot_=root;lastFocus_=focus;lastPid_=pid;lastTid_=tid;
 }
 static void CALLBACK foregroundEvent(HWINEVENTHOOK,DWORD,HWND hwnd,LONG,LONG,DWORD,DWORD)noexcept{if(instance_)instance_->remember(hwnd);}
 static void NETIOAPI_API_ ipInterfaceChanged(PVOID ctx,PMIB_IPINTERFACE_ROW,MIB_NOTIFICATION_TYPE)noexcept{
  auto* self=reinterpret_cast<NativePanelFrontend*>(ctx);
  if(self&&self->iphone_)self->iphone_->notifyNetworkChanged();
  if(self&&self->android_)self->android_->networkChanged();
 }
 static LRESULT CALLBACK ownerProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
  if(msg==WM_CLOSE){dk::diagnostics::line("owner_close_requested");PostQuitMessage(0);return 0;}
  if(msg==WM_POWERBROADCAST&&(wp==PBT_APMSUSPEND||wp==PBT_APMRESUMEAUTOMATIC||wp==PBT_APMRESUMESUSPEND))
   dk::diagnostics::info("power_event","event=%s",wp==PBT_APMSUSPEND?"suspend":wp==PBT_APMRESUMESUSPEND?"resume_user":"resume_automatic");
  if(msg==WM_QUERYENDSESSION)dk::diagnostics::info("session_ending_query","flags=0x%llx",static_cast<unsigned long long>(lp));
  if(msg==WM_ENDSESSION)dk::diagnostics::info("session_ending","ending=%d flags=0x%llx",wp?1:0,static_cast<unsigned long long>(lp));
  if(msg==WM_POWERBROADCAST&&(wp==PBT_APMRESUMEAUTOMATIC||wp==PBT_APMRESUMESUSPEND)&&instance_&&instance_->persistentSync_){
   // Wake only existing, authorized workers. Never restore a paused device.
   dk_native::liveSync.reconnect(true);
   if(instance_->iphone_)instance_->iphone_->notifyPowerResumed();
   if(instance_->android_){instance_->android_->networkChanged();instance_->android_->reconnectNow();}
   return TRUE;
  }
  if(msg==WM_TIMER&&wp==quickTimer&&instance_){instance_->completeQuickPaste();return 0;}
  if(msg==WM_TIMER&&wp==restoreTimer&&instance_){instance_->completeBufferRestore();return 0;}
  if(msg==WM_TIMER&&wp==copyTimer&&instance_){instance_->completeBufferCopy();return 0;}
  if(msg==WM_TIMER&&wp==importTimer&&instance_){instance_->completeLocalImport();return 0;}
  if(msg==WM_TIMER&&wp==iphoneTimer&&instance_){instance_->pollIPhoneStatus();instance_->pollAndroidStatus();return 0;}
  return DefWindowProcW(hwnd,msg,wp,lp);
 }
 void pollIPhoneStatus()noexcept{
  if(!persistentSync_||!iphone_)return;
  const auto snap=iphone_->snapshot();
  if(snap.phase==dk::win32::IPhoneSyncPhase::connected){
   everLiveConnected_=true;
   lastLiveConnectedAtMs_=GetTickCount64();
  }else if(snap.phase==dk::win32::IPhoneSyncPhase::stopped){
   everLiveConnected_=false;
  }
  const std::uint64_t counts=snap.pushedCount+snap.pulledCount;
  if(snap.phase!=lastPolledPhase_||counts!=lastPolledCounts_){
   lastPolledPhase_=snap.phase;lastPolledCounts_=counts;
   if(dk_native::panel&&IsWindow(dk_native::panel)&&dk_native::settingsOpen&&dk_native::settingsPage==dk_native::iphoneSyncPage){
    dk_native::refreshAccess(dk_native::panel);InvalidateRect(dk_native::panel,nullptr,FALSE);
   }
  }
 }
 void pollAndroidStatus()noexcept{
  if(!persistentSync_||!android_)return;
  const auto now=android_->snapshot();
  if(now.phase==lastAndroidPhase_&&now.sent+now.received==lastAndroidCounts_)return;
  lastAndroidPhase_=now.phase;lastAndroidCounts_=now.sent+now.received;
  if(dk_native::panel&&IsWindow(dk_native::panel)&&dk_native::settingsOpen&&dk_native::settingsPage==dk_native::androidSyncPage){
   dk_native::refreshAccess(dk_native::panel);InvalidateRect(dk_native::panel,nullptr,FALSE);
  }
 }
 void completeLocalImport()noexcept{
  if(!importTask_.valid()||importTask_.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
  KillTimer(owner_,importTimer);
  dk::NativeHistoryStore::ImportReport report;try{report=importTask_.get();}catch(...){}
  if(backend_)backend_->captureControl().setRequested(resumeCapture_);
  dk_native::busy=false;if(backend_)backend_->shortcuts().refreshHistory();dk::historyCommitted();
  auto message=report.committed?L"Imported "+std::to_wstring(report.records)+L" records / "+std::to_wstring(report.formats)+L" formats. Original database retained.":std::wstring(L"Import rejected or failed. Existing history was not replaced. A previously imported source cannot be imported twice.");
  if(report.pendingDeleteFormats)message+=L"\nFormats pending deletion in Ditto (excluded): "+std::to_wstring(report.pendingDeleteFormats);
  dk_native::prompt(IsWindow(importOwner_)?importOwner_:owner_,message.c_str(),L"Daste",MB_OK|(report.committed?MB_ICONINFORMATION:MB_ICONWARNING));importOwner_=nullptr;
 }
 void finishBufferRestore(bool warn=false)noexcept{
  if(owner_){KillTimer(owner_,restoreTimer);KillTimer(owner_,copyTimer);}bufferCopy_=BufferCopyPhase::idle;copyRestore_=false;copySaveOnly_=false;if(copyGroup_&&bufferCapture_)bufferCapture_->disarmGroupCapture();copyGroup_=0;groupSequence_=0;if(bufferWriter_)bufferWriter_->cancelPublication();bufferClipboard_.clear();restoreAt_=restoreDeadline_=0;if(warn)MessageBeep(MB_ICONWARNING);
 }
 void completeBufferRestore()noexcept{
  if(!bufferClipboard_.ready()||!restoreAt_)return;
  if(!bufferClipboard_.replacementIntact()){finishBufferRestore();return;}
  if(GetTickCount64()<restoreAt_)return;
  // Ditto allows Shift to suppress the scheduled restoration.
  if(!copyRestore_&&(GetAsyncKeyState(VK_SHIFT)&0x8000)){dk::win32::traceClipboardRestore("shift-opt-out");finishBufferRestore();return;}
  const auto result=bufferClipboard_.restore(owner_);
  if(result!=dk::win32::ClipboardSnapshot::Restore::failed){finishBufferRestore(result==dk::win32::ClipboardSnapshot::Restore::partial);return;}
  if(GetTickCount64()>=restoreDeadline_)finishBufferRestore(true);
 }
 void scheduleBufferRestore(bool sent)noexcept{
  if(!bufferClipboard_.ready())return;
  const auto delay=sent?std::clamp(backend_->settings().integer(u"DasteNativeRestoreClipboardDelay",750),0,600000):0;
  restoreAt_=GetTickCount64()+static_cast<ULONGLONG>(delay);restoreDeadline_=restoreAt_+2000;dk::win32::traceClipboardRestore("scheduled",quickSequence_,delay);
  if(!SetTimer(owner_,restoreTimer,25,nullptr)){
   auto result=bufferClipboard_.restore(owner_);finishBufferRestore(result==dk::win32::ClipboardSnapshot::Restore::failed||result==dk::win32::ClipboardSnapshot::Restore::partial);return;
  }
  completeBufferRestore();
 }
 void completeBufferCopy()noexcept{
  if(bufferCopy_==BufferCopyPhase::idle)return;
  // Never restore after timeout or failed capture: a cut selection may
  // exist only on the current clipboard. Keep it accessible to the user.
  if(GetTickCount64()>=copyDeadline_){finishBufferRestore(true);return;}
  const bool directAction=copyGroup_!=0||copySaveOnly_;
  if(bufferCopy_==BufferCopyPhase::releaseKeys){
   if((directAction?GetClipboardSequenceNumber()!=groupSequence_:!bufferClipboard_.originalIntact())||!quickTarget_.focusedTarget()){finishBufferRestore(true);return;}
   if(dk::win32::modifiersDown())return;
   if(!quickTarget_.sendBoundCopy(directAction?groupSequence_:bufferClipboard_.originalSequence(),cut_)){finishBufferRestore(true);return;}
   bufferCopy_=BufferCopyPhase::awaitClipboard;copyDeadline_=GetTickCount64()+1500;
   copyReadyAt_=0;delayedGeneration_=0;return;
  }
  if(bufferCopy_==BufferCopyPhase::awaitClipboard){
   if(!quickTarget_.focusedTarget()){finishBufferRestore(true);return;}
   dk::win32::Win32ClipboardCapturePort port;auto observed=port.observe();
   if(!observed.ready()||observed.token.generation==(directAction?groupSequence_:bufferClipboard_.originalSequence()))return;
   DWORD pid=0;GetWindowThreadProcessId(reinterpret_cast<HWND>(static_cast<UINT_PTR>(observed.token.owner)),&pid);
   if(!pid||(pid!=quickTarget_.pid&&pid!=quickTarget_.focusProcess)){finishBufferRestore(true);return;}
   if(!copyReadyAt_){
    const auto delay=std::clamp(backend_->settings().integer(u"DasteNativeCopySaveDelay",0),0,5000);
    copyReadyAt_=GetTickCount64()+delay;copyDeadline_+=delay;
    delayedGeneration_=static_cast<DWORD>(observed.token.generation);
   }
   if(delayedGeneration_!=observed.token.generation){finishBufferRestore(true);return;}
   if(GetTickCount64()<copyReadyAt_)return;
   if(copySaveOnly_){
    const bool saved=manualSave_&&manualSave_(manualSaveContext_);
    finishBufferRestore(!saved);
    return;
   }
   if(!copyGroup_&&!bufferClipboard_.markExternalReplacement(observed.token))return;
   if(!bufferCapture_||!(copyGroup_?bufferCapture_->requestGroupCapture(observed.token,copyGroup_):bufferCapture_->requestBufferCapture(observed.token,copySlot_))){finishBufferRestore(true);return;}
   dk::win32::traceClipboardRestore("buffer-copy-request",static_cast<DWORD>(observed.token.generation),static_cast<long>(copySlot_));
   bufferCopy_=BufferCopyPhase::awaitCommit;copyDeadline_=GetTickCount64()+5000;return;
  }
  const auto result=bufferCapture_?bufferCapture_->takeBufferCaptureResult():-1;
  if(!result)return;
  dk::win32::traceClipboardRestore("buffer-copy-commit",0,result);
  if(result<0){finishBufferRestore(true);return;}
  if(copyGroup_){finishBufferRestore();dk::historyCommitted();return;} // Group copy leaves the selected data on the clipboard.
  if(copySlot_<5&&backend_){
   static constexpr const char16_t* soundKeys[]={u"DasteNativeBuffer1Sound",u"DasteNativeBuffer2Sound",u"DasteNativeBuffer3Sound",u"DasteNativeBuffer4Sound",u"DasteNativeBuffer5Sound"};
   if(backend_->settings().integer(soundKeys[copySlot_],0)!=0){
    const auto wav=backend_->settings().text(u"DasteToolCopySound",u"");
    dk::win32::tools::playBufferSound(std::wstring(reinterpret_cast<const wchar_t*>(wav.data()),wav.size()));
   }
  }
  KillTimer(owner_,copyTimer);bufferCopy_=BufferCopyPhase::idle;copyRestore_=true;scheduleBufferRestore(false);
 }
 void completeQuickPaste()noexcept{
  if(!quickId_)return;
  if(GetTickCount64()>=quickDeadline_||!quickTarget_.focusedTarget()||GetClipboardSequenceNumber()!=quickSequence_){KillTimer(owner_,quickTimer);quickId_=0;quickUpdateOrder_=false;scheduleBufferRestore(false);return;}
  if(dk::win32::modifiersDown())return;
  KillTimer(owner_,quickTimer);
  const auto id=quickId_;const bool updateOrder=quickUpdateOrder_;quickId_=0;quickUpdateOrder_=false;
  const bool sent=quickTarget_.sendBoundPaste(quickSequence_);
  if(sent)try{backend_->engineCompatibility().pasteDispatchedWithOrder({id},updateOrder);dk::historyCommitted();}catch(...){}
  scheduleBufferRestore(sent);
 }
public:
 explicit NativePanelFrontend(bool standalone=false):persistentSync_(standalone){}
 bool allowsPersistentNativeSync()const noexcept override{return persistentSync_;}
 dk::app::IMcpSession* mcpSession()const noexcept override{return mcpSession_;}
 void bindPhoneSync(dk::win32::WindowsIPhoneClipboard* iphone,dk::win32::WindowsAndroidClipboard* android,dk::PhoneTextSinks* phones)noexcept{
  iphone_=iphone;android_=android;phones_=phones;
 }
 dk::win32::WindowsIPhoneClipboard* iphoneSync()const noexcept override{return iphone_;}
 bool iphoneSyncEnabled()const noexcept override{
  return persistentSync_&&backend_&&iphone_&&backend_->settings().integer(u"DasteIPhoneSyncEnabled",0)!=0;
 }
 bool iphoneIncludePrivacy()const noexcept override{
  if(phones_)return phones_->iphoneIncludesPrivacy();
  return backend_?backend_->settings().integer(u"DasteIPhoneSyncIncludePrivacy",1)!=0:true;
 }
 void setIPhoneIncludePrivacy(bool enabled)noexcept override{
  if(backend_)backend_->settings().setInteger(u"DasteIPhoneSyncIncludePrivacy",enabled?1:0);
  if(phones_)phones_->setIPhoneIncludesPrivacy(enabled);
 }
 void applyIPhoneSyncSettings()noexcept override{
  if(!persistentSync_||!backend_)return;
  auto& s=backend_->settings();
  const bool send=s.integer(u"DasteIPhoneSyncSend",1)!=0;
  const bool recv=s.integer(u"DasteIPhoneSyncReceive",1)!=0;
  const bool priv=s.integer(u"DasteIPhoneSyncIncludePrivacy",1)!=0;
  const bool autoDdi=s.integer(u"DasteIPhoneDdiAutoInstall",0)!=0;
  if(phones_)phones_->setIPhoneIncludesPrivacy(priv);
  if(iphone_){
   iphone_->setSendEnabled(send);
   iphone_->setReceiveEnabled(recv);
   iphone_->setAutoDdiInstallEnabled(autoDdi);
   const auto allowU16=s.text(u"DasteIPhoneSyncAllowedApps",u"*");
   const auto exclU16=s.text(u"DasteIPhoneSyncExcludedApps",u"");
   const std::wstring allowW(allowU16.begin(),allowU16.end());
   const std::wstring exclW(exclU16.begin(),exclU16.end());
   auto pol=dk::sync::windowsStandaloneCapturePolicy({allowW.empty()?L"*":allowW,exclW,false});
   if(dk::sync::localPolicyHasSources(pol))iphone_->setPolicy(std::move(pol));
  }
 }
 bool setIPhoneSyncEnabled(bool enabled)noexcept override{
  if(!persistentSync_||!backend_||!iphone_)return false;
  auto& s=backend_->settings();
  if(!enabled){
   s.setInteger(u"DasteIPhoneSyncEnabled",0);
   iphone_->stop();
   return true;
  }
  applyIPhoneSyncSettings();
  const auto allowU16=s.text(u"DasteIPhoneSyncAllowedApps",u"*");
  const auto exclU16=s.text(u"DasteIPhoneSyncExcludedApps",u"");
  const auto epU16=s.text(u"DasteIPhoneSyncEndpoint",u"");
  const std::wstring allowW(allowU16.begin(),allowU16.end());
  const std::wstring exclW(exclU16.begin(),exclU16.end());
  auto pol=dk::sync::windowsStandaloneCapturePolicy({allowW.empty()?L"*":allowW,exclW,false});
  if(!dk::sync::localPolicyHasSources(pol))return false;
  std::string epAscii;
  for(char16_t ch:epU16){if(ch>32&&ch<=126)epAscii.push_back(static_cast<char>(ch));}
  if(!iphone_->running()){
   if(!iphone_->start(std::move(pol),std::move(epAscii))){
    s.setInteger(u"DasteIPhoneSyncEnabled",0);
    return false;
   }
  }
  s.setInteger(u"DasteIPhoneSyncEnabled",1);
  return true;
 }
 bool startPersistedIPhoneSync(bool cliForce,const dk::sync::AutoCapturePolicy& cliApps,const std::string& cliEndpoint)noexcept{
  if(!persistentSync_||!backend_||!iphone_)return true;
  auto& s=backend_->settings();
  if(cliForce){
   if(!cliApps.allowed.empty()){
    s.setText(u"DasteIPhoneSyncAllowedApps",std::u16string(cliApps.allowed.begin(),cliApps.allowed.end()));
   }
   if(!cliEndpoint.empty()){
    s.setText(u"DasteIPhoneSyncEndpoint",std::u16string(cliEndpoint.begin(),cliEndpoint.end()));
   }
   return setIPhoneSyncEnabled(true);
  }
  if(s.integer(u"DasteIPhoneSyncEnabled",0)!=0){
   dk::sync::apple::IPhonePairingRecord rec;
   if(dk::sync::apple::loadPairingRecord(dk::sync::apple::defaultPairingRecordPath(),rec)==dk::sync::apple::PairingLoadStatus::ok){
    (void)setIPhoneSyncEnabled(true);
   }
  }
  return true;
 }
 dk::win32::WindowsAndroidClipboard* androidSync()const noexcept override{return android_;}
 bool androidSyncEnabled()const noexcept override{
  return persistentSync_&&backend_&&android_&&backend_->settings().integer(u"DasteAndroidSyncEnabled",0)!=0;
 }
 // Until it is chosen for this phone, the iPhone's choice holds.
 bool savedAndroidPrivacy()const noexcept{
  auto& s=backend_->settings();return s.integer(u"DasteAndroidSyncIncludePrivacy",s.integer(u"DasteIPhoneSyncIncludePrivacy",1))!=0;
 }
 bool androidIncludePrivacy()const noexcept override{return backend_?savedAndroidPrivacy():true;}
 void setAndroidIncludePrivacy(bool enabled)noexcept override{
  if(backend_)backend_->settings().setInteger(u"DasteAndroidSyncIncludePrivacy",enabled?1:0);
  if(phones_)phones_->setAndroidIncludesPrivacy(enabled);
 }
 dk::sync::CapturePolicy androidPolicy()const{
  auto& s=backend_->settings();
  const auto allowed=s.text(u"DasteAndroidSyncAllowedApps",u"*"),excluded=s.text(u"DasteAndroidSyncExcludedApps",u"");
  return dk::sync::windowsStandaloneCapturePolicy({allowed.empty()?L"*":std::wstring(allowed.begin(),allowed.end()),std::wstring(excluded.begin(),excluded.end()),false});
 }
 void applyAndroidSyncSettings()noexcept override{
  if(!persistentSync_||!backend_||!android_)return;
  try{
   auto& s=backend_->settings();
   if(phones_)phones_->setAndroidIncludesPrivacy(savedAndroidPrivacy());
   android_->setSendEnabled(s.integer(u"DasteAndroidSyncSend",1)!=0);
   android_->setReceiveEnabled(s.integer(u"DasteAndroidSyncReceive",1)!=0);
   auto policy=androidPolicy();
   if(dk::sync::localPolicyHasSources(policy))android_->setPolicy(std::move(policy));
   std::string address;
   for(char16_t ch:s.text(u"DasteAndroidSyncEndpoint",u""))if(ch>32&&ch<127)address.push_back(static_cast<char>(ch));
   android_->setManualEndpoint(std::move(address));
  }catch(...){}
 }
 bool setAndroidSyncEnabled(bool enabled)noexcept override{
  if(!persistentSync_||!backend_||!android_)return false;
  try{
   auto& s=backend_->settings();
   if(!enabled){s.setInteger(u"DasteAndroidSyncEnabled",0);android_->stop();return true;}
   applyAndroidSyncSettings();
   auto policy=androidPolicy();
   const bool started=dk::sync::localPolicyHasSources(policy)&&(android_->running()||android_->start(std::move(policy)));
   s.setInteger(u"DasteAndroidSyncEnabled",started?1:0);
   return started;
  }catch(...){return false;}
 }
 void startPersistedAndroidSync()noexcept{
  applyAndroidSyncSettings();
  if(androidSyncEnabled()&&dk::win32::loadAndroidPairing())(void)setAndroidSyncEnabled(true);
 }
 void setAutoStartMcpHttp(bool enable,unsigned port=38473)noexcept{
  autoStartMcpHttp_=enable;
  autoStartMcpPort_=(port>=1024&&port<=65535)?port:38473;
 }
 void bindMcpSession(dk::app::IMcpSession* session)noexcept override{
  mcpSession_=session;
  if(session&&autoStartMcpHttp_){
   autoStartMcpHttp_=false;
   (void)dk_native::mcpStartSavedHttp(session,autoStartMcpPort_);
  }
  if(session&&dk_native::panel&&dk_native::settingsOpen&&dk_native::settingsPage==dk_native::mcpPage){
   dk_native::refreshAccess(dk_native::panel);InvalidateRect(dk_native::panel,nullptr,FALSE);
  }
 }
 void bindManualSave(bool(*save)(void*)noexcept,void* context)noexcept override{manualSave_=save;manualSaveContext_=context;}
 void bindClipboardWriter(dk::win32::Win32ClipboardPayloadWriter* writer)noexcept override{bufferWriter_=writer;}
 void bindBufferCapture(dk::app::Win32NativeRuntime* runtime)noexcept override{bufferCapture_=runtime;}
 void bindNativeShell(dk::win32::NativeShell* shell)noexcept override{shell_=shell;}
 bool setTrayIconVisible(bool visible)noexcept override{return shell_&&shell_->setTrayVisible(visible);}
 bool trayIconVisible()const noexcept override{return shell_&&shell_->trayVisible();}
 void captureReady()noexcept override{
  if(!persistentSync_||!owner_||!backend_)return;
  if(syncInitialized_){dk_native::liveSync.reconnect(true);return;}
  syncInitialized_=true;
  dk_native::restoreSyncService(owner_);
 }
 dk::mcp::KernelInvoke buildMcpKernel(dk::IApplicationBackend& backend,dk::app::IMcpSession& session,std::uint64_t startedTick)noexcept override{
  dk::win32::McpKernelContext ctx;
  ctx.backend=&backend;
  ctx.iphone=iphone_;
  ctx.syncCache=&syncSnapshotCache_;
  ctx.sampleDiagnostic=[&session](){return session.diagnostic();};
  ctx.startedTick=startedTick;
  if(auto* http=session.http())ctx.mcpEndpoint=http->status().endpoint;
  ctx.readMcpEndpoint=[&session]()->std::string{
   auto* http=session.http();
   return http?http->status().endpoint:std::string{};
  };
  return dk::win32::makeWindowsMcpKernel(std::move(ctx));
 }
 static const char* phaseStr(dk::sync::SyncServicePhase p)noexcept{
  using P=dk::sync::SyncServicePhase;
  switch(p){
  case P::idle:return "idle";
  case P::starting:return "starting";
  case P::listening:return "listening";
  case P::connecting:return "connecting";
  case P::authenticating:return "authenticating";
  case P::online:return "online";
  case P::backoff:return "backoff";
  case P::stopping:return "stopping";
  case P::stopped:return "stopped";
  case P::denied:return "denied";
  case P::failed:return "failed";
  }
  return "unknown";
 }
 static const char* faultStr(dk::sync::SyncFault f)noexcept{
  using F=dk::sync::SyncFault;
  switch(f){
  case F::none:return "none";
  case F::bindFailed:return "bindFailed";
  case F::addressMissing:return "addressMissing";
  case F::portBusy:return "portBusy";
  case F::transport:return "transport";
  case F::handshake:return "handshake";
  case F::trust:return "trust";
  case F::configuration:return "configuration";
  case F::certificate:return "certificate";
  case F::profile:return "profile";
  case F::capture:return "capture";
  case F::storage:return "storage";
  }
  return "unknown";
 }
 static const char* issueStr(dk::sync::SyncIssue is)noexcept{
  using I=dk::sync::SyncIssue;
  switch(is){
  case I::none:return "none";
  case I::sourceChanged:return "sourceChanged";
  case I::queueRejected:return "queueRejected";
  case I::unsupportedFormat:return "unsupportedFormat";
  case I::quarantined:return "quarantined";
  case I::storageError:return "storageError";
  case I::transport:return "transport";
  }
  return "unknown";
 }
 static const char* chanStr(dk::sync::SyncChannelKind c)noexcept{
  using C=dk::sync::SyncChannelKind;
  switch(c){
  case C::none:return "none";
  case C::direct:return "direct";
  case C::relay:return "relay";
  }
  return "unknown";
 }
 static const char* routeStr(dk::sync::SyncRouteState r)noexcept{
  using R=dk::sync::SyncRouteState;
  switch(r){
  case R::unconfigured:return "unconfigured";
  case R::connecting:return "connecting";
  case R::waiting:return "waiting";
  case R::unavailable:return "unavailable";
  case R::authenticationFailed:return "authenticationFailed";
  case R::addressMissing:return "addressMissing";
  case R::portBusy:return "portBusy";
  case R::standby:return "standby";
  case R::peerAuthenticationFailed:return "peerAuthenticationFailed";
  }
  return "unknown";
 }
 static const char* stateStr(dk::sync::SyncState s)noexcept{
  using S=dk::sync::SyncState;
  switch(s){
  case S::off:return "off";
  case S::starting:return "starting";
  case S::listening:return "listening";
  case S::connecting:return "connecting";
  case S::authenticating:return "authenticating";
  case S::unreachable:return "unreachable";
  case S::bindFailed:return "bindFailed";
  case S::addressMissing:return "addressMissing";
  case S::portBusy:return "portBusy";
  case S::handshake:return "handshake";
  case S::trust:return "trust";
  case S::configuration:return "configuration";
  case S::certificate:return "certificate";
  case S::profile:return "profile";
  case S::captureUnavailable:return "captureUnavailable";
  case S::storage:return "storage";
  case S::stopped:return "stopped";
  case S::connectedOnly:return "connectedOnly";
  case S::queueOnly:return "queueOnly";
  case S::capturePaused:return "capturePaused";
  case S::waitingForCopy:return "waitingForCopy";
  case S::filtered:return "filtered";
  case S::pending:return "pending";
  case S::sourceChanged:return "sourceChanged";
  case S::queueRejected:return "queueRejected";
  case S::unsupported:return "unsupported";
  case S::quarantined:return "quarantined";
  case S::transferred:return "transferred";
  case S::firstSent:return "firstSent";
  case S::firstReceived:return "firstReceived";
  case S::firstBoth:return "firstBoth";
  case S::saveFailed:return "saveFailed";
  case S::inviteExpired:return "inviteExpired";
  case S::inviteFailed:return "inviteFailed";
  }
  return "unknown";
 }
 // State changes only, from the host's existing monitor tick: no clip data,
 // peer ids, addresses or pins.
 std::string lastSyncLog_;
 void diagnosticTick()noexcept override{
  if(!persistentSync_||!syncInitialized_)return;
  try{
   std::string summary="failure=";summary+=stateStr(dk_native::lastSyncFailure);
   unsigned index=0;
   for(const auto& worker:dk_native::liveSync.workers()){
    char row[256];const auto& req=worker->request();
    snprintf(row,sizeof(row)," [%u %s %s fault=%s issue=%s channel=%s direct=%s relay=%s]",index++,
     req.role==dk::sync::PeerConnectionRole::listen?"listen":"connect",phaseStr(worker->phase()),faultStr(worker->fault()),
     issueStr(worker->issue()),chanStr(worker->channel()),routeStr(worker->directState()),routeStr(worker->relayState()));
    summary+=row;
   }
   if(summary==lastSyncLog_)return;
   lastSyncLog_=summary;
   dk::diagnostics::info("sync_state","workers=%u %s",index,summary.c_str());
  }catch(...){}
 }
 dk::app::DiagnosticSyncStats diagnosticSync()const noexcept override{
  if(!persistentSync_||!syncInitialized_)return {};
  dk::app::DiagnosticSyncStats stats;stats.known=true;
  // Include unresolved startup failures even when the failed worker is gone.
  stats.fault=dk_native::lastSyncFailure!=dk::sync::SyncState::off;
  // Active is worker state, not the saved sync switch.
  using P=dk::sync::SyncServicePhase;
  auto wToUtf8=[](std::wstring_view ws)->std::string{
   if(ws.empty())return {};
   const int n=WideCharToMultiByte(CP_UTF8,0,ws.data(),static_cast<int>(ws.size()),nullptr,0,nullptr,nullptr);
   if(n<=0)return {};
   std::string out(static_cast<std::size_t>(n),'\0');
   if(WideCharToMultiByte(CP_UTF8,0,ws.data(),static_cast<int>(ws.size()),out.data(),n,nullptr,nullptr)<=0)return {};
   return out;
  };
  std::vector<dk::win32::McpSyncPeerSnapshot> peerSnaps;
  peerSnaps.reserve(dk_native::liveSync.workers().size());
  for(const auto& worker:dk_native::liveSync.workers()){
   const auto phase=worker->phase();
   ++stats.workers;
   if(phase==P::online)++stats.online;
   if(phase!=P::idle&&phase!=P::stopping&&phase!=P::stopped&&phase!=P::denied&&phase!=P::failed)stats.enabled=true;
   if(phase==P::denied||phase==P::failed||worker->fault()!=dk::sync::SyncFault::none||
      worker->issue()!=dk::sync::SyncIssue::none)stats.fault=true;
   const auto& req=worker->request();
   dk::win32::McpSyncPeerSnapshot snap;
   snap.peerId=req.peer.id;
   snap.peerPin=req.peer.pin;
   snap.role=req.role==dk::sync::PeerConnectionRole::listen?"listen":"connect";
   snap.address=wToUtf8(req.address);
   snap.port=req.port;
   snap.boundPort=worker->boundPort();
   snap.phase=phaseStr(phase);
   snap.fault=faultStr(worker->fault());
   snap.issue=issueStr(worker->issue());
   snap.channel=chanStr(worker->channel());
   snap.directState=routeStr(worker->directState());
   snap.relayState=routeStr(worker->relayState());
   snap.sent=worker->sent();
   snap.received=worker->received();
   snap.skipped=worker->skipped();
   snap.pending=worker->pending();
   snap.heartbeats=worker->heartbeats();
   snap.automaticTextTransfer=req.automaticTextTransfer;
   peerSnaps.push_back(std::move(snap));
  }
  syncSnapshotCache_.update(std::move(peerSnaps),stateStr(dk_native::lastSyncFailure));
  return stats;
 }
 void notifySyncStatus(const wchar_t* title,const wchar_t* text)noexcept override{
  if(shell_&&backend_)shell_->showNotification(title,text);
 }
 void notifySyncClipReceived(std::int64_t)noexcept override{
  if(!shell_||!backend_)return;
  const bool zh=backend_->settings().integer(u"DasteLanguage",1)==1;
  shell_->showNotification(L"Daste",zh?L"已收到可信设备同步的剪贴板条目":L"Received a synchronized clip from a trusted device");
 }
 bool resetLocalCaptureFilters(HWND hwnd)noexcept override{
  try{
   if(!persistentSync_||!backend_)return false;
   const bool chinese=backend_->settings().integer(u"DasteLanguage",1)==1;
   if(dk_native::prompt(hwnd,chinese?L"重置应用白名单、黑名单及内容排除规则为默认值？":L"Reset application allowlist, exclusion list, and content exclusions to defaults?",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)return false;
   dk::sync::win::HistoryFile file(dk::win32::standalonePath());
   const dk::sync::AutoCapturePolicy defaults{L"*",{},true};
   if(!dk::win32::saveStandaloneNamedConsent(file,defaults,true)||!dk::win32::saveStandalonePolicy(file,defaults))return false;
   if(auto* book=backend_->applicationRules()){
    for(std::size_t i=0;i<dk::rules::slots;++i)book->replace(dk::rules::List::exclusions,i,u"");
   }
   dk_native::prompt(hwnd,chinese?L"过滤规则已重置。应用列表更改将在重启 Daste 后生效。":L"Filters reset. Application allowlist changes apply on next Daste restart.",L"Daste",MB_OK|MB_ICONINFORMATION);
   return true;
  }catch(...){return false;}
 }
 bool copySelectionToGroup(HWND panel,std::int64_t group)noexcept override{
  if(group<=0||!panel||!dk_native::pasteTargetPort.validTarget()||!dk_native::foregroundBelongsToPanel(panel))return false;
  auto target=dk_native::pasteTarget;
  if(!target.activateBoundTarget()||!target.focusedTarget())return false;
  dk_native::parkPanel(panel);
  if(!target.focusedTarget())return false;
  runShortcut({},0,group);return copyGroup_==group;
 }
 void historyShortcut(dk::HistoryShortcut action)noexcept override{
  if(dk_native::panel&&IsWindowVisible(dk_native::panel)&&dk_native::foregroundBelongsToPanel(dk_native::panel)){
   try{dk_native::executeHistoryShortcut(dk_native::panel,action);}catch(...){}return;
  }
  if(action.action==dk::HistoryShortcutAction::copyToGroup){if(action.group)runShortcut({},0,action.id);return;}
  if(action.action!=dk::HistoryShortcutAction::pasteOrOpen)return;
  if(action.group){
   try{
    if(!backend_||!owner_||dk_native::busy||dk_native::previewEditing||bufferClipboard_.ready()||bufferCopy_!=BufferCopyPhase::idle||quickId_)return;
    if(!dk_native::show(owner_,false)||!dk_native::panel)return;
    dk_native::closeSettings(dk_native::panel);dk_native::board=action.id;dk_native::favorites=false;dk_native::filter=0;dk_native::query.clear();dk_native::cursors.assign(1,0);dk_native::requestPage(dk_native::panel);
   }catch(...){}
  }else runShortcut({},action.id);
 }
 void shortcut(dk::ShortcutSlot slot)noexcept override{runShortcut(slot,0);}
 void runShortcut(dk::ShortcutSlot slot,std::int64_t directId,std::int64_t group=0)noexcept{
  try{
   if(!backend_||!owner_||quickId_||bufferClipboard_.ready()||bufferCopy_!=BufferCopyPhase::idle||dk_native::busy||dk_native::previewEditing||importTask_.valid())return;
   const bool copyAndSave=!directId&&!group&&slot.group==dk::ShortcutGroup::save&&slot.index==1;
   const bool positionSlot=slot.group==dk::ShortcutGroup::position||slot.group==dk::ShortcutGroup::positionPlain;
   if(!directId&&!group&&!copyAndSave&&(!dk::validShortcutSlot(slot)||(!positionSlot&&slot.group!=dk::ShortcutGroup::textOnly&&slot.group!=dk::ShortcutGroup::buffer)))return;
   auto root=GetForegroundWindow();if(!external(root))return;
   remember(root);if(root!=lastRoot_)return;
   quickTarget_.bind(root,lastFocus_,backend_->applicationRules(),&backend_->settings());if(!quickTarget_.focusedTarget())return;
   if(copyAndSave){
    groupSequence_=GetClipboardSequenceNumber();if(!groupSequence_||!manualSave_)return;
    copySaveOnly_=true;copyGroup_=0;cut_=false;bufferCopy_=BufferCopyPhase::releaseKeys;copyDeadline_=GetTickCount64()+1500;
    if(!SetTimer(owner_,copyTimer,25,nullptr)){finishBufferRestore(true);return;}completeBufferCopy();return;
   }
   if(group){
    groupSequence_=GetClipboardSequenceNumber();if(!groupSequence_||!bufferCapture_||!bufferCapture_->armGroupCapture(quickTarget_.pid,quickTarget_.focusProcess))return;
    copyGroup_=group;cut_=false;bufferCopy_=BufferCopyPhase::releaseKeys;copyDeadline_=GetTickCount64()+1500;
    if(!SetTimer(owner_,copyTimer,25,nullptr)){finishBufferRestore(true);return;}completeBufferCopy();return;
   }
   if(slot.group==dk::ShortcutGroup::buffer&&slot.index%3!=1){
    if(!bufferCapture_||!bufferClipboard_.capture()||!quickTarget_.focusedTarget()||!bufferClipboard_.originalIntact()){finishBufferRestore(true);return;}
    copySlot_=slot.index/3;cut_=slot.index%3==2;bufferCopy_=BufferCopyPhase::releaseKeys;copyDeadline_=GetTickCount64()+1500;
    if(!SetTimer(owner_,copyTimer,25,nullptr)){finishBufferRestore(true);return;}completeBufferCopy();return;
   }
   const auto start=std::clamp<int>(backend_->settings().integer(u"DasteNativeFirstPosition",1),1,1000000);
   const bool useSelectedGroup=positionSlot&&backend_->settings().integer(u"DasteNativePositionUseSelectedGroup",0)!=0&&dk_native::board>0;
   const auto posGroup=useSelectedGroup?dk_native::board:0;
   const auto id=directId?directId:slot.group==dk::ShortcutGroup::buffer?backend_->engineCompatibility().copyBuffer(slot.index/3):backend_->engineCompatibility().historyPositionInGroup(slot.group==dk::ShortcutGroup::textOnly?0:static_cast<unsigned>(start-1)+slot.index,posGroup);
   if(id<=0)return;
   bool plainPaste=slot.group==dk::ShortcutGroup::textOnly||slot.group==dk::ShortcutGroup::positionPlain;
   if(!directId&&slot.group==dk::ShortcutGroup::position){
    const auto now=GetTickCount64();
    const auto dblMs=std::clamp<int>(backend_->settings().integer(u"DasteNativeDoubleShortcutTimeout",350),0,5000);
    if(dblMs>0&&lastPositionSlot_.group==slot.group&&lastPositionSlot_.index==slot.index&&lastPositionTick_>0&&now>=lastPositionTick_&&now-lastPositionTick_<=static_cast<ULONGLONG>(dblMs))
     plainPaste=true;
    lastPositionSlot_=slot;lastPositionTick_=now;
   }
   const bool buffer=slot.group==dk::ShortcutGroup::buffer;
   // Buffer paste always sends paste, independent of the history-panel
   // "copy only" setting. Never replace an original we cannot preserve.
   if(buffer&&(!bufferWriter_||!bufferClipboard_.capture()||!quickTarget_.focusedTarget()||!bufferClipboard_.originalIntact())){finishBufferRestore(true);return;}
   auto loader=backend_->clipboardLoader(u"");
   if(buffer){bufferWriter_->watchPublication();dk::win32::traceClipboardRestore("snapshot-ready",bufferClipboard_.originalSequence());}
   if(!loader->load({{id},plainPaste?dk::PasteMode::PlainText:dk::PasteMode::Original}).loaded()){finishBufferRestore(buffer);return;}
   if(buffer&&!bufferClipboard_.markReplacement(bufferWriter_->takePublication())){finishBufferRestore(true);return;}
   if(positionSlot&&!backend_->settings().integer(u"DasteNativePasteOnPosition",1))return;
   if(!buffer&&!backend_->engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection))return;
   quickId_=id;
   quickUpdateOrder_=(!directId&&positionSlot)?(backend_->settings().integer(u"DasteNativeMoveClipsOnPosition",0)!=0):(backend_->settings().integer(u"DasteNativeUpdateOrderOnPaste",0)!=0);
   quickSequence_=GetClipboardSequenceNumber();quickDeadline_=GetTickCount64()+1800;
   if(!SetTimer(owner_,quickTimer,25,nullptr)){quickId_=0;quickUpdateOrder_=false;scheduleBufferRestore(false);}else completeQuickPaste();
  }catch(...){if(owner_)KillTimer(owner_,quickTimer);if(bufferWriter_)bufferWriter_->cancelPublication();quickId_=0;quickUpdateOrder_=false;scheduleBufferRestore(false);}
 }
 std::wstring localCaptureSummary()noexcept override{
  try{if(!persistentSync_)return L"Review only";dk::sync::win::HistoryFile file(dk::win32::standalonePath());auto saved=dk::win32::loadStandalonePolicy(file);if(!saved)return L"Not configured";const bool chinese=backend_->settings().integer(u"DasteLanguage",1)==1;return (saved->allowed==L"*"?(chinese?std::wstring(L"所有普通应用"):std::wstring(L"All ordinary apps")):saved->allowed)+(saved->images?(chinese?L" · 多格式":L" · rich formats"):(chinese?L" · 文本":L" · text"));}catch(...){return L"Unavailable";}
 }
 bool localCaptureSettings(HWND hwnd)noexcept override{
  try{
   if(!persistentSync_)return false;
   dk::sync::win::HistoryFile file(dk::win32::standalonePath());auto saved=dk::win32::loadStandalonePolicy(file);if(!saved)return false;
   const bool chinese=backend_->settings().integer(u"DasteLanguage",1)==1;
   auto choose=dk_native::prompt(hwnd,chinese?L"是否启用所有普通应用的本地多格式捕获？\n是：所有普通应用；否：设置指定应用列表；取消：保持不变。\n同步授权不变。":L"Enable all ordinary apps for local rich-format history?\nYes: all apps; No: choose an application allowlist; Cancel: no change.\nSync authorization is unchanged.",L"Daste",MB_YESNOCANCEL|MB_ICONQUESTION);
   if(choose==IDCANCEL)return false;
   auto policy=*saved;
   if(choose==IDYES)policy.allowed=L"*";
   else if(choose==IDNO){std::wstring list;if(!dk_native::syncInput(hwnd,chinese?L"允许捕获的应用":L"Allowed local applications",L"notepad.exe;chrome*.exe;winword.exe",saved->allowed==L"*"?L"notepad.exe;explorer.exe":saved->allowed,list,128))return false;policy.allowed=list;}
   else return false;
   std::wstring excludes;
   if(!dk_native::syncInput(hwnd,chinese?L"排除的应用":L"Excluded local applications",chinese?L"用分号分隔 exe 名称或通配符；输入 * 清空":L"Semicolon-separated exe names or globs; enter * to clear",policy.excluded.empty()?L"*":policy.excluded,excludes,128))return false;
   if(excludes==L"*")excludes.clear();
   policy.excluded=excludes;policy.images=true;
   if(!dk::sync::standalonePolicyValid(policy)||!dk::sync::localPolicyHasSources(dk::sync::windowsStandaloneCapturePolicy(policy)))return false;
   if(!dk::win32::saveStandaloneNamedConsent(file,policy,true)||!dk::win32::saveStandalonePolicy(file,policy))return false;
   dk_native::prompt(hwnd,chinese?L"本地捕获规则已保存。请退出并重新启动 Daste 使其生效。":L"Local capture rules saved. Exit and restart Daste to apply them.",L"Daste",MB_OK|MB_ICONINFORMATION);
   return true;
  }catch(...){return false;}
 }
 // Settings > System > Database management: every maintenance action by name.
 bool manageLocalHistory(HWND hwnd)noexcept override{
  try{
   if(!persistentSync_||!backend_||dk_native::busy)return false;
   const bool chinese=backend_->settings().integer(u"DasteLanguage",1)==1;
   HMENU menu=CreatePopupMenu();if(!menu)return false;
   auto add=[&](UINT id,const wchar_t* zh,const wchar_t* en,ULONG_PTR style){
    AppendMenuW(menu,MF_STRING,id,chinese?zh:en);
    MENUITEMINFOW info{sizeof(info)};info.fMask=MIIM_DATA;info.dwItemData=dk::NativeMenu::ownIcon|style;SetMenuItemInfoW(menu,id,FALSE,&info);
   };
   add(7601,L"备份数据库…",L"Back up database...",0xEA35);
   add(7605,L"合并历史 / 恢复备份…",L"Merge history / restore backup...",0xE777);
   add(7602,L"清理过期及超量条目…",L"Run retention cleanup...",0xEA99);
   add(7603,L"清空未保护条目…",L"Delete unprotected clips...",0xE74D|dk::NativeMenu::destructive);
   AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
   add(7604,L"导入 Ditto 或旧版 Daste 设置…",L"Import Ditto or legacy Daste preferences...",0xE8B5);
   RECT r{};GetWindowRect(hwnd,&r);dk_native::busy=true;
   const auto id=dk_native::styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);
   dk_native::busy=false;DestroyMenu(menu);
   if(id==7601)return manageLocalHistoryAction(hwnd,1);
   if(id==7605)return openLocalImport(hwnd);
   if(id==7602)return manageLocalHistoryAction(hwnd,2);
   if(id==7603)return deleteAllUnprotectedHistory(hwnd);
   if(id==7604)return importLocalPreferences(hwnd);
  }catch(...){dk_native::busy=false;}
  return false;
 }
 static bool runLocalFilePicker(OPENFILENAMEW& dialog,bool save)noexcept{
  // Trace the real common-dialog result; never substitute a test-selected path.
  SetPropW(dialog.hwndOwner,L"Daste.FileDialogStage",reinterpret_cast<HANDLE>(INT_PTR(1)));
  RemovePropW(dialog.hwndOwner,L"Daste.FileDialogError");
  const BOOL accepted=save?GetSaveFileNameW(&dialog):GetOpenFileNameW(&dialog);
  const DWORD error=accepted?0:CommDlgExtendedError();
  if(error)SetPropW(dialog.hwndOwner,L"Daste.FileDialogError",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(error)));
  SetPropW(dialog.hwndOwner,L"Daste.FileDialogStage",reinterpret_cast<HANDLE>(INT_PTR(accepted?2:error?4:3)));
  return accepted!=FALSE;
 }
 bool manageLocalHistoryAction(HWND hwnd,int action)noexcept{
  try{
   if(!persistentSync_||!backend_||dk_native::busy||bufferClipboard_.ready()||bufferCopy_!=BufferCopyPhase::idle)return false;
   const bool chinese=backend_->settings().integer(u"DasteLanguage",1)==1;
   if(action==2){
    if(dk_native::prompt(hwnd,chinese?L"清理会永久删除未受保护的过期/超量条目。继续？":L"Retention permanently deletes unprotected expired/excess entries. Continue?",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)return false;
    const auto n=backend_->engineCompatibility().cleanupNativeHistory();dk::historyCommitted();auto result=(chinese?std::wstring(L"删除条目："):std::wstring(L"Entries removed: "))+std::to_wstring(n);dk_native::prompt(hwnd,result.c_str(),L"Daste",MB_OK);return true;
   }
   if(action!=1)return false;
   wchar_t destination[32768]=L"Daste-history-backup.db";OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=hwnd;ofn.lpstrFile=destination;ofn.nMaxFile=32768;ofn.lpstrFilter=L"SQLite backup (*.db)\0*.db\0";ofn.lpstrDefExt=L"db";ofn.lpstrTitle=chinese?L"备份 Daste 数据库":L"Daste backup database";ofn.Flags=OFN_EXPLORER|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
   if(!runLocalFilePicker(ofn,true))return false;
   auto created=CreateFileW(destination,GENERIC_READ|GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
   if(created==INVALID_HANDLE_VALUE){dk_native::prompt(hwnd,L"Backup requires a new file. Existing files were not replaced.",L"Daste",MB_OK|MB_ICONWARNING);return false;}
   CloseHandle(created);
   auto name=dk::sync::host::hostUtf8(destination);const bool ok=name&&backend_->engineCompatibility().backupNativeHistory(*name);
   dk_native::prompt(hwnd,ok?(chinese?L"数据库快照已保存。通过“合并历史/恢复备份”可恢复条目，不覆盖当前数据库。":L"Snapshot saved. Use Merge history / restore backup to recover entries without replacing current history."):(chinese?L"备份失败，原数据库未修改。":L"Backup failed; source unchanged."),L"Daste",MB_OK|(ok?MB_ICONINFORMATION:MB_ICONWARNING));return ok;
  }catch(...){return false;}
 }
 bool importLocalPreferences(HWND hwnd)noexcept{
  try{
   if(!persistentSync_||!backend_||dk_native::busy||bufferClipboard_.ready()||bufferCopy_!=BufferCopyPhase::idle)return false;
   const bool chinese=backend_->settings().integer(u"DasteLanguage",1)==1;
   // Explicitly choose the installed configuration or a portable file.
   const auto sourceChoice=dk_native::prompt(hwnd,chinese?L"选择旧版设置来源。\n是：已安装版本（注册表）；否：便携版设置文件；取消：返回。":L"Choose legacy preferences source.\nYes: installed version (registry); No: portable settings file; Cancel: return.",L"Daste",MB_YESNOCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION);
   if(sourceChoice!=IDYES&&sourceChoice!=IDNO)return false;
   struct RegistryHandle{HKEY key=nullptr;~RegistryHandle(){if(key)RegCloseKey(key);}} registry;
   wchar_t path[32768]{};
   if(sourceChoice==IDYES){
    const auto installed=dk_native::prompt(hwnd,chinese?L"选择已安装的旧版。\n是：Daste；否：Ditto；取消：返回。":L"Choose installed legacy version.\nYes: Daste; No: Ditto; Cancel: return.",L"Daste",MB_YESNOCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION);
    if(installed!=IDYES&&installed!=IDNO)return false;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,installed==IDYES?L"Software\\Daste":L"Software\\Ditto",0,KEY_QUERY_VALUE,&registry.key)!=ERROR_SUCCESS){
     dk_native::prompt(hwnd,chinese?L"未找到所选版本的注册表设置。":L"Selected legacy registry settings were not found.",L"Daste",MB_OK|MB_ICONINFORMATION);return false;
    }
   }else{
   OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=hwnd;
   dialog.lpstrFile=path;dialog.nMaxFile=32768;dialog.lpstrFilter=L"Daste / Ditto settings (*.Settings;*.ini)\0*.Settings;*.ini\0\0";
   dialog.lpstrTitle=chinese?L"导入 Daste 设置":L"Daste import preferences";
   dialog.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY;
   if(!runLocalFilePicker(dialog,false))return false;
   const auto attr=GetFileAttributesW(path);
   if(attr==INVALID_FILE_ATTRIBUTES||(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return false;
   WIN32_FILE_ATTRIBUTE_DATA file{};if(!GetFileAttributesExW(path,GetFileExInfoStandard,&file)||file.nFileSizeHigh||file.nFileSizeLow>2u*1024u*1024u)return false;
   }
   const auto choice=dk_native::prompt(hwnd,chinese?L"导入缺失的外观、粘贴偏好及快捷键？\n是：包含快捷键（重启后注册）；否：仅外观和粘贴；取消：不导入。\n已有设置不覆盖，不迁移授权、数据库路径、密码、同步及自动清理设置。源文件不修改。\n旧内容过滤规则和按应用设置的按键不会导入，请在启用捕获前重新配置。":L"Import missing appearance, paste preferences and hotkeys?\nYes: include hotkeys (registered on restart); No: appearance and paste only; Cancel: no import.\nExisting values are preserved. Consent, paths, credentials, sync and automatic retention are excluded. Source file stays unchanged.\nRecreate content exclusions and per-app keys before enabling capture. They are not imported.",L"Daste",MB_YESNOCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION);
   if(choice!=IDYES&&choice!=IDNO)return false;
   dk::sync::win::HistoryFile target(dk::win32::standalonePath());if(!dk::win32::standaloneIdentity(target))return false;
   dk::NativeSettingsStore prefs(target.path());dk::NativeSettingsStore::PreferencesReport report;
   if(registry.key)report=dk::win32::importLegacyRegistryPreferences(prefs,registry.key,choice==IDYES);
   else{
   std::vector<wchar_t> section(1048576);
   DWORD n=GetPrivateProfileSectionW(L"Daste",section.data(),static_cast<DWORD>(section.size()),path);
   if(!n)n=GetPrivateProfileSectionW(L"Ditto",section.data(),static_cast<DWORD>(section.size()),path);
   if(!n||n>=section.size()-2)return false;
   std::vector<std::pair<std::u16string,std::u16string>> values;
   for(const wchar_t* p=section.data();*p;){
    std::wstring_view line(p);auto eq=line.find(L'=');
    if(eq!=line.npos&&eq)values.emplace_back(std::u16string(line.begin(),line.begin()+eq),std::u16string(line.begin()+eq+1,line.end()));
    p+=line.size()+1;
   }
   report=prefs.importLegacyPreferences(values,choice==IDYES);
   }
   if(!report.committed){dk_native::prompt(hwnd,chinese?L"配置导入失败，未写入任何设置。":L"Preferences import failed; no settings written.",L"Daste",MB_OK|MB_ICONWARNING);return false;}
   auto result=(chinese?std::wstring(L"已导入："):std::wstring(L"Imported: "))+std::to_wstring(report.imported)+(chinese?L"\n保留已有：":L"\nExisting kept: ")+std::to_wstring(report.existing)+(chinese?L"\n无效值：":L"\nInvalid values: ")+std::to_wstring(report.rejected)+(chinese?L"\n配置内快捷键冲突：":L"\nShortcut conflicts in profile: ")+std::to_wstring(report.shortcutConflicts)+(chinese?L"\n请重启 Daste，并在全局快捷键页面检查实际注册状态。":L"\nRestart Daste and check actual registration in Global hotkeys.");
   dk_native::prompt(hwnd,result.c_str(),L"Daste",MB_OK|MB_ICONINFORMATION);return true;
  }catch(...){return false;}
 }
 bool openLocalImport(HWND hwnd)noexcept override{
  try{
   if(!persistentSync_||!backend_||dk_native::busy||bufferClipboard_.ready()||bufferCopy_!=BufferCopyPhase::idle||importTask_.valid()||dk_native::databaseTaskGate.occupied())return false;
   const bool chinese=backend_->settings().integer(u"DasteLanguage",1)==1;
   wchar_t path[32768]{};OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=hwnd;ofn.lpstrFile=path;ofn.nMaxFile=32768;ofn.lpstrFilter=L"Clipboard history or native backup (*.db)\0*.db\0All files\0*.*\0";ofn.lpstrTitle=chinese?L"恢复 Daste 历史":L"Daste restore history";ofn.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
   if(!runLocalFilePicker(ofn,false))return false;
   if(dk_native::prompt(hwnd,chinese?L"合并旧版历史或原生备份到当前数据库？源文件只读，现有条目不会被覆盖。不会恢复同步授权或旧设置。保留条目快捷键，已有冲突会显示在全局快捷键页面。可能保留重复条目。":L"Merge legacy history or native backup into the active profile? Source is read-only; existing entries are not overwritten. Sync authorization and old settings are not restored. Record shortcuts are retained; conflicts appear in Global hotkeys. Duplicate content may be retained.",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)return false;
   const auto destination=dk::win32::standalonePath();const std::wstring source=path;
   resumeCapture_=backend_->captureControl().requested();backend_->captureControl().setRequested(false);dk_native::busy=true;importOwner_=hwnd;
   if(!SetTimer(owner_,importTimer,100,nullptr)){backend_->captureControl().setRequested(resumeCapture_);dk_native::busy=false;return false;}
   try{importTask_=std::async(std::launch::async,[source,destination]{
    dk::sync::win::HistoryFile original(source),target(destination);if(!original||!target||original.identity()==target.identity()||!dk::win32::standaloneIdentity(target))return dk::NativeHistoryStore::ImportReport{};
    dk::NativeHistoryStore store(target.path(),false);try{dk::NativeHistoryStore native(original.path(),false,true);return store.mergeNativeSnapshot(original.path(),original.identity());}catch(...){return store.importDitto(original.path(),original.identity());}
   });}catch(...){KillTimer(owner_,importTimer);backend_->captureControl().setRequested(resumeCapture_);dk_native::busy=false;return false;}
   return true;
  }catch(...){return false;}
 }
 bool open(dk::IApplicationBackend& backend)override{
  if(backend_||instance_)return false;
  backend_=&backend;
  if(persistentSync_){backend.settings().setInteger(u"DasteNativeSessionCopies",0);backend.settings().setInteger(u"DasteNativeSessionPastes",0);if(backend.settings().integer(u"DasteNativeUpdateOrderOnCopy",-1)<0)backend.settings().setInteger(u"DasteNativeUpdateOrderOnCopy",1);}
  if(!dk::panel::bindHost(*this)){backend_=nullptr;return false;}
#ifdef DASTE_NATIVE_BACKEND_ONLY
  dk_native::refreshCaptureFeedback();
#endif
  WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=ownerProc;cls.lpszClassName=L"Daste.NativePanel.Owner.1";
  if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
  owner_=CreateWindowExW(WS_EX_TOOLWINDOW,cls.lpszClassName,L"Daste native host",WS_OVERLAPPED,0,0,1,1,nullptr,nullptr,cls.hInstance,nullptr);
  if(!owner_)return false;
  remember(GetForegroundWindow());instance_=this;
  foreground_=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,foregroundEvent,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
  if(persistentSync_){
   SetTimer(owner_,iphoneTimer,500,nullptr);
   (void)NotifyIpInterfaceChange(AF_UNSPEC,ipInterfaceChanged,this,FALSE,&netChangeHandle_);
  }
  return true;
 }
 bool deleteAllUnprotectedHistory(HWND hwnd)noexcept{
  try{
   if(!persistentSync_||!backend_||dk_native::busy||bufferClipboard_.ready()||bufferCopy_!=BufferCopyPhase::idle)return false;
   const bool chinese=backend_->settings().integer(u"DasteLanguage",1)==1;
   if(dk_native::prompt(hwnd,chinese?L"永久删除全部未收藏且未置顶的历史条目？收藏、置顶及看板分组将保留。":L"Permanently delete all non-favorite, unpinned clipboard entries? Favorites, pinned clips, and pinboards are retained.",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)return false;
   const auto removed=backend_->engineCompatibility().deleteUnprotectedNativeHistory();
   dk::historyCommitted();
   const auto msg=(chinese?std::wstring(L"已删除未保护条目："):std::wstring(L"Unprotected entries removed: "))+std::to_wstring(removed);
   dk_native::prompt(hwnd,msg.c_str(),L"Daste",MB_OK|MB_ICONINFORMATION);
   return true;
  }catch(...){return false;}
 }
 HMENU buildTrayMenu(bool chinese,bool capturing){
   HMENU popup=CreatePopupMenu();if(!popup)return nullptr;
   // The icon is a code point of the Windows icon font, passed as item data.
   using Menu=dk::NativeMenu;
   auto add=[&](UINT id,const wchar_t* zh,const wchar_t* en,wchar_t icon,ULONG_PTR flags=0,UINT state=0){
    AppendMenuW(popup,MF_STRING|state,id,chinese?zh:en);
    MENUITEMINFOW info{sizeof(info)};info.fMask=MIIM_DATA;info.dwItemData=Menu::ownIcon|flags|icon;SetMenuItemInfoW(popup,id,FALSE,&info);
   };
   auto separator=[&]{AppendMenuW(popup,MF_SEPARATOR,0,nullptr);};
   add(1,L"打开剪贴板历史",L"Open clipboard history",0xE81C);
   add(2,L"设置",L"Settings",0xE713);
   add(4,L"全局快捷键",L"Global hotkeys",0xE765);
   separator();
   add(5,L"剪贴板捕获",L"Clipboard capture",0,0,capturing?MF_CHECKED:0); // check mark or nothing
   add(11,L"保存当前剪贴板",L"Save current clipboard",0xE74E);
   if(persistentSync_){
    add(14,L"新建条目…",L"New clip...",0xE710);
    add(15,L"导入条目文件…",L"Import clip file...",0xE8B5);
    separator(); // sync group, present only with it
    add(8,L"设备同步",L"Device synchronization",0xE895);
    add(18,L"iPhone 同步",L"iPhone sync",0xE8EA);
    add(20,L"安卓同步",L"Android sync",0xE8EA);
    add(17,L"AI 连接 (MCP)",L"AI connection (MCP)",0xE99A);
   }
   separator();
   add(9,L"检查更新",L"Check for updates",0xE896);
   add(10,L"关于 Daste",L"About Daste",0xE946);
   separator();
   add(3,L"退出 Daste",L"Exit Daste",0xE7E8);
   return popup;
 }
 void addAndroidStatus(HMENU popup,bool chinese){
  using P=dk::win32::AndroidSyncPhase;
  const auto phase=android_->snapshot().phase;
  const wchar_t* suffix=L"";bool reconnect=true;
  switch(phase){
  case P::connected:suffix=chinese?L" · 已连接":L" · Connected";reconnect=false;break;
  case P::phoneAway:suffix=chinese?L" · 未发现手机":L" · Away";break;
  case P::unreachable:suffix=chinese?L" · 连接受阻":L" · Unreachable";break;
  case P::pairAgain:case P::wrongPhone:suffix=chinese?L" · 需重新连接手机":L" · Connect again";break;
  case P::helperFailed:suffix=chinese?L" · 手机端没启动":L" · Not started";break;
  case P::refused:suffix=chinese?L" · 无线调试已关":L" · Wireless debugging off";break;
  default:reconnect=false;
  }
  if(suffix[0]){
   std::wstring label=std::wstring(chinese?L"安卓同步":L"Android sync")+suffix;
   MENUITEMINFOW info{sizeof(info)};info.fMask=MIIM_STRING;info.dwTypeData=label.data();SetMenuItemInfoW(popup,20,FALSE,&info);
  }
  if(!reconnect)return;
  for(int i=0,count=GetMenuItemCount(popup);i<count;++i)if(GetMenuItemID(popup,i)==20){
   if(InsertMenuW(popup,static_cast<UINT>(i+1),MF_BYPOSITION|MF_STRING,21,chinese?L"立即重连安卓手机":L"Reconnect Android now")){
    MENUITEMINFOW info{sizeof(info)};info.fMask=MIIM_DATA;info.dwItemData=dk::NativeMenu::ownIcon|0xE72C;SetMenuItemInfoW(popup,21,FALSE,&info);
   }
   break;
  }
 }
 HMENU buildTrayMenu(){
  const bool chinese=backend_->settings().integer(u"DasteLanguage",1)==1;
  const bool capturing=backend_->captureControl().requested();
  HMENU popup=buildTrayMenu(chinese,capturing);
  if(popup&&persistentSync_&&androidSyncEnabled())addAndroidStatus(popup,chinese);
  if(!popup||!persistentSync_||!iphone_||!iphoneSyncEnabled())return popup;
  const auto snap=iphone_->snapshot();
  using P=dk::win32::IPhoneSyncPhase;
  const bool briefBlip=everLiveConnected_&&(snap.phase==P::discovering||snap.phase==P::connecting||snap.phase==P::backoff)&&(GetTickCount64()-lastLiveConnectedAtMs_<3000ULL);
  const wchar_t* suffix=L"";
  bool showReconnect=false;
  if(snap.phase==P::connected||briefBlip)suffix=chinese?L" · 已连接":L" · Connected";
  else if(snap.phase==P::ddiMissing){suffix=chinese?L" · 需准备 DDI":L" · DDI needed";showReconnect=true;}
  else if(snap.phase==P::phoneAway){suffix=chinese?L" · 未发现手机":L" · Away";showReconnect=true;}
  else if(snap.phase==P::endpointUnreachable){suffix=chinese?L" · 连接受阻":L" · Unreachable";showReconnect=true;}
  else if(snap.phase==P::identityMismatch){suffix=chinese?L" · 身份校验失败":L" · Mismatch";}
  if(suffix[0]){
   std::wstring label=std::wstring(chinese?L"iPhone 同步":L"iPhone sync")+suffix;
   MENUITEMINFOW mii{sizeof(mii)};mii.fMask=MIIM_STRING;mii.dwTypeData=label.data();
   SetMenuItemInfoW(popup,18,FALSE,&mii);
  }
  if(showReconnect){
   const int cnt=GetMenuItemCount(popup);
   int pos=-1;
   for(int idx=0;idx<cnt;++idx){if(GetMenuItemID(popup,idx)==18){pos=idx+1;break;}}
   if(pos>=0&&InsertMenuW(popup,static_cast<UINT>(pos),MF_BYPOSITION|MF_STRING,19,chinese?L"立即重连 iPhone":L"Reconnect iPhone now")){
    MENUITEMINFOW info{sizeof(info)};info.fMask=MIIM_DATA;info.dwItemData=dk::NativeMenu::ownIcon|0xE72C;SetMenuItemInfoW(popup,19,FALSE,&info);
   }
  }
  return popup;
 }
 bool trayMenuSelfTest(){
  struct Entry{UINT id;const wchar_t* zh;const wchar_t* en;};
  constexpr UINT syncGroup=~0u; // a separator that belongs to the sync entries
  const Entry expected[]={{1,L"打开剪贴板历史",L"Open clipboard history"},{2,L"设置",L"Settings"},{4,L"全局快捷键",L"Global hotkeys"},{0,nullptr,nullptr},{5,L"剪贴板捕获",L"Clipboard capture"},{11,L"保存当前剪贴板",L"Save current clipboard"},{14,L"新建条目…",L"New clip..."},{15,L"导入条目文件…",L"Import clip file..."},{syncGroup,nullptr,nullptr},{8,L"设备同步",L"Device synchronization"},{18,L"iPhone 同步",L"iPhone sync"},{20,L"安卓同步",L"Android sync"},{17,L"AI 连接 (MCP)",L"AI connection (MCP)"},{0,nullptr,nullptr},{9,L"检查更新",L"Check for updates"},{10,L"关于 Daste",L"About Daste"},{0,nullptr,nullptr},{3,L"退出 Daste",L"Exit Daste"}};
  for(bool chinese:{false,true})for(bool capturing:{false,true}){
   auto menu=buildTrayMenu(chinese,capturing);if(!menu)return false;
   bool good=true;int position=0;
   for(const auto& item:expected){
    if(!persistentSync_&&((item.id>=6&&item.id<=8)||(item.id>=12&&item.id<=21)||item.id==syncGroup))continue;
    MENUITEMINFOW info{sizeof(info)};wchar_t label[128]{};
    info.fMask=MIIM_ID|MIIM_FTYPE|MIIM_STATE|MIIM_STRING;info.dwTypeData=label;info.cch=128;
    if(!GetMenuItemInfoW(menu,position++,TRUE,&info)){good=false;break;}
    if(!item.id||item.id==syncGroup){good=good&&bool(info.fType&MFT_SEPARATOR);continue;}
    good=good&&info.wID==item.id&&!(info.fType&MFT_SEPARATOR)&&!(info.fState&(MFS_DISABLED|MFS_GRAYED))&&bool(info.fState&MFS_CHECKED)==(item.id==5&&capturing)&&wcscmp(label,chinese?item.zh:item.en)==0;
   }
   good=good&&GetMenuItemCount(menu)==position;DestroyMenu(menu);if(!good)return false;
  }
  return true;
 }
 bool openSettingsPage(int page){
  if(!dk_native::showSettings(owner_)||!dk_native::panel||dk_native::busy||!dk_native::settingsOpen)return false;
  dk_native::goSettingsPage(dk_native::panel,page);return true;
 }
 // While a dialog of the tray or the panel is open, commands would be ignored
 // or stack a second dialog. Bring the open one forward instead.
 bool surfaceOpenDialog(){
  for(HWND base:{owner_,dk_native::panel}){
   if(!base||!IsWindow(base)||IsWindowEnabled(base))continue;
   HWND top=GetLastActivePopup(base);
   if(top&&top!=base&&IsWindowVisible(top)){SetForegroundWindow(top);MessageBeep(MB_OK);return true;}
  }
  return false;
 }
 void dispatchTrayCommand(UINT cmd){
  if(!owner_||!backend_)return;
  // Observability only: record the command selected by the real popup.
  if(++trayDispatchSerial_==0)++trayDispatchSerial_;
  if(cmd)SetPropW(owner_,L"Daste.TrayLastCommand",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(cmd)));else RemovePropW(owner_,L"Daste.TrayLastCommand");
  RemovePropW(owner_,L"Daste.FileDialogStage");RemovePropW(owner_,L"Daste.FileDialogError");RemovePropW(owner_,L"Daste.TrayActionResult");
  SetPropW(owner_,L"Daste.TrayDispatchSerial",reinterpret_cast<HANDLE>(trayDispatchSerial_));
  auto actionResult=[&](bool ok){SetPropW(owner_,L"Daste.TrayActionResult",reinterpret_cast<HANDLE>(INT_PTR(ok?1:2)));};
  const bool chinese=backend_->settings().integer(u"DasteLanguage",1)==1;
  if(!persistentSync_&&(cmd==6||cmd==7||cmd==8||(cmd>=12&&cmd<=21)))return;
  if(cmd&&surfaceOpenDialog())return;
   if(cmd==1)dk_native::show(owner_,false);else if(cmd==2)dk_native::showSettings(owner_);else if(cmd==3){if(!dk_native::busy){dk::diagnostics::line("tray_exit_requested");PostQuitMessage(0);}}
   else if(cmd==4)openSettingsPage(dk_native::shortcutsPage);
   else if(cmd==5)dk_native::toggleCapture(owner_);
   else if(cmd==11){if(!manualSave_||!manualSave_(manualSaveContext_))dk_native::prompt(owner_,chinese?L"当前剪贴板保存请求未能提交。":L"Could not queue the current clipboard save.",L"Daste",MB_OK|MB_ICONWARNING); }
   else if(cmd==14)actionResult(dk_native::createNewClipDialog(owner_));
   else if(cmd==15)actionResult(dk_native::importClipFileDialog(owner_));
   else if(cmd==8)openSettingsPage(dk_native::syncPage);
   else if(cmd==17)openSettingsPage(dk_native::mcpPage);
   else if(cmd==18)openSettingsPage(dk_native::iphoneSyncPage);
   else if(cmd==19){if(iphone_)iphone_->requestReconnectNow();}
   else if(cmd==20)openSettingsPage(dk_native::androidSyncPage);
   else if(cmd==21){if(android_)android_->reconnectNow();}
   else if(cmd==9){
    // Open the update page itself: the check reports its result there. Back leads to System.
    if(openSettingsPage(dk_native::systemPage)){dk_native::updateCenter(dk_native::panel);dk_native::requestRemoteUi(dk_native::panel,true);}
   }
   else if(cmd==10){
    const bool zh=backend_->settings().integer(u"DasteLanguage",1)==1;
    auto about=L"Daste Alpha "+std::to_wstring(dk::programVersion)+L"\n\n%LOCALAPPDATA%\\Daste\\Diagnostics\n\n";
    about+=zh?L"打开本地诊断目录？\n分享前请检查文件。崩溃转储可能包含敏感信息。":L"Open the local diagnostics folder?\nReview files before sharing. Crash dumps may contain sensitive data.";
    if(dk_native::prompt(owner_,about.c_str(),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONINFORMATION)==IDYES){
     const auto dir=std::filesystem::path(dk::diagnostics::dumpPath).parent_path();
     if(dk::diagnostics::logFile==INVALID_HANDLE_VALUE||!dk::diagnostics::ordinaryDirectory(dir.parent_path())||
        !dk::diagnostics::ordinaryDirectory(dir)||reinterpret_cast<INT_PTR>(ShellExecuteW(owner_,L"open",dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
      dk_native::prompt(owner_,zh?L"无法打开本地诊断目录。":L"Could not open the local diagnostics folder.",L"Daste",MB_OK|MB_ICONWARNING);
    }
   }
 }
 // The installed self-test calls the exact same dispatch as the tracked
 // popup; no test-only command messages or access to the real profile.
 bool trayCommandSelfTest(){
  if(!owner_||!backend_||persistentSync_)return false;
  dispatchTrayCommand(1);if(!dk_native::panel||!IsWindow(dk_native::panel))return false;
  dispatchTrayCommand(2);if(!dk_native::settingsOpen)return false;
  // Persistent-only actions must be no-ops in the disposable review host.
  const auto page=dk_native::settingsPage;
  for(UINT cmd:{8u,14u,15u,18u,19u})dispatchTrayCommand(cmd);
  return dk_native::settingsOpen&&dk_native::settingsPage==page&&!importTask_.valid();
 }
 void activate(bool menu)noexcept override{
  if(!owner_||!backend_)return;
  try{
   if(!menu){dk_native::show(owner_,true);return;}
   HMENU popup=buildTrayMenu();if(!popup)return;
   const bool chinese=backend_->settings().integer(u"DasteLanguage",1)==1;
   POINT pt{};GetCursorPos(&pt);SetForegroundWindow(owner_);UINT cmd=0;bool shown=false;
   const auto appearance=backend_->settings().integer(u"DasteAppearance",0);
   const bool dark=appearance==2||(appearance==0&&darkSystem());
   const bool material=backend_->settings().integer(u"DasteAcrylic",1)!=0;
   const int mode=backend_->settings().integer(u"DasteMaterialMode",3),opacity=static_cast<int>(dk::panel::PanelProfile::GetThemedLong(L"DasteAcrylicTint",dark,12));
   HIGHCONTRASTW hc{sizeof(hc)};BOOL screenReader=FALSE;
   const bool accessible=(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON))||(SystemParametersInfoW(SPI_GETSCREENREADER,0,&screenReader,0)&&screenReader);
   if(!accessible&&!dk_native::activeMenu){
    try{dk_native::loadPersistentGlassParameters(dark);dk::display::chooseRenderDevice(backend_->settings().integer(u"DasteRenderDevice",0)==1);const auto& style=dk_native::uiStyle;dk::NativeMenu menu;
     if(menu.prepare(owner_,popup,dark?style.dark:style.light,chinese,style.menuFont,style.menuRow,style.menuRadius,style.menuHighlightRadius,material,dark,mode,opacity,dk::panel::PanelProfile::GetProfileLong(L"DasteHdrPreference",1)!=0,static_cast<int>(backend_->settings().integer(u"DasteUiScale",100)))){dk_native::activeMenu=&menu;shown=menu.trackTray(owner_,pt.x,pt.y,cmd);dk_native::activeMenu=nullptr;}
    }catch(...){dk_native::activeMenu=nullptr;}
   }
   if(!shown){dk::NativeMenu::recordSystemFallback();cmd=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,owner_,nullptr);}
   DestroyMenu(popup);PostMessageW(owner_,WM_NULL,0,0);
   dispatchTrayCommand(cmd);
  }catch(...){dk_native::prompt(owner_,L"Native panel operation failed.",L"Daste",MB_OK|MB_ICONWARNING);}
 }
 void close()noexcept override{
  if(netChangeHandle_){CancelMibChangeNotify2(netChangeHandle_);netChangeHandle_=nullptr;}
  if(owner_){KillTimer(owner_,quickTimer);KillTimer(owner_,importTimer);KillTimer(owner_,iphoneTimer);}quickId_=0;
  if(owner_)KillTimer(owner_,copyTimer);
  iphone_=nullptr;android_=nullptr;phones_=nullptr;
  // Shutdown cannot prove an outstanding copy/cut was committed. Preserve
  // the current selection clipboard instead of discarding a possible cut.
  if(bufferClipboard_.ready()&&bufferCopy_==BufferCopyPhase::idle)bufferClipboard_.restore(owner_);finishBufferRestore();
  if(importTask_.valid()){try{importTask_.wait();(void)importTask_.get();}catch(...){}dk_native::busy=false;}
  if(foreground_){UnhookWinEvent(foreground_);foreground_=nullptr;}if(instance_==this)instance_=nullptr;
  if(backend_){try{dk_native::shutdownSyncService();dk_native::close();}catch(...){}dk::panel::unbindHost(*this);}
  if(owner_){DestroyWindow(owner_);owner_=nullptr;}backend_=nullptr;syncInitialized_=false;lastRoot_=lastFocus_=nullptr;
 }
 dk::IApplicationBackend& backend()noexcept override{return *backend_;}
 void resolvePasteTarget(HWND& root,HWND& child,DWORD)noexcept override{
  if(external(root)){remember(root);if(!child||GetAncestor(child,GA_ROOT)!=root)child=lastFocus_;return;}
  DWORD pid=0;
  if(external(lastRoot_)&&GetWindowThreadProcessId(lastRoot_,&pid)==lastTid_&&pid==lastPid_&&IsWindow(lastRoot_)){root=lastRoot_;child=IsWindow(lastFocus_)&&GetAncestor(lastFocus_,GA_ROOT)==lastRoot_?lastFocus_:lastRoot_;}
  else root=child=nullptr;
 }
 void notifyHistoryDeleted(std::int64_t)noexcept override{if(backend_)backend_->shortcuts().refreshHistory();}
 bool darkSystem()noexcept override{
  DWORD value=1,bytes=sizeof(value);return RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&value,&bytes)==ERROR_SUCCESS&&value==0;
 }
 HICON windowIcon()noexcept override{auto icon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(101));return icon?icon:LoadIconW(nullptr,IDI_APPLICATION);}
 HICON ownedBrandIcon()noexcept override{return CopyIcon(windowIcon());}
 void discardException()noexcept override{}
 void stopHotkeys()noexcept override{} // Win32NativeAppHost owns shell shutdown.
 bool hotkeyBound()noexcept override{try{return backend_->shortcuts().binding({}).report.bound();}catch(...){return false;}}
 bool hotkeyRegistered()noexcept override{try{return backend_->shortcuts().binding({}).report.state==dk::ShortcutState::registered;}catch(...){return false;}}
 DWORD hotkeyError()noexcept override{try{return backend_->shortcuts().binding({}).report.nativeError;}catch(...){return 0;}}
};
std::wstring chooseSource(){
 std::wstring path(32768,L'\0');OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.lpstrFile=path.data();ofn.nMaxFile=static_cast<DWORD>(path.size());
 ofn.lpstrFilter=L"Daste history (*.db)\0*.db\0All files\0*.*\0";ofn.lpstrTitle=L"Select the original Daste or Ditto history database";ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
 if(!GetOpenFileNameW(&ofn))return {};path.resize(wcslen(path.c_str()));return path;
}
int warning(const wchar_t* text){
 char brief[96]{};if(text)WideCharToMultiByte(CP_UTF8,0,text,static_cast<int>((std::min<std::size_t>)(wcslen(text),40)),brief,sizeof(brief)-1,nullptr,nullptr);
 dk::diagnostics::warn("application_warning","text=%s",brief);MessageBoxW(nullptr,text,L"Daste",MB_OK|MB_ICONWARNING);return 1;}
// Never wait for acknowledgement here. A second copy in another folder
// remains visible to the incumbent's competing-host scan while it is alive.
// A session-local, asynchronous OS notice does not keep the rejected PID up.
int rejectCompetingLaunch()noexcept{
 dk::diagnostics::line("launch_blocked_by_host");
 wchar_t title[]=L"Daste";
 wchar_t english[]=L"Daste could not start. Close other Daste or Ditto instances first.";
 wchar_t chinese[]=L"Daste 未启动。请先退出其他 Daste 或 Ditto 实例。";
 auto* text=PRIMARYLANGID(GetUserDefaultUILanguage())==LANG_CHINESE?chinese:english;
 DWORD response=0;
 if(!WTSSendMessageW(WTS_CURRENT_SERVER_HANDLE,WTS_CURRENT_SESSION,title,sizeof(title)-sizeof(wchar_t),
    text,static_cast<DWORD>(wcslen(text)*sizeof(wchar_t)),MB_OK|MB_ICONINFORMATION,2,&response,FALSE)){
  dk::diagnostics::line("launch_notice_failed",GetLastError());
  MessageBeep(MB_ICONINFORMATION);
 }
 return 1;
}
int showIPhoneProbe(bool pair=false){
 using dk::win32::IPhoneProbeResult;
 if(pair&&MessageBoxW(nullptr,L"通过 USB 授权这台 iPhone 给 Daste？请解锁手机并确认你发起的配对提示。",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return 0;
 const auto result=std::async(std::launch::async,pair?dk::win32::pairIPhoneOverUsb:dk::win32::probeIPhoneOverUsb).get();
 switch(result){
 case IPhoneProbeResult::sdkUnavailable:return warning(L"本机 USB/TLS 安全协议栈初始化失败。请检查系统环境后重试。");
 case IPhoneProbeResult::appleServiceUnavailable:return warning(L"无法连接本机 Apple 设备连接服务。请检查 Apple Devices 和 USB 驱动。");
 case IPhoneProbeResult::noUsbDevice:return warning(L"未发现 USB 连接的 Apple 移动设备。请连接数据线并解锁手机。");
 case IPhoneProbeResult::multipleUsbDevices:return warning(L"检测到多台 USB Apple 移动设备。请只保留要诊断的设备。");
 case IPhoneProbeResult::missingTrust:return warning(L"Apple 连接服务未提供 USB 信任记录。请解锁 iPhone，并在 Apple Devices 中完成信任后重试。");
 case IPhoneProbeResult::usbTunnelUnavailable:return warning(L"无法打开 iPhone 的 USB CoreDevice 会话。请检查解锁状态、USB 信任、iOS 版本和开发者模式。");
 case IPhoneProbeResult::ddiRequired:return warning(L"USB CoreDevice 已连接，但尚未挂载 iOS 开发者镜像（DDI），剪贴板服务不可用。");
 case IPhoneProbeResult::pasteboardUnavailable:return warning(L"USB CoreDevice 已连接，但设备尚未公布剪贴板服务。请检查开发者模式和开发者服务准备状态。");
 case IPhoneProbeResult::pasteboardAvailable:
  MessageBoxW(nullptr,L"USB CoreDevice 已连接，设备已公布剪贴板服务。",L"Daste",MB_OK|MB_ICONINFORMATION);
  return 0;
 case IPhoneProbeResult::remotePairingAlreadySaved:return warning(L"Daste 已有一条 iPhone 配对记录。此操作不会替换当前记录。");
 case IPhoneProbeResult::remotePairingFailed:return warning(L"USB 远程配对未完成。请检查开发者模式，并在解锁的 iPhone 上确认配对。");
 case IPhoneProbeResult::remotePairingSaveFailed:return warning(L"无法保存当前 Windows 用户的 iPhone 配对记录。");
 case IPhoneProbeResult::remotePairingSaved:
  MessageBoxW(nullptr,L"iPhone USB 配对已完成，配对记录已加密保存。",L"Daste",MB_OK|MB_ICONINFORMATION);
  return 0;
 }
 return 1;
}
int showIPhoneDiscovery(){
 using dk::win32::IPhoneDiscoveryResult;
 const auto result=std::async(std::launch::async,dk::win32::discoverPairedIPhoneOnLan).get();
 switch(result){
 case IPhoneDiscoveryResult::missingPairing:return warning(L"找不到可读取的 iPhone 无线发现密钥。请先运行 --iphone-pair-usb。");
 case IPhoneDiscoveryResult::noLocalNetwork:return warning(L"没有可用的本地 Wi-Fi 或以太网发现接口。");
 case IPhoneDiscoveryResult::noMatch:return warning(L"未找到与 USB 配对记录匹配的无线广播。请确认 iPhone 和电脑处于同一局域网，并解锁 iPhone。");
 case IPhoneDiscoveryResult::candidateFound:
  MessageBoxW(nullptr,L"找到与 USB 配对记录匹配的无线广播。需要完成连接级身份验证，才能同步剪贴板。",L"Daste",MB_OK|MB_ICONINFORMATION);
  return 0;
 }
 return 1;
}
int showIPhoneWifiVerify(std::wstring_view endpointW={}){
 std::string endpoint;
 if(!endpointW.empty()){
  for(wchar_t ch:endpointW){
   if(ch<=32||ch>126)return warning(L"iPhone 地址格式无效，请提供 IPv4 或 IPv6:port。");
   endpoint.push_back(static_cast<char>(ch));
  }
 }
 using dk::win32::IPhoneWifiVerifyResult;
 const auto result=std::async(std::launch::async,[&]{return dk::win32::verifyIPhoneOverWifi(endpoint);}).get();
 switch(result){
 case IPhoneWifiVerifyResult::missingPairing:return warning(L"找不到 iPhone 配对记录。请先通过 USB 运行 --iphone-pair-usb。");
 case IPhoneWifiVerifyResult::legacyPairingNeedsRepair:return warning(L"检测到旧版配对记录（缺少设备 Ed25519 公钥，无法验证无线对端身份）。请先运行 --iphone-forget，再用 USB 数据线运行 --iphone-pair-usb 重新配对。");
 case IPhoneWifiVerifyResult::noEndpoint:return warning(L"未找到可连接的 iPhone 无线地址。请确认手机和电脑在同一局域网，或通过 --iphone-wifi-verify <ip> 指定地址。");
 case IPhoneWifiVerifyResult::tcpConnectFailed:return warning(L"无法连接到 iPhone 无线配对端口。请确认手机未处于隔离网络且在同一局域网内。");
 case IPhoneWifiVerifyResult::deviceIdentityMismatch:return warning(L"无线对端身份校验失败：对端签名或设备标识与 USB 配对记录不一致，已拒绝连接。");
 case IPhoneWifiVerifyResult::tunnelFailed:return warning(L"已通过身份校验，但 TLS-PSK 加密隧道或 CoreDevice 数据通道建立失败。");
 case IPhoneWifiVerifyResult::rsdFailed:return warning(L"加密隧道已建立，但 RSD 服务发现失败。");
 case IPhoneWifiVerifyResult::ddiRequired:return warning(L"CoreDevice 加密隧道已连接，但设备尚未挂载开发者镜像（DDI），无法启用剪贴板服务。");
 case IPhoneWifiVerifyResult::pasteboardUnavailable:return warning(L"CoreDevice 隧道已验证，但手机未公布剪贴板或通知代理服务，请解锁 iPhone 后重试。");
 case IPhoneWifiVerifyResult::verified:
  MessageBoxW(nullptr,L"iPhone 无线身份校验、TLS-PSK 加密隧道及 Pasteboard 服务验证全部通过。",L"Daste",MB_OK|MB_ICONINFORMATION);
  return 0;
 }
 return 1;
}
int showIPhoneDdiInstall(std::wstring_view endpointW={}){
 std::string endpoint;
 if(!endpointW.empty()){
  for(wchar_t ch:endpointW){
   if(ch<=32||ch>126)return warning(L"iPhone 地址格式无效，请提供 IPv4 或 IPv6:port。");
   endpoint.push_back(static_cast<char>(ch));
  }
 }
 const bool cached=dk::sync::apple::isCryptexDdiCacheValid(dk::sync::apple::defaultCryptexDdiCacheDir());
 if(!cached){
  const int ans=MessageBoxW(nullptr,L"需要准备 iOS 开发者镜像（DDI）以启用无线剪贴板服务。\n\n将从 GitHub（doronz88/DeveloperDiskImage）下载固定版本的 Cryptex1 DDI 并通过内置 SHA-256 校验，随后连接 Apple 签名服务器（gs.apple.com）为当前设备签名并安装。\n\n是否允许下载并安装？",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION);
  if(ans!=IDYES)return 0;
 }
 using dk::win32::IPhoneDdiInstallResult;
 const auto result=std::async(std::launch::async,[&]{
  return dk::win32::installIPhoneDdiOverWifi(endpoint,true);
 }).get();
 switch(result){
 case IPhoneDdiInstallResult::missingPairing:return warning(L"找不到 iPhone 配对记录。请先通过 USB 运行 --iphone-pair-usb。");
 case IPhoneDdiInstallResult::legacyPairingNeedsRepair:return warning(L"检测到旧版配对记录。请先运行 --iphone-forget，再用 USB 数据线重新配对。");
 case IPhoneDdiInstallResult::noEndpoint:return warning(L"未找到可连接的 iPhone 无线地址。请确认手机和电脑在同一局域网，或手动指定地址。");
 case IPhoneDdiInstallResult::tcpConnectFailed:return warning(L"无法连接到 iPhone 无线配对端口。请确认处于同一局域网且未被隔离。");
 case IPhoneDdiInstallResult::deviceIdentityMismatch:return warning(L"无线对端身份校验失败，已拒绝连接。");
 case IPhoneDdiInstallResult::tunnelFailed:
 case IPhoneDdiInstallResult::rsdFailed:return warning(L"建立 CoreDevice 加密隧道或 RSD 会话失败，请解锁 iPhone 后重试。");
 case IPhoneDdiInstallResult::alreadyInstalled:
  MessageBoxW(nullptr,L"iPhone 已挂载开发者镜像（CoreDevice 服务就绪）。",L"Daste",MB_OK|MB_ICONINFORMATION);
  return 0;
 case IPhoneDdiInstallResult::hashMismatch:return warning(L"下载的开发者镜像 SHA-256 校验不匹配，已中止安装。");
 case IPhoneDdiInstallResult::downloadRequired:
 case IPhoneDdiInstallResult::downloadFailed:return warning(L"无法下载 iOS 开发者镜像，请检查网络连接后重试。");
 case IPhoneDdiInstallResult::tssNetworkFailed:return warning(L"无法连接 Apple 签名服务器（gs.apple.com）。请检查网络或代理设置。");
 case IPhoneDdiInstallResult::tssRejected:return warning(L"Apple 签名服务器拒绝签发该设备的个性化票据。");
 case IPhoneDdiInstallResult::cryptexdUnavailable:return warning(L"设备未公布 cryptexd 安装服务，请确认 iOS 17.4+ 且已解锁 iPhone。");
 case IPhoneDdiInstallResult::badManifest:
 case IPhoneDdiInstallResult::installFailed:return warning(L"向 iPhone 安装开发者镜像失败，请保持手机解锁并在同一 Wi-Fi 下重试。");
 case IPhoneDdiInstallResult::cancelled:return 0;
 case IPhoneDdiInstallResult::installed:
  MessageBoxW(nullptr,L"开发者镜像（DDI）已成功签名并安装到 iPhone，现可进行无线剪贴板同步。",L"Daste",MB_OK|MB_ICONINFORMATION);
  return 0;
 }
 return 1;
}
int launchStandalone(const std::wstring& path,dk::sync::AutoCapturePolicy raw,bool explicitPolicy,bool namedCapture=false,bool skipConsentPrompt=false,dk::app::McpLaunch diagnosticsMode=dk::app::McpLaunch::restricted,bool iphoneSync=false,const dk::sync::AutoCapturePolicy& iphoneApps={L"*",{},false},const std::string& iphoneEndpoint={},bool autoStartMcpHttp=false){
 if(path.empty())return warning(L"Native local profile location unavailable.");
 dk::win32::WindowsIPhoneClipboard iphone;
 dk::win32::WindowsAndroidClipboard android;
 dk::PhoneTextSinks phones(iphone,android);
 dk::ILocalTextSyncSink* sink=&phones;
 auto run=[&](NativePanelFrontend& ui,dk::app::Win32NativeAppHost& host){
  ui.setAutoStartMcpHttp(autoStartMcpHttp);
  if(!ui.startPersistedIPhoneSync(iphoneSync,iphoneApps,iphoneEndpoint)&&iphoneSync)
   return warning(L"iPhone 原生无线同步无法启动：请先完成 USB 配对（设置 > iPhone 同步），并检查是否指定了有效地址。");
  ui.startPersistedAndroidSync();
  ui.activate(false);
  const int rc=host.run(diagnosticsMode);
  iphone.stop();
  android.stop();
  if(rc)warning(L"Daste stopped unexpectedly. See %LOCALAPPDATA%\\Daste\\Diagnostics for the reason.");
  return rc;
 };
 const auto attr=GetFileAttributesW(path.c_str());
 const bool exists=attr!=INVALID_FILE_ATTRIBUTES;
 if(!exists&&GetLastError()!=ERROR_FILE_NOT_FOUND&&GetLastError()!=ERROR_PATH_NOT_FOUND)return warning(L"Could not inspect native history location.");
 if(exists){
  dk::sync::win::HistoryFile file(path);
  if(!dk::win32::standaloneIdentity(file))return warning(L"Existing history is not an initialized standalone profile. It was not overwritten.");
  if(!explicitPolicy)if(auto saved=dk::win32::loadStandalonePolicy(file)){
   // Alpha 167 default was a restrictive trial policy. Ask once before expanding local capture.
   dk::NativeSettingsStore settings(file.path());
   if(saved->allowed==L"notepad.exe;explorer.exe"&&saved->excluded.empty()&&!saved->images&&settings.integer(u"DasteLocalCaptureUpgrade168",0)==0){
    const int answer=MessageBoxW(nullptr,L"Alpha 167 默认只捕获记事本和资源管理器。是否修复为所有普通应用的本地剪贴板历史（包括图片、文件、富文本）？同步授权不会改变。\n\nEnable local clipboard history for all ordinary apps? Sync permissions remain unchanged.",L"Daste",MB_YESNO|MB_ICONQUESTION);
    if(answer==IDYES){raw={L"*",{},true};explicitPolicy=true;namedCapture=true;}
    else settings.setInteger(u"DasteLocalCaptureUpgrade168",1);
   }
   if(!explicitPolicy){
   NativePanelFrontend ui(true);ui.bindPhoneSync(&iphone,&android,&phones);dk::app::Win32NativeAppHost host({},path,ui,ui.windowIcon(),dk::sync::windowsStandaloneCapturePolicy(*saved),dk::win32::loadStandaloneNamedConsent(file,*saved),sink,&phones.includePrivacy());
   if(!host.startStandalone(*saved,false,false))return warning(L"Saved native profile could not start. No compatibility host was launched.");
   return run(ui,host);
   }
  }
 }
 if(!dk::sync::standalonePolicyValid(raw)||!dk::sync::localPolicyHasSources(dk::sync::windowsStandaloneCapturePolicy(raw)))return warning(L"Invalid capture application list.");
 if(namedCapture&&!raw.images)return warning(L"Extended local formats require explicit image/rich data consent.");
 const auto prompt=std::wstring(L"Start Daste with its independent native database?\n\nHistory: ")+path+L"\nLocal capture applications: "+(raw.allowed==L"*"?std::wstring(L"All ordinary applications / 所有普通应用"):raw.allowed)+(raw.images?L"\nImages enabled":L"\nText only")+(namedCapture?L"\nExtended local formats enabled. Only eligible portable formats can sync; other data stays local.":L"")+L"\n\nThis does not import, replace or open a Ditto database. Remember this capture policy, including the selected local format mode, for future launches?";
 if(!skipConsentPrompt&&MessageBoxW(nullptr,prompt.c_str(),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)return 0;
 if(!exists&&!dk::win32::createStandaloneProfile(path))return warning(L"Could not create a new native profile; existing files were not overwritten.");
 NativePanelFrontend ui(true);ui.bindPhoneSync(&iphone,&android,&phones);dk::app::Win32NativeAppHost host({},path,ui,ui.windowIcon(),dk::sync::windowsStandaloneCapturePolicy(raw),namedCapture,sink,&phones.includePrivacy());
 if(!host.startStandalone(raw,true,true))return warning(L"Native host failed to start or persist its policy.");
 return run(ui,host);
}
// Import into a fresh independent profile, never into the active legacy file
// or an existing native profile. Only a fully committed and checked import
// receives the physical standalone identity used by normal startup.
dk::NativeHistoryStore::ImportReport importStandalone(const std::wstring& source,const std::wstring& destination)noexcept{
 try{
  dk::win32::NativeHostLease lease;
  if(!lease||dk::win32::otherClipboardHostRunning()||destination.empty())return {};
  dk::sync::win::HistoryFile original(source);
  if(!original)return {};
  auto slash=destination.find_last_of(L"\\/");
  if(slash==destination.npos)return {};
  const auto dir=destination.substr(0,slash);
  if(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return {};
  const auto attr=GetFileAttributesW(dir.c_str());
  if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY)||(attr&FILE_ATTRIBUTE_REPARSE_POINT))return {};
  HANDLE created=CreateFileW(destination.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(created==INVALID_HANDLE_VALUE)return {};
  CloseHandle(created);
  dk::sync::win::HistoryFile target(destination);
  if(!target||target.identity()==original.identity())return {};
  dk::NativeHistoryStore store(target.path());
  const auto report=store.importDitto(original.path());
  if(!report.committed||store.count()!=report.records)return {};
  sqlite3* raw=nullptr;
  const auto rc=sqlite3_open_v2(target.path().c_str(),&raw,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);
  dk::sync::win::HistoryDb verify(raw,sqlite3_close);
  if(rc!=SQLITE_OK)return {};
  auto check=dk::sqlite_write::prepare(raw,"PRAGMA quick_check");
  if(sqlite3_step(check.get())!=SQLITE_ROW)return {};
  const auto* value=sqlite3_column_text(check.get(),0);
  if(!value||std::string_view(reinterpret_cast<const char*>(value))!="ok"||sqlite3_step(check.get())!=SQLITE_DONE)return {};
  check.reset();verify.reset();
  dk::NativeSettingsStore settings(target.path());
  const auto& id=target.identity();
  if(!settings.setText(u"DasteStandaloneIdentityV1",std::u16string(id.begin(),id.end()))||!dk::win32::standaloneIdentity(target))return {};
  return report;
 }catch(...){return {};} // retain incomplete destination; it cannot auto-start
}
int migrateStandalone(const std::wstring& source,dk::sync::AutoCapturePolicy policy){
 const auto destination=dk::win32::standalonePath();
 if(destination.empty()||source.empty())return warning(L"Source or native profile location unavailable.");
 if(!dk::sync::standalonePolicyValid(policy)||!dk::sync::localPolicyHasSources(dk::sync::windowsStandaloneCapturePolicy(policy)))return warning(L"Invalid capture application list.");
 const auto question=std::wstring(L"Import a read-only snapshot into a new independent Daste profile?\n\nSource: ")+source+L"\nDestination: "+destination+
  L"\n\nThe original database is retained. Existing destinations are never overwritten. Unknown formats are archived but may not paste. Legacy settings and pairing are not transferred. Record shortcuts are retained with their original scope; conflicts are shown in Global hotkeys. If import fails, an incomplete destination may remain for inspection.";
 if(MessageBoxW(nullptr,question.c_str(),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)return 0;
 const auto report=importStandalone(source,destination);
 if(!report.committed)return warning(L"Import failed or destination already exists. The original is unchanged; do not delete any existing native history without a backup.");
 auto summary=std::wstring(L"Imported records: ")+std::to_wstring(report.records)+L"\nRaw formats: "+std::to_wstring(report.formats)+L"\nFormats pending deletion in Ditto (excluded): "+std::to_wstring(report.pendingDeleteFormats)+L"\nUnknown format names: "+std::to_wstring(report.unsupported)+
  L"\n\nThe original history remains available. To return to it, close the native host and start the previous Daste. Native changes are not merged back. Use --fresh to reopen this profile if a previously remembered review takes precedence.";
 MessageBoxW(nullptr,summary.c_str(),L"Daste",MB_OK|MB_ICONINFORMATION);
 return launchStandalone(destination,policy,true,policy.images);
}
// The updater runs the new version's self test right after setup, on the user's
// desktop. It uses a throw-away profile, so its panel ignored the saved theme and
// flashed up light before the real start in dark. DWM still composes cloaked
// windows, so every check runs as before; only nothing reaches the screen.
class CloakThreadWindows{
 HHOOK hook_=nullptr;
 static LRESULT CALLBACK proc(int code,WPARAM wp,LPARAM lp){
  if(code==HC_ACTION){
   const auto* m=reinterpret_cast<const CWPSTRUCT*>(lp);
   if(m->message==WM_CREATE&&!(GetWindowLongPtrW(m->hwnd,GWL_STYLE)&WS_CHILD)){const BOOL on=TRUE;DwmSetWindowAttribute(m->hwnd,DWMWA_CLOAK,&on,sizeof(on));}
  }
  return CallNextHookEx(nullptr,code,wp,lp);
 }
public:
 CloakThreadWindows():hook_(SetWindowsHookExW(WH_CALLWNDPROC,proc,nullptr,GetCurrentThreadId())){dk::FirstFrame::keepHidden=hook_!=nullptr;}
 ~CloakThreadWindows(){if(hook_)UnhookWindowsHookEx(hook_);dk::FirstFrame::keepHidden=false;}
 CloakThreadWindows(const CloakThreadWindows&)=delete;CloakThreadWindows& operator=(const CloakThreadWindows&)=delete;
};
int selfTest(bool acrylic=false){
 const CloakThreadWindows cloak;
 // No production registry writes, no user history, no clipboard writes. The randomly
 // named allowed executable does not exist; actual capture admission denies
 // the ambient clipboard. Exercise the installed real frontend and host.
 namespace fs=std::filesystem;
 wchar_t temp[MAX_PATH]{},name[MAX_PATH]{};
 if(!GetTempPathW(MAX_PATH,temp)||!GetTempFileNameW(temp,L"dst",0,name))return 10;
 if(!DeleteFileW(name)||!CreateDirectoryW(name,nullptr))return 11;
 struct Cleanup{std::wstring path;~Cleanup(){std::error_code error;fs::remove_all(path,error);}} cleanup{name};
 // Scope the smoke-test host lease to its disposable profile so the installed
 // instance can keep running during local Release verification.
 if(!dk::win32::setCustomProfileDirectory(name))return 11;
 dk::win32::setIsolatedHostScope(true);
 const auto path=std::wstring(name)+L"\\History.db";
 if(!dk::win32::createStandaloneProfile(path)||dk::win32::createStandaloneProfile(path))return 12;
 dk::sync::AutoCapturePolicy policy{L"daste-smoke-"+fs::path(name).filename().wstring()+L".exe",{},false};
 if(!dk::sync::autoPolicyValid(policy))return 13;
 {
  dk::sync::win::HistoryFile file(path);if(!dk::win32::standaloneIdentity(file))return 14;
  dk::NativeSettingsStore settings(file.path());
  if(!settings.setInteger(u"DasteUiAutoUpdate",0)||!settings.setInteger(u"DasteAnimations",0)||!settings.setInteger(u"DasteAcrylic",acrylic?1:0)||!settings.setInteger(u"DasteMaterialMode",3)||!settings.setInteger(u"DasteSystemAcrylicTint",12)||!settings.setInteger(u"DasteSystemAcrylicLuminosity",65))return 15;
  // Real read-only registry adapter regression using a unique volatile
  // fixture key, never Software\Daste or Software\Ditto. Delete only the
  // key created by this test, including on failure.
  {
   const auto fixtureKey=std::wstring(L"Software\\Daste-CI-Preferences-")+fs::path(name).filename().wstring()+L"-"+std::to_wstring(GetCurrentProcessId());
   HKEY writable=nullptr;DWORD disposition=0;
   if(RegCreateKeyExW(HKEY_CURRENT_USER,fixtureKey.c_str(),0,nullptr,REG_OPTION_VOLATILE,KEY_SET_VALUE|KEY_QUERY_VALUE,nullptr,&writable,&disposition)!=ERROR_SUCCESS)return 45;
   struct CleanupKey{HKEY key;std::wstring path;bool owned;~CleanupKey(){RegCloseKey(key);if(owned)RegDeleteKeyW(HKEY_CURRENT_USER,path.c_str());}} fixture{writable,fixtureKey,disposition==REG_CREATED_NEW_KEY};
   if(!fixture.owned)return 45;
   auto number=[&](const wchar_t* key,DWORD v){return RegSetValueExW(writable,key,0,REG_DWORD,reinterpret_cast<const BYTE*>(&v),sizeof(v))==ERROR_SUCCESS;};
   const wchar_t sep[]=L" [LF] ";
   if(!number(L"RestoreClipboardDelay",850)||!number(L"DittoHotKey",704)||!number(L"DasteMaterialMode",6)||!number(L"DasteNativeExpireEnabled",1)||RegSetValueExW(writable,L"MultiPasteSeparator",0,REG_SZ,reinterpret_cast<const BYTE*>(sep),sizeof(sep))!=ERROR_SUCCESS)return 46;
   HKEY readOnly=nullptr;if(RegOpenKeyExW(HKEY_CURRENT_USER,fixtureKey.c_str(),0,KEY_QUERY_VALUE,&readOnly)!=ERROR_SUCCESS)return 47;
   auto report=dk::win32::importLegacyRegistryPreferences(settings,readOnly,false);RegCloseKey(readOnly);
   if(!report.committed||report.imported!=2||report.existing!=1||settings.integer(u"DasteNativeRestoreClipboardDelay",0)!=850||settings.text(u"DasteNativeMultiPasteSeparator",u"")!=u" [LF] "||settings.integer(u"DasteMaterialMode",0)!=3||settings.integer(u"DastePrimaryHotkey",-1)!=-1||settings.integer(u"DasteNativeExpireEnabled",-1)!=-1)return 48;
   if(dk::win32::legacyPreferenceValue(writable,u"RestoreClipboardDelay")!=std::optional<std::u16string>(u"850"))return 49;
  }
  dk::NativeHistoryStore store(file.path(),false);
  dk::ClipboardPayload a,b;
  if(a.add(dk::ClipboardFormatId::unicodeText,{65,0,0,0})!=dk::ClipboardPayloadStatus::ok||b.add(dk::ClipboardFormatId::unicodeText,{66,0,0,0})!=dk::ClipboardPayloadStatus::ok)return 16;
  if(store.saveLocal({a,"win32:fixture.exe",1000}).status!=dk::LocalSaveStatus::inserted||store.saveLocal({b,"win32:fixture.exe",2000}).status!=dk::LocalSaveStatus::inserted)return 17;
  dk::NativeHistoryRepository repository(file.path());
  auto records=repository.query({"",0,20});if(records.records.size()!=2)return 18;
  dk::HistoryMutationRequest pin;pin.kind=dk::HistoryMutationKind::pin;pin.ids={records.records.front().id};pin.enabled=true;
  if(!repository.mutate(pin).committed())return 19;
 }
 {
  NativePanelFrontend ui;dk::app::Win32NativeAppHost host({},path,ui,ui.windowIcon(),dk::sync::windowsStandaloneCapturePolicy(policy));
  if(!host.startStandalone(policy,true,true))return 20;
  ui.activate(false);
  const auto deadline=GetTickCount64()+15000;bool shown=false;
  while(GetTickCount64()<deadline){
   MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){if(msg.message==WM_QUIT)return 21;TranslateMessage(&msg);DispatchMessageW(&msg);}
   if(dk_native::panel&&IsWindow(dk_native::panel)&&dk_native::historyReady&&dk_native::panelRowCount()==2&&dk_native::panelPinnedCount()==1){
    const auto matBackend=reinterpret_cast<INT_PTR>(GetPropW(dk_native::panel,L"Daste.MaterialBackend"));
    const auto acrBackend=reinterpret_cast<INT_PTR>(GetPropW(dk_native::panel,L"Daste.AcrylicBackend"));
    const auto backdropState=reinterpret_cast<UINT_PTR>(GetPropW(dk_native::panel,L"Daste.BackdropState"));
    const auto tintApplied=reinterpret_cast<INT_PTR>(GetPropW(dk_native::panel,L"Daste.AcrylicTintApplied"));
    const auto lumApplied=reinterpret_cast<INT_PTR>(GetPropW(dk_native::panel,L"Daste.AcrylicLuminosityApplied"));
    const bool validBackend=(matBackend==2&&acrBackend==4)||(matBackend==1&&acrBackend==2);
    if(!acrylic||(validBackend&&backdropState==1&&tintApplied==13&&lumApplied==66&&GetPropW(dk_native::panel,L"Daste.AcrylicRuntimePath")==nullptr)){shown=true;break;}
   }
   MsgWaitForMultipleObjects(0,nullptr,FALSE,50,QS_ALLINPUT);
  }
  if(!shown)return 22;
  if(!ui.trayMenuSelfTest()||!ui.trayCommandSelfTest())return 42;
  {
   HMENU root=CreatePopupMenu(),child=CreatePopupMenu(),grand=CreatePopupMenu();
   if(!root||!child||!grand){if(root)DestroyMenu(root);if(child)DestroyMenu(child);if(grand)DestroyMenu(grand);return 50;}
   AppendMenuW(grand,MF_STRING,7401,L"Leaf");
   AppendMenuW(child,MF_POPUP,reinterpret_cast<UINT_PTR>(grand),L"More");
   AppendMenuW(root,MF_STRING,1,L"First");
   AppendMenuW(root,MF_POPUP,reinterpret_cast<UINT_PTR>(child),L"Transform");
   RECT bounds{};GetWindowRect(dk_native::panel,&bounds);
   dk::NativeMenu menu;bool ok=false;
   if(menu.prepare(dk_native::panel,root,dk_native::palette,false,13,32,6,4,false,dk_native::darkAppearance,3,77,false,static_cast<int>(dk::panel::PanelProfile::GetProfileLong(L"DasteUiScale",100)))){
    dk_native::busy=true;dk_native::activeMenu=&menu;
    ok=menu.hierarchySelfTest(dk_native::panel,bounds.left+30,bounds.top+30,7401);
    dk_native::activeMenu=nullptr;dk_native::busy=false;
   }
   DestroyMenu(root);if(!ok)return 50;
  }
  {
   // Real native message dialog and control dispatch; HDR is attempted only
   // if the actual monitor allows it. The timer closes the isolated fixture.
   auto timer=SetTimer(nullptr,0,250,[](HWND,UINT,UINT_PTR, DWORD){
    EnumThreadWindows(GetCurrentThreadId(),[](HWND dialog,LPARAM)->BOOL{
     wchar_t cls[32]{},title[64]{};GetClassNameW(dialog,cls,32);GetWindowTextW(dialog,title,64);
     if(lstrcmpiW(cls,L"#32770")!=0||lstrcmpW(title,L"Daste self-test")!=0)return TRUE;
     if(auto button=GetDlgItem(dialog,IDYES)){SendMessageW(button,BM_CLICK,0,0);}
     else PostMessageW(dialog,WM_CLOSE,0,0);
     return FALSE;
    },0);
   });
   if(!timer)return 54;
   dk_native::busy=true;
   const auto answer=dk::nativePrompt(dk_native::panel,L"Isolated native dialog fixture.",L"Daste self-test",MB_YESNO|MB_DEFBUTTON2,L"Yes",L"No",L"OK",L"Cancel",dk_native::palette,dk_native::darkAppearance,false,8,true);
   KillTimer(nullptr,timer);dk_native::busy=false;
   if(answer!=IDYES)return 54;
  }
   // Verify persistent-only entries without binding another UI or opening
   // the real standalone profile: menu construction is pure Win32.
   {NativePanelFrontend standaloneMenu(true);if(!standaloneMenu.trayMenuSelfTest())return 44;}
  // Real Explorer restart remains a separate desktop acceptance gate.
  wchar_t ci[16]{};if(GetEnvironmentVariableW(L"GITHUB_ACTIONS",ci,16)&&wcscmp(ci,L"true")==0&&!host.trayRecoverySelfTest())return 43;
  // Exercise every supported native settings value and toggle in both languages without
  // calling the compatibility option facade or changing the real profile.
  {
   const auto previous=dk_native::settingsPage;
   const auto previousLang=dk_native::language;
   try{
    for(int lang:{0,1}){
     dk_native::language=lang;
     for(int page=0;page<dk_native::settingsPageCount();++page){
      dk_native::settingsPage=page;
      for(int i=0;i<dk_native::settingCount();++i){
       const auto* name=dk_native::settingName(i);
       if(!name||!name[0])return 40;
       const auto val=dk_native::settingValue(i);
       if(val.empty()||val==L"尚未移植"||val==L"Not yet ported")return 40;
       bool on=false;
       if(page>=dk_native::syncPage)(void)dk_native::syncToggle(i,on);
       else if(page>=dk_native::capturePage)(void)dk_native::advancedToggle(i,on);
      }
     }
    }
   }catch(...){dk_native::settingsPage=previous;dk_native::language=previousLang;return 41;}
   dk_native::settingsPage=previous;dk_native::language=previousLang;
  }
  if(!host.stop()||dk_native::panel||dk::win32::nativeHostPresent())return 23;
 }
 {
  dk::sync::win::HistoryFile file(path);auto saved=dk::win32::loadStandalonePolicy(file);if(!saved||saved->allowed!=policy.allowed)return 24;
  dk::NativeHistoryStore store(file.path(),false,true);if(store.count()!=2)return 25;
 }
 // Restart the same physical profile without a new consent prompt.
 {NativePanelFrontend ui;dk::app::Win32NativeAppHost host({},path,ui,ui.windowIcon(),dk::sync::windowsStandaloneCapturePolicy(policy));if(!host.startStandalone(policy,false,false)||!host.stop())return 26;}
 // Real independent migration: legacy snapshot, original preserved,
 // no overwrite, unknown raw format retained and malformed import denied.
 const auto legacy=std::wstring(name)+L"\\legacy.db";
 const auto migrated=std::wstring(name)+L"\\migrated.db";
 {
  const auto utf8=fs::path(legacy).u8string();
  sqlite3* raw=nullptr;
  const auto rc=sqlite3_open_v2(reinterpret_cast<const char*>(utf8.c_str()),&raw,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,nullptr);
  dk::sync::win::HistoryDb db(raw,sqlite3_close);
  if(rc!=SQLITE_OK||sqlite3_exec(raw,
   "CREATE TABLE Main(lID INTEGER PRIMARY KEY,mText TEXT,lDate INTEGER,bIsGroup INTEGER,lParentID INTEGER,lDontAutoDelete INTEGER,clipOrder REAL,clipGroupOrder REAL,stickyClipOrder REAL,stickyClipGroupOrder REAL,CRC INTEGER);"
   "CREATE TABLE Data(lID INTEGER PRIMARY KEY,lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB);"
   "INSERT INTO Main VALUES(7,'A',1,0,0,123,1,0,4,-2147483647,0);"
   "INSERT INTO Data VALUES(1,7,'CF_UNICODETEXT',X'41000000'),(2,7,'CustomVendorFormat',X'00FF0102');",
   nullptr,nullptr,nullptr)!=SQLITE_OK)return 27;
 }
 const auto imported=importStandalone(legacy,migrated);
 if(!imported.committed||imported.records!=1||imported.formats!=2||imported.unsupported!=1||importStandalone(legacy,migrated).committed)return 28;
 {
  dk::sync::win::HistoryFile file(migrated);
  if(!dk::win32::standaloneIdentity(file))return 29;
  dk::NativeHistoryStore store(file.path(),false,true);
  if(store.count()!=1)return 30;
  dk::sync::win::HistoryFile original(legacy);
  sqlite3* raw=nullptr;
  const auto rc=sqlite3_open_v2(original.path().c_str(),&raw,SQLITE_OPEN_READWRITE,nullptr);
  dk::sync::win::HistoryDb db(raw,sqlite3_close);
  if(rc!=SQLITE_OK)return 31;
  auto q=dk::sqlite_write::prepare(raw,"SELECT count(*) FROM Data WHERE lParentID=7");
  if(sqlite3_step(q.get())!=SQLITE_ROW||sqlite3_column_int(q.get(),0)!=2)return 32;
  q.reset();
  if(sqlite3_exec(raw,"INSERT INTO Data VALUES(3,999,'CF_UNICODETEXT',X'41000000')",nullptr,nullptr,nullptr)!=SQLITE_OK)return 33;
 }
 // Rich capture approval must survive restart only for this exact policy.
 {
  dk::sync::win::HistoryFile file(path);
  auto extended=policy;extended.images=true;
  if(dk::win32::loadStandaloneNamedConsent(file,extended))return 35;
  if(!dk::win32::saveStandalonePolicy(file,extended)||!dk::win32::saveStandaloneNamedConsent(file,extended,true)||!dk::win32::loadStandaloneNamedConsent(file,extended))return 36;
  auto changed=extended;changed.allowed+=L";other-fixture.exe";
  if(dk::win32::loadStandaloneNamedConsent(file,changed))return 37;
  NativePanelFrontend ui;dk::app::Win32NativeAppHost host({},path,ui,ui.windowIcon(),dk::sync::windowsStandaloneCapturePolicy(extended),true);
  if(!host.startStandalone(extended,false,false)||!host.stop())return 38;
  if(!dk::win32::saveStandaloneNamedConsent(file,extended,false)||dk::win32::loadStandaloneNamedConsent(file,extended))return 39;
 }
 const auto failed=std::wstring(name)+L"\\failed.db";
 if(importStandalone(legacy,failed).committed||dk::win32::standaloneIdentity(dk::sync::win::HistoryFile(failed)))return 34;
 return 0;
}
}
static void cleanupResolvedUpdates()noexcept{
 try{
  wchar_t exe[32768]{},sys[32768]{};
  const DWORD n=GetModuleFileNameW(nullptr,exe,32768);
  const UINT s=GetSystemDirectoryW(sys,32768);
  if(!n||n>=32768||!s||s>=32768)return;
  const auto root=std::filesystem::path(exe).parent_path();
  if(!std::filesystem::exists(root/L"Daste-version.txt"))return;
  bool found=false;std::error_code ec;
  for(std::filesystem::directory_iterator it(root,ec),end;!ec&&it!=end;it.increment(ec))if(it->path().filename().wstring().rfind(L".daste-update-",0)==0){found=true;break;}
  if(!found)return;
  const auto script=root/L"DasteUpdate.ps1";const DWORD a=GetFileAttributesW(script.c_str());
  if(a==INVALID_FILE_ATTRIBUTES||(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return;
  const auto powershell=std::filesystem::path(sys)/L"WindowsPowerShell/v1.0/powershell.exe";
  std::wstring cmd=L"\""+powershell.wstring()+L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \""+script.wstring()+L"\" -CleanupResolved";
  STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
  if(CreateProcessW(powershell.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,root.c_str(),&si,&pi)){CloseHandle(pi.hThread);CloseHandle(pi.hProcess);}
 }catch(...){}
}
// Every thread started after diagnostics are ready keeps 32 KiB in reserve
// for exception dispatch, so a worker stack overflow still reaches the
// unhandled filter (Windows otherwise leaves very little after the guard).
extern "C" void NTAPI dasteThreadAttach(PVOID,DWORD reason,PVOID){
 if(reason==DLL_THREAD_ATTACH&&dk::diagnostics::logFile!=INVALID_HANDLE_VALUE){ULONG reserve=32*1024;SetThreadStackGuarantee(&reserve);}
}
#if defined(_MSC_VER)
#pragma comment(linker,"/INCLUDE:_tls_used")
#pragma comment(linker,"/INCLUDE:dasteThreadAttachCallback")
#pragma const_seg(".CRT$XLD")
extern "C" const PIMAGE_TLS_CALLBACK dasteThreadAttachCallback=dasteThreadAttach;
#pragma const_seg()
#else
extern "C" __attribute__((section(".CRT$XLD"),used)) const PIMAGE_TLS_CALLBACK dasteThreadAttachCallback=dasteThreadAttach;
#endif
// Unbounded recursion for the stack-overflow fixture only.
volatile int diagnosticDepthLimit=0x7fffffff;
#if defined(_MSC_VER)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
int diagnosticRecurse(volatile char* parent,int depth){
 // Each frame's buffer is passed down, so no compiler can fold this into a loop.
 volatile char frame[4096];frame[0]=static_cast<char>(depth);frame[sizeof(frame)-1]=parent?parent[0]:0;
 if(depth>=diagnosticDepthLimit)return frame[0];
 const int below=diagnosticRecurse(frame,depth+1);
 return below+frame[sizeof(frame)-1];
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
 int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);if(!argv)return 1;
 struct Guard{LPWSTR* argv;~Guard(){LocalFree(argv);}} args{argv};
 // No GUI, diagnostics files, profile initialization, host lease or updater
 // is allowed on the stateless broker path (even for invalid combinations).
 const auto mcpExit=dk::win32::tryMcpStdio(argc,argv);if(mcpExit>=0)return mcpExit;
 dk::diagnostics::Session diagnosticSession;
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 try{
  const auto diagnosticMode=argc==3?std::wstring_view(argv[1]):std::wstring_view{};
  if(diagnosticMode==L"--diagnostics-crash-test"||diagnosticMode==L"--diagnostics-worker-test"||diagnosticMode==L"--diagnostics-cpp-test"||
     diagnosticMode==L"--diagnostics-thread-cpp-test"||diagnosticMode==L"--diagnostics-abort-test"||diagnosticMode==L"--diagnostics-stack-test"){
   wchar_t allowed[8]{};if(GetEnvironmentVariableW(L"DASTE_DIAGNOSTICS_TEST",allowed,8)!=1||allowed[0]!=L'1')return 51;
   SetErrorMode(SEM_NOGPFAULTERRORBOX|SEM_FAILCRITICALERRORS);
   if(!dk::diagnostics::initialize(argv[2]))return 52;
   if(diagnosticMode==L"--diagnostics-worker-test"){
    // Simulate the exception code without accessing an invalid address.
    std::thread([]{
     dk::diagnostics::line("diagnostic_worker_started");
     RaiseException(EXCEPTION_ACCESS_VIOLATION,EXCEPTION_NONCONTINUABLE,0,nullptr);
    }).join();
    return 54;
   }
   if(diagnosticMode==L"--diagnostics-cpp-test"){
    try{throw 1;}catch(...){std::terminate();}
   }
   // The failures that used to leave no trace: an exception escaping a
   // worker thread, abort() on a worker, and a worker stack overflow.
   if(diagnosticMode==L"--diagnostics-thread-cpp-test"){
    std::thread([]{dk::diagnostics::line("diagnostic_worker_started");throw std::runtime_error("diagnostic worker exception");}).join();
    return 55;
   }
   if(diagnosticMode==L"--diagnostics-abort-test"){
    std::thread([]{dk::diagnostics::line("diagnostic_worker_started");std::abort();}).join();
    return 56;
   }
   if(diagnosticMode==L"--diagnostics-stack-test"){
    std::thread([]{dk::diagnostics::line("diagnostic_worker_started");diagnosticRecurse(nullptr,1);}).join();
    return 57;
   }
   RaiseException(0xe000da58,EXCEPTION_NONCONTINUABLE,0,nullptr);return 53;
  }
  const bool selfTestArg=(argc==2&&(std::wstring_view(argv[1])==L"--self-test"||std::wstring_view(argv[1])==L"--self-test-acrylic"||std::wstring_view(argv[1])==L"--self-test-materials"));
  const bool verifyMaterialsArg=(argc==2&&(std::wstring_view(argv[1])==L"--self-test-acrylic"||std::wstring_view(argv[1])==L"--self-test-materials"));
  if(!selfTestArg)dk::diagnostics::initialize();
  if(selfTestArg){try{return selfTest(verifyMaterialsArg);}catch(...){return 99;}}
  if(argc==2&&std::wstring_view(argv[1])==L"--iphone-probe")return showIPhoneProbe();
  if(argc==2&&std::wstring_view(argv[1])==L"--iphone-pair-usb")return showIPhoneProbe(true);
  if(argc==2&&std::wstring_view(argv[1])==L"--iphone-discover")return showIPhoneDiscovery();
  if((argc==2||argc==3)&&std::wstring_view(argv[1])==L"--iphone-wifi-verify")
   return showIPhoneWifiVerify(argc==3?std::wstring_view(argv[2]):std::wstring_view{});
  if((argc==2||argc==3)&&std::wstring_view(argv[1])==L"--iphone-install-ddi")
   return showIPhoneDdiInstall(argc==3?std::wstring_view(argv[2]):std::wstring_view{});
  if(argc==2&&std::wstring_view(argv[1])==L"--iphone-forget"){
   if(MessageBoxW(nullptr,L"移除 Daste 保存的 iPhone 配对记录？",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return 0;
   return dk::win32::forgetIPhonePairing()?0:warning(L"无法移除 iPhone 配对记录。请确认没有正在进行的 USB 配对。");
  }
  if(argc==2&&std::wstring_view(argv[1])==L"--forget"){
   // Remove the discovery pointer first; no silent native auto-start remains.
   const auto saved=dk::win32::loadReviewLaunch();
   if(!dk::win32::clearReviewLaunch())return warning(L"Could not clear native startup selection.");
   if(saved){
    try{dk::sync::win::HistoryFile source(saved->source),candidate(saved->source+L".native-trial.db");if(source&&candidate&&source.identity()!=candidate.identity()){
     dk::NativeTrialJournal journal(candidate.path(),source.identity());
     dk::NativeSettingsStore settings(candidate.path());dk::app::NativeStartupSelection(settings).clearReview();
    }}catch(...){}
   }
   MessageBoxW(nullptr,L"Native startup selection cleared. History is retained.",L"Daste",MB_OK);return 0;
  }
  bool isolatedPeer=false,noConsentPrompt=false;
  for(int i=1;i<argc;++i){
   std::wstring_view arg(argv[i]);
   if(arg==L"--profile-dir"){
    if(i+1>=argc||!dk::win32::setCustomProfileDirectory(argv[++i]))
     return warning(L"Invalid --profile-dir: provide an absolute non-reparse directory on a local fixed drive.");
   }else if(arg==L"--isolated-peer"){
    isolatedPeer=true;
   }else if(arg==L"--no-consent-prompt"){
    noConsentPrompt=true;
   }
  }
  if(isolatedPeer){
   if(dk::win32::customProfileDirectory().empty())
    return warning(L"--isolated-peer requires an explicit --profile-dir.");
   dk::win32::setIsolatedHostScope(true);
  }
  if(noConsentPrompt&&dk::win32::customProfileDirectory().empty())
   return warning(L"--no-consent-prompt requires an explicit --profile-dir.");
  if(dk::win32::nativeHostPresent()||(!isolatedPeer&&dk::win32::otherClipboardHostRunning()))return rejectCompetingLaunch();
  if(dk::win32::customProfileDirectory().empty())cleanupResolvedUpdates();
  bool reviewRequested=false,freshRequested=false,explicitPolicy=false,namedCapture=true,exposeDiagnostics=false,startMcpHttp=false;
  if(argc==2&&std::wstring_view(argv[1])==L"--import-dialog"){
   const auto source=chooseSource();if(source.empty())return 0;
   return migrateStandalone(source,{L"*",{},true});
  }
  std::wstring importSource;
  bool iphoneSync=false;
  std::wstring iphoneEndpointW;
  dk::sync::AutoCapturePolicy iphoneApps{L"*",{},false};
  bool iphoneAllow=false;
  dk::sync::AutoCapturePolicy standalone{L"*",{},true};
  for(int i=1;i<argc;++i){
   std::wstring_view arg(argv[i]);
   if(arg==L"--profile-dir"&&i+1<argc){++i;}
   else if(arg==L"--isolated-peer"||arg==L"--no-consent-prompt"){}
   else if(arg==L"--source"&&i+1<argc){reviewRequested=true;++i;}
   else if(arg==L"--import"&&i+1<argc){if(!importSource.empty())return warning(L"Choose one import source.");importSource=argv[++i];if(importSource.empty())return warning(L"Import source is empty.");}
   else if(arg==L"--fresh"){freshRequested=true;}
   else if(arg==L"--mcp-diagnostics"){
    if(exposeDiagnostics&&!startMcpHttp)return warning(L"Specify --mcp-diagnostics only once.");
    exposeDiagnostics=true;
   }
   else if(arg==L"--mcp-http"){
    exposeDiagnostics=true;
    startMcpHttp=true;
   }
   else if(arg==L"--allow"&&i+1<argc){standalone.allowed=argv[++i];explicitPolicy=true;}
   else if(arg==L"--images"){standalone.images=true;explicitPolicy=true;}
   else if(arg==L"--local-formats"){namedCapture=true;explicitPolicy=true;standalone.images=true;}
   else if(arg==L"--basic-formats"){namedCapture=false;standalone.images=false;explicitPolicy=true;}
   else if(arg==L"--iphone-sync"&&!iphoneSync){
    iphoneSync=true;
    if(i+1<argc&&std::wstring_view(argv[i+1]).rfind(L"--",0)!=0){
     iphoneEndpointW=argv[++i];
     if(iphoneEndpointW.empty())return warning(L"iPhone 同步地址不能为空。");
    }
   }
   else if(arg==L"--iphone-allow"&&i+1<argc&&!iphoneAllow){iphoneApps.allowed=argv[++i];iphoneAllow=true;}
   else return warning(L"Usage: Daste [--profile-dir <dir>] [--isolated-peer] [--fresh] [--mcp-diagnostics] [--allow <exe;exe>] [--images] [--local-formats|--basic-formats] [--iphone-sync [<ip[:port]>] [--iphone-allow <exe;exe|*>]], or --iphone-probe, --iphone-pair-usb, --iphone-discover, --iphone-wifi-verify [<ip>], --iphone-install-ddi [<ip>], --iphone-forget, --import <original.db>, --source <original.db>, --forget.");
  }
  if(exposeDiagnostics&&(isolatedPeer||noConsentPrompt||reviewRequested||!importSource.empty()))
   return warning(L"--mcp-diagnostics requires a regular standalone session.");
  const auto iphonePolicy=dk::sync::windowsStandaloneCapturePolicy(iphoneApps);
  if((iphoneAllow&&!iphoneSync)||(iphoneSync&&(reviewRequested||!importSource.empty()||!dk::sync::localPolicyHasSources(iphonePolicy))))
   return warning(L"iPhone sync requires the standalone profile and a valid allowlist (default *).");
  std::string iphoneEndpoint;
  for(wchar_t ch:iphoneEndpointW){
   if(ch<=32||ch>126)return warning(L"iPhone 同步地址包含无效字符。");
   iphoneEndpoint.push_back(static_cast<char>(ch));
  }
  if(iphoneSync&&!iphoneEndpoint.empty()&&!dk::win32::parseIPhoneEndpoint(iphoneEndpoint,49152))
   return warning(L"iPhone 同步地址格式无效，请提供 IPv4 或 IPv6:port。");
  if(!importSource.empty()){
   if(freshRequested||reviewRequested)return warning(L"Choose import, fresh profile or review separately. Enable extended local formats on the next launch.");
   return migrateStandalone(importSource,standalone);
  }
  if(freshRequested&&reviewRequested)return warning(L"Choose fresh native history or an imported review, not both.");
  dk::win32::NativeReviewLaunch launch;bool restored=false;
  if((argc==1||(argc==2&&exposeDiagnostics))&&dk::win32::customProfileDirectory().empty()){
   if(auto saved=dk::win32::loadReviewLaunch()){launch=*saved;restored=true;}
  }
  if(exposeDiagnostics&&restored)return warning(L"MCP diagnostics are not available in a remembered review. Use --fresh for standalone mode.");
  if(!reviewRequested&&!restored){
   const auto mode=isolatedPeer||noConsentPrompt?dk::app::McpLaunch::restricted:
    exposeDiagnostics?dk::app::McpLaunch::commandLine:dk::app::McpLaunch::off;
   return launchStandalone(dk::win32::standalonePath(),standalone,explicitPolicy,namedCapture,noConsentPrompt,mode,iphoneSync,iphoneApps,iphoneEndpoint,startMcpHttp);
  }
  if(!restored){
   launch.allowed=L"notepad.exe;explorer.exe";
   for(int i=1;i<argc;++i){
    std::wstring_view arg(argv[i]);
    if(arg==L"--source"&&i+1<argc)launch.source=argv[++i];
    else if(arg==L"--allow"&&i+1<argc)launch.allowed=argv[++i];
    else if(arg==L"--images")launch.images=true;
    else return warning(L"Usage: Daste [--source <Daste.db>] [--allow <exe;exe>] [--images] or --forget.");
   }
   if(launch.source.empty())launch.source=chooseSource();
   if(launch.source.empty())return 0;
  }
  if(!dk::win32::validReviewLaunch(launch))return warning(L"Invalid native profile or capture allowlist.");
  dk::sync::AutoCapturePolicy raw{launch.allowed,{},launch.images};if(!dk::sync::autoPolicyValid(raw))return warning(L"Invalid capture allowlist.");
  const auto policy=dk::sync::windowsCapturePolicy(raw);
  bool remember=false;
  if(!restored){
   const auto message=std::wstring(L"Start the independent native review using a prepared archive?\nOriginal history is preserved; unsupported formats may not paste. Legacy capture and legacy sync will not run.\n\nSource: ")+launch.source+L"\nNative archive: "+launch.source+L".native-trial.db\n\nAllowed applications: "+launch.allowed+(launch.images?L"\nImages enabled":L"\nText only")+L"\n\nYes: run and remember this exact native profile for future launches.\nNo: run once.\nCancel: do not start.";
   int answer=MessageBoxW(nullptr,message.c_str(),L"Daste",MB_YESNOCANCEL|MB_DEFBUTTON3|MB_ICONWARNING);
   if(answer==IDCANCEL)return 0;if(answer!=IDYES&&answer!=IDNO)return 1;remember=answer==IDYES;
  }
  // Permanent acceptance remains separate: this is a scoped prepared-archive
  // review, never a claim of unsupported-format or physical-device parity.
  dk::BackendTrialGates gates{true,true,true,true,true,true,false};
  NativePanelFrontend ui;
  dk::app::Win32NativeAppHost host(launch.source,launch.source+L".native-trial.db",ui,ui.windowIcon(),policy);
  if(!host.startReview(gates,true,!restored))return warning(L"Native startup denied. Check the prepared archive, source identity, saved policy and other running clipboard hosts. No legacy fallback was started.");
  if(remember&&(!host.rememberReview(gates,true)||!dk::win32::saveReviewLaunch(launch))){host.forgetReview();warning(L"Native profile could not be remembered. This run is not a persisted startup selection.");}
  ui.activate(false);
  const auto result=host.run();
  if(result)warning(L"Native host stopped safely after capture failure or a competing clipboard host was detected.");
  return result;
 }catch(const std::exception& e){dk::diagnostics::error("main_cpp_exception","type=%s what=%.160s",typeid(e).name(),e.what());return warning(L"Native startup failed; original history was not switched or deleted. See %LOCALAPPDATA%\\Daste\\Diagnostics.");
 }catch(...){dk::diagnostics::line("main_cpp_exception");return warning(L"Native startup failed; original history was not switched or deleted. See %LOCALAPPDATA%\\Daste\\Diagnostics.");}
}
