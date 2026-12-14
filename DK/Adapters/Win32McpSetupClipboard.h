#pragma once
#include <windows.h>
#include <cstring>
#include <string_view>
#include <array>

namespace dk::win32 {
// Owner-thread adapter. No read/snapshot of the user's previous clipboard.
// Register and preallocate every privacy marker before opening it. Put the
// payload LAST so failing to publish even one veto never exposes any text.
// NativeCaptureAdmission rejects the owner and these markers independently,
// before the history reader or sync commit may see the generated config.
class McpSetupClipboard {
 DWORD secretSequence_=0;
 HWND secretOwner_=nullptr;
 struct Block{
  HGLOBAL handle=nullptr;
  Block()=default;
  Block(const Block&)=delete;
  ~Block(){
   if(handle){
    if(auto p=GlobalLock(handle)){SecureZeroMemory(p,GlobalSize(handle));GlobalUnlock(handle);}
    GlobalFree(handle);
   }
  }
  bool fill(const void* source,SIZE_T count,SIZE_T extra=0)noexcept{
   handle=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,count+extra);
   if(!handle)return false;
   auto* dst=GlobalLock(handle);if(!dst)return false;
   std::memcpy(dst,source,count);GlobalUnlock(handle);return true;
  }
  bool publish(UINT format)noexcept{
   if(!SetClipboardData(format,handle))return false;
   handle=nullptr;return true;
  }
 };
public:
 static constexpr UINT_PTR expiryTimer=536;
 bool copy(HWND owner,std::wstring_view text,bool secret)noexcept{
  if(!IsWindow(owner)||text.empty()||text.size()>131072||text.find(L'\0')!=text.npos)return false;
  DWORD pid=0;if(!GetWindowThreadProcessId(owner,&pid)||pid!=GetCurrentProcessId())return false;
  const wchar_t* names[]={L"Clipboard Viewer Ignore",L"ExcludeClipboardContentFromMonitorProcessing",
   L"CanIncludeInClipboardHistory",L"CanUploadToCloudClipboard"};
  std::array<Block,4> markers;UINT ids[4]{};
  for(std::size_t i=0;i<markers.size();++i){
   const DWORD value=i<2?1:0;
   if(!(ids[i]=RegisterClipboardFormatW(names[i]))||!markers[i].fill(&value,sizeof(value)))return false;
  }
  Block data;
  if(!data.fill(text.data(),text.size()*sizeof(wchar_t),sizeof(wchar_t))||!OpenClipboard(owner))return false;
  struct Close{~Close(){CloseClipboard();}} close;
  if(!EmptyClipboard())return false;
  if(secretOwner_)KillTimer(secretOwner_,expiryTimer);
  secretOwner_=nullptr;secretSequence_=0;
  for(std::size_t i=0;i<markers.size();++i)if(!markers[i].publish(ids[i]))return false;
  if(secret&&!SetTimer(owner,expiryTimer,60000,nullptr))return false;
  if(!data.publish(CF_UNICODETEXT)){if(secret)KillTimer(owner,expiryTimer);return false;}
  if(secret){
   secretOwner_=owner;secretSequence_=GetClipboardSequenceNumber();
   if(!secretSequence_){EmptyClipboard();KillTimer(owner,expiryTimer);secretOwner_=nullptr;return false;}
  }
  return true;
 }
 void clear(HWND owner)noexcept{
  if(!owner||secretOwner_!=owner)return;
  if(secretSequence_&&GetClipboardOwner()==owner&&GetClipboardSequenceNumber()==secretSequence_){
   if(!OpenClipboard(owner))return; // A busy clipboard is not ours to change.
   if(GetClipboardOwner()==owner&&GetClipboardSequenceNumber()==secretSequence_)EmptyClipboard();
   CloseClipboard();
  }
  KillTimer(owner,expiryTimer);secretOwner_=nullptr;secretSequence_=0;
 }
};
}
