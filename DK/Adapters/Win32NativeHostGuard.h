#pragma once
#include <windows.h>
#include "Win32McpRole.h"
#include <tlhelp32.h>
#include <cwchar>
#include <filesystem>
#include <string>
namespace dk::win32 {
inline std::wstring& customProfileDirectoryStorage()noexcept{
 static std::wstring value;
 return value;
}
inline const std::wstring& customProfileDirectory()noexcept{
 return customProfileDirectoryStorage();
}
inline bool& isolatedHostScopeFlag()noexcept{
 static bool isolated=false;
 return isolated;
}
inline void setIsolatedHostScope(bool enabled)noexcept{
 isolatedHostScopeFlag()=enabled;
}
inline bool isolatedHostScope()noexcept{
 return isolatedHostScopeFlag()&&!customProfileDirectory().empty();
}
inline bool setCustomProfileDirectory(const std::wstring& requested)noexcept{
 if(requested.empty()){customProfileDirectoryStorage().clear();isolatedHostScopeFlag()=false;return true;}
 if(requested.size()<4||requested.find_first_of(L"\"\r\n")!=requested.npos||requested.find(L'\0')!=requested.npos)return false;
 wchar_t full[32768]{};
 const DWORD len=GetFullPathNameW(requested.c_str(),32768,full,nullptr);
 if(len<4||len>=32768)return false;
 std::wstring normalized(full,len);
 while(normalized.size()>3&&(normalized.back()==L'\\'||normalized.back()==L'/'))normalized.pop_back();
 if(normalized.size()<4||normalized[1]!=L':'||normalized[2]!=L'\\'||normalized.find(L':',2)!=normalized.npos)return false;
 if(GetDriveTypeW(normalized.substr(0,3).c_str())!=DRIVE_FIXED)return false;
 std::error_code ec;
 std::filesystem::create_directories(normalized,ec);
 const DWORD attr=GetFileAttributesW(normalized.c_str());
 if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY)||(attr&FILE_ATTRIBUTE_REPARSE_POINT))return false;
 customProfileDirectoryStorage()=std::move(normalized);
 return true;
}
// Session-local exclusion marker. The integrated executable checks this
// before starting its legacy capture host. Older unpatched instances are
// additionally detected by executable name; this is not a system-wide
// clipboard listener enumeration API.
inline constexpr const wchar_t* nativeHostMarker=L"Local\\Daste.NativeClipboardHost.1";
inline std::wstring activeHostMarker(){
 if(!isolatedHostScope())return nativeHostMarker;
 std::uint64_t hash=14695981039346656037ull;
 for(wchar_t ch:customProfileDirectory()){
  const wchar_t lower=(ch>=L'A'&&ch<=L'Z')?static_cast<wchar_t>(ch+32):ch;
  hash^=static_cast<std::uint64_t>(lower);
  hash*=1099511628211ull;
 }
 wchar_t buf[96]{};
 swprintf_s(buf,L"Local\\Daste.IsolatedHost.%016llx",static_cast<unsigned long long>(hash));
 return buf;
}
inline bool nativeHostPresent()noexcept{
 const auto marker=activeHostMarker();
 HANDLE h=OpenMutexW(SYNCHRONIZE,FALSE,marker.c_str());
 if(h){CloseHandle(h);return true;}
 return GetLastError()!=ERROR_FILE_NOT_FOUND;
}
class NativeHostLease{
 HANDLE mutex_=nullptr;
public:
 NativeHostLease()noexcept{
  const auto marker=activeHostMarker();
  HANDLE h=CreateMutexW(nullptr,TRUE,marker.c_str());
  if(!h)return;
  if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(h);return;}
  mutex_=h;
 }
 ~NativeHostLease(){if(mutex_){ReleaseMutex(mutex_);CloseHandle(mutex_);}}
 NativeHostLease(const NativeHostLease&)=delete;
 NativeHostLease& operator=(const NativeHostLease&)=delete;
 explicit operator bool()const noexcept{return mutex_!=nullptr;}
};
// Installed Ditto holds this session-local mutex while it runs (portable and
// store builds append their executable path, so they are left to the scan).
// Opening it costs microseconds, unlike a whole-system process snapshot.
inline bool dittoMutexPresent()noexcept{
 HANDLE h=OpenMutexW(SYNCHRONIZE,FALSE,L"Ditto Is Now Running");
 if(h){CloseHandle(h);return true;}
 return GetLastError()==ERROR_ACCESS_DENIED;
}
enum class OtherHostState { absent, present, unknown };
inline OtherHostState otherClipboardHostState(DWORD* foundPid=nullptr,bool ignoreSameBinary=false)noexcept{
 if(foundPid)*foundPid=0;
 if(isolatedHostScope())return OtherHostState::absent;
 DWORD ownSession=0;const DWORD own=GetCurrentProcessId();
 if(!ProcessIdToSessionId(own,&ownSession))return OtherHostState::unknown;
 HANDLE h=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(h==INVALID_HANDLE_VALUE)return OtherHostState::unknown;
 PROCESSENTRY32W e{};e.dwSize=sizeof(e);
 if(!Process32FirstW(h,&e)){CloseHandle(h);return OtherHostState::unknown;}
 bool found=false,uncertain=false;
 do{
  if(e.th32ProcessID==own)continue;
  if(_wcsicmp(e.szExeFile,L"Daste.exe")&&_wcsicmp(e.szExeFile,L"Ditto.exe")&&_wcsicmp(e.szExeFile,L"DasteNative.exe")&&_wcsicmp(e.szExeFile,L"DasteNativeCandidate.exe"))continue;
  DWORD session=0;if(!ProcessIdToSessionId(e.th32ProcessID,&session)){uncertain=true;continue;}
  if(session==ownSession){
   // A second launch of the same standalone executable is denied by our
   // host mutex; its startup warning may remain open for minutes. It is
   // not a second listener and must not terminate the existing host.
   // A marker alone never exempts a process: require the same full image.
   // Host startup and imports still take the independent native host lease.
   if(_wcsicmp(e.szExeFile,L"Daste.exe")==0&&(ignoreSameBinary||isBrokerRole(e.th32ProcessID))){
    wchar_t ownPath[32768]{},peerPath[32768]{};DWORD size=32768;
    const DWORD ownLength=GetModuleFileNameW(nullptr,ownPath,32768);
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,e.th32ProcessID);
    if(!process){uncertain=true;continue;}
    const BOOL queried=QueryFullProcessImageNameW(process,0,peerPath,&size);CloseHandle(process);
    if(!queried||!ownLength||ownLength>=32768){uncertain=true;continue;}
    if(_wcsicmp(ownPath,peerPath)==0)continue;
   }
   found=true;if(foundPid)*foundPid=e.th32ProcessID;break;
  }
 }while(Process32NextW(h,&e));
 const DWORD err=GetLastError();CloseHandle(h);
 if(found)return OtherHostState::present;
 return uncertain||err!=ERROR_NO_MORE_FILES?OtherHostState::unknown:OtherHostState::absent;
}
inline bool otherClipboardHostRunning()noexcept{return otherClipboardHostState()!=OtherHostState::absent;}
}
