#pragma once
#include "Win32LocalNamedClipboardReader.h"
#include "Win32ClipboardCapturePort.h"
#include <cstdio>
namespace dk::win32 {
inline void traceClipboardRestore(const char* stage,DWORD expected=0,long result=0)noexcept{
 wchar_t ci[16]{},hosted[32]{},path[32768]{};
 if(!GetEnvironmentVariableW(L"GITHUB_ACTIONS",ci,16)||wcscmp(ci,L"true")||
    !GetEnvironmentVariableW(L"RUNNER_ENVIRONMENT",hosted,32)||wcscmp(hosted,L"github-hosted"))return;
 auto n=GetEnvironmentVariableW(L"DASTE_CI_RESTORE_TRACE",path,32768);if(!n||n>=32768)return;
 FILE* file=nullptr;if(_wfopen_s(&file,path,L"ab")||!file)return;
 DWORD pid=0;GetWindowThreadProcessId(GetClipboardOwner(),&pid);
 std::fprintf(file,"%s expected=%lu actual=%lu owner=%lu result=%ld\n",stage,static_cast<unsigned long>(expected),static_cast<unsigned long>(GetClipboardSequenceNumber()),static_cast<unsigned long>(pid),result);
 std::fclose(file);
}
// UI-thread-only, bounded, memory-only full-format clipboard snapshot.
// Do not hold a live foreign OLE object as the saved clipboard: after a
// replacement it may be disconnected or unable to render delayed data.
class ClipboardSnapshot final{
 struct Release{void operator()(IDataObject* p)const noexcept{if(p)p->Release();}};
 // Native handles are fully materialized before the clipboard is replaced.
 // Ownership transfers to Windows only after successful SetClipboardData.
 struct NativeMedium{
  CLIPFORMAT format=0;STGMEDIUM medium{};
  ~NativeMedium(){if(medium.tymed)ReleaseStgMedium(&medium);}
  HANDLE handle()const noexcept{
   switch(medium.tymed){
   case TYMED_HGLOBAL:return medium.hGlobal;
   case TYMED_GDI:return medium.hBitmap;
   case TYMED_ENHMF:return medium.hEnhMetaFile;
   case TYMED_MFPICT:return medium.hMetaFilePict;
   default:return nullptr;
   }
  }
 };
 std::vector<std::unique_ptr<NativeMedium>> direct_;
 bool requiresOle_=false;
 Win32ClipboardCapturePort port_;
 std::unique_ptr<IDataObject,Release> original_,replacement_;
 ClipboardCaptureToken originalToken_{},replacementToken_{};
 bool ready_=false,empty_=false;
public:
 enum class Restore{restored,changed,failed,partial};
 ClipboardSnapshot()=default;
 ClipboardSnapshot(const ClipboardSnapshot&)=delete;
 ClipboardSnapshot& operator=(const ClipboardSnapshot&)=delete;
 bool ready()const noexcept{return ready_;}
 void clear()noexcept{direct_.clear();requiresOle_=false;replacement_.reset();original_.reset();originalToken_={};replacementToken_={};ready_=empty_=false;}
 bool capture()noexcept{
  clear();
  try{
   for(unsigned attempt=0;attempt<3;++attempt){
    auto observed=port_.observe();if(!observed.ready())continue;
    if(!OpenClipboard(nullptr))continue;
    SetLastError(ERROR_SUCCESS);const auto count=CountClipboardFormats();const auto error=GetLastError();CloseClipboard();
    if(port_.validate(observed.token)!=ClipboardCaptureStatus::observed)continue;
    if(!count){
     if(error!=ERROR_SUCCESS)return false;
     originalToken_=observed.token;ready_=empty_=true;return true;
    }
    Win32LocalNamedClipboardReader reader(&OleGetClipboard,false,true);
    auto read=reader.read(port_,observed.token,nullptr);
    if(read.status==ClipboardPayloadReadStatus::stale)continue;
    if(read.status!=ClipboardPayloadReadStatus::ok)return false;
    // Take the read bytes rather than copy them; only the names are used below.
    std::unique_ptr<IDataObject,Release> saved(prepareNamedClipboard(std::move(read.named),true));
    if(!saved)return false;
    // Indexed virtual file streams and structured OLE compound storages
    // require IDataObject semantics; all other formats use direct Win32 handles.
    const bool requiresOle=std::any_of(read.named.begin(),read.named.end(),[](const auto& f){return virtualIndex(f.name).has_value()||storageWriteFormat(f.name)!=0;});
    std::vector<std::unique_ptr<NativeMedium>> native;
    if(!requiresOle){
     for(const auto& item:read.named){
      const auto format=snapshotWriteFormat(item.name);
      auto data=std::make_unique<NativeMedium>();data->format=format;
      FORMATETC request{format,nullptr,DVASPECT_CONTENT,-1,namedGdiMedium(format)};
      if(!format||FAILED(saved->GetData(&request,&data->medium))||data->medium.pUnkForRelease||!data->handle())return false;
      native.push_back(std::move(data));
     }
    }
    if(port_.validate(observed.token)!=ClipboardCaptureStatus::observed)continue;
    direct_=std::move(native);requiresOle_=requiresOle;
    // A native restore uses only the handles above. Keeping the data object
    // too would hold a second full copy of every format until the restore.
    if(requiresOle)original_=std::move(saved);else saved.reset();
    originalToken_=observed.token;ready_=true;
    traceClipboardRestore(requiresOle?"snapshot-ole":"snapshot-native",originalSequence(),static_cast<long>(direct_.size()));return true;
   }
  }catch(...){}
  clear();return false;
 }
 bool originalIntact()noexcept{return ready_&&port_.validate(originalToken_)==ClipboardCaptureStatus::observed;}
 DWORD originalSequence()const noexcept{return static_cast<DWORD>(originalToken_.generation);}
 // Takes the exact AddRef'd IDataObject handed to OleSetClipboard by the
 // writer, not a clipboard proxy whose COM identity may be different.
 bool markReplacement(IDataObject* published)noexcept{
  std::unique_ptr<IDataObject,Release> object(published);
  if(!ready_||!object)return false;
  const auto current=OleIsCurrentClipboard(object.get());
  traceClipboardRestore("mark-replacement",originalSequence(),current);
  if(current!=S_OK)return false;
  auto observed=port_.observe();if(!observed.ready()||observed.token.matches(originalToken_))return false;
  DWORD pid=0;GetWindowThreadProcessId(reinterpret_cast<HWND>(static_cast<UINT_PTR>(observed.token.owner)),&pid);
  if(pid!=GetCurrentProcessId())return false;
  replacement_=std::move(object);replacementToken_=observed.token;return true;
 }
 // A copied/cut selection belongs to the validated external target, not
 // Daste's writer. Record only its exact generation; never follow later
 // updates by that same application (they could be a new user copy).
 bool markExternalReplacement(const ClipboardCaptureToken& token)noexcept{
  if(!ready_||!token.valid()||token.matches(originalToken_)||
     port_.validate(token)!=ClipboardCaptureStatus::observed)return false;
  replacement_.reset();replacementToken_=token;return true;
 }
 bool replacementIntact()noexcept{
  if(!ready_||!replacementToken_.valid())return false;
  if(!replacement_)return port_.validate(replacementToken_)==ClipboardCaptureStatus::observed;
  const auto current=OleIsCurrentClipboard(replacement_.get());
  // Rendering requested by the paste target may advance the native sequence.
  // Only the very same published OLE object can authorize restoration.
  if(current!=S_OK){traceClipboardRestore("replacement-changed",static_cast<DWORD>(replacementToken_.generation),current);return false;}
  return true;
 }
 Restore restore(HWND owner)noexcept{
  if(!replacementIntact()){clear();return Restore::changed;}
  if(requiresOle_){
   // Indexed virtual files cannot be represented as one native handle per
   // format. Keep their owned stream data object, never flatten them.
   const auto result=OleSetClipboard(original_.get());
   traceClipboardRestore("restore-ole",static_cast<DWORD>(replacementToken_.generation),result);
   if(FAILED(result))return Restore::failed;
   clear();return Restore::restored;
  }
  if(!owner||!IsWindow(owner)||GetWindowThreadProcessId(owner,nullptr)!=GetCurrentThreadId())return Restore::failed;
  // Acquire the clipboard lock before the final token validation and keep
  // it across EmptyClipboard/SetClipboardData. A different process cannot
  // publish a new clipboard between validation and native restoration.
  const auto current=port_.observe();
  if(!current.ready()||!replacementIntact())return Restore::failed;
  if(!OpenClipboard(owner))return Restore::failed;
  struct Close{~Close(){CloseClipboard();}} close;
  if(port_.validate(current.token)!=ClipboardCaptureStatus::observed)return Restore::failed;
  if(!EmptyClipboard())return Restore::failed;
  bool complete=true;
  for(auto& item:direct_){
   SetLastError(ERROR_SUCCESS);
   const auto written=SetClipboardData(item->format,item->handle());
   const auto error=written?ERROR_SUCCESS:GetLastError();
   traceClipboardRestore("restore-native-format",item->format,static_cast<long>(error));
   if(written)item->medium={}; // Windows now owns the native handle.
   else complete=false;
  }
  traceClipboardRestore("restore-native-complete",static_cast<DWORD>(replacementToken_.generation),complete?0:1);
  clear();return complete?Restore::restored:Restore::partial;
 }
};
}
