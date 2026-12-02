#pragma once
#include "UiRemoteContract.h"
#include <windows.h>
#include <string>
#include <iterator>
namespace dk {
inline bool launchNativeUpdater(int version,HWND host,bool chinese){
 if(version<=remoteNative||version>9999||!host||!IsWindow(host))return false;
 DWORD pid=0;GetWindowThreadProcessId(host,&pid);if(pid!=GetCurrentProcessId())return false;
 wchar_t exe[32768]{},sys[32768]{};
 DWORD n=GetModuleFileNameW(nullptr,exe,static_cast<DWORD>(std::size(exe)));
 UINT m=GetSystemDirectoryW(sys,static_cast<UINT>(std::size(sys)));
 if(!n||n>=std::size(exe)||!m||m>=std::size(sys))return false;
 std::wstring root(exe,n);auto slash=root.find_last_of(L"\\/");if(slash==std::wstring::npos)return false;root.resize(slash);
 auto script=root+L"\\DasteUpdate.ps1";
 auto a=GetFileAttributesW(script.c_str());
 if(a==INVALID_FILE_ATTRIBUTES||(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return false;
 std::wstring ps=std::wstring(sys,m)+L"\\WindowsPowerShell\\v1.0\\powershell.exe";
 // No command interpreter, remote script, user-supplied URL, or elevation.
 std::wstring cmd=L"\""+ps+L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \""+script+
   L"\" -Current "+std::to_wstring(remoteNative)+L" -Target "+std::to_wstring(version)+
   L" -ParentId "+std::to_wstring(pid)+L" -HostHandle "+std::to_wstring(reinterpret_cast<UINT_PTR>(host))+
   L" -Chinese "+std::to_wstring(chinese?1:0);
 STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
 if(!CreateProcessW(ps.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,root.c_str(),&si,&pi))return false;
 CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return true;
}
}
