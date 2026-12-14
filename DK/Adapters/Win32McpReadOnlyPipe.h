#pragma once
#include "../Services/NativeDiagnosticSnapshot.h"
#include "../Services/McpSelectionGrants.h"
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#include <sddl.h>
#include <string>
#include <thread>
#include <atomic>
#include <utility>

namespace dk::win32 {
namespace diagnostic_pipe {
using Frame=app::diagnostic_wire::Frame;
enum class Endpoint { diagnostics, receipt, selected, image };
struct Handle {
 HANDLE value=nullptr;
 explicit Handle(HANDLE h=nullptr)noexcept:value(h){}
 Handle(const Handle&)=delete;
 Handle& operator=(const Handle&)=delete;
 explicit operator bool()const noexcept{return value&&value!=INVALID_HANDLE_VALUE;}
 void reset(HANDLE h=nullptr)noexcept{if(*this)CloseHandle(value);value=h;}
 HANDLE release()noexcept{return std::exchange(value,nullptr);}
 ~Handle(){reset();}
};
template<class T> struct Local {
 T value=nullptr;
 ~Local(){if(value)LocalFree(value);}
};
struct Identity {
 alignas(SID) BYTE account[SECURITY_MAX_SID_SIZE]{};
 alignas(SID) BYTE logon[SECURITY_MAX_SID_SIZE]{};
 alignas(SID) BYTE integrity[SECURITY_MAX_SID_SIZE]{};
 DWORD session{};
 LUID authentication{};
 std::wstring image;
 bool load(HANDLE process){
  Handle token;
  if(!OpenProcessToken(process,TOKEN_QUERY,&token.value))return false;
  DWORD bytes=0,container=0;
  TOKEN_STATISTICS stats{};
  alignas(TOKEN_GROUPS) BYTE buffer[sizeof(TOKEN_GROUPS)+SECURITY_MAX_SID_SIZE+sizeof(void*)]{};
  auto query=[&](TOKEN_INFORMATION_CLASS kind,void* out,DWORD n){
   return GetTokenInformation(token.value,kind,out,n,&bytes)!=FALSE;
  };
  if(!query(TokenIsAppContainer,&container,sizeof(container))||container||
     !query(TokenSessionId,&session,sizeof(session))||
     !query(TokenStatistics,&stats,sizeof(stats)))return false;
  authentication=stats.AuthenticationId;
  if(!query(TokenUser,buffer,sizeof(buffer))||
     !CopySid(sizeof(account),account,reinterpret_cast<TOKEN_USER*>(buffer)->User.Sid)||
     !query(TokenIntegrityLevel,buffer,sizeof(buffer))||
     !CopySid(sizeof(integrity),integrity,reinterpret_cast<TOKEN_MANDATORY_LABEL*>(buffer)->Label.Sid)||
     !query(TokenLogonSid,buffer,sizeof(buffer)))return false;
  const auto groups=reinterpret_cast<TOKEN_GROUPS*>(buffer);
  if(groups->GroupCount!=1||!CopySid(sizeof(logon),logon,groups->Groups[0].Sid))return false;
  DWORD size=32768;image.resize(size);
  if(!QueryFullProcessImageNameW(process,PROCESS_NAME_NATIVE,image.data(),&size)||!size)return false;
  image.resize(size);return true;
 }
 std::wstring name(Endpoint endpoint=Endpoint::diagnostics)const{
#ifdef DASTE_DIAGNOSTIC_BRIDGE_TEST
  constexpr auto prefix=LR"(\\.\pipe\Daste.UnitTest.Diagnostics.v1.)";
#else
  constexpr auto prefix=LR"(\\.\pipe\Daste.NativeDiagnostics.v1.)";
#endif
  return prefix+std::to_wstring(session)+L"."+std::to_wstring(authentication.HighPart)+L"."+std::to_wstring(authentication.LowPart)+
    (endpoint==Endpoint::receipt?L".Reply":endpoint==Endpoint::selected?L".Selected":endpoint==Endpoint::image?L".Image":L"");
 }
 bool matches(Identity& other)noexcept{
  // Same installed image is hygiene, not authentication against a malicious
  // program with control of this user's writable executable directory.
  return session==other.session&&authentication.LowPart==other.authentication.LowPart&&
   authentication.HighPart==other.authentication.HighPart&&EqualSid(account,other.account)&&
   EqualSid(logon,other.logon)&&EqualSid(integrity,other.integrity)&&image==other.image;
 }
 bool verify(HANDLE pipe,bool server,Handle& peer){
  ULONG pid=0,id=0;
  if(!(server?GetNamedPipeClientProcessId(pipe,&pid):GetNamedPipeServerProcessId(pipe,&pid))||
     !pid||pid==GetCurrentProcessId()||
     !(server?GetNamedPipeClientSessionId(pipe,&id):GetNamedPipeServerSessionId(pipe,&id))||
     id!=session)return false;
  peer.reset(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid));
  Identity other;
  return peer&&other.load(peer.value)&&matches(other)&&WaitForSingleObject(peer.value,0)==WAIT_TIMEOUT;
 }
 HANDLE createServer(Endpoint endpoint=Endpoint::diagnostics){
  Local<LPWSTR> sid;Local<PSECURITY_DESCRIPTOR> descriptor;
  if(!ConvertSidToStringSidW(logon,&sid.value))return nullptr;
  // Only this logon receives read access. No create-instance or write grant;
  // suppress implicit owner WRITE_DAC even across logons of the same account.
  const auto acl=std::wstring(L"D:P(D;;WDWO;;;OW)(A;;GR;;;")+sid.value+L")";
  if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(acl.c_str(),SDDL_REVISION_1,&descriptor.value,nullptr))return nullptr;
  SECURITY_ATTRIBUTES sa{sizeof(sa),descriptor.value,FALSE};
  return CreateNamedPipeW(name(endpoint).c_str(),PIPE_ACCESS_OUTBOUND|FILE_FLAG_FIRST_PIPE_INSTANCE|FILE_FLAG_OVERLAPPED,
    PIPE_TYPE_BYTE|PIPE_READMODE_BYTE|PIPE_WAIT|PIPE_REJECT_REMOTE_CLIENTS,1,
    static_cast<DWORD>(endpoint==Endpoint::image?app::selected_image::wireSize:
       endpoint==Endpoint::selected?6+app::selected_text::maxBytes:sizeof(Frame)),0,200,&sa);
 }
};
// A STDIO client closing its input withdraws a pending content request.
// Probe only broker-owned pipe liveness, never read, queue or parse its bytes.
inline bool inputOpen(HANDLE input)noexcept{
 DWORD available=0;
 return !input||PeekNamedPipe(input,nullptr,0,nullptr,&available,nullptr)!=FALSE;
}
struct Operation {
 Handle event{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
 OVERLAPPED io{};
 Operation()noexcept{io.hEvent=event.value;}
 bool finish(HANDLE pipe,BOOL done,HANDLE stop,DWORD timeout,bool connect=false,DWORD expected=sizeof(Frame),HANDLE input=nullptr)noexcept{
  DWORD count=0;
  if(!done){
   const DWORD error=GetLastError();
   if(connect&&error==ERROR_PIPE_CONNECTED)return true;
   if(error!=ERROR_IO_PENDING)return false;
   const HANDLE events[]={event.value,stop};
   DWORD result=WAIT_TIMEOUT;
   do{
    const auto slice=input&&timeout>100?100UL:timeout;
    result=WaitForMultipleObjects(stop?2:1,events,FALSE,slice);
    timeout-=slice;
   }while(input&&result==WAIT_TIMEOUT&&timeout&&inputOpen(input));
   if(result!=WAIT_OBJECT_0){
    CancelIoEx(pipe,&io);
    GetOverlappedResult(pipe,&io,&count,TRUE); // join cancellation before releasing OVERLAPPED
    return false;
   }
  }
  return GetOverlappedResult(pipe,&io,&count,FALSE)&&(connect||count==expected);
 }
};
inline app::selected_text::Client clientKey(HANDLE process)noexcept{
 FILETIME created{},exit{},kernel{},user{};
 if(!GetProcessTimes(process,&created,&exit,&kernel,&user))return {};
 return {GetProcessId(process),(std::uint64_t{created.dwHighDateTime}<<32)|created.dwLowDateTime,{}};
}
// All four slots are outbound-only. A distinct suffix is NOT authority:
// the OS peer identity, same live process and session grant remain required.
inline bool openReader(Identity& self,Endpoint endpoint,Handle& pipe,Handle& peer,HANDLE verifiedHost){
 if(!verifiedHost||WaitForSingleObject(verifiedHost,0)!=WAIT_TIMEOUT)return false;
 pipe.reset(CreateFileW(self.name(endpoint).c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,
  FILE_FLAG_OVERLAPPED|SECURITY_SQOS_PRESENT|SECURITY_ANONYMOUS,nullptr));
 return pipe&&self.verify(pipe.value,false,peer)&&GetProcessId(peer.value)==GetProcessId(verifiedHost)&&
  WaitForSingleObject(verifiedHost,0)==WAIT_TIMEOUT;
}
}
}
#endif
