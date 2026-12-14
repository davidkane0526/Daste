#pragma once
// Application names as the user sees them in Windows, not as the executable
// file calls itself: Start menu shortcut names (localized by the shell, e.g.
// "微信" for Weixin.exe), packaged app names and the installed-programs list.
// Read only from local shell data and the registry; never from a network.
// Nothing here is per-application: every name comes from Windows itself.
#include "WindowsOwnerName.h"
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <propsys.h>
#include <appmodel.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"advapi32.lib")
#pragma comment(lib,"shlwapi.lib")
#pragma comment(lib,"user32.lib")
namespace dk::appnames {
inline std::wstring lower(std::wstring s){if(!s.empty())CharLowerBuffW(s.data(),static_cast<DWORD>(s.size()));return s;}
inline std::wstring expand(const std::wstring& s){
 if(s.find(L'%')==std::wstring::npos)return s;
 const DWORD n=ExpandEnvironmentStringsW(s.c_str(),nullptr,0);if(!n||n>32768)return s;
 std::wstring out(n,L'\0');if(!ExpandEnvironmentStringsW(s.c_str(),out.data(),n))return s;
 out.resize(wcsnlen(out.c_str(),out.size()));return out;
}
// Lower-case absolute path with backslashes and no quotes or trailing slash.
inline std::wstring normalPath(std::wstring p){
 auto first=p.find_first_not_of(L" \t\"");if(first==std::wstring::npos)return {};
 auto last=p.find_last_not_of(L" \t\"");p=expand(p.substr(first,last-first+1));
 std::replace(p.begin(),p.end(),L'/',L'\\');
 while(p.size()>3&&p.back()==L'\\')p.pop_back();
 if(p.size()<3||p[1]!=L':'||p[2]!=L'\\')return {};
 return lower(p);
}
inline std::wstring parentOf(const std::wstring& p){auto i=p.find_last_of(L'\\');return i==std::wstring::npos?std::wstring{}:p.substr(0,i);}
inline std::wstring fileOf(const std::wstring& p){auto i=p.find_last_of(L'\\');return i==std::wstring::npos?p:p.substr(i+1);}
inline std::wstring stemOf(const std::wstring& p){auto f=fileOf(p);auto i=f.find_last_of(L'.');return i==std::wstring::npos?f:f.substr(0,i);}
inline bool isExe(const std::wstring& p){return p.size()>4&&p.compare(p.size()-4,4,L".exe")==0;}
inline bool uninstaller(const std::wstring& p){const auto s=stemOf(p);return s.rfind(L"unins",0)==0||s.find(L"uninstall")!=std::wstring::npos;}

// Installed-program names often carry a version or architecture:
// "Snipaste 2.10.3", "7-Zip 23.01 (x64)". Keep the product name.
inline std::wstring withoutVersion(std::wstring name){
 auto trim=[](std::wstring& s){auto a=s.find_first_not_of(L" 　-");auto b=s.find_last_not_of(L" 　-");s=a==std::wstring::npos?std::wstring{}:s.substr(a,b-a+1);};
 for(int round=0;round<4;++round){
  trim(name);const auto before=name;
  if(!name.empty()&&name.back()==L')'){
   const auto open=name.find_last_of(L'(');
   if(open!=std::wstring::npos&&open>0){
    const auto inner=lower(name.substr(open+1,name.size()-open-2));
    bool arch=false;
    for(auto w:{L"x64",L"x86",L"64-bit",L"32-bit",L"64 bit",L"32 bit",L"64bit",L"32bit",L"64位",L"32位",L"64 位",L"32 位",L"amd64",L"arm64",L"user",L"machine",L"per-user",L"all users"})if(inner==w)arch=true;
    bool version=!inner.empty();for(auto c:inner)if(!(iswdigit(c)||c==L'.'||c==L'v'))version=false;
    if(arch||version)name=name.substr(0,open);
   }
  }
  trim(name);
  const auto space=name.find_last_of(L' ');
  if(space!=std::wstring::npos&&space>0){
   auto token=lower(name.substr(space+1));if(!token.empty()&&token[0]==L'v')token=token.substr(1);
   bool version=!token.empty()&&iswdigit(token[0]);
   for(auto c:token)if(!(iswdigit(c)||c==L'.'||c==L'-'||c==L'_'||(c>=L'a'&&c<=L'z')))version=false;
   if(version&&token.find(L'.')!=std::wstring::npos)name=name.substr(0,space);
  }
  if(name==before)break;
 }
 trim(name);return name;
}

enum class Origin{shortcut=0,apps=1,installed=2};
struct DirEntry{std::wstring dir,stem,name;Origin origin;};
struct Index{
 std::unordered_map<std::wstring,std::wstring> byAumid;         // lower AUMID -> name
 std::unordered_map<std::wstring,std::wstring> byPath[3];       // per origin: exact exe path -> name
 std::unordered_map<std::wstring,std::wstring> byFile[3];       // per origin: unique exe file name -> name
 std::wstring windowsDir; // trusted Windows root, not a shortcut target
 std::vector<DirEntry> dirs;                                    // application folders
};
struct Roots{
 std::vector<std::pair<std::wstring,int>> shortcuts; // folder, rank (lower is preferred)
 struct Uninstall{HKEY hive;std::wstring key;REGSAM view;};
 std::vector<Uninstall> uninstall;
 bool appsFolder=false;
 std::vector<std::wstring> genericDirs; // never treated as an application folder
 std::wstring windowsDir;
};
inline std::wstring knownFolder(REFKNOWNFOLDERID id){
 PWSTR raw=nullptr;std::wstring out;
 if(SUCCEEDED(SHGetKnownFolderPath(id,KF_FLAG_DONT_VERIFY,nullptr,&raw))&&raw)out=raw;
 if(raw)CoTaskMemFree(raw);return out;
}
inline Roots defaultRoots(){
 Roots r;
 for(auto id:{&FOLDERID_Programs,&FOLDERID_CommonPrograms}){auto p=knownFolder(*id);if(!p.empty())r.shortcuts.emplace_back(p,0);}
 for(auto id:{&FOLDERID_Desktop,&FOLDERID_PublicDesktop}){auto p=knownFolder(*id);if(!p.empty())r.shortcuts.emplace_back(p,1);}
 const std::wstring key=L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
 r.uninstall={{HKEY_CURRENT_USER,key,0},{HKEY_LOCAL_MACHINE,key,KEY_WOW64_64KEY},{HKEY_LOCAL_MACHINE,key,KEY_WOW64_32KEY}};
 r.appsFolder=true;
 r.windowsDir=knownFolder(FOLDERID_Windows);
 for(auto id:{&FOLDERID_ProgramFiles,&FOLDERID_ProgramFilesX86,&FOLDERID_ProgramFilesX64,&FOLDERID_ProgramData,
              &FOLDERID_LocalAppData,&FOLDERID_RoamingAppData,&FOLDERID_UserProgramFiles,&FOLDERID_Profile,&FOLDERID_Desktop,
              &FOLDERID_Downloads,&FOLDERID_Documents,&FOLDERID_ProgramFilesCommon,&FOLDERID_ProgramFilesCommonX86,&FOLDERID_LocalAppDataLow}){
  auto p=knownFolder(*id);if(!p.empty())r.genericDirs.push_back(p);
 }
 auto local=knownFolder(FOLDERID_LocalAppData);if(!local.empty())r.genericDirs.push_back(local+L"\\Programs");
 return r;
}

namespace detail {
struct Candidate{std::wstring name;bool arguments;int rank;};
inline bool better(const Candidate& a,const Candidate& b){
 if(a.arguments!=b.arguments)return !a.arguments;
 if(a.rank!=b.rank)return a.rank<b.rank;
 if(a.name.size()!=b.name.size())return a.name.size()<b.name.size();
 return a.name<b.name;
}
inline std::wstring shortcutName(const std::wstring& link){
 SHFILEINFOW info{};std::wstring name;
 if(SHGetFileInfoW(link.c_str(),0,&info,sizeof(info),SHGFI_DISPLAYNAME))name=info.szDisplayName;
 if(name.empty())name=stemOf(link);
 if(name.size()>4&&lower(name.substr(name.size()-4))==L".lnk")name.resize(name.size()-4);
 return cleanOwnerName(name,nullptr);
}
// Squirrel-style launchers: Update.exe --processStart "App.exe".
inline std::wstring processStart(const std::wstring& args){
 const auto l=lower(args);const auto at=l.find(L"--processstart");if(at==std::wstring::npos)return {};
 auto i=l.find_first_not_of(L" =",at+14);if(i==std::wstring::npos)return {};
 std::wstring token;
 if(l[i]==L'"'){auto e=l.find(L'"',i+1);token=l.substr(i+1,e==std::wstring::npos?std::wstring::npos:e-i-1);}
 else{auto e=l.find(L' ',i);token=l.substr(i,e==std::wstring::npos?std::wstring::npos:e-i);}
 return isExe(token)&&token.find_first_of(L"\\/:")==std::wstring::npos?token:std::wstring{};
}
struct ComPtrRelease{IUnknown* p;~ComPtrRelease(){if(p)p->Release();}};
struct Builder{
 std::unordered_map<std::wstring,std::vector<Candidate>> paths[3];
 std::unordered_map<std::wstring,std::vector<Candidate>> extraFiles; // processStart targets
 std::vector<std::wstring> generic;std::wstring windows;
 Index index;
 // Shared folders never name one application; nothing under Windows does.
 bool genericDir(const std::wstring& dir)const{
  if(dir.size()<=3)return true;
  if(!windows.empty()&&(dir==windows||dir.rfind(windows+L"\\",0)==0))return true;
  return std::find(generic.begin(),generic.end(),dir)!=generic.end();
 }
 void addShortcut(const std::wstring& link,int rank,IShellLinkW* shell){
  IPersistFile* file=nullptr;if(FAILED(shell->QueryInterface(IID_PPV_ARGS(&file)))||!file)return;
  const HRESULT loaded=file->Load(link.c_str(),STGM_READ);file->Release();if(FAILED(loaded))return;
  std::vector<wchar_t> target(32768);if(FAILED(shell->GetPath(target.data(),static_cast<int>(target.size()),nullptr,SLGP_RAWPATH)))return;
  const auto path=normalPath(target.data());if(path.empty()||!isExe(path)||uninstaller(path))return;
  std::vector<wchar_t> args(4096);if(FAILED(shell->GetArguments(args.data(),static_cast<int>(args.size()))))args[0]=0;
  const std::wstring arguments(args.data());
  const auto name=shortcutName(link);if(name.empty())return;
  // A shortcut opening a document, folder or sample is not an app identity.
  const auto started=processStart(arguments);
  if(!arguments.empty()&&started.empty())return;
  paths[0][path].push_back({name,!arguments.empty(),rank});
  if(!started.empty())extraFiles[started].push_back({name,false,rank});
 }
 void scanShortcuts(const std::wstring& root,int rank){
  IShellLinkW* shell=nullptr;
  if(FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&shell)))||!shell)return;
  ComPtrRelease release{shell};
  std::error_code ec;unsigned seen=0;
  for(std::filesystem::recursive_directory_iterator it(root,std::filesystem::directory_options::skip_permission_denied,ec),end;!ec&&it!=end;it.increment(ec)){
   if(++seen>8000)break;
   if(it.depth()>5){it.disable_recursion_pending();continue;}
   std::error_code typeError;
   if(it->is_symlink(typeError)&&it->is_directory(typeError)){it.disable_recursion_pending();continue;}
   if(!it->is_regular_file(typeError))continue;
   const auto& p=it->path();
   if(lower(p.extension().wstring())!=L".lnk")continue;
   try{addShortcut(p.wstring(),rank,shell);}catch(...){}
  }
 }
 static std::wstring regText(HKEY key,const wchar_t* value){
  std::vector<wchar_t> buffer(4096);DWORD bytes=static_cast<DWORD>(buffer.size()*sizeof(wchar_t));DWORD type=0;
  if(RegGetValueW(key,nullptr,value,RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ|RRF_NOEXPAND,&type,buffer.data(),&bytes)!=ERROR_SUCCESS)return {};
  std::wstring out(buffer.data());if(type==REG_EXPAND_SZ)out=expand(out);
  if(!out.empty()&&out[0]==L'@'){
   wchar_t resolved[512]{};if(SUCCEEDED(SHLoadIndirectString(out.c_str(),resolved,512,nullptr)))out=resolved;else out.clear();
  }
  return out;
 }
 static DWORD regNumber(HKEY key,const wchar_t* value){DWORD v=0,bytes=sizeof(v);return RegGetValueW(key,nullptr,value,RRF_RT_REG_DWORD,nullptr,&v,&bytes)==ERROR_SUCCESS?v:0;}
 void scanUninstall(const Roots::Uninstall& root){
  HKEY base=nullptr;if(RegOpenKeyExW(root.hive,root.key.c_str(),0,KEY_READ|root.view,&base)!=ERROR_SUCCESS)return;
  struct Close{HKEY k;~Close(){RegCloseKey(k);}} close{base};
  for(DWORD i=0;i<4000;++i){
   wchar_t sub[256];DWORD length=256;if(RegEnumKeyExW(base,i,sub,&length,nullptr,nullptr,nullptr,nullptr)!=ERROR_SUCCESS)break;
   HKEY entry=nullptr;if(RegOpenKeyExW(base,sub,0,KEY_READ|root.view,&entry)!=ERROR_SUCCESS)continue;
   Close entryClose{entry};
   if(regNumber(entry,L"SystemComponent")==1||!regText(entry,L"ParentKeyName").empty()||!regText(entry,L"ReleaseType").empty())continue;
   const auto name=cleanOwnerName(withoutVersion(regText(entry,L"DisplayName")),nullptr);if(name.empty())continue;
   auto icon=regText(entry,L"DisplayIcon");
   if(auto comma=icon.find_last_of(L',');comma!=std::wstring::npos&&comma>icon.find_last_of(L'\\'))icon=icon.substr(0,comma);
   const auto iconPath=normalPath(icon);
   if(!iconPath.empty()&&isExe(iconPath)&&!uninstaller(iconPath)){
    paths[2][iconPath].push_back({name,false,0});
    const auto dir=parentOf(iconPath);if(!genericDir(dir))index.dirs.push_back({dir,stemOf(iconPath),name,Origin::installed});
   }
   const auto location=normalPath(regText(entry,L"InstallLocation"));
   if(!location.empty()&&!genericDir(location))index.dirs.push_back({location,{},name,Origin::installed});
  }
 }
 void scanApps(){
  IShellItem* folder=nullptr;
  if(FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder,KF_FLAG_DEFAULT,nullptr,IID_PPV_ARGS(&folder)))||!folder)return;
  ComPtrRelease releaseFolder{folder};
  IEnumShellItems* items=nullptr;if(FAILED(folder->BindToHandler(nullptr,BHID_EnumItems,IID_PPV_ARGS(&items)))||!items)return;
  ComPtrRelease releaseItems{items};
  // Fixed property keys (propkey.h): System.AppUserModel.ID, System.Link.TargetParsingPath.
  static const PROPERTYKEY aumidKey{{0x9F4C2855,0x9F79,0x4B39,{0xA8,0xD0,0xE1,0xD4,0x2D,0xE1,0xD5,0xF3}},5};
  static const PROPERTYKEY targetKey{{0xB9B4B3FC,0x2B51,0x4A42,{0xB5,0xD8,0x32,0x41,0x46,0xAF,0xCF,0x25}},2};
  for(unsigned count=0;count<4000;++count){
   IShellItem* item=nullptr;ULONG fetched=0;if(items->Next(1,&item,&fetched)!=S_OK||!item)break;
   ComPtrRelease releaseItem{item};
   PWSTR display=nullptr;if(FAILED(item->GetDisplayName(SIGDN_NORMALDISPLAY,&display))||!display)continue;
   const auto name=cleanOwnerName(display,nullptr);CoTaskMemFree(display);if(name.empty())continue;
   IShellItem2* rich=nullptr;if(FAILED(item->QueryInterface(IID_PPV_ARGS(&rich)))||!rich)continue;
   ComPtrRelease releaseRich{rich};
   PWSTR value=nullptr;
   if(SUCCEEDED(rich->GetString(aumidKey,&value))&&value){auto id=lower(value);CoTaskMemFree(value);value=nullptr;if(!id.empty()&&id.size()<1024)index.byAumid.emplace(id,name);}
   if(SUCCEEDED(rich->GetString(targetKey,&value))&&value){
    const auto path=normalPath(value);CoTaskMemFree(value);value=nullptr;
    if(!path.empty()&&isExe(path)&&!uninstaller(path))paths[1][path].push_back({name,false,0});
   }
  }
 }
 // One name per exact executable. A path reached only through shortcuts with
 // different arguments ("Computer Management" and "Services" both open
 // mmc.exe) has no single name.
 void finish(){
  for(int origin=0;origin<3;++origin){
   std::unordered_map<std::wstring,std::wstring> files;std::unordered_set<std::wstring> ambiguous;
   for(auto& [path,list]:paths[origin]){
    std::sort(list.begin(),list.end(),better);
    const auto& best=list.front();
    if((best.arguments||origin!=0)&&std::any_of(list.begin(),list.end(),[&](const Candidate& c){return c.name!=best.name;}))continue;
    index.byPath[origin].emplace(path,best.name);
    const auto file=fileOf(path);
    if(auto it=files.find(file);it!=files.end()&&it->second!=best.name)ambiguous.insert(file);else files.emplace(file,best.name);
    const auto dir=parentOf(path);
    if(origin==0&&!genericDir(dir))index.dirs.push_back({dir,stemOf(path),best.name,Origin::shortcut});
   }
   if(origin==0)for(auto& [file,list]:extraFiles){
    std::sort(list.begin(),list.end(),better);
    if(auto it=files.find(file);it!=files.end()&&it->second!=list.front().name)ambiguous.insert(file);else files.emplace(file,list.front().name);
   }
   for(auto& [file,name]:files)if(!ambiguous.count(file))index.byFile[origin].emplace(file,name);
  }
 }
};
}

// Build synchronously. COM must be initialized on the calling thread.
inline Index buildIndex(const Roots& roots){
 detail::Builder b;
 for(const auto& g:roots.genericDirs){auto n=normalPath(g);if(!n.empty())b.generic.push_back(n);}
 b.windows=normalPath(roots.windowsDir);b.index.windowsDir=b.windows;
 for(const auto& [dir,rank]:roots.shortcuts)try{b.scanShortcuts(dir,rank);}catch(...){}
 if(roots.appsFolder)try{b.scanApps();}catch(...){}
 for(const auto& u:roots.uninstall)try{b.scanUninstall(u);}catch(...){}
 b.finish();
 return std::move(b.index);
}

inline std::wstring nameForFileLower(const Index& index,const std::wstring& file){
 for(int origin=0;origin<3;++origin)if(auto it=index.byFile[origin].find(file);it!=index.byFile[origin].end())return it->second;
 return {};
}
// Name for a running process, from its full image path and, for packaged
// apps, its application user model ID.
inline std::wstring nameForProcess(const Index& index,const std::wstring& image,const std::wstring& aumid={}){
 const auto path=normalPath(image);if(path.empty())return {};
 if(!index.windowsDir.empty()&&path==index.windowsDir+L"\\explorer.exe")return explorerDisplayName();
 if(!aumid.empty())if(auto it=index.byAumid.find(lower(aumid));it!=index.byAumid.end())return it->second;
 for(int origin=0;origin<3;++origin)if(auto it=index.byPath[origin].find(path);it!=index.byPath[origin].end())return it->second;
 // A helper or launched process inside an application's folder
 // (C:\...\DingDing\main\current\DingTalk.exe under the launcher's folder).
 const DirEntry* best=nullptr;const auto stem=stemOf(path);
 auto rankOf=[&](const DirEntry& e){return std::make_tuple(e.dir.size(),e.origin==Origin::shortcut?1:0,!e.stem.empty()&&e.stem==stem?1:0);};
 for(const auto& e:index.dirs){
  if(path.size()<=e.dir.size()+1||path.compare(0,e.dir.size(),e.dir)!=0||path[e.dir.size()]!=L'\\')continue;
  if(!best||rankOf(e)>rankOf(*best)||(rankOf(e)==rankOf(*best)&&e.name.size()<best->name.size()))best=&e;
 }
 if(best)return best->name;
 // A basename match across unrelated installations is not process identity.
 return {};
}
// Name for an executable file name alone (history rows keep only that).
inline std::wstring nameForFile(const Index& index,const std::wstring& exe){
 const auto file=lower(exe);if(file.empty()||file.find_first_of(L"\\/:")!=std::wstring::npos)return {};
 if(file==L"explorer.exe")return explorerDisplayName();
 return nameForFileLower(index,file);
}

// Process-wide catalog, built once in the background and refreshed after
// software changes. Lookups never block the UI; capture may wait briefly.
class Catalog{
 std::mutex lock_;std::condition_variable ready_;
 std::shared_ptr<const Index> index_;bool building_=false;
 std::chrono::steady_clock::time_point built_{};
 void start(){
  if(building_)return;building_=true;
  try{
   std::thread([this]{
    std::shared_ptr<const Index> next;
    const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
    try{next=std::make_shared<Index>(buildIndex(defaultRoots()));}catch(...){next=std::make_shared<Index>();}
    if(SUCCEEDED(com))CoUninitialize();
    {std::lock_guard guard(lock_);index_=std::move(next);building_=false;built_=std::chrono::steady_clock::now();}
    ready_.notify_all();
   }).detach();
  }catch(...){building_=false;}
 }
public:
 // Never destroyed: the builder thread may outlive static destruction.
 static Catalog& get(){static Catalog* catalog=new Catalog;return *catalog;}
 std::shared_ptr<const Index> current(std::chrono::milliseconds wait=std::chrono::milliseconds(0),bool refreshIfOld=false){
  std::unique_lock guard(lock_);
  if(!index_)start();
  else if(refreshIfOld&&std::chrono::steady_clock::now()-built_>std::chrono::minutes(3))start();
  if(!index_&&wait.count()>0)ready_.wait_for(guard,wait,[&]{return index_!=nullptr;});
  return index_;
 }
};
inline std::wstring processAumid(HANDLE process){
 UINT32 length=0;if(GetApplicationUserModelId(process,&length,nullptr)!=ERROR_INSUFFICIENT_BUFFER||!length||length>1024)return {};
 std::wstring id(length,L'\0');if(GetApplicationUserModelId(process,&length,id.data())!=ERROR_SUCCESS)return {};
 id.resize(wcsnlen(id.c_str(),id.size()));return id;
}
}
