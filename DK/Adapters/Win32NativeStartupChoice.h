#pragma once
#include <windows.h>
#include <optional>
#include <string>
namespace dk::win32 {
// Discovery pointer only; the candidate database separately authenticates
// the exact physical source/archive and approved capture policy binding.
struct NativeReviewLaunch{std::wstring source,allowed;bool images=false;};
inline constexpr const wchar_t* nativeReviewKey=L"Software\\Daste\\NativeCandidate";
inline bool validReviewLaunch(const NativeReviewLaunch& r)noexcept{
 return !r.source.empty()&&r.source.size()<=30000&&!r.allowed.empty()&&r.allowed.size()<=2048&&
 r.source.find_first_of(L"\r\n")==r.source.npos&&r.allowed.find_first_of(L"\r\n")==r.allowed.npos&&
 r.source.find(L'\0')==r.source.npos&&r.allowed.find(L'\0')==r.allowed.npos;
}
inline std::optional<NativeReviewLaunch> loadReviewLaunch(){
 DWORD bytes=0;auto rc=RegGetValueW(HKEY_CURRENT_USER,nativeReviewKey,L"Selection",RRF_RT_REG_SZ,nullptr,nullptr,&bytes);
 if(rc!=ERROR_SUCCESS||bytes<sizeof(wchar_t)||bytes>65536||bytes%sizeof(wchar_t))return {};
 std::wstring value(bytes/sizeof(wchar_t),L'\0');
 if(RegGetValueW(HKEY_CURRENT_USER,nativeReviewKey,L"Selection",RRF_RT_REG_SZ,nullptr,value.data(),&bytes)!=ERROR_SUCCESS)return {};
 if(bytes<sizeof(wchar_t)||bytes%sizeof(wchar_t))return {};
 value.resize(bytes/sizeof(wchar_t));if(value.back()!=L'\0')return {};value.pop_back();
 auto first=value.find(L'\n'),second=first==value.npos?value.npos:value.find(L'\n',first+1);
 if(first==value.npos||second==value.npos||second+2!=value.size()||(value.back()!=L'0'&&value.back()!=L'1'))return {};
 NativeReviewLaunch r{value.substr(0,first),value.substr(first+1,second-first-1),value.back()==L'1'};
 return validReviewLaunch(r)?std::optional<NativeReviewLaunch>(std::move(r)):std::nullopt;
}
inline bool saveReviewLaunch(const NativeReviewLaunch& r){
 if(!validReviewLaunch(r))return false;
 const auto value=r.source+L"\n"+r.allowed+L"\n"+(r.images?L"1":L"0");
 if((value.size()+1)*sizeof(wchar_t)>65536)return false;
 HKEY key=nullptr;if(RegCreateKeyExW(HKEY_CURRENT_USER,nativeReviewKey,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return false;
 auto rc=RegSetValueExW(key,L"Selection",0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),static_cast<DWORD>((value.size()+1)*sizeof(wchar_t)));
 RegCloseKey(key);return rc==ERROR_SUCCESS;
}
inline bool clearReviewLaunch()noexcept{
 HKEY key=nullptr;auto rc=RegOpenKeyExW(HKEY_CURRENT_USER,nativeReviewKey,0,KEY_SET_VALUE,&key);
 if(rc==ERROR_FILE_NOT_FOUND||rc==ERROR_PATH_NOT_FOUND)return true;
 if(rc!=ERROR_SUCCESS)return false;
 rc=RegDeleteValueW(key,L"Selection");RegCloseKey(key);return rc==ERROR_SUCCESS||rc==ERROR_FILE_NOT_FOUND;
}
}
