#pragma once
#include <windows.h>
#include <shellapi.h>
#include "Win32NativeHostGuard.h"
#include "../Services/NativeStartupCommand.h"
namespace dk::win32 {
class StartupPort final:public IStartupPort{
 static constexpr const wchar_t* path=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
 static constexpr const wchar_t* entry=L"Daste";
 static bool transientSession()noexcept{
  if(isolatedHostScope())return true;
  for(auto name:{L"DASTE_DEBUG_SESSION",L"DASTE_DIAGNOSTICS_TEST",L"DASTE_CI_BINARY_PARITY",L"GITHUB_ACTIONS",L"CI"}){
   wchar_t flag[8]{};auto n=GetEnvironmentVariableW(name,flag,8);
   if(n&&n<8&&(!wcscmp(flag,L"1")||!_wcsicmp(flag,L"true")))return true;
  }
  int argc=0;auto args=CommandLineToArgvW(GetCommandLineW(),&argc);
  if(!args)return true;
  bool temporary=false;
  for(int i=1;i<argc;++i)if(app::transientStartupArgument(args[i])){temporary=true;break;}
  LocalFree(args);return temporary;
 }
 static std::wstring command(){
  wchar_t exe[32768]{};const auto n=GetModuleFileNameW(nullptr,exe,32768);
  if(!n||n>=32768)return {};
  return app::nativeStartupCommand({exe,n},customProfileDirectory(),transientSession());
 }
 const bool custom_=!customProfileDirectory().empty();
 const std::wstring command_=command();
public:
 StartupState state()override{
  if(command_.empty())return StartupState::otherOrUnavailable;
  wchar_t value[32768]{};DWORD size=sizeof(value);
  auto rc=RegGetValueW(HKEY_CURRENT_USER,path,entry,RRF_RT_REG_SZ,nullptr,value,&size);
  if(rc==ERROR_FILE_NOT_FOUND||rc==ERROR_PATH_NOT_FOUND)return StartupState::disabled;
  if(rc!=ERROR_SUCCESS||size!=(command_.size()+1)*sizeof(wchar_t))return StartupState::otherOrUnavailable;
  return command_==value?StartupState::enabled:StartupState::otherOrUnavailable;
 }
 bool canChange(StartupState state)const noexcept override{
  return app::canChangeNativeStartup(custom_,!command_.empty(),state);
 }
 StartupChange setEnabled(bool enabled)override{
  const auto current=state();
  if(!canChange(current)||(enabled&&current==StartupState::otherOrUnavailable))return StartupChange::unavailable;
  if((current==StartupState::enabled)==enabled&&current!=StartupState::otherOrUnavailable)return StartupChange::changed;
  HKEY key=nullptr;if(RegCreateKeyExW(HKEY_CURRENT_USER,path,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return StartupChange::failed;
  LONG rc=enabled?RegSetValueExW(key,entry,0,REG_SZ,reinterpret_cast<const BYTE*>(command_.c_str()),static_cast<DWORD>((command_.size()+1)*sizeof(wchar_t))):RegDeleteValueW(key,entry);
  RegCloseKey(key);return rc==ERROR_SUCCESS?StartupChange::changed:StartupChange::failed;
 }
};
}
