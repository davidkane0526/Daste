#pragma once
// Friendly, localized application names for history card headers.
// Read only from the local executable and the shell's own registration
// (FriendlyAppName or the file's version description). Never from a network.
#include <windows.h>
#include <shlwapi.h>
#include <cstdint>
#include <cwchar>
#include <string>
#include <vector>
#pragma comment(lib,"shlwapi.lib")
#pragma comment(lib,"version.lib")
namespace dk {
// Trim, reject control characters and overly long values. An empty result
// means "no usable friendly name"; the caller falls back to the file name.
inline std::wstring cleanOwnerName(std::wstring value,const wchar_t* image){
 for(auto c:value)if(c<32||c==127||(c>=0x200B&&c<=0x200F)||(c>=0x202A&&c<=0x202E)||(c>=0x2066&&c<=0x2069))return {};
 const auto first=value.find_first_not_of(L" 　");if(first==std::wstring::npos)return {};
 const auto last=value.find_last_not_of(L" 　");value=value.substr(first,last-first+1);
 if(value.size()>64)return {};
 const wchar_t* tail=image?wcsrchr(image,L'\\'):nullptr;tail=tail?tail+1:image;
 if(tail&&_wcsicmp(value.c_str(),tail)==0)return {};
 return value;
}
inline std::wstring versionDescription(const wchar_t* image){
 DWORD ignored=0;const DWORD size=GetFileVersionInfoSizeExW(FILE_VER_GET_LOCALISED|FILE_VER_GET_NEUTRAL,image,&ignored);
 if(!size||size>4*1024*1024)return {};
 std::vector<std::uint8_t> data(size);
 if(!GetFileVersionInfoExW(FILE_VER_GET_LOCALISED|FILE_VER_GET_NEUTRAL,image,0,size,data.data()))return {};
 struct Lang{WORD language,codePage;};Lang* langs=nullptr;UINT bytes=0;
 if(!VerQueryValueW(data.data(),L"\\VarFileInfo\\Translation",reinterpret_cast<void**>(&langs),&bytes)||!langs||bytes<sizeof(Lang))return {};
 const LANGID ui=GetUserDefaultUILanguage();UINT pick=0;
 for(UINT i=0;i<bytes/sizeof(Lang);++i)if(langs[i].language==ui){pick=i;break;}
 wchar_t key[64]{};swprintf_s(key,L"\\StringFileInfo\\%04x%04x\\FileDescription",langs[pick].language,langs[pick].codePage);
 wchar_t* text=nullptr;UINT chars=0;
 if(!VerQueryValueW(data.data(),key,reinterpret_cast<void**>(&text),&chars)||!text||!chars)return {};
 return std::wstring(text,wcsnlen(text,chars));
}
// Explorer is a shared shell host; shortcuts to arbitrary folders must never
// determine its application name. Localize the canonical name, not the folder.
inline std::wstring explorerDisplayName(){
 return PRIMARYLANGID(GetUserDefaultUILanguage())==LANG_CHINESE?L"文件资源管理器":L"File Explorer";
}
// Use the executable's own metadata, not a document association's name.
inline std::wstring executableDisplayName(const wchar_t* image){
 if(!image||!image[0])return {};
 try{
  const auto* tail=wcsrchr(image,L'\\');
  if(tail&&_wcsicmp(tail+1,L"explorer.exe")==0){
   wchar_t windows[MAX_PATH]{};const auto n=GetWindowsDirectoryW(windows,MAX_PATH);
   if(n&&n<MAX_PATH&&_wcsicmp((std::wstring(windows)+L"\\explorer.exe").c_str(),image)==0)return explorerDisplayName();
  }
  return cleanOwnerName(versionDescription(image),image);
 }catch(...){}
 return {};
}
// Old history rows keep only the file name. Resolve it through App Paths,
// as registeredOwnerIcon does, without searching the disk.
inline std::wstring registeredOwnerName(const std::wstring& exe){
 try{
  if(exe.size()<5||exe.size()>128||exe.find_first_of(L"\\/:")!=std::wstring::npos||_wcsicmp(exe.c_str()+exe.size()-4,L".exe")!=0)return {};
  const std::wstring key=L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\"+exe;
  for(auto hive:{HKEY_CURRENT_USER,HKEY_LOCAL_MACHINE}){
   std::vector<wchar_t> path(32768);DWORD bytes=static_cast<DWORD>(path.size()*sizeof(wchar_t));
   if(RegGetValueW(hive,key.c_str(),nullptr,RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ,nullptr,path.data(),&bytes)!=ERROR_SUCCESS)continue;
   std::wstring image(path.data());if(image.size()>2&&image.front()==L'"'&&image.back()==L'"')image=image.substr(1,image.size()-2);
   if(image.size()<4||image[1]!=L':'||image[2]!=L'\\')continue;
   wchar_t root[]={image[0],L':',L'\\',0};if(GetDriveTypeW(root)!=DRIVE_FIXED)continue;
   auto tail=image.find_last_of(L'\\');if(tail==std::wstring::npos||_wcsicmp(image.c_str()+tail+1,exe.c_str())!=0)continue;
   auto name=executableDisplayName(image.c_str());if(!name.empty())return name;
  }
 }catch(...){}
 return {};
}
}
