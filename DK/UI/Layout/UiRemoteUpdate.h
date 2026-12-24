#pragma once
#include "UiRemoteContract.h"
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <thread>
#include <mutex>
#include <memory>
#include <iterator>
#pragma comment(lib,"winhttp.lib")
#pragma comment(lib,"bcrypt.lib")
namespace dk {
inline std::string uiSha256(std::string_view bytes){
 if(bytes.size()>uiConfigMaxBytes)return {};
 BCRYPT_ALG_HANDLE alg=nullptr;
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return {};
 unsigned char digest[32]{};
 auto status=BCryptHash(alg,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),digest,sizeof(digest));
 BCryptCloseAlgorithmProvider(alg,0);if(status<0)return {};
 constexpr char hex[]="0123456789abcdef";std::string result;result.reserve(64);
 for(auto b:digest){result+=hex[b>>4];result+=hex[b&15];}return result;
}
inline bool verifyUiBundle(const UiManifest& m,std::string_view bytes){
 UiStyle parsed;
 return m.native==remoteNative&&m.revision>0&&bytes.size()==static_cast<size_t>(m.size)&&uiSha256(bytes)==m.hash&&parseUiStyle(bytes,parsed);
}
struct HttpGuard {HINTERNET h=nullptr;~HttpGuard(){if(h)WinHttpCloseHandle(h);}};
inline bool getUiHttps(const wchar_t* host,const wchar_t* path,size_t cap,bool redirects,std::string& output){
 HttpGuard session{WinHttpOpen(L"Daste-UI/27",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0)};
 if(!session.h)return false;
 if(!WinHttpSetTimeouts(session.h,4000,4000,4000,4000))return false;
 HttpGuard connection{WinHttpConnect(session.h,host,INTERNET_DEFAULT_HTTPS_PORT,0)};if(!connection.h)return false;
 HttpGuard request{WinHttpOpenRequest(connection.h,L"GET",path,nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE)};
 if(!request.h)return false;
 DWORD policy=redirects?WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP:WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
 DWORD maxRedirects=4;
 if(!WinHttpSetOption(request.h,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy)))return false;
 // Redirect count is a session option on some WinHTTP versions; the HTTPS
 // downgrade prohibition above is mandatory even if the count override fails.
 WinHttpSetOption(session.h,WINHTTP_OPTION_MAX_HTTP_AUTOMATIC_REDIRECTS,&maxRedirects,sizeof(maxRedirects));
 if(!WinHttpSendRequest(request.h,L"Cache-Control: no-cache\r\n",-1L,WINHTTP_NO_REQUEST_DATA,0,0,0)||!WinHttpReceiveResponse(request.h,nullptr))return false;
 DWORD status=0,length=sizeof(status);if(!WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&status,&length,WINHTTP_NO_HEADER_INDEX)||status!=200)return false;
 std::string result;char buffer[1024];auto start=GetTickCount64();
 for(;;){DWORD n=0;if(GetTickCount64()-start>15000||!WinHttpReadData(request.h,buffer,sizeof(buffer),&n))return false;if(!n)break;if(n>cap-result.size())return false;result.append(buffer,n);}
 output.swap(result);return true;
}
enum class UiRemoteStatus{idle,checking,current,ready,error,applied,rolledBack,paused};
struct UiRemoteResult {UiRemoteStatus status=UiRemoteStatus::error;UiManifest manifest;std::string bytes;int nativeVersion=-1;bool nativeBeta=false;UpdateChannel channel=UpdateChannel::stable;};
inline UiRemoteResult fetchUiRemote(int highwater,UpdateChannel channel){
 UiRemoteResult result;result.channel=channel;std::string raw;
 // A failure in one channel must not hide the result from the other.
 std::string nativeRaw;int native=0;
#ifdef DASTE_STANDALONE_VERSION
 int stable=-1,beta=-1;
 if(getUiHttps(remoteManifestHost,standaloneManifestPath,64,false,nativeRaw)&&parseStandaloneVersion(nativeRaw,native))stable=native;
 if(channel==UpdateChannel::beta){std::string betaRaw;if(getUiHttps(remoteManifestHost,betaManifestPath,64,false,betaRaw)&&parseBetaVersion(betaRaw,native))beta=native;}
 const auto target=programTarget(channel,stable,beta,programVersion);result.nativeVersion=target.version;result.nativeBeta=target.beta;
#else
 if(getUiHttps(remoteManifestHost,nativeManifestPath,64,false,nativeRaw)&&parseNativeVersion(nativeRaw,native))result.nativeVersion=native;
#endif
 if(!getUiHttps(remoteManifestHost,remoteManifestPath,512,false,raw)||!parseUiManifest(raw,result.manifest))return result;
 if(!newerUi(result.manifest,highwater)){result.status=UiRemoteStatus::current;return result;}
 auto path=remoteAssetPath(result.manifest.revision);
 if(path.empty()||!getUiHttps(L"github.com",path.c_str(),uiConfigMaxBytes,true,result.bytes)||!verifyUiBundle(result.manifest,result.bytes))return result;
 result.status=UiRemoteStatus::ready;return result;
}
// The worker owns only bounded public HTTP data, never clipboard data or HWNDs.
// Closing the panel need not wait for DNS/TLS; shared state outlives a worker.
class UiRemoteWorker {
 struct Shared {std::mutex mutex;bool running=false,done=false;UiRemoteResult result;};
 std::shared_ptr<Shared> shared_=std::make_shared<Shared>();
 ULONGLONG last_=0;
public:
 bool pending(){std::lock_guard<std::mutex> lock(shared_->mutex);return shared_->running||shared_->done;}
 bool request(int highwater,UpdateChannel channel,bool manual=false){
  auto s=shared_;std::lock_guard<std::mutex> lock(s->mutex);
  if(s->running||s->done)return false;
  auto now=GetTickCount64();if(!manual&&last_&&now-last_<900000)return false;
  last_=now;s->running=true;
  try{std::thread([s,highwater,channel]{
    UiRemoteResult result;try{result=fetchUiRemote(highwater,channel);}catch(...){}
    result.channel=channel;
    std::lock_guard<std::mutex> guard(s->mutex);s->result=std::move(result);s->running=false;s->done=true;
  }).detach();}catch(...){s->running=false;return false;}
  return true;
 }
 bool take(UiRemoteResult& result){std::lock_guard<std::mutex> lock(shared_->mutex);if(!shared_->done)return false;result=std::move(shared_->result);shared_->done=false;return true;}
};
inline std::wstring uiDirectory(){
 wchar_t path[32768]{};DWORD n=GetModuleFileNameW(nullptr,path,static_cast<DWORD>(std::size(path)));if(!n||n>=std::size(path))return {};
 std::wstring result(path,n);auto at=result.find_last_of(L"\\/");if(at==std::wstring::npos)return {};result.resize(at);return result+L"\\ui\\";
}
inline bool readUiFile(const std::wstring& file,std::string& data){
 HANDLE h=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE_VALUE)return false;
 struct Guard{HANDLE h;~Guard(){CloseHandle(h);}} guard{h};
 LARGE_INTEGER size{};if(GetFileType(h)!=FILE_TYPE_DISK||!GetFileSizeEx(h,&size)||size.QuadPart<2||size.QuadPart>static_cast<LONGLONG>(uiConfigMaxBytes))return false;
 std::string value(static_cast<size_t>(size.QuadPart),'\0');DWORD n=0;if(!ReadFile(h,value.data(),static_cast<DWORD>(value.size()),&n,nullptr)||n!=value.size())return false;
 UiStyle parsed;if(!parseUiStyle(value,parsed))return false;data.swap(value);return true;
}
inline bool atomicUiFile(const std::wstring& file,std::string_view data){
 UiStyle parsed;if(!parseUiStyle(data,parsed))return false;
 auto temp=file+L".tmp."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64());
 HANDLE h=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE_VALUE)return false;
 DWORD n=0;bool ok=WriteFile(h,data.data(),static_cast<DWORD>(data.size()),&n,nullptr)&&n==data.size()&&FlushFileBuffers(h);
 CloseHandle(h);if(ok)ok=MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
 if(!ok)DeleteFileW(temp.c_str());return ok;
}
inline bool installUiBundle(const std::wstring& dir,const UiRemoteResult& result,std::string_view lastGood){
 if(dir.empty()||result.status!=UiRemoteStatus::ready||!verifyUiBundle(result.manifest,result.bytes))return false;
 // Backup first. A failure must never replace the last-good live file.
 if(!atomicUiFile(dir+L"Daste.previous.json",lastGood.empty()?std::string_view("{}"):lastGood))return false;
 return atomicUiFile(dir+L"Daste.ui.json",result.bytes);
}
inline bool rollbackUiBundle(const std::wstring& dir){
 std::string data;return !dir.empty()&&readUiFile(dir+L"Daste.previous.json",data)&&atomicUiFile(dir+L"Daste.ui.json",data);
}
}
