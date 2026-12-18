#pragma once
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib,"bcrypt.lib")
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
 using Digest=std::array<unsigned char,32>;
 using Stamp=std::array<unsigned char,16>;
 struct Identity{Stamp stamp{};Digest digest{};UINT format=0;ULONG bytes=0;};
 Identity secret_{};
 unsigned attempts_=0;
 static bool digest(const void* data,ULONG count,Digest& out)noexcept{
  BCRYPT_ALG_HANDLE provider=nullptr;
  if(BCryptOpenAlgorithmProvider(&provider,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
  auto result=BCryptHash(provider,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<void*>(data)),count,out.data(),static_cast<ULONG>(out.size()));
  BCryptCloseAlgorithmProvider(provider,0);
  return result>=0;
 }
 void forget()noexcept{
  if(secretOwner_)KillTimer(secretOwner_,expiryTimer);
  secretOwner_=nullptr;secretSequence_=0;attempts_=0;
  SecureZeroMemory(&secret_,sizeof(secret_));
 }
 bool current(HWND h)const noexcept{
  return h&&h==secretOwner_&&secretSequence_&&GetClipboardOwner()==h&&GetClipboardSequenceNumber()==secretSequence_;
 }
 // Only inspect our own marked publication with the clipboard locked. No
 // delayed reads from other owners, backups, or retained plaintext token.
 bool unchanged(HWND owner)const noexcept{
  if(!current(owner))return false;
  const auto tag=GetClipboardData(secret_.format);
  if(!tag||GlobalSize(tag)<secret_.stamp.size())return false;
  const auto stamp=GlobalLock(tag);if(!stamp)return false;
  const bool ours=std::memcmp(stamp,secret_.stamp.data(),secret_.stamp.size())==0;
  GlobalUnlock(tag);
  if(!ours||!current(owner))return false;
  const auto data=GetClipboardData(CF_UNICODETEXT);
  if(!data||GlobalSize(data)<secret_.bytes+sizeof(wchar_t))return false;
  const auto text=static_cast<const wchar_t*>(GlobalLock(data));if(!text)return false;
  Digest actual{};
  const bool match=!text[secret_.bytes/sizeof(wchar_t)]&&digest(text,secret_.bytes,actual)&&actual==secret_.digest;
  SecureZeroMemory(actual.data(),actual.size());GlobalUnlock(data);
  return match&&current(owner);
 }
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
  Identity next;
  Block stamp,data;
  next.bytes=static_cast<ULONG>(text.size()*sizeof(wchar_t));
  if(secret){
   next.format=RegisterClipboardFormatW(L"Daste.Mcp.PrivateCopy.v1");
   if(!next.format||BCryptGenRandom(nullptr,next.stamp.data(),static_cast<ULONG>(next.stamp.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0||
      !stamp.fill(next.stamp.data(),next.stamp.size())||!digest(text.data(),next.bytes,next.digest))return false;
  }
  if(!data.fill(text.data(),next.bytes,sizeof(wchar_t)))return false;
  bool opened=false;
  for(int attempt=0;attempt<5;++attempt){
   if(OpenClipboard(owner)){opened=true;break;}
   Sleep(10);
  }
  if(!opened)return false;
  struct Close{
   bool open=true;
   bool finish()noexcept{if(!CloseClipboard())return false;open=false;return true;}
   ~Close(){if(open)CloseClipboard();}
  } close;
  if(!EmptyClipboard())return false;
  forget();
  for(std::size_t i=0;i<markers.size();++i)if(!markers[i].publish(ids[i]))return false;
  if(secret&&(!GetClipboardSequenceNumber()||!stamp.publish(next.format)||!SetTimer(owner,expiryTimer,60000,nullptr)))return false;
  if(!data.publish(CF_UNICODETEXT)){if(secret)KillTimer(owner,expiryTimer);return false;}
  // Windows can add synthesized text formats on CloseClipboard. Compare
  // against the final generation, never the one inside our write lock.
  if(!close.finish()){
   if(secret){EmptyClipboard();KillTimer(owner,expiryTimer);}
   return false;
  }
  if(secret){
   secretOwner_=owner;secretSequence_=GetClipboardSequenceNumber();secret_=next;
   if(!current(owner)){forget();return false;}
  }
  return true;
 }
 void clear(HWND owner)noexcept{
  if(!owner||secretOwner_!=owner)return;
  if(current(owner)){
   if(!OpenClipboard(owner)){
    // Never block UI cleanup or retry against a replacement generation.
    if(attempts_++<16&&SetTimer(owner,expiryTimer,125,nullptr))return;
   }else{
    if(unchanged(owner))EmptyClipboard();
    CloseClipboard();
   }
  }
  forget();
 }
};
}
