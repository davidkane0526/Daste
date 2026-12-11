#pragma once
#include "Win32LocalNamedClipboardReader.h"
#include "Win32ClipboardCapturePort.h"
namespace dk::win32 {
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
 bool markReplacement(bool own)noexcept{
  if(!ready_)return false;
  auto observed=port_.observe();if(!observed.ready()||observed.token.matches(originalToken_))return false;
  if(own){
   DWORD pid=0;GetWindowThreadProcessId(reinterpret_cast<HWND>(static_cast<UINT_PTR>(observed.token.owner)),&pid);
   if(pid!=GetCurrentProcessId())return false;
   IDataObject* raw=nullptr;
   if(SUCCEEDED(OleGetClipboard(&raw))&&raw){
    std::unique_ptr<IDataObject,Release> current(raw);
    if(OleIsCurrentClipboard(raw)==S_OK)replacement_=std::move(current);
   }
   if(port_.validate(observed.token)!=ClipboardCaptureStatus::observed&&(!replacement_||OleIsCurrentClipboard(replacement_.get())!=S_OK))return false;
  }
  replacementToken_=observed.token;return true;
 }
 bool replacementIntact()noexcept{
  return ready_&&replacementToken_.valid()&&
   (port_.validate(replacementToken_)==ClipboardCaptureStatus::observed||(replacement_&&OleIsCurrentClipboard(replacement_.get())==S_OK));
 }
 Restore restore()noexcept{
  if(!replacementIntact()){clear();return Restore::changed;}
  // Prebuilt, owned data; no foreign delayed rendering during restoration.
  if(FAILED(OleSetClipboard(empty_?nullptr:original_.get())))return Restore::failed;
  clear();return Restore::restored;
 }
};
}
