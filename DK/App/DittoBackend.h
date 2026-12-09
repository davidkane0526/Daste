#pragma once
// Composition root for the current shipping backend. UI and services use
// ports; replace this provider only after equivalent native behavior exists.
// Included after the vendor PCH in the embedded host translation unit.
#include "../Adapters/DittoSettingsStore.h"
#include "../Adapters/DittoHistoryRepository.h"
#include "../Adapters/DittoClipboardLoadPort.h"
#include <optional>
namespace dk::app {
inline ditto::SettingsStore currentSettings;
inline ditto::HistoryLocation currentLocation;
inline ISettingsStore& settings()noexcept{return currentSettings;}
inline IHistoryLocation& historyLocation()noexcept{return currentLocation;}
inline std::unique_ptr<IHistoryViewRepository> openHistory(std::string path,const std::atomic<bool>* cancel=nullptr,ThumbnailSourceCache* cache=nullptr){
 return std::make_unique<DittoHistoryRepository>(std::move(path),cancel,cache);
}
inline std::unique_ptr<IClipboardLoadPort> clipboardLoader(const CString& script=CString()){
 return std::make_unique<ditto::ClipboardLoadPort>(script);
}
// Temporary MFC string bridge confined to composition boundary; preserve
// existing keys and CGetSetOptions default values without changing UI behavior.
struct Profile {
 static long GetProfileLong(const wchar_t* key,long fallback){
  const CString k(key);return settings().integer(ditto::settingText(k),static_cast<std::int32_t>(fallback));
 }
 static void SetProfileLong(const wchar_t* key,long value){
  settings().setInteger(ditto::settingText(CString(key)),static_cast<std::int32_t>(value));
 }
 static CString GetProfileString(const wchar_t* key,const wchar_t* fallback){
  auto value=settings().text(ditto::settingText(CString(key)),ditto::settingText(CString(fallback)));
  return CString(ditto::nativeSettingText(value).c_str());
 }
 static bool SetProfileString(const wchar_t* key,const CString& value){
  return settings().setText(ditto::settingText(CString(key)),ditto::settingText(value));
 }
 static CString GetDBPath(){return CString(ditto::nativeSettingText(historyLocation().activeLocation()).c_str());}
};
// CRC, description and legacy format preparation must stay on MFC/OLE
// owner thread. The worker receives only owned values, not a CClip.
inline std::optional<HistoryEditRequest> prepareHistoryEdit(std::int64_t source,const std::wstring& value,const std::string& rtf,const PreviewSnapshot& revision){
 CClip clip;
 if(!clip.AddFormat(CF_UNICODETEXT,const_cast<wchar_t*>(value.c_str()),UINT((value.size()+1)*sizeof(wchar_t)),true))return {};
 if(!rtf.empty()&&!clip.AddFormat(theApp.m_RTFFormat,const_cast<char*>(rtf.c_str()),UINT(rtf.size()+1),false))return {};
 HistoryEditRequest request;request.source=source;request.revision=revision;
 request.description.assign(clip.m_Desc.GetString(),clip.m_Desc.GetString()+clip.m_Desc.GetLength());
 request.text.assign(value.begin(),value.end());request.rtf=rtf;request.crc=int(clip.GenerateCRC());
 return request;
}
}
