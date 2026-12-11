#pragma once
#include <windows.h>
#include <optional>
#include <string>
#include <vector>
#include "../Storage/NativeSettingsStore.h"
namespace dk::win32 {
// No registry enumeration, creation, export, or writes in production.
// The caller selects one verified legacy HKCU root and explicitly opts in.
inline std::optional<std::u16string> legacyPreferenceValue(HKEY key,std::u16string_view name){
 if(!key||name.empty()||name.size()>128||name.find(u'\0')!=name.npos)return {};
 const std::wstring valueName(name.begin(),name.end());
 DWORD type=0,bytes=0;
 if(RegQueryValueExW(key,valueName.c_str(),nullptr,&type,nullptr,&bytes)!=ERROR_SUCCESS)return {};
 if(type==REG_DWORD&&bytes==sizeof(DWORD)){
  DWORD n=0;if(RegQueryValueExW(key,valueName.c_str(),nullptr,&type,reinterpret_cast<BYTE*>(&n),&bytes)!=ERROR_SUCCESS||type!=REG_DWORD||bytes!=sizeof(n))return {};
  auto s=std::to_wstring(n);return std::u16string(s.begin(),s.end());
 }
 // Do not expand environment variables or accept binary/multi-string values.
 if(type!=REG_SZ||bytes<sizeof(wchar_t)||bytes>4098||bytes%sizeof(wchar_t))return {};
 std::vector<wchar_t> text(bytes/sizeof(wchar_t));
 if(RegQueryValueExW(key,valueName.c_str(),nullptr,&type,reinterpret_cast<BYTE*>(text.data()),&bytes)!=ERROR_SUCCESS||type!=REG_SZ||bytes<sizeof(wchar_t)||bytes>text.size()*sizeof(wchar_t)||bytes%sizeof(wchar_t))return {};
 text.resize(bytes/sizeof(wchar_t));if(text.back()!=L'\0')return {};
 text.pop_back();if(std::find(text.begin(),text.end(),L'\0')!=text.end())return {};
 return std::u16string(text.begin(),text.end());
}
inline NativeSettingsStore::PreferencesReport importLegacyRegistryPreferences(NativeSettingsStore& target,HKEY source,bool shortcuts){
 if(!source)return {};
 return target.importLegacyPreferencesFrom([&](std::u16string_view key){return legacyPreferenceValue(source,key);},shortcuts);
}
}
