#pragma once
#include <windows.h>
#include <tlhelp32.h>
#include <cwchar>
namespace dk::win32 {
// Session-local exclusion marker. The integrated executable checks this
// before starting its legacy capture host. Older unpatched instances are
// additionally detected by executable name; this is not a system-wide
// clipboard listener enumeration API.
inline constexpr const wchar_t* nativeHostMarker=L"Local\\Daste.NativeClipboardHost.1";
inline bool nativeHostPresent()noexcept{
 HANDLE h=OpenMutexW(SYNCHRONIZE,FALSE,nativeHostMarker);
 if(h){CloseHandle(h);return true;}
 return GetLastError()!=ERROR_FILE_NOT_FOUND;
}
class NativeHostLease{
 HANDLE mutex_=nullptr;
public:
 NativeHostLease()noexcept{
  HANDLE h=CreateMutexW(nullptr,TRUE,nativeHostMarker);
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
