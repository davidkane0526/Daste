#pragma once
#include <shlobj.h>
#include <filesystem>
#include "Win32NativeHostGuard.h"
#include "WindowsTextHistory.h"
#include "../Storage/NativeSettingsStore.h"
#include "../Services/AutoCapturePolicy.h"
namespace dk::win32 {
// Independent profile: creation is exclusive, existing files are inspected
// read-only and must have been initialized as a standalone profile.
inline std::wstring standalonePath(){
 if(!customProfileDirectory().empty())return customProfileDirectory()+L"\\History.db";
 PWSTR raw=nullptr;if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&raw)))return {};
 std::wstring root(raw);CoTaskMemFree(raw);
 // Keep existing profile identities intact. Never copy a live database or
 // silently fork the history when the former profile cannot be inspected.
 const auto previous=root+L"\\DasteNative\\History.db";
 if(GetFileAttributesW(previous.c_str())!=INVALID_FILE_ATTRIBUTES)return previous;
 const auto error=GetLastError();
 if(error!=ERROR_FILE_NOT_FOUND&&error!=ERROR_PATH_NOT_FOUND)return {};
 return root+L"\\Daste\\History.db";
}
inline bool standaloneIdentity(const sync::win::HistoryFile& file){
 if(!file)return false;
 try{
  NativeHistoryStore verify(file.path(),false,true);
  sqlite3* raw=nullptr;auto rc=sqlite3_open_v2(file.path().c_str(),&raw,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);
  sync::win::HistoryDb db(raw,sqlite3_close);if(rc!=SQLITE_OK)return false;
  auto q=sqlite_write::prepare(raw,"SELECT value FROM native_settings WHERE key='DasteStandaloneIdentityV1' AND kind=1");
  if(sqlite3_step(q.get())!=SQLITE_ROW)return false;
  const auto* value=sqlite3_column_text(q.get(),0);return value&&file.identity()==reinterpret_cast<const char*>(value);
 }catch(...){return false;}
}
inline bool createStandaloneProfile(const std::wstring& path){
 if(path.empty())return false;
 auto slash=path.find_last_of(L"\\/");if(slash==path.npos)return false;
 auto dir=path.substr(0,slash);
 if(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
 const DWORD attr=GetFileAttributesW(dir.c_str());
 if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY)||(attr&FILE_ATTRIBUTE_REPARSE_POINT))return false;
 HANDLE created=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(created==INVALID_HANDLE_VALUE)return false; // never overwrite or adopt a pre-existing DB
 CloseHandle(created);
 try{
  sync::win::HistoryFile file(path);if(!file)return false;
  NativeHistoryStore db(file.path());
  NativeSettingsStore settings(file.path());
  const auto& id=file.identity();
  return settings.setText(u"DasteStandaloneIdentityV1",std::u16string(id.begin(),id.end()))&&standaloneIdentity(file);
 }catch(...){return false;} // retain even incomplete files for explicit recovery
}
inline std::u16string standalonePolicyBinding(const sync::win::HistoryFile& file,const sync::AutoCapturePolicy& policy){
 auto id=file.identity();std::u16string value(id.begin(),id.end());value+=u"\n";
 value.append(policy.allowed.begin(),policy.allowed.end());value+=u"\n";value.append(policy.excluded.begin(),policy.excluded.end());value+=policy.images?u"\n1":u"\n0";return value;
}
inline std::optional<sync::AutoCapturePolicy> loadStandalonePolicy(const sync::win::HistoryFile& file){
 if(!standaloneIdentity(file))return {};
 NativeSettingsStore settings(file.path());
 auto value=settings.text(u"DasteStandalonePolicyV1",u"");auto first=value.find(u'\n'),second=first==value.npos?value.npos:value.find(u'\n',first+1),third=second==value.npos?value.npos:value.find(u'\n',second+1);
 if(third==value.npos||third+2!=value.size()||(value.back()!=u'0'&&value.back()!=u'1'))return {};
 auto allow=value.substr(first+1,second-first-1),exclude=value.substr(second+1,third-second-1);
 sync::AutoCapturePolicy policy{{allow.begin(),allow.end()},{exclude.begin(),exclude.end()},value.back()==u'1'};
 if(!sync::standalonePolicyValid(policy)||value!=standalonePolicyBinding(file,policy)||!sync::localPolicyHasSources(sync::windowsStandaloneCapturePolicy(policy)))return {};
 return policy;
}
// Extended local capture is a separate grant bound to the exact physical
// profile and basic allowlist. Old profiles do not gain consent on upgrade.
inline bool loadStandaloneNamedConsent(const sync::win::HistoryFile& file,const sync::AutoCapturePolicy& policy){
 if(!policy.images||!standaloneIdentity(file))return false;
 NativeSettingsStore settings(file.path());
 return settings.text(u"DasteStandaloneNamedConsentV1",u"")==standalonePolicyBinding(file,policy)+u"\nNamedLocalV1";
}
inline bool saveStandaloneNamedConsent(const sync::win::HistoryFile& file,const sync::AutoCapturePolicy& policy,bool enabled){
 if(!standaloneIdentity(file)||(enabled&&!policy.images))return false;
 NativeSettingsStore settings(file.path());
 return settings.setText(u"DasteStandaloneNamedConsentV1",enabled?standalonePolicyBinding(file,policy)+u"\nNamedLocalV1":u"");
}
inline bool saveStandalonePolicy(const sync::win::HistoryFile& file,const sync::AutoCapturePolicy& policy){
 if(!standaloneIdentity(file)||!sync::standalonePolicyValid(policy)||!sync::localPolicyHasSources(sync::windowsStandaloneCapturePolicy(policy)))return false;
 NativeSettingsStore settings(file.path());return settings.setText(u"DasteStandalonePolicyV1",standalonePolicyBinding(file,policy));
}
}
