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
inline std::wstring environmentPath(const wchar_t* name){
 DWORD n=GetEnvironmentVariableW(name,nullptr,0);if(!n||n>32768)return {};
 std::vector<wchar_t> value(n);DWORD got=GetEnvironmentVariableW(name,value.data(),n);
 return got&&got<n?std::wstring(value.data(),got):std::wstring{};
}
inline std::wstring registryDittoDb(){
 DWORD bytes=0,type=0;
 LONG rc=RegGetValueW(HKEY_CURRENT_USER,L"Software\\Ditto",L"DBPath3",RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ,&type,nullptr,&bytes);
 if(rc!=ERROR_SUCCESS||bytes<sizeof(wchar_t)||bytes>65536)return {};
 std::vector<wchar_t> value(bytes/sizeof(wchar_t)+1);
 rc=RegGetValueW(HKEY_CURRENT_USER,L"Software\\Ditto",L"DBPath3",RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ,&type,value.data(),&bytes);
 if(rc!=ERROR_SUCCESS)return {};
 return expandedPath(value.data());
}
inline std::string sqliteUtf8Path(const wchar_t* path){
 if(!path||!*path)return {};
 int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,nullptr,0,nullptr,nullptr);if(n<=1)return {};
 std::string out(static_cast<std::size_t>(n),'\\0');
 if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,out.data(),n,nullptr,nullptr))return {};
 out.resize(static_cast<std::size_t>(n-1));return out;
}
inline bool sameDatabasePath(const std::wstring& a,const std::wstring& b){
 if(a.empty()||b.empty())return false;
 wchar_t aa[32768]{},bb[32768]{};
 DWORD na=GetFullPathNameW(a.c_str(),32768,aa,nullptr),nb=GetFullPathNameW(b.c_str(),32768,bb,nullptr);
 if(!na||na>=32768||!nb||nb>=32768)return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_EQUAL;
 return CompareStringOrdinal(aa,-1,bb,-1,TRUE)==CSTR_EQUAL;
}
inline std::wstring discoverDittoDb(){
 // Prefer an adjacent portable database, then the original installed Ditto database.
 wchar_t exe[32768]{};auto n=GetModuleFileNameW(nullptr,exe,32768);
 if(n&&n<32768){std::wstring dir(exe,n);auto slash=dir.find_last_of(L"\\/");if(slash!=std::wstring::npos){auto p=dir.substr(0,slash+1)+L"Ditto.db";if(compatibleDittoDb(p.c_str()))return p;}}
 if(debugSession())return {};
 auto configured=registryDittoDb();if(compatibleDittoDb(configured.c_str()))return configured;
 auto roaming=environmentPath(L"APPDATA");
 if(!roaming.empty()){auto p=roaming+L"\\Ditto\\Ditto.db";if(compatibleDittoDb(p.c_str()))return p;}
 auto local=environmentPath(L"LOCALAPPDATA");
 if(!local.empty()){
   auto p=local+L"\\Packages\\60145ScottBrogden.ditto-cp_n6b029mg40na2\\LocalCache\\Local\\Ditto_WindowsApp\\Ditto.db";
   if(compatibleDittoDb(p.c_str()))return p;
   auto packages=local+L"\\Packages\\*ditto*";
   WIN32_FIND_DATAW item{};HANDLE h=FindFirstFileW(packages.c_str(),&item);
   if(h!=INVALID_HANDLE_VALUE){
     do{if((item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!(item.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)){
       auto candidate=local+L"\\Packages\\"+item.cFileName+L"\\LocalCache\\Local\\Ditto_WindowsApp\\Ditto.db";
       if(compatibleDittoDb(candidate.c_str())){FindClose(h);return candidate;}
     }}while(FindNextFileW(h,&item));FindClose(h);
   }
 }
 return {};
}
inline std::wstring defaultDasteDatabasePath(){
 auto roaming=environmentPath(L"APPDATA");if(roaming.empty())return {};
 auto directory=roaming+L"\\Daste";auto attr=GetFileAttributesW(directory.c_str());
 if(attr==INVALID_FILE_ATTRIBUTES){if(!CreateDirectoryW(directory.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return {};attr=GetFileAttributesW(directory.c_str());}
 if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY))return {};
 return directory+L"\\Daste.db";
}
inline std::wstring importedDatabasePath(const std::wstring& current){
 auto slash=current.find_last_of(L"\\/");if(slash==std::wstring::npos)return {};
 auto dir=current.substr(0,slash+1);
 for(unsigned i=0;i<100;++i){
   std::wstring name=L"Daste-Ditto-imported";if(i)name+=L"-"+std::to_wstring(i+1);
   auto candidate=dir+name+L".db";if(GetFileAttributesW(candidate.c_str())==INVALID_FILE_ATTRIBUTES)return candidate;
 }
 return {};
}
inline bool backupDittoDb(const wchar_t* source,const wchar_t* destination){
 if(!compatibleDittoDb(source)||!destination||!*destination||GetFileAttributesW(destination)!=INVALID_FILE_ATTRIBUTES)return false;
 auto srcPath=sqliteUtf8Path(source),dstPath=sqliteUtf8Path(destination);if(srcPath.empty()||dstPath.empty())return false;
 sqlite3* src=nullptr;sqlite3* dst=nullptr;
 int rc=sqlite3_open_v2(srcPath.c_str(),&src,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);
 if(rc!=SQLITE_OK){if(src)sqlite3_close_v2(src);return false;}
 rc=sqlite3_open_v2(dstPath.c_str(),&dst,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_NOMUTEX,nullptr);
 if(rc!=SQLITE_OK){if(dst)sqlite3_close_v2(dst);sqlite3_close_v2(src);DeleteFileW(destination);return false;}
 sqlite3_busy_timeout(src,1500);sqlite3_busy_timeout(dst,1500);
 sqlite3_backup* backup=sqlite3_backup_init(dst,"main",src,"main");bool ok=false;
 if(backup){
   for(unsigned attempt=0;attempt<2000;++attempt){
     rc=sqlite3_backup_step(backup,-1);
     if(rc==SQLITE_DONE){ok=true;break;}
     if(rc==SQLITE_OK)continue;
     if(rc==SQLITE_BUSY||rc==SQLITE_LOCKED){Sleep(50);continue;}
     break;
   }
   int finish=sqlite3_backup_finish(backup);ok=ok&&finish==SQLITE_OK;
 }
 sqlite3_close_v2(dst);sqlite3_close_v2(src);
 if(ok)ok=compatibleDittoDb(destination);
 if(!ok)DeleteFileW(destination);
 return ok;
}
inline long long dittoClipCount(const wchar_t* path){
 auto utf8=sqliteUtf8Path(path);if(utf8.empty())return -1;
 sqlite3* db=nullptr;if(sqlite3_open_v2(utf8.c_str(),&db,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr)!=SQLITE_OK){if(db)sqlite3_close_v2(db);return -1;}
 sqlite3_stmt* st=nullptr;long long count=-1;
 if(sqlite3_prepare_v2(db,"SELECT count(*) FROM Main WHERE bIsGroup=0",-1,&st,nullptr)==SQLITE_OK&&sqlite3_step(st)==SQLITE_ROW)count=sqlite3_column_int64(st,0);
 if(st)sqlite3_finalize(st);sqlite3_close_v2(db);return count;
}
}
