#pragma once
// Included in the existing Windows MFC host only. Keep exact profile keys,
// registry/portable behavior and existing DB selection. No migration.
#include "../Services/SettingsStore.h"
namespace dk::ditto {
inline std::wstring nativeSettingText(std::u16string_view s){return {s.begin(),s.end()};}
inline std::u16string settingText(const CString& s){return {s.GetString(),s.GetString()+s.GetLength()};}
class SettingsStore final:public ISettingsStore{
public:
 std::int32_t integer(std::u16string_view key,std::int32_t fallback)override{
  if(!appSettingKey(key))return fallback;
  return static_cast<std::int32_t>(CGetSetOptions::GetProfileLong(nativeSettingText(key).c_str(),fallback));
 }
 bool setInteger(std::u16string_view key,std::int32_t value)override{
  if(!appSettingKey(key))return false;
  return CGetSetOptions::SetProfileLong(nativeSettingText(key).c_str(),value)!=FALSE;
 }
 std::u16string text(std::u16string_view key,std::u16string_view fallback)override{
  if(!appSettingKey(key))return std::u16string(fallback);
  return settingText(CGetSetOptions::GetProfileString(nativeSettingText(key).c_str(),nativeSettingText(fallback).c_str()));
 }
 bool setText(std::u16string_view key,std::u16string_view value)override{
  if(!appSettingKey(key)||value.find(u'\0')!=value.npos)return false;
  return CGetSetOptions::SetProfileString(nativeSettingText(key).c_str(),CString(nativeSettingText(value).c_str()))!=FALSE;
 }
};
class HistoryLocation final:public IHistoryLocation{
public:
 std::u16string activeLocation()override{return settingText(CGetSetOptions::GetDBPath());}
};
}
