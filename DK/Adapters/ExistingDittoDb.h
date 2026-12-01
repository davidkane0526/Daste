#pragma once
// Included after Ditto's PCH: the upstream SQLite API is already declared.
#include <windows.h>
#include <shlobj.h>
#include <string>
#include <vector>
namespace dk {
inline bool nativeDaste(){
 wchar_t v[4]{};return !(GetEnvironmentVariableW(L"DASTE_NATIVE_PANEL",v,4)==1&&v[0]==L'0');
}
inline bool debugSession(){
 wchar_t v[4]{};return GetEnvironmentVariableW(L"DASTE_DEBUG_SESSION",v,4)==1&&v[0]==L'1';
}
inline bool existingLocalDb(const wchar_t* path){
 if(!path||!*path)return false;
 auto attr=GetFileAttributesW(path);return attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_DIRECTORY);
}
inline bool compatibleDittoDb(const wchar_t* path){
 if(!existingLocalDb(path))return false;
 int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,nullptr,0,nullptr,nullptr);if(n<=1)return false;
 std::string u(static_cast<size_t>(n),'\0');if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,u.data(),n,nullptr,nullptr))return false;
 sqlite3* db=nullptr;int rc=sqlite3_open_v2(u.c_str(),&db,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);
 if(rc!=SQLITE_OK){if(db)sqlite3_close(db);return false;}
 sqlite3_busy_timeout(db,500);
 const char* statements[]={
   "SELECT lID,lDate,mText,lShortCut,lDontAutoDelete,CRC,bIsGroup,lParentID,QuickPasteText,clipOrder,clipGroupOrder,stickyClipOrder,stickyClipGroupOrder,globalShortCut FROM Main LIMIT 0",
   "SELECT lID,lParentID,strClipBoardFormat,ooData FROM Data LIMIT 0",
   "SELECT lID,TypeText FROM Types LIMIT 0",
   "SELECT lID,lClipID,lCopyBuffer FROM CopyBuffers LIMIT 0",
   "SELECT clipID,modifiedDate FROM MainDeletes LIMIT 0"
 };
 bool ok=true;for(auto sql:statements){sqlite3_stmt* st=nullptr;rc=sqlite3_prepare_v2(db,sql,-1,&st,nullptr);if(rc!=SQLITE_OK||sqlite3_step(st)!=SQLITE_DONE)ok=false;sqlite3_finalize(st);if(!ok)break;}
 sqlite3_close(db);return ok;
}
inline std::wstring expandedPath(const wchar_t* input){
 if(!input||!*input)return {};
 wchar_t b[32768]{};auto n=ExpandEnvironmentStringsW(input,b,static_cast<DWORD>(sizeof(b)/sizeof(*b)));
 return n&&n<sizeof(b)/sizeof(*b)?std::wstring(b):std::wstring{};
}
inline std::wstring discoverDittoDb(){
 // A user's explicit DBPath3 always takes precedence. This is first-run discovery only.
 wchar_t configured[32768]{};DWORD bytes=sizeof(configured);
 if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Ditto",L"DBPath3",RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ,nullptr,configured,&bytes)==ERROR_SUCCESS){
   auto p=expandedPath(configured);if(compatibleDittoDb(p.c_str()))return p;
 }
 wchar_t appdata[MAX_PATH]{};
 if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,appdata))){
   auto dir=std::wstring(appdata)+L"\\Ditto\\";
   wchar_t value[32768]{};GetPrivateProfileStringW(L"Ditto",L"DBPath3",L"",value,32768,(dir+L"Ditto.Settings").c_str());
   auto p=expandedPath(value);if(!p.empty()&&p.find(L':')==std::wstring::npos&&p.find(L'\\')!=0)p=dir+p;
   if(compatibleDittoDb(p.c_str()))return p;
   p=dir+L"Ditto.db";if(compatibleDittoDb(p.c_str()))return p;
 }
 // Portable databases already next to the running executable.
 wchar_t exe[32768]{};auto n=GetModuleFileNameW(nullptr,exe,32768);
 if(n&&n<32768){std::wstring dir(exe,n);auto slash=dir.find_last_of(L"\\/");if(slash!=std::wstring::npos){auto p=dir.substr(0,slash+1)+L"Ditto.db";if(compatibleDittoDb(p.c_str()))return p;}}
 return {};
}
}
