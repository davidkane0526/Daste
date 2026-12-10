#pragma once
#include "Win32ClipboardCapturePort.h"
#include "Win32AutoCaptureHandoff.h"
#include "../Services/NativeCapturePipeline.h"
#include <cwchar>
#include "../UI/Renderer/WindowsOwnerIcon.h"
namespace dk::win32 {
// Unknown owners, self copies and any explicit privacy marker fail closed.
// The native reader must be constructed in strict-format mode as well.
class NativeCaptureAdmission final:public ICaptureAdmission{
public:
 sync::CaptureSource source(const ClipboardCaptureToken& token)override{
  const auto ignore=RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
  if(!token.valid()||!ignore||IsClipboardFormatAvailable(ignore)||localClipboardPrivacyExcluded())return {{},true,false};
  const auto owner=reinterpret_cast<HWND>(static_cast<std::uintptr_t>(token.owner));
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
  return sync::windowsLocalCaptureSource(tail+1);
 }
 bool syncAllowed(const ClipboardCaptureToken&)override{return !autoClipboardPrivacyExcluded();}
 std::vector<std::uint8_t> icon(const ClipboardCaptureToken& token)override{
  const auto owner=reinterpret_cast<HWND>(static_cast<std::uintptr_t>(token.owner));DWORD pid=0;if(!owner||!GetWindowThreadProcessId(owner,&pid)||!pid||pid==GetCurrentProcessId())return {};
  HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!process)return {};
  wchar_t name[32768]{};DWORD size=32768;const auto ok=QueryFullProcessImageNameW(process,0,name,&size);CloseHandle(process);if(!ok)return {};
  const auto* tail=wcsrchr(name,L'\\');if(!tail||!tail[1])return {};
  return dk::cachedOwnerIcon(owner,pid,tail+1);
 }
};
}
