#pragma once
#include <windows.h>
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
inline bool otherClipboardHostRunning()noexcept{
 if(isolatedHostScope())return false;
 DWORD ownSession=0;const DWORD own=GetCurrentProcessId();
 if(!ProcessIdToSessionId(own,&ownSession))return true;
 HANDLE h=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(h==INVALID_HANDLE_VALUE)return true;
 PROCESSENTRY32W e{};e.dwSize=sizeof(e);
 if(!Process32FirstW(h,&e)){CloseHandle(h);return true;}
 bool found=false;
 do{
  if(e.th32ProcessID==own)continue;
  if(_wcsicmp(e.szExeFile,L"Daste.exe")&&_wcsicmp(e.szExeFile,L"Ditto.exe")&&_wcsicmp(e.szExeFile,L"DasteNative.exe")&&_wcsicmp(e.szExeFile,L"DasteNativeCandidate.exe"))continue;
  DWORD session=0;if(!ProcessIdToSessionId(e.th32ProcessID,&session)||session==ownSession){found=true;break;}
 }while(Process32NextW(h,&e));
 const DWORD err=GetLastError();CloseHandle(h);
 return found||err!=ERROR_NO_MORE_FILES;
}
}
