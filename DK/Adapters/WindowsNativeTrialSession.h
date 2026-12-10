#pragma once
#include "WindowsNativeTrialArchive.h"
#include "WindowsHistorySelection.h"
#include "Win32NativeCaptureSession.h"
#include "Win32ClipboardPayloadWriter.h"
#include "../Services/AutoCaptureMailbox.h"
#include "../Services/HistoryCommitted.h"
#include "../Services/Win32NativeTrialCaptureGate.h"
#include "../Sync/WindowsPayloadStore.h"
#include "../Sync/WindowsPayloadProtector.h"
#include <future>
#include <thread>
namespace dk::app {
class NativeTrialSession final:public INativeTrialSession{
 std::shared_ptr<NativeArchiveReadSession> reader_;
 std::wstring widePath_;
 sync::CapturePolicy policy_;
 win32::Win32ClipboardPayloadWriter writer_;
 std::thread capture_;
 std::atomic_bool stop_{false},running_{false};
 bool owns_=false;
 static std::wstring widePath(const std::string& s){
  int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
  if(n<=0)throw std::runtime_error("native path");
  std::wstring out(n,L'\0');if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n)!=n)throw std::runtime_error("native path");return out;
 }
 class Loader final:public IClipboardLoadPort{
  NativeHistoryStore store_;PayloadClipboardLoader loader_;
  ClipboardLoadResult loadValidated(const ClipboardLoadRequest& r)noexcept override{return loader_.load(r);}
 public:
  Loader(const std::string& path,IClipboardPayloadWriter& writer):store_(path,false),loader_(store_,writer){}
 };
public:
 NativeTrialSession(const std::wstring& source,const sync::AutoCapturePolicy& policy)
 :reader_(std::make_shared<NativeArchiveReadSession>(source,true)),widePath_(widePath(reader_->archivePath())),policy_(sync::windowsCapturePolicy(policy)){
  if(policy_.allowed.empty()||!sync::capturePolicyValid(policy_))throw std::invalid_argument("capture allowlist");
 }
 ~NativeTrialSession()override{stopCapture();}
 bool valid()noexcept override{try{reader_->verify();return true;}catch(...){return false;}}
 std::wstring historyPath()const override{return widePath_;}
 std::wstring sidecarPath()const override{return widePath_+L".sync.db";}
 std::shared_ptr<IHistoryReadSession> reader()override{return reader_;}
 std::unique_ptr<IHistoryViewRepository> repository()override{reader_->verify();return std::make_unique<NativeHistoryRepository>(reader_->archivePath(),false,nullptr,false);}
 std::unique_ptr<IClipboardLoadPort> loader()override{reader_->verify();return std::make_unique<Loader>(reader_->archivePath(),writer_);}
 std::optional<HistoryEditRequest> prepareEdit(std::int64_t id,std::u16string_view text,const std::string& rtf,const PreviewSnapshot& revision)override{
  if(!valid()||id<=0||text.empty()||text.size()>32768||rtf.size()>65536||(!rtf.empty()&&!safeTextRtf(rtf)))return {};
  HistoryEditRequest edit;edit.source=id;edit.text=text;edit.rtf=rtf;edit.description=text.substr(0,1024);edit.revision=revision;return edit;
 }
 bool startCapture(bool legacyDisconnected)noexcept override{
  if(!legacyDisconnected||capture_.joinable()||!valid())return false;
  bool expected=false;if(!nativeTrialOwnsCapture.compare_exchange_strong(expected,true))return false;owns_=true;
  try{
   stop_.store(false);std::promise<bool> ready;auto result=ready.get_future();
   capture_=std::thread([this,ready=std::move(ready)]()mutable{
    bool signalled=false;
    try{
     NativeHistoryStore store(reader_->archivePath(),false);
     win32::NativeCaptureSession session(store,policy_,[](void*,std::int64_t)noexcept{dk::historyCommitted();},nullptr,&sync::autoCaptureMailbox.commitPort(),reader_->archivePath());
     const bool started=session.start(true);running_.store(started);ready.set_value(started);signalled=true;
     if(started){
      ULONGLONG lastVerify=GetTickCount64();
      while(!stop_.load()){
       // Periodic revocation check; do not reopen SQLite at 10 Hz.
       if(GetTickCount64()-lastVerify>=1000){if(!valid())break;lastVerify=GetTickCount64();}
       if(!session.pump())break;
       MsgWaitForMultipleObjects(0,nullptr,FALSE,100,QS_ALLINPUT);
      }
      session.stop();
     }
    }catch(...){if(!signalled)try{ready.set_value(false);}catch(...){}}
    running_.store(false);
   });
   if(result.get())return true;
  }catch(...){}
  stopCapture();return false;
 }
 bool capturing()const noexcept override{return running_.load();}
 void stopCapture()noexcept override{
  stop_.store(true);if(capture_.joinable())capture_.join();running_.store(false);
  if(owns_){nativeTrialOwnsCapture.store(false);owns_=false;}
 }
};
// Existing bound sidecar or a newly created ordinary file only. Never adopt
// an unbound pre-existing ledger or rewrite the default Ditto sidecar.
inline bool provisionNativeTrialSync(const std::wstring& history,const std::wstring& sidecar)noexcept{
 using namespace sync::win;
 try{
  if(history.empty()||sidecar!=history+L".sync.db")return false;
  HistoryFile file(history);if(!file)return false;NativeHistoryStore native(file.path(),false,true);
  HANDLE h=CreateFileW(sidecar.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  const bool created=h!=INVALID_HANDLE_VALUE;
  if(created)CloseHandle(h);else if(GetLastError()!=ERROR_FILE_EXISTS&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
  HistoryFile ledger(sidecar);if(!ledger||file.identity()==ledger.identity())return false;
  if(!created){
   sqlite3* raw=nullptr;auto rc=sqlite3_open_v2(ledger.path().c_str(),&raw,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);HistoryDb db(raw,sqlite3_close);
   if(rc!=SQLITE_OK||!matchesTextHistoryBinding(raw,file))return false;
  }
  sync::win::PayloadStore store(sidecar,history);sync::win::WindowsPayloadProtector protector;
  WindowsHistorySelection selection(history,sidecar,sync::HistoryBackendKind::native,protector);
  return selection.ready()&&(created?selection.prepareNativeBinding(store.database()):selection.bind(store.database(),true));
 }catch(...){return false;}
}
}
