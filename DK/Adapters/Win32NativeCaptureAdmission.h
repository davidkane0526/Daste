#pragma once
#include "Win32ClipboardCapturePort.h"
#include "Win32AutoCaptureHandoff.h"
#include "../Services/NativeCapturePipeline.h"
#include <cwchar>
#include "../UI/Renderer/WindowsOwnerIcon.h"
#include "../UI/Renderer/WindowsOwnerName.h"
#include <map>
#include <mutex>
namespace dk::win32 {
// Unknown owners, self copies and any explicit privacy marker fail closed.
// The native reader must be constructed in strict-format mode as well.
class NativeCaptureAdmission final:public ICaptureAdmission{
 // Only an ownerless clipboard may use Ditto's foreground fallback.
 // If an actual owner exists but cannot be identified, do not substitute an
 // unrelated application. Source is uncertain, so no network transmission.
 HWND fallback_=nullptr;ClipboardCaptureToken fallbackToken_{};
 std::map<std::wstring,std::string> names_; // full image path -> friendly name
 std::mutex namesLock_;
 HWND sourceWindow(const ClipboardCaptureToken& token){
  const auto owner=reinterpret_cast<HWND>(static_cast<std::uintptr_t>(token.owner));
  if(owner)return owner;
  if(!fallbackToken_.matches(token)){fallbackToken_=token;fallback_=GetForegroundWindow();}
  return fallback_;
 }
public:
 sync::CaptureSource source(const ClipboardCaptureToken& token)override{
  const auto ignore=RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
  if(!token.valid()||!ignore||IsClipboardFormatAvailable(ignore)||localClipboardPrivacyExcluded())return {{},true,false};
  const auto owner=sourceWindow(token);
  DWORD pid=0;if(!owner||!GetWindowThreadProcessId(owner,&pid)||!pid||pid==GetCurrentProcessId())return {};
  HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!process)return {};
  struct Guard{HANDLE h;~Guard(){CloseHandle(h);}} guard{process};
  wchar_t name[32768]{};DWORD size=static_cast<DWORD>(sizeof(name)/sizeof(*name));
  if(!QueryFullProcessImageNameW(process,0,name,&size))return {};
  const auto* tail=wcsrchr(name,L'\\');if(!tail||!tail[1])return {};
  // Never admit known password manager or Daste/Ditto process names.
  for(auto blocked:{L"daste.exe",L"dastenativecandidate.exe",L"dastenative.exe",L"ditto.exe",L"keepass.exe",L"keepassxc.exe",L"1password.exe",L"bitwarden.exe",L"lastpass.exe"})
   if(sync::autoNameEqual(tail+1,blocked))return {};
  DWORD current=0;GetWindowThreadProcessId(owner,&current);if(current!=pid)return {};
  auto source=sync::windowsLocalCaptureSource(tail+1);source.uncertainOwner=!token.owner;return source;
 }
 bool syncAllowed(const ClipboardCaptureToken& token)override{return token.owner&&!autoClipboardPrivacyExcluded();}
 std::vector<std::uint8_t> icon(const ClipboardCaptureToken& token)override{
  const auto owner=sourceWindow(token);DWORD pid=0;if(!owner||!GetWindowThreadProcessId(owner,&pid)||!pid||pid==GetCurrentProcessId())return {};
  HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!process)return {};
  wchar_t name[32768]{};DWORD size=32768;const auto ok=QueryFullProcessImageNameW(process,0,name,&size);CloseHandle(process);if(!ok)return {};
  const auto* tail=wcsrchr(name,L'\\');if(!tail||!tail[1])return {};
  // A basename is not a window identity. Resolve the live icon for this
  // observed owner; captureOwnerIcon retains the executable fallback.
  return dk::captureOwnerIcon(owner,pid);
 }
 std::string displayName(const ClipboardCaptureToken& token)override{
  const auto owner=sourceWindow(token);DWORD pid=0;if(!owner||!GetWindowThreadProcessId(owner,&pid)||!pid||pid==GetCurrentProcessId())return {};
  HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!process)return {};
  std::wstring image(32768,L'\0');DWORD size=static_cast<DWORD>(image.size());const auto ok=QueryFullProcessImageNameW(process,0,image.data(),&size);CloseHandle(process);
  if(!ok||!size||size>=image.size())return {};
  image.resize(size);for(auto& c:image)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c+32);
  {std::lock_guard guard(namesLock_);if(auto it=names_.find(image);it!=names_.end())return it->second;}
  const auto name=dk::executableDisplayName(image.c_str());std::string utf;
  if(!name.empty()){
   const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name.data(),static_cast<int>(name.size()),nullptr,0,nullptr,nullptr);
   if(n>0&&n<=256){utf.resize(n);if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name.data(),static_cast<int>(name.size()),utf.data(),n,nullptr,nullptr))utf.clear();}
  }
  std::lock_guard guard(namesLock_);if(names_.size()>=256)names_.clear();
  names_.emplace(std::move(image),utf);return utf;
 }
};
}
