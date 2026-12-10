#pragma once
#include <windows.h>
#include <string>
#include "../Services/ApplicationHost.h"
namespace dk::win32 {
class StartupPort final:public IStartupPort{
 static constexpr const wchar_t* path=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
 static constexpr const wchar_t* entry(){
#ifdef DASTE_NATIVE_BACKEND_ONLY
 return L"DasteNative";
#else
 return L"Daste";
#endif
 }
 static std::wstring command(){
  wchar_t exe[32768]{};DWORD n=GetModuleFileNameW(nullptr,exe,static_cast<DWORD>(sizeof(exe)/sizeof(*exe)));
  if(!n||n>=sizeof(exe)/sizeof(*exe))return {};
  return std::wstring(L"\"")+exe+L"\"";
 }
public:
 StartupState state()override{
  wchar_t value[32768]{};DWORD size=sizeof(value);
  auto rc=RegGetValueW(HKEY_CURRENT_USER,path,entry(),RRF_RT_REG_SZ,nullptr,value,&size);
  if(rc==ERROR_FILE_NOT_FOUND||rc==ERROR_PATH_NOT_FOUND)return StartupState::disabled;
  if(rc!=ERROR_SUCCESS)return StartupState::otherOrUnavailable;
  auto cmd=command();return !cmd.empty()&&cmd==value?StartupState::enabled:StartupState::otherOrUnavailable;
 }
 StartupChange setEnabled(bool enabled)override{
  wchar_t debug[4]{};if(GetEnvironmentVariableW(L"DASTE_DEBUG_SESSION",debug,4)==1&&debug[0]==L'1')return StartupChange::unavailable;
  const auto cmd=command();if(cmd.empty())return StartupChange::unavailable;
  HKEY key=nullptr;if(RegCreateKeyExW(HKEY_CURRENT_USER,path,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return StartupChange::failed;
  LONG rc=enabled?RegSetValueExW(key,entry(),0,REG_SZ,reinterpret_cast<const BYTE*>(cmd.c_str()),static_cast<DWORD>((cmd.size()+1)*sizeof(wchar_t))):RegDeleteValueW(key,entry());
  RegCloseKey(key);return rc==ERROR_SUCCESS?StartupChange::changed:StartupChange::failed;
 }
};
}
