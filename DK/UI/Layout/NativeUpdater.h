#pragma once
#include "UiRemoteContract.h"
#include <windows.h>
#include <wincrypt.h>
#pragma comment(lib,"crypt32.lib")
#include <string>
#include <iterator>
#include <sstream>
#include <vector>
#include <algorithm>
namespace dk {
// UI process owns a read-only progress channel. The updater owns all file I/O,
// including shutdown/restart. No commands or executable paths come from the pipe.
class NativeUpdateSession {
 HANDLE process_=nullptr,read_=nullptr;
 std::string pending_;
 std::wstring error_;
 int phase_=0,percent_=0,version_=0;
 unsigned long long received_=0,total_=0;
 void release(){if(read_)CloseHandle(read_);if(process_)CloseHandle(process_);read_=process_=nullptr;pending_.clear();}
 void consume(const std::string& line){
  if(line.rfind("E ",0)==0){
   auto encoded=line.substr(2);DWORD size=0;
   if(encoded.size()>8192||!CryptStringToBinaryA(encoded.c_str(),static_cast<DWORD>(encoded.size()),CRYPT_STRING_BASE64,nullptr,&size,nullptr,nullptr)||!size||size>4096)return;
   std::string bytes(size,0);if(!CryptStringToBinaryA(encoded.c_str(),static_cast<DWORD>(encoded.size()),CRYPT_STRING_BASE64,reinterpret_cast<BYTE*>(bytes.data()),&size,nullptr,nullptr))return;
   int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),size,nullptr,0);if(count<=0)return;
   error_.resize(count);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),size,error_.data(),count);return;
  }
  std::istringstream in(line);char tag=0;int p=0;unsigned long long received=0,total=0;
  if(!(in>>tag>>p>>received>>total)||tag!='P'||p<1||p>6||received>536870912ull||total>536870912ull)return;
  std::string extra;if(in>>extra)return;
  if(p<phase_&&p!=5)return;
  phase_=p;received_=received;total_=total;percent_=total?static_cast<int>((std::min)(100ull,received*100/total)):0;
 }
public:
 ~NativeUpdateSession(){release();}
 bool running()const{return process_!=nullptr;}
 bool installing()const{return running()&&phase_==4;}
 const std::wstring& error()const{return error_;}
 int phase()const{return phase_;}int percent()const{return percent_;}int version()const{return version_;}
 unsigned long long received()const{return received_;}unsigned long long total()const{return total_;}
 void detach(){release();}
 bool start(int version,HWND host,bool chinese){
  error_.clear();
  if(running()||version<=programVersion||version>9999||!host||!IsWindow(host))return false;
  DWORD pid=0;GetWindowThreadProcessId(host,&pid);if(pid!=GetCurrentProcessId())return false;
  wchar_t exe[32768]{},sys[32768]{};
  DWORD n=GetModuleFileNameW(nullptr,exe,static_cast<DWORD>(std::size(exe)));UINT m=GetSystemDirectoryW(sys,static_cast<UINT>(std::size(sys)));
  if(!n||n>=std::size(exe)||!m||m>=std::size(sys))return false;
  std::wstring root(exe,n);auto slash=root.find_last_of(L"\\/");if(slash==std::wstring::npos)return false;root.resize(slash);
#ifdef DASTE_STANDALONE_VERSION
  auto script=root+L"\\DasteNativeUpdate.ps1";
#else
  auto script=root+L"\\DasteUpdate.ps1";
#endif
  auto a=GetFileAttributesW(script.c_str());
  if(a==INVALID_FILE_ATTRIBUTES||(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return false;
  auto ps=std::wstring(sys,m)+L"\\WindowsPowerShell\\v1.0\\powershell.exe";
  std::wstring cmd=L"\""+ps+L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \""+script+
    L"\" -Current "+std::to_wstring(programVersion)+L" -Target "+std::to_wstring(version)+
    L" -ParentId "+std::to_wstring(pid)+L" -HostHandle "+std::to_wstring(reinterpret_cast<UINT_PTR>(host))+
    L" -Chinese "+std::to_wstring(chinese?1:0)+L" -Embedded";
  SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};HANDLE input=nullptr,output=nullptr;
  if(!CreatePipe(&input,&output,&sa,0))return false;
  auto nul=CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
  bool ok=false;PROCESS_INFORMATION pi{};
  if(nul!=INVALID_HANDLE_VALUE&&SetHandleInformation(input,HANDLE_FLAG_INHERIT,0)){
    SIZE_T bytes=0;InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
    std::vector<unsigned char> attrs(bytes);auto list=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrs.data());
    if(bytes&&InitializeProcThreadAttributeList(list,1,0,&bytes)){
      HANDLE inherit[]={output,nul};
      if(UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,inherit,sizeof(inherit),nullptr,nullptr)){
        STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput=nul;si.StartupInfo.hStdOutput=output;si.StartupInfo.hStdError=output;si.lpAttributeList=list;
        ok=CreateProcessW(ps.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,root.c_str(),&si.StartupInfo,&pi)!=FALSE;
      }
      DeleteProcThreadAttributeList(list);
    }
  }
  CloseHandle(output);if(nul!=INVALID_HANDLE_VALUE)CloseHandle(nul);
  if(!ok){CloseHandle(input);return false;}
  CloseHandle(pi.hThread);process_=pi.hProcess;read_=input;phase_=1;percent_=0;version_=version;received_=total_=0;pending_.clear();return true;
 }
 void poll(){
  if(!running())return;
  char data[1024];DWORD available=0,n=0;
  for(int i=0;i<8&&PeekNamedPipe(read_,nullptr,0,nullptr,&available,nullptr)&&available;++i){
   if(!ReadFile(read_,data,(std::min)(available,static_cast<DWORD>(sizeof(data))),&n,nullptr)||!n)break;
   pending_.append(data,n);std::size_t e=0;
   while((e=pending_.find('\n'))!=std::string::npos){consume(pending_.substr(0,e));pending_.erase(0,e+1);}
   if(pending_.size()>8192)pending_.clear();
  }
  if(WaitForSingleObject(process_,0)==WAIT_OBJECT_0){DWORD code=1;GetExitCodeProcess(process_,&code);if(code||phase_!=6){phase_=5;if(error_.empty())error_=L"Updater exited with code "+std::to_wstring(code)+L". See DasteUpdate.last-error.txt.";}release();}
 }
};
}
