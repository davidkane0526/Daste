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
 Win32ClipboardCapturePort port_;
 std::unique_ptr<IDataObject,Release> original_,replacement_;
 ClipboardCaptureToken originalToken_{},replacementToken_{};
 bool ready_=false,empty_=false;
public:
 enum class Restore{restored,changed,failed};
 ClipboardSnapshot()=default;
 ClipboardSnapshot(const ClipboardSnapshot&)=delete;
 ClipboardSnapshot& operator=(const ClipboardSnapshot&)=delete;
 bool ready()const noexcept{return ready_;}
 void clear()noexcept{replacement_.reset();original_.reset();originalToken_={};replacementToken_={};ready_=empty_=false;}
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
    std::unique_ptr<IDataObject,Release> saved(prepareNamedClipboard(read.named,true));
    if(!saved)return false;
    if(port_.validate(observed.token)!=ClipboardCaptureStatus::observed)continue;
    original_=std::move(saved);originalToken_=observed.token;ready_=true;return true;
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
 bool replacementIntact()noexcept{
  if(!ready_||!replacement_)return false;
  const auto current=OleIsCurrentClipboard(replacement_.get());
  // Rendering requested by the paste target may advance the native sequence.
  // Only the very same published OLE object can authorize restoration.
  if(current!=S_OK){traceClipboardRestore("replacement-changed",static_cast<DWORD>(replacementToken_.generation),current);return false;}
  return true;
 }
 Restore restore()noexcept{
  if(!replacementIntact()){clear();return Restore::changed;}
  // Prebuilt, owned data; no foreign delayed rendering during restoration.
  const auto result=OleSetClipboard(empty_?nullptr:original_.get());
  traceClipboardRestore("restore-publish",static_cast<DWORD>(replacementToken_.generation),result);
  if(FAILED(result))return Restore::failed;
  clear();return Restore::restored;
 }
};
}
