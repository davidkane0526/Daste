#pragma once
// Bounded local diagnostics, independent of clipboard history, UI and SQLite.
#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <vector>
#include <algorithm>
#include <functional>
#include <string>
#include <cwchar>
namespace dk::diagnostics {
inline HANDLE logFile=INVALID_HANDLE_VALUE;
inline HMODULE dbgHelp=nullptr;
using DumpFn=decltype(&MiniDumpWriteDump);
inline DumpFn dumpFn=nullptr;
inline wchar_t dumpPath[32768]{};
inline volatile LONG crashInProgress=0,lastMessage=0;
inline void noteMessage(UINT msg)noexcept{InterlockedExchange(&lastMessage,static_cast<LONG>(msg));}
inline void write(const char* bytes,DWORD n)noexcept{
 if(logFile==INVALID_HANDLE_VALUE)return;
 DWORD written=0;WriteFile(logFile,bytes,n,&written,nullptr);FlushFileBuffers(logFile);
}
inline void line(const char* event,DWORD value=0)noexcept{
 if(logFile==INVALID_HANDLE_VALUE)return;
 LARGE_INTEGER size{};if(!GetFileSizeEx(logFile,&size)||size.QuadPart>=1024*1024)return;
 SYSTEMTIME t{};GetSystemTime(&t);char b[384]{};
 int n=snprintf(b,sizeof(b),"%04u-%02u-%02uT%02u:%02u:%02u.%03uZ pid=%lu tid=%lu %s code=0x%08lx msg=0x%lx\r\n",unsigned(t.wYear),unsigned(t.wMonth),unsigned(t.wDay),unsigned(t.wHour),unsigned(t.wMinute),unsigned(t.wSecond),unsigned(t.wMilliseconds),GetCurrentProcessId(),GetCurrentThreadId(),event,value,static_cast<unsigned long>(InterlockedCompareExchange(&lastMessage,0,0)));
 if(n>0&&n<int(sizeof(b)))write(b,static_cast<DWORD>(n));
}
inline LONG WINAPI unhandled(EXCEPTION_POINTERS* ep)noexcept{
 if(InterlockedCompareExchange(&crashInProgress,1,0)!=0)return EXCEPTION_CONTINUE_SEARCH;
 const DWORD code=ep&&ep->ExceptionRecord?ep->ExceptionRecord->ExceptionCode:0xe000da57;
 line("unhandled_exception",code);
 if(ep&&ep->ExceptionRecord&&logFile!=INVALID_HANDLE_VALUE){
  MEMORY_BASIC_INFORMATION mbi{};auto address=ep->ExceptionRecord->ExceptionAddress;
  if(VirtualQuery(address,&mbi,sizeof(mbi))&&mbi.Type==MEM_IMAGE){
   wchar_t module[MAX_PATH]{};GetModuleFileNameW(static_cast<HMODULE>(mbi.AllocationBase),module,MAX_PATH);
   module[MAX_PATH-1]=0;const wchar_t* base=wcsrchr(module,L'\\');base=base?base+1:module;
   char name[MAX_PATH*3]{};WideCharToMultiByte(CP_UTF8,0,base,-1,name,sizeof(name),nullptr,nullptr);
   char row[1024]{};int n=snprintf(row,sizeof(row),"fault_module=%s rva=0x%llx\r\n",name,static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(address)-reinterpret_cast<ULONG_PTR>(mbi.AllocationBase)));
   if(n>0&&n<int(sizeof(row)))write(row,static_cast<DWORD>(n));
  }
 }
 if(dumpFn&&dumpPath[0]){
  HANDLE file=CreateFileW(dumpPath,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(file!=INVALID_HANDLE_VALUE){
   MINIDUMP_EXCEPTION_INFORMATION ex{GetCurrentThreadId(),ep,FALSE};
   const BOOL ok=dumpFn(GetCurrentProcess(),GetCurrentProcessId(),file,static_cast<MINIDUMP_TYPE>(MiniDumpNormal|MiniDumpWithThreadInfo|MiniDumpWithUnloadedModules),ep?&ex:nullptr,nullptr,nullptr);
   const DWORD error=ok?0:GetLastError();FlushFileBuffers(file);CloseHandle(file);
   if(!ok)DeleteFileW(dumpPath);line(ok?"minidump_written":"minidump_failed",error);
  }else line("minidump_open_failed",GetLastError());
 }
 return EXCEPTION_EXECUTE_HANDLER;
}
[[noreturn]] inline void terminateHandler()noexcept{
 line("cpp_terminate");
 CONTEXT c{};RtlCaptureContext(&c);EXCEPTION_RECORD r{};r.ExceptionCode=0xe000da57;r.ExceptionAddress=reinterpret_cast<void*>(c.Rip);
 EXCEPTION_POINTERS ep{&r,&c};unhandled(&ep);TerminateProcess(GetCurrentProcess(),r.ExceptionCode);std::abort();
}
inline bool ordinaryDirectory(const std::filesystem::path& p){
 const DWORD a=GetFileAttributesW(p.c_str());return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)&&!(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
inline bool ownStem(const std::wstring& s){
 // Daste-YYYYMMDD-HHMMSS-mmm-PID
 if(s.size()<27||s.rfind(L"Daste-",0)!=0||s[14]!=L'-'||s[21]!=L'-'||s[25]!=L'-')return false;
 for(std::size_t i=6;i<s.size();++i)if(i!=14&&i!=21&&i!=25&&(s[i]<L'0'||s[i]>L'9'))return false;
 return true;
}
inline void prune(const std::filesystem::path& dir,const wchar_t* extension,std::size_t keep){
 namespace fs=std::filesystem;std::error_code ec;std::vector<fs::path> files;
 for(fs::directory_iterator it(dir,ec),end;!ec&&it!=end;it.increment(ec)){
  const auto p=it->path();const DWORD a=GetFileAttributesW(p.c_str());
  if(a==INVALID_FILE_ATTRIBUTES||(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||p.extension()!=extension||!ownStem(p.stem().wstring()))continue;
  files.push_back(p);
 }
 std::sort(files.begin(),files.end(),std::greater<fs::path>());
 for(std::size_t i=keep;i<files.size();++i)DeleteFileW(files[i].c_str());
}
inline void recordSource(){
 wchar_t exe[32768]{};if(!GetModuleFileNameW(nullptr,exe,32768))return;
 const auto source=std::filesystem::path(exe).parent_path()/L"source-commit.txt";
 const DWORD a=GetFileAttributesW(source.c_str());if(a==INVALID_FILE_ATTRIBUTES||(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return;
 HANDLE file=CreateFileW(source.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);if(file==INVALID_HANDLE_VALUE)return;
 char data[96]{};DWORD n=0;const bool ok=ReadFile(file,data,95,&n,nullptr)!=FALSE;CloseHandle(file);
 if(!ok||n<40)return;
 for(unsigned i=0;i<40;++i)if(!((data[i]>='0'&&data[i]<='9')||(data[i]>='a'&&data[i]<='f')||(data[i]>='A'&&data[i]<='F')))return;
 char b[64]{};const int count=snprintf(b,sizeof(b),"source_commit=%.40s\r\n",data);if(count>0&&count<int(sizeof(b)))write(b,static_cast<DWORD>(count));
}
inline bool initialize(const wchar_t* testDirectory=nullptr)noexcept{
 try{
  namespace fs=std::filesystem;fs::path dir;
  if(testDirectory)dir=testDirectory;
  else{
   wchar_t base[32768]{};const DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",base,32768);if(!n||n>=32768)return false;
   const auto root=fs::path(base)/L"Daste";std::error_code ec;fs::create_directory(root,ec);if(!ordinaryDirectory(root))return false;
   dir=root/L"Diagnostics";
  }
  std::error_code ec;fs::create_directory(dir,ec);if(!ordinaryDirectory(dir))return false;
  prune(dir,L".log",4);prune(dir,L".dmp",2);
  SYSTEMTIME t{};GetSystemTime(&t);wchar_t stem[100]{};
  swprintf_s(stem,L"Daste-%04u%02u%02u-%02u%02u%02u-%03u-%lu",unsigned(t.wYear),unsigned(t.wMonth),unsigned(t.wDay),unsigned(t.wHour),unsigned(t.wMinute),unsigned(t.wSecond),unsigned(t.wMilliseconds),GetCurrentProcessId());
  auto log=dir/(std::wstring(stem)+L".log"),dump=dir/(std::wstring(stem)+L".dmp");
  if(dump.native().size()>=32768)return false;
  wcscpy_s(dumpPath,dump.c_str());
  logFile=CreateFileW(log.c_str(),FILE_APPEND_DATA|GENERIC_READ,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(logFile==INVALID_HANDLE_VALUE)return false;
  dbgHelp=LoadLibraryExW(L"dbghelp.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
  if(dbgHelp)dumpFn=reinterpret_cast<DumpFn>(GetProcAddress(dbgHelp,"MiniDumpWriteDump"));
  ULONG guarantee=64*1024;SetThreadStackGuarantee(&guarantee);
  SetUnhandledExceptionFilter(unhandled);std::set_terminate(terminateHandler);
#ifdef DASTE_STANDALONE_VERSION
  line("startup_alpha",DASTE_STANDALONE_VERSION);
#else
  line("startup");
#endif
  recordSource();
  return true;
 }catch(...){return false;}
}
// Keep the handle alive through static teardown, including a late crash.
struct Session{~Session(){line("process_return");}};
}
