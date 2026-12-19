#pragma once
// Bounded local diagnostics, independent of clipboard history, UI and SQLite.
//
// What ends up in %LOCALAPPDATA%\Daste\Diagnostics:
//  - Daste-<UTC stamp>-<pid>.log, one per process (with -p2.. segments when a
//    segment reaches segmentBytes). Lines carry a level: DEBUG INFO WARN ERROR
//    FATAL. DEBUG is written only when DASTE_LOG_LEVEL=debug or the file
//    Diagnostics\debug-logging exists. Never clip text, keys or pairing codes.
//  - Daste-<UTC stamp>-<pid>.dmp, a small minidump for a crash in this process.
//  - reviewed-sessions.txt, which earlier sessions this file already reported.
//
// Crash coverage: unhandled SEH exceptions on any thread (including stack
// overflow, written from a dedicated reporter thread), std::terminate on the
// main thread, abort() from any thread (default std::terminate on worker
// threads lands here because MSVC terminate handlers are per thread), CRT
// invalid-parameter and pure-call failures, and heap corruption (seen by a
// vectored handler; the unhandled filter never receives it). A fail-fast
// (__fastfail, /GS stack overrun) cannot be observed in-process: the next
// start notices that the previous session ended without a clean exit and
// copies the matching Windows "Application Error" event into its log.
#include <windows.h>
#include <shellapi.h>
#include <dbghelp.h>
#include <winevt.h>
#include <csignal>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <typeinfo>
#include <vector>
#include <algorithm>
#include <functional>
#include <string>
#include <cwchar>
namespace dk::diagnostics {
enum class Level:int{debug=0,info=1,warn=2,error=3,fatal=4};
inline HANDLE logFile=INVALID_HANDLE_VALUE;
inline HMODULE dbgHelp=nullptr;
using DumpFn=decltype(&MiniDumpWriteDump);
inline DumpFn dumpFn=nullptr;
inline wchar_t dumpPath[32768]{};
inline wchar_t logDirectory[32768]{};
inline wchar_t logStem[100]{};
inline volatile LONG crashInProgress=0,lastMessage=0,minimumLevel=1,segment=1;
inline volatile LONG64 segmentWritten=0;
inline SRWLOCK writeLock=SRWLOCK_INIT;
inline DWORD mainThreadId=0;
inline constexpr LONG64 segmentBytes=4ll*1024*1024;
inline constexpr LONG maxSegments=8;
inline constexpr std::size_t keepLogs=24,keepDumps=6;
inline constexpr std::uintmax_t keepLogBytes=48ull*1024*1024;
// Synthetic exception codes for failures that are not SEH exceptions.
inline constexpr DWORD codeTerminate=0xe000da57,codeAbort=0xe000da59,codeInvalidParameter=0xe000da5a,codePureCall=0xe000da5b;
inline void noteMessage(UINT msg)noexcept{InterlockedExchange(&lastMessage,static_cast<LONG>(msg));}
inline const char* levelName(Level l)noexcept{
 switch(l){case Level::debug:return "DEBUG";case Level::info:return "INFO";case Level::warn:return "WARN";case Level::error:return "ERROR";case Level::fatal:return "FATAL";}
 return "INFO";
}
inline bool enabled(Level l)noexcept{return static_cast<LONG>(l)>=InterlockedCompareExchange(&minimumLevel,0,0)&&logFile!=INVALID_HANDLE_VALUE;}
inline bool openSegment(LONG index)noexcept{
 // Caller holds writeLock (or initializes before any other thread logs).
 wchar_t path[32768]{};
 if(index<=1)swprintf_s(path,L"%ls\\%ls.log",logDirectory,logStem);else swprintf_s(path,L"%ls\\%ls-p%ld.log",logDirectory,logStem,index);
 HANDLE next=CreateFileW(path,FILE_APPEND_DATA|GENERIC_READ,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(next==INVALID_HANDLE_VALUE)return false;
 const HANDLE old=logFile;logFile=next;InterlockedExchange64(&segmentWritten,0);InterlockedExchange(&segment,index);
 if(old!=INVALID_HANDLE_VALUE)CloseHandle(old);
 return true;
}
// Ordinary writes serialize and rotate. A crash write never waits long for a
// lock its own faulting thread may hold, and is never refused by the cap.
inline void writeBytes(const char* bytes,DWORD n,bool crash=false)noexcept{
 if(logFile==INVALID_HANDLE_VALUE||!n)return;
 bool locked=false;
 static volatile LONG lockAbandoned=0;
 if(crash){
  // If the failing thread died holding the lock, stop waiting for it.
  for(int i=0;i<200&&!locked&&!InterlockedCompareExchange(&lockAbandoned,0,0);++i){locked=TryAcquireSRWLockExclusive(&writeLock)!=FALSE;if(!locked)Sleep(1);}
  if(!locked)InterlockedExchange(&lockAbandoned,1);
 }
 else{AcquireSRWLockExclusive(&writeLock);locked=true;}
 if(!crash&&InterlockedCompareExchange64(&segmentWritten,0,0)+n>segmentBytes){
  const LONG current=InterlockedCompareExchange(&segment,0,0);
  if(current>=maxSegments||!openSegment(current+1)){if(locked)ReleaseSRWLockExclusive(&writeLock);return;}
  static const char note[]="segment_continued\r\n";DWORD w=0;WriteFile(logFile,note,sizeof(note)-1,&w,nullptr);InterlockedExchangeAdd64(&segmentWritten,w);
 }
 DWORD written=0;
 if(WriteFile(logFile,bytes,n,&written,nullptr))InterlockedExchangeAdd64(&segmentWritten,written);
 // WriteFile hands the bytes to the OS, so they survive a process crash
 // without a flush. Flush only fatal lines, for a power loss right after.
 if(crash)FlushFileBuffers(logFile);
 if(locked)ReleaseSRWLockExclusive(&writeLock);
}
inline void write(const char* bytes,DWORD n)noexcept{writeBytes(bytes,n,false);}
inline int stamp(char* b,std::size_t cap,Level level,DWORD tid)noexcept{
 SYSTEMTIME t{};GetSystemTime(&t);
 return snprintf(b,cap,"%04u-%02u-%02uT%02u:%02u:%02u.%03uZ %-5s pid=%lu tid=%lu ",unsigned(t.wYear),unsigned(t.wMonth),unsigned(t.wDay),unsigned(t.wHour),unsigned(t.wMinute),unsigned(t.wSecond),unsigned(t.wMilliseconds),levelName(level),GetCurrentProcessId(),tid);
}
// One line: "<time> <LEVEL> pid= tid= <event> <details>". Details are
// printf-formatted; keep them to states, counts, sizes, codes and names.
inline void vlog(Level level,DWORD tid,const char* event,const char* fmt,va_list args,bool crash=false)noexcept{
 if(!crash&&!enabled(level))return;
 if(logFile==INVALID_HANDLE_VALUE)return;
 char b[1536];int n=stamp(b,sizeof(b),level,tid);if(n<=0||n>=int(sizeof(b)))return;
 int m=snprintf(b+n,sizeof(b)-n,"%s",event?event:"event");if(m<0)return;n+=m;if(n>=int(sizeof(b))-3)n=int(sizeof(b))-3;
 if(fmt&&*fmt&&n<int(sizeof(b))-3){b[n++]=' ';m=vsnprintf(b+n,sizeof(b)-n,fmt,args);if(m>0)n+=m;if(n>int(sizeof(b))-3)n=int(sizeof(b))-3;}
 for(int i=0;i<n;++i)if(b[i]=='\r'||b[i]=='\n')b[i]=' ';
 b[n++]='\r';b[n++]='\n';
 writeBytes(b,static_cast<DWORD>(n),crash);
}
inline void logf(Level level,const char* event,const char* fmt=nullptr,...)noexcept{
 va_list a;va_start(a,fmt);vlog(level,GetCurrentThreadId(),event,fmt,a);va_end(a);
}
inline void crashf(DWORD tid,const char* event,const char* fmt=nullptr,...)noexcept{
 va_list a;va_start(a,fmt);vlog(Level::fatal,tid,event,fmt,a,true);va_end(a);
}
#define DASTE_LOG_LEVEL_FN(name,lv) inline void name(const char* event,const char* fmt=nullptr,...)noexcept{if(!enabled(lv))return;va_list a;va_start(a,fmt);vlog(lv,GetCurrentThreadId(),event,fmt,a);va_end(a);}
DASTE_LOG_LEVEL_FN(debug,Level::debug)
DASTE_LOG_LEVEL_FN(info,Level::info)
DASTE_LOG_LEVEL_FN(warn,Level::warn)
DASTE_LOG_LEVEL_FN(error,Level::error)
#undef DASTE_LOG_LEVEL_FN
// Historic form, kept so older call sites and fixtures read the same.
inline void line(const char* event,DWORD value=0)noexcept{
 logf(Level::info,event,"code=0x%08lx msg=0x%lx",value,static_cast<unsigned long>(InterlockedCompareExchange(&lastMessage,0,0)));
}
inline void lineAt(Level level,const char* event,DWORD value=0)noexcept{
 logf(level,event,"code=0x%08lx msg=0x%lx",value,static_cast<unsigned long>(InterlockedCompareExchange(&lastMessage,0,0)));
}
// ---- crash reporting ----------------------------------------------------
inline bool readSelf(const void* at,void* out,std::size_t n)noexcept{
 SIZE_T got=0;return ReadProcessMemory(GetCurrentProcess(),at,out,n,&got)&&got==n;
}
inline void moduleOf(ULONG_PTR address,char* name,std::size_t cap,ULONG_PTR& base)noexcept{
 name[0]=0;base=0;MEMORY_BASIC_INFORMATION mbi{};
 if(!address||!VirtualQuery(reinterpret_cast<void*>(address),&mbi,sizeof(mbi))||mbi.Type!=MEM_IMAGE){snprintf(name,cap,"?");return;}
 base=reinterpret_cast<ULONG_PTR>(mbi.AllocationBase);
 wchar_t module[MAX_PATH]{};if(!GetModuleFileNameW(static_cast<HMODULE>(mbi.AllocationBase),module,MAX_PATH)){snprintf(name,cap,"?");return;}
 module[MAX_PATH-1]=0;const wchar_t* b=wcsrchr(module,L'\\');b=b?b+1:module;
 if(!WideCharToMultiByte(CP_UTF8,0,b,-1,name,static_cast<int>(cap),nullptr,nullptr))snprintf(name,cap,"?");
}
inline const char* codeName(DWORD code)noexcept{
 switch(code){
 case 0xc0000005:return "access_violation";
 case 0xc00000fd:return "stack_overflow";
 case 0xc0000374:return "heap_corruption";
 case 0xc0000409:return "fail_fast_or_stack_buffer_overrun";
 case 0xc0000094:return "integer_divide_by_zero";
 case 0xc000001d:return "illegal_instruction";
 case 0xc0000006:return "in_page_error";
 case 0xc0000602:return "fail_fast";
 case 0xe06d7363:return "cpp_exception";
 case codeTerminate:return "std_terminate";
 case codeAbort:return "abort";
 case codeInvalidParameter:return "crt_invalid_parameter";
 case codePureCall:return "pure_virtual_call";
 }
 return "other";
}
// MSVC C++ throw: ExceptionInformation = magic, object, ThrowInfo, image base.
// Read through ReadProcessMemory so a damaged record cannot fault the reporter.
inline void cppThrowType(const EXCEPTION_RECORD& r,char* out,std::size_t cap)noexcept{
 out[0]=0;
#if defined(_WIN64)
 if(r.ExceptionCode!=0xe06d7363||r.NumberParameters<4)return;
 const auto image=static_cast<ULONG_PTR>(r.ExceptionInformation[3]);const auto info=static_cast<ULONG_PTR>(r.ExceptionInformation[2]);
 if(!image||!info)return;
 // ThrowInfo{attributes, pmfnUnwind, pForwardCompat, pCatchableTypeArray} as 32-bit RVAs.
 std::int32_t throwInfo[4]{};if(!readSelf(reinterpret_cast<void*>(info),throwInfo,sizeof(throwInfo))||throwInfo[3]<=0)return;
 std::int32_t array[2]{};if(!readSelf(reinterpret_cast<void*>(image+throwInfo[3]),array,sizeof(array))||array[0]<=0||array[1]<=0)return;
 // CatchableType{properties, pType, ...}; TypeDescriptor{vftable, spare, name[]}.
 std::int32_t catchable[2]{};if(!readSelf(reinterpret_cast<void*>(image+array[1]),catchable,sizeof(catchable))||catchable[1]<=0)return;
 char name[160]{};const auto at=image+catchable[1]+2*sizeof(void*);
 std::size_t got=0;for(;got+1<sizeof(name);++got){char c=0;if(!readSelf(reinterpret_cast<void*>(at+got),&c,1)||!c)break;name[got]=(c>32&&c<127)?c:'?';}
 name[got]=0;if(got)snprintf(out,cap,"%s",name);
#else
 (void)r;(void)cap;
#endif
}
inline void writeStack(DWORD tid,const CONTEXT* source)noexcept{
#if defined(_M_X64)||defined(__x86_64__)
 if(!source)return;
 CONTEXT c=*source;
 for(unsigned frame=0;frame<48&&c.Rip;++frame){
  char name[MAX_PATH*3];ULONG_PTR base=0;moduleOf(static_cast<ULONG_PTR>(c.Rip),name,sizeof(name),base);
  crashf(tid,"stack_frame","#%02u %s+0x%llx",frame,name,static_cast<unsigned long long>(base?c.Rip-base:c.Rip));
  // Only unwind through committed, readable stack memory.
  MEMORY_BASIC_INFORMATION mbi{};
  if(!VirtualQuery(reinterpret_cast<void*>(c.Rsp),&mbi,sizeof(mbi))||mbi.State!=MEM_COMMIT||(mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS))||!(mbi.Protect&(PAGE_READWRITE|PAGE_READONLY|PAGE_EXECUTE_READWRITE)))break;
  DWORD64 imageBase=0;auto* fn=RtlLookupFunctionEntry(c.Rip,&imageBase,nullptr);
  if(!fn){DWORD64 ret=0;if(!readSelf(reinterpret_cast<void*>(c.Rsp),&ret,sizeof(ret)))break;c.Rip=ret;c.Rsp+=8;}
  else{void* handlerData=nullptr;DWORD64 establisher=0;const DWORD64 before=c.Rsp;RtlVirtualUnwind(UNW_FLAG_NHANDLER,imageBase,c.Rip,fn,&c,&handlerData,&establisher,nullptr);if(c.Rsp<=before&&frame)break;}
 }
#else
 (void)tid;(void)source;
#endif
}
inline void writeDump(EXCEPTION_POINTERS* ep,DWORD tid)noexcept{
 if(!dumpFn||!dumpPath[0]){crashf(tid,"minidump_unavailable","code=0x%08lx",0ul);return;}
 HANDLE file=CreateFileW(dumpPath,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE){crashf(tid,"minidump_open_failed","code=0x%08lx",GetLastError());return;}
 MINIDUMP_EXCEPTION_INFORMATION ex{tid,ep,FALSE};
 // No full or indirect memory: dumps stay small and avoid clip contents.
 const BOOL ok=dumpFn(GetCurrentProcess(),GetCurrentProcessId(),file,static_cast<MINIDUMP_TYPE>(MiniDumpNormal|MiniDumpWithThreadInfo|MiniDumpWithUnloadedModules|MiniDumpWithHandleData),ep?&ex:nullptr,nullptr,nullptr);
 const DWORD error=ok?0:GetLastError();FlushFileBuffers(file);CloseHandle(file);
 if(!ok)DeleteFileW(dumpPath);
 char name[160]{};const wchar_t* b=wcsrchr(dumpPath,L'\\');WideCharToMultiByte(CP_UTF8,0,b?b+1:dumpPath,-1,name,sizeof(name),nullptr,nullptr);
 if(ok)crashf(tid,"minidump_written","code=0x%08lx file=%s",error,name);else crashf(tid,"minidump_failed","code=0x%08lx",error);
}
inline void writeCrashReport(EXCEPTION_POINTERS* ep,DWORD tid,const char* kind)noexcept{
 const EXCEPTION_RECORD* r=ep?ep->ExceptionRecord:nullptr;
 const DWORD code=r?r->ExceptionCode:codeTerminate;
 crashf(tid,"unhandled_exception","code=0x%08lx msg=0x%lx kind=%s name=%s main_thread=%d",code,static_cast<unsigned long>(InterlockedCompareExchange(&lastMessage,0,0)),kind?kind:"seh",codeName(code),tid==mainThreadId?1:0);
 if(r){
  const auto address=reinterpret_cast<ULONG_PTR>(r->ExceptionAddress);char name[MAX_PATH*3];ULONG_PTR base=0;moduleOf(address,name,sizeof(name),base);
  crashf(tid,"fault_location","fault_module=%s rva=0x%llx",name,static_cast<unsigned long long>(base?address-base:address));
  if((code==0xc0000005||code==0xc0000006)&&r->NumberParameters>=2){
   const auto op=r->ExceptionInformation[0];
   crashf(tid,"access_violation_detail","op=%s address=0x%llx",op==0?"read":op==1?"write":op==8?"execute":"other",static_cast<unsigned long long>(r->ExceptionInformation[1]));
  }
  char type[192];cppThrowType(*r,type,sizeof(type));if(type[0])crashf(tid,"cpp_exception_type","type=%s",type);
 }
 // The dump first: walking a damaged stack is the riskier step.
 writeDump(ep,tid);
 writeStack(tid,ep?ep->ContextRecord:nullptr);
 crashf(tid,"crash_report_complete","");
}
inline HANDLE reporterWake=nullptr,reporterDone=nullptr;
inline DWORD reporterThreadId=0;
inline EXCEPTION_POINTERS* volatile pendingCrash=nullptr;
inline volatile DWORD pendingTid=0;
inline const char* volatile pendingKind=nullptr;
inline DWORD WINAPI reporterMain(void*)noexcept{
 if(WaitForSingleObject(reporterWake,INFINITE)!=WAIT_OBJECT_0)return 0;
 writeCrashReport(pendingCrash,pendingTid,pendingKind);
 SetEvent(reporterDone);return 0;
}
// Runs on the failing thread, which may have almost no stack left: hand the
// report to the reporter thread and wait for it.
inline LONG handleCrash(EXCEPTION_POINTERS* ep,const char* kind)noexcept{
 const DWORD tid=GetCurrentThreadId();
 if(InterlockedCompareExchange(&crashInProgress,1,0)!=0){
  if(tid==reporterThreadId)return EXCEPTION_CONTINUE_SEARCH;
  if(reporterDone)WaitForSingleObject(reporterDone,60000);
  return EXCEPTION_EXECUTE_HANDLER;
 }
 pendingCrash=ep;pendingTid=tid;pendingKind=kind;
 if(reporterWake&&reporterDone&&reporterThreadId&&tid!=reporterThreadId&&SetEvent(reporterWake)){
  WaitForSingleObject(reporterDone,60000);
  return EXCEPTION_EXECUTE_HANDLER;
 }
 writeCrashReport(ep,tid,kind);
 if(reporterDone)SetEvent(reporterDone);
 return EXCEPTION_EXECUTE_HANDLER;
}
inline LONG WINAPI unhandled(EXCEPTION_POINTERS* ep)noexcept{return handleCrash(ep,"seh");}
// Heap corruption is reported to vectored handlers but not to the filter.
inline LONG WINAPI vectored(EXCEPTION_POINTERS* ep)noexcept{
 if(!ep||!ep->ExceptionRecord||ep->ExceptionRecord->ExceptionCode!=0xc0000374)return EXCEPTION_CONTINUE_SEARCH;
 handleCrash(ep,"heap_corruption");TerminateProcess(GetCurrentProcess(),0xc0000374);return EXCEPTION_CONTINUE_SEARCH;
}
[[noreturn]] inline void syntheticCrash(DWORD code,const char* kind)noexcept{
 CONTEXT c{};RtlCaptureContext(&c);EXCEPTION_RECORD r{};r.ExceptionCode=code;
#if defined(_M_X64)||defined(__x86_64__)
 r.ExceptionAddress=reinterpret_cast<void*>(c.Rip);
#endif
 EXCEPTION_POINTERS ep{&r,&c};handleCrash(&ep,kind);TerminateProcess(GetCurrentProcess(),code);std::abort();
}
inline void describeCurrentException(DWORD tid)noexcept{
 try{
  auto current=std::current_exception();if(!current)return;
  try{std::rethrow_exception(current);}
  catch(const std::exception& e){
   char what[200]{};const char* w=e.what();std::size_t i=0;for(;w&&w[i]&&i+1<sizeof(what);++i)what[i]=(w[i]>=32&&w[i]<127)?w[i]:'?';what[i]=0;
   crashf(tid,"cpp_exception_in_flight","type=%s what=%s",typeid(e).name(),what);
  }
  catch(...){crashf(tid,"cpp_exception_in_flight","type=non_std");}
 }catch(...){}
}
[[noreturn]] inline void terminateHandler()noexcept{
 const DWORD tid=GetCurrentThreadId();
 crashf(tid,"cpp_terminate","code=0x%08lx",codeTerminate);describeCurrentException(tid);
 syntheticCrash(codeTerminate,"std_terminate");
}
// Process-wide in the CRT, so it also covers std::terminate on threads that
// never installed terminateHandler (their default terminate calls abort).
inline void abortSignal(int)noexcept{
 const DWORD tid=GetCurrentThreadId();
 crashf(tid,"abort_called","code=0x%08lx hint=%s",codeAbort,tid==mainThreadId?"abort_or_terminate":"abort_or_uncaught_cpp_exception_on_worker_thread");
 describeCurrentException(tid);
 syntheticCrash(codeAbort,"abort");
}
#if defined(_MSC_VER)
inline void invalidParameter(const wchar_t*,const wchar_t*,const wchar_t*,unsigned,uintptr_t)noexcept{
 crashf(GetCurrentThreadId(),"crt_invalid_parameter","code=0x%08lx",codeInvalidParameter);syntheticCrash(codeInvalidParameter,"crt_invalid_parameter");
}
inline void pureCall()noexcept{
 crashf(GetCurrentThreadId(),"pure_virtual_call","code=0x%08lx",codePureCall);syntheticCrash(codePureCall,"pure_virtual_call");
}
#endif
// Another module can replace the process filter (drivers, IME, shell
// extensions). Called from an existing timer: restore and say so once.
inline void ensureExceptionFilter()noexcept{
 static volatile LONG reported=0;
 if(logFile==INVALID_HANDLE_VALUE)return;
 const auto previous=SetUnhandledExceptionFilter(unhandled);
 if(previous!=unhandled&&InterlockedExchange(&reported,1)==0){
  char name[MAX_PATH*3];ULONG_PTR base=0;moduleOf(reinterpret_cast<ULONG_PTR>(previous),name,sizeof(name),base);
  warn("exception_filter_restored","replaced_by=%s",name);
 }
}
// ---- files ---------------------------------------------------------------
inline bool ordinaryDirectory(const std::filesystem::path& p){
 const DWORD a=GetFileAttributesW(p.c_str());return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)&&!(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
inline bool baseStem(const std::wstring& s){
 // Daste-YYYYMMDD-HHMMSS-mmm-PID
 if(s.size()<27||s.rfind(L"Daste-",0)!=0||s[14]!=L'-'||s[21]!=L'-'||s[25]!=L'-')return false;
 for(std::size_t i=6;i<s.size();++i)if(i!=14&&i!=21&&i!=25&&(s[i]<L'0'||s[i]>L'9'))return false;
 return true;
}
inline std::wstring sessionOf(const std::wstring& s){
 // Optional rotation suffix: -p<segment>.
 const auto cut=s.rfind(L"-p");
 if(cut!=std::wstring::npos&&cut>26&&cut+2<s.size()&&std::all_of(s.begin()+cut+2,s.end(),[](wchar_t c){return c>=L'0'&&c<=L'9';}))return s.substr(0,cut);
 return s;
}
inline bool ownStem(const std::wstring& s){return baseStem(sessionOf(s));}
inline void prune(const std::filesystem::path& dir,const wchar_t* extension,std::size_t keep,std::uintmax_t keepBytes=~std::uintmax_t{}){
 namespace fs=std::filesystem;std::error_code ec;std::vector<std::pair<fs::path,std::uintmax_t>> files;
 for(fs::directory_iterator it(dir,ec),end;!ec&&it!=end;it.increment(ec)){
  const auto p=it->path();const DWORD a=GetFileAttributesW(p.c_str());
  if(a==INVALID_FILE_ATTRIBUTES||(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||p.extension()!=extension||!ownStem(p.stem().wstring()))continue;
  std::error_code sizeError;const auto size=fs::file_size(p,sizeError);
  files.emplace_back(p,sizeError?0:size);
 }
 std::sort(files.begin(),files.end(),[](const auto& a,const auto& b){return a.first>b.first;});
 std::uintmax_t total=0;
 for(std::size_t i=0;i<files.size();++i){total+=files[i].second;if(i>=keep||(i>0&&total>keepBytes))DeleteFileW(files[i].first.c_str());}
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
inline void recordEnvironment()noexcept{
 RTL_OSVERSIONINFOW os{sizeof(os)};
 using RtlGetVersionFn=LONG(WINAPI*)(RTL_OSVERSIONINFOW*);
 if(auto ntdll=GetModuleHandleW(L"ntdll.dll"))if(auto get=reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void*>(GetProcAddress(ntdll,"RtlGetVersion"))))get(&os);
 SYSTEM_INFO si{};GetNativeSystemInfo(&si);MEMORYSTATUSEX mem{sizeof(mem)};GlobalMemoryStatusEx(&mem);
 TIME_ZONE_INFORMATION tz{};const DWORD zone=GetTimeZoneInformation(&tz);
 const long bias=-(tz.Bias+(zone==TIME_ZONE_ID_DAYLIGHT?tz.DaylightBias:0));
 info("environment","windows=%lu.%lu.%lu cpus=%lu ram_mib=%llu utc_offset_min=%ld monitors=%d ui_lang=0x%04x",os.dwMajorVersion,os.dwMinorVersion,os.dwBuildNumber,si.dwNumberOfProcessors,static_cast<unsigned long long>(mem.ullTotalPhys/(1024*1024)),bias,GetSystemMetrics(SM_CMONITORS),static_cast<unsigned>(GetUserDefaultUILanguage()));
 // Flag names only: values can hold paths or application lists.
 int argc=0;if(auto argv=CommandLineToArgvW(GetCommandLineW(),&argc)){
  std::string flags;for(int i=1;i<argc&&flags.size()<400;++i){if(argv[i][0]!=L'-')continue;char f[64]{};WideCharToMultiByte(CP_UTF8,0,argv[i],-1,f,sizeof(f)-1,nullptr,nullptr);if(!flags.empty())flags+=',';flags+=f;}
  LocalFree(argv);info("command_line","args=%d flags=%s",argc-1,flags.empty()?"none":flags.c_str());
 }
}
// ---- the previous session --------------------------------------------------
inline bool sessionAlive(DWORD pid)noexcept{
 if(!pid||pid==GetCurrentProcessId())return pid!=0;
 HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!p)return false;
 DWORD code=0;bool alive=GetExitCodeProcess(p,&code)&&code==STILL_ACTIVE;
 if(alive){wchar_t image[MAX_PATH]{};DWORD n=MAX_PATH;if(QueryFullProcessImageNameW(p,0,image,&n)){const wchar_t* b=wcsrchr(image,L'\\');alive=_wcsicmp(b?b+1:image,L"Daste.exe")==0;}}
 CloseHandle(p);return alive;
}
inline std::string tailOf(const std::filesystem::path& p,DWORD bytes=8192)noexcept{
 std::string out;HANDLE f=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
 if(f==INVALID_HANDLE_VALUE)return out;
 LARGE_INTEGER size{};if(GetFileSizeEx(f,&size)){
  const LONGLONG start=size.QuadPart>bytes?size.QuadPart-bytes:0;LARGE_INTEGER at{};at.QuadPart=start;
  if(SetFilePointerEx(f,at,nullptr,FILE_BEGIN)){try{out.resize(static_cast<std::size_t>(size.QuadPart-start));DWORD n=0;if(!ReadFile(f,out.data(),static_cast<DWORD>(out.size()),&n,nullptr))n=0;out.resize(n);}catch(...){out.clear();}}
 }
 CloseHandle(f);return out;
}
inline std::string narrow(const std::wstring& w){
 std::string s;for(wchar_t c:w)s.push_back(c<128?static_cast<char>(c):'?');return s;
}
// "Daste-20261219-063101-123-4567" -> "2026-12-19T06:31:01.123Z"
inline std::string stemTime(const std::wstring& stem){
 const auto s=narrow(stem);if(s.size()<25)return {};
 return s.substr(6,4)+"-"+s.substr(10,2)+"-"+s.substr(12,2)+"T"+s.substr(15,2)+":"+s.substr(17,2)+":"+s.substr(19,2)+"."+s.substr(22,3)+"Z";
}
inline DWORD stemPid(const std::wstring& stem){return stem.size()>26?static_cast<DWORD>(wcstoul(stem.c_str()+26,nullptr,10)):0;}
inline std::string hexDigits(std::string v){
 if(v.size()>2&&v[0]=='0'&&(v[1]=='x'||v[1]=='X'))v.erase(0,2);
 std::string out;for(char c:v)if((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F'))out.push_back(c);
 return out.empty()?std::string("0"):out;
}
inline std::string xmlAttr(const std::wstring& xml,const wchar_t* element,const wchar_t* attribute){
 const auto e=xml.find(std::wstring(L"<")+element);if(e==std::wstring::npos)return {};
 const auto close=xml.find(L'>',e);const auto a=xml.find(std::wstring(attribute)+L"=",e);if(a==std::wstring::npos||a>close)return {};
 const auto q=a+wcslen(attribute)+1;if(q>=xml.size())return {};const wchar_t quote=xml[q];const auto end=xml.find(quote,q+1);if(end==std::wstring::npos)return {};
 return narrow(xml.substr(q+1,end-q-1));
}
inline std::string xmlText(const std::wstring& xml,const wchar_t* element){
 const auto e=xml.find(std::wstring(L"<")+element);if(e==std::wstring::npos)return {};const auto gt=xml.find(L'>',e);if(gt==std::wstring::npos||xml[gt-1]==L'/')return {};
 const auto end=xml.find(L'<',gt);return end==std::wstring::npos?std::string{}:narrow(xml.substr(gt+1,end-gt-1));
}
// Application Error 1000 / Application Hang 1002 for Daste.exe in a window.
// Only names, versions, codes and offsets are copied, never paths.
inline void importWindowsReports(DWORD pid,const std::string& fromUtc,const std::string& toUtc)noexcept{
 HMODULE wevt=LoadLibraryExW(L"wevtapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!wevt){info("windows_error_reports_unavailable","reason=no_wevtapi");return;}
 using QueryFn=decltype(&EvtQuery);using NextFn=decltype(&EvtNext);using RenderFn=decltype(&EvtRender);using CloseFn=decltype(&EvtClose);
 auto query=reinterpret_cast<QueryFn>(reinterpret_cast<void*>(GetProcAddress(wevt,"EvtQuery")));auto next=reinterpret_cast<NextFn>(reinterpret_cast<void*>(GetProcAddress(wevt,"EvtNext")));
 auto render=reinterpret_cast<RenderFn>(reinterpret_cast<void*>(GetProcAddress(wevt,"EvtRender")));auto close=reinterpret_cast<CloseFn>(reinterpret_cast<void*>(GetProcAddress(wevt,"EvtClose")));
 unsigned found=0;
 if(query&&next&&render&&close){
  std::wstring xpath=L"*[System[((Provider[@Name='Application Error'] and EventID=1000) or (Provider[@Name='Application Hang'] and EventID=1002)) and TimeCreated[@SystemTime>='";
  xpath+=std::wstring(fromUtc.begin(),fromUtc.end());xpath+=L"'";
  if(!toUtc.empty()){xpath+=L" and @SystemTime<='";xpath+=std::wstring(toUtc.begin(),toUtc.end());xpath+=L"'";}
  xpath+=L"]]]";
  if(EVT_HANDLE results=query(nullptr,L"Application",xpath.c_str(),EvtQueryChannelPath|EvtQueryForwardDirection)){
   EVT_HANDLE events[16]{};DWORD returned=0;
   while(found<8&&next(results,16,events,3000,0,&returned)&&returned){
    for(DWORD i=0;i<returned;++i){
     std::wstring xml(16384,L'\0');DWORD used=0,props=0;
     if(render(nullptr,events[i],EvtRenderEventXml,static_cast<DWORD>(xml.size()*sizeof(wchar_t)),xml.data(),&used,&props)){
      xml.resize(wcslen(xml.c_str()));
      // Collect <Data> values in order, by name where the schema has names.
      std::vector<std::pair<std::string,std::string>> data;
      for(std::size_t at=xml.find(L"<Data");at!=std::wstring::npos&&data.size()<24;at=xml.find(L"<Data",at+5)){
       const auto gt=xml.find(L'>',at);if(gt==std::wstring::npos)break;
       std::string name;const auto n=xml.find(L"Name=",at);if(n!=std::wstring::npos&&n<gt){const wchar_t q=xml[n+5];const auto e=xml.find(q,n+6);if(e!=std::wstring::npos&&e<gt)name=narrow(xml.substr(n+6,e-n-6));}
       std::string value;if(xml[gt-1]!=L'/'){const auto end=xml.find(L"</Data>",gt);if(end!=std::wstring::npos)value=narrow(xml.substr(gt+1,end-gt-1));}
       data.emplace_back(name,value);
      }
      auto field=[&](const char* name,std::size_t index)->std::string{for(auto& d:data)if(d.first==name)return d.second;return index<data.size()&&data[index].first.empty()?data[index].second:std::string{};};
      const auto app=field("AppName",0);
      if(_stricmp(app.c_str(),"Daste.exe")!=0)continue;
      const auto id=xmlText(xml,L"EventID");const auto when=xmlAttr(xml,L"TimeCreated",L"SystemTime");
      if(id=="1000"){
       // Event fields are hex, with or without 0x depending on Windows.
       const auto eventPid=static_cast<DWORD>(strtoul(hexDigits(field("ProcessId",8)).c_str(),nullptr,16));
       if(pid&&eventPid&&eventPid!=pid)continue;
       const auto code=hexDigits(field("ExceptionCode",6));const DWORD value=static_cast<DWORD>(strtoul(code.c_str(),nullptr,16));
       warn("windows_error_report","event=1000 time=%s pid=%lu exception=0x%s name=%s module=%s module_version=%s offset=0x%s app_version=%s",when.c_str(),eventPid,code.c_str(),codeName(value),field("ModuleName",3).c_str(),field("ModuleVersion",4).c_str(),hexDigits(field("FaultingOffset",7)).c_str(),field("AppVersion",1).c_str());
      }else{
       const auto eventPid=static_cast<DWORD>(strtoul(hexDigits(field("ProcessID",2)).c_str(),nullptr,16));
       if(pid&&eventPid&&eventPid!=pid)continue;
       warn("windows_hang_report","event=1002 time=%s pid=%lu app_version=%s",when.c_str(),eventPid,field("AppVersion",1).c_str());
      }
      ++found;
     }
    }
    for(DWORD i=0;i<returned;++i)if(events[i])close(events[i]);
    returned=0;
   }
   close(results);
  }else info("windows_error_reports_unavailable","reason=query_failed code=0x%08lx",GetLastError());
 }
 if(!found)info("windows_error_reports_none","pid=%lu from=%s",pid,fromUtc.c_str());
 FreeLibrary(wevt);
}
// Reports, once each, earlier sessions that ended neither cleanly nor with a
// recorded crash: a fail-fast, a kill, or power loss leaves exactly that.
inline void reviewEarlierSessions()noexcept{
 try{
  namespace fs=std::filesystem;const fs::path dir(logDirectory);const auto state=dir/L"reviewed-sessions.txt";
  std::vector<std::wstring> reviewed;
  {const auto text=tailOf(state,16384);std::size_t at=0;while(at<text.size()){auto end=text.find('\n',at);if(end==std::string::npos)end=text.size();auto row=text.substr(at,end-at);while(!row.empty()&&(row.back()=='\r'||row.back()==' '))row.pop_back();if(!row.empty())reviewed.emplace_back(row.begin(),row.end());at=end+1;}}
  // Newest segment per session, excluding this one.
  std::vector<std::pair<std::wstring,fs::path>> sessions;std::error_code ec;
  for(fs::directory_iterator it(dir,ec),end;!ec&&it!=end;it.increment(ec)){
   const auto p=it->path();if(p.extension()!=L".log")continue;const auto stem=p.stem().wstring();if(!ownStem(stem))continue;
   const auto session=sessionOf(stem);if(session==logStem)continue;
   auto found=std::find_if(sessions.begin(),sessions.end(),[&](auto& s){return s.first==session;});
   if(found==sessions.end())sessions.emplace_back(session,p);else if(p.filename().wstring().size()>found->second.filename().wstring().size()||(p.filename().wstring().size()==found->second.filename().wstring().size()&&p.filename()>found->second.filename()))found->second=p;
  }
  std::sort(sessions.begin(),sessions.end());
  std::vector<std::wstring> newlyReviewed;
  for(std::size_t i=0;i<sessions.size();++i){
   const auto& [session,path]=sessions[i];
   if(std::find(reviewed.begin(),reviewed.end(),session)!=reviewed.end())continue;
   const DWORD pid=stemPid(session);if(sessionAlive(pid))continue;
   newlyReviewed.push_back(session);
   if(sessions.size()-i>8)continue; // only the most recent unreviewed ones get reports
   const auto tail=tailOf(path);
   std::string last;{auto t=tail;while(!t.empty()&&(t.back()=='\n'||t.back()=='\r'))t.pop_back();const auto nl=t.rfind('\n');last=t.substr(nl==std::string::npos?0:nl+1,24);}
   const auto name=narrow(path.filename().wstring());
   if(tail.find(" process_return ")!=std::string::npos)continue;
   if(tail.find(" FATAL ")!=std::string::npos){warn("previous_session_crashed","file=%s pid=%lu last_entry=%s see=that_log_and_dump",name.c_str(),pid,last.c_str());continue;}
   if(tail.find(" session_ending ending=1")!=std::string::npos){info("previous_session_ended_by_windows","file=%s pid=%lu last_entry=%s",name.c_str(),pid,last.c_str());continue;}
   warn("previous_session_ended_unexpectedly","file=%s pid=%lu started=%s last_entry=%s",name.c_str(),pid,stemTime(session).c_str(),last.c_str());
   importWindowsReports(pid,stemTime(session),{});
  }
  if(!newlyReviewed.empty()){
   // Keep the most recent 64 names.
   for(auto& s:newlyReviewed)reviewed.push_back(s);
   if(reviewed.size()>64)reviewed.erase(reviewed.begin(),reviewed.end()-64);
   std::string text;for(auto& s:reviewed){text+=narrow(s);text+="\r\n";}
   const auto temp=dir/L"reviewed-sessions.tmp";
   HANDLE f=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
   if(f!=INVALID_HANDLE_VALUE){DWORD w=0;const bool ok=WriteFile(f,text.data(),static_cast<DWORD>(text.size()),&w,nullptr)&&w==text.size();CloseHandle(f);if(ok)MoveFileExW(temp.c_str(),state.c_str(),MOVEFILE_REPLACE_EXISTING);else DeleteFileW(temp.c_str());}
  }
 }catch(...){warn("previous_session_review_failed");}
}
inline DWORD WINAPI reviewMain(void*)noexcept{
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
 reviewEarlierSessions();return 0;
}
// ---- startup -------------------------------------------------------------
inline bool debugRequested(const std::filesystem::path& dir)noexcept{
 wchar_t level[16]{};const DWORD n=GetEnvironmentVariableW(L"DASTE_LOG_LEVEL",level,16);
 if(n&&n<16&&_wcsicmp(level,L"debug")==0)return true;
 const DWORD a=GetFileAttributesW((dir/L"debug-logging").c_str());
 return a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_DIRECTORY);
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
  prune(dir,L".log",keepLogs,keepLogBytes);prune(dir,L".dmp",keepDumps);
  SYSTEMTIME t{};GetSystemTime(&t);
  swprintf_s(logStem,L"Daste-%04u%02u%02u-%02u%02u%02u-%03u-%lu",unsigned(t.wYear),unsigned(t.wMonth),unsigned(t.wDay),unsigned(t.wHour),unsigned(t.wMinute),unsigned(t.wSecond),unsigned(t.wMilliseconds),GetCurrentProcessId());
  auto dump=dir/(std::wstring(logStem)+L".dmp");
  if(dump.native().size()>=32000||dir.native().size()>=32000)return false;
  wcscpy_s(dumpPath,dump.c_str());wcscpy_s(logDirectory,dir.c_str());
  if(!openSegment(1))return false;
  mainThreadId=GetCurrentThreadId();
  if(debugRequested(dir))InterlockedExchange(&minimumLevel,static_cast<LONG>(Level::debug));
  dbgHelp=LoadLibraryExW(L"dbghelp.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
  if(dbgHelp)dumpFn=reinterpret_cast<DumpFn>(reinterpret_cast<void*>(GetProcAddress(dbgHelp,"MiniDumpWriteDump")));
  // The reporter runs on its own stack, so a stack overflow can still be
  // written. Created before any handler can fire.
  reporterWake=CreateEventW(nullptr,TRUE,FALSE,nullptr);reporterDone=CreateEventW(nullptr,TRUE,FALSE,nullptr);
  if(reporterWake&&reporterDone){
   DWORD id=0;if(HANDLE th=CreateThread(nullptr,256*1024,reporterMain,nullptr,STACK_SIZE_PARAM_IS_A_RESERVATION,&id)){reporterThreadId=id;CloseHandle(th);}
  }
  ULONG guarantee=64*1024;SetThreadStackGuarantee(&guarantee);
  SetUnhandledExceptionFilter(unhandled);std::set_terminate(terminateHandler);
  AddVectoredExceptionHandler(1,vectored);
  std::signal(SIGABRT,abortSignal);
#if defined(_MSC_VER)
  _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
  _set_invalid_parameter_handler(invalidParameter);
  _set_purecall_handler(pureCall);
#endif
#ifdef DASTE_STANDALONE_VERSION
  line("startup_alpha",DASTE_STANDALONE_VERSION);
#else
  line("startup");
#endif
  recordSource();
  info("diagnostics_ready","level=%s reporter=%d dumps=%d",levelName(static_cast<Level>(InterlockedCompareExchange(&minimumLevel,0,0))),reporterThreadId?1:0,dumpFn?1:0);
  if(!testDirectory){
   recordEnvironment();
   if(HANDLE th=CreateThread(nullptr,0,reviewMain,nullptr,0,nullptr))CloseHandle(th);
  }
  return true;
 }catch(...){return false;}
}
// Keep the handle alive through static teardown, including a late crash.
struct Session{~Session(){line("process_return");}};
}
