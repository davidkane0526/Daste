#include <winsock2.h>
#include <windows.h>
#include <bcrypt.h>
#include <http.h>
#include <shlobj.h>
#include <wincrypt.h>
#include "WindowsMobileClipboard.h"
#include "../Core/TextModel.h"
#include "../Sync/WindowsPayloadProtector.h"
#include <array>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <mutex>
#include <span>
#include <string_view>
#include <thread>

namespace dk::sync::win {
namespace {
constexpr std::size_t maxTextBytes=65536;
constexpr std::size_t maxBodyBytes=128*1024;
constexpr std::string_view keyPrefix="DASTE2|MOBILE-";
constexpr std::size_t keyLength=keyPrefix.size()+64;
using Clock=std::chrono::steady_clock;
constexpr auto lifetime=std::chrono::minutes(10);

template<std::size_t N> std::string randomHex(){
 std::array<BYTE,N> bytes{};
 if(BCryptGenRandom(nullptr,bytes.data(),static_cast<ULONG>(bytes.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)return {};
 std::string output;
 output.reserve(N*2);
 constexpr char digits[]="0123456789abcdef";
 for(auto byte:bytes){output.push_back(digits[byte>>4]);output.push_back(digits[byte&15]);}
 SecureZeroMemory(bytes.data(),bytes.size());
 return output;
}

bool validAuthority(std::wstring_view value){
 const auto colon=value.find(L':');
 if(colon==value.npos||!colon||colon>253||colon+1==value.size()||value.size()-colon-1>5)return false;
 for(auto c:value.substr(0,colon)){
  if(!(c>=L'a'&&c<=L'z')&&!(c>=L'A'&&c<=L'Z')&&!(c>=L'0'&&c<=L'9')&&c!=L'.'&&c!=L'-')return false;
 }
 unsigned port=0;
 for(auto c:value.substr(colon+1)){if(c<L'0'||c>L'9')return false;port=port*10+(c-L'0');}
 return port>0&&port<=65535;
}

std::optional<core::Bytes> loadKey(const std::wstring& path){
 HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE)return {};
 std::array<BYTE,1024> buffer{};
 DWORD read=0;
 const bool ok=ReadFile(file,buffer.data(),static_cast<DWORD>(buffer.size()),&read,nullptr)!=FALSE;
 CloseHandle(file);
 if(!ok||!read||read==buffer.size())return {};
 auto key=WindowsPayloadProtector{}.unprotect({buffer.begin(),buffer.begin()+read});
 if(!key||key->size()!=keyLength||!std::equal(keyPrefix.begin(),keyPrefix.end(),key->begin())||
    !std::all_of(key->begin()+keyPrefix.size(),key->end(),[](char c){return (c>='a'&&c<='f')||(c>='0'&&c<='9');}))return {};
 return key;
}

std::string base64(std::string_view input){
 constexpr DWORD flags=CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF;
 DWORD length=0;
 const auto* bytes=reinterpret_cast<const BYTE*>(input.data());
 if(!CryptBinaryToStringA(bytes,static_cast<DWORD>(input.size()),flags,nullptr,&length))return {};
 std::string output(length,'\0');
 if(!CryptBinaryToStringA(bytes,static_cast<DWORD>(input.size()),flags,output.data(),&length))return {};
 output.resize(length);
 return output;
}

std::optional<std::wstring> decodeText(const std::string& body){
 if(body.empty()||body.size()>maxBodyBytes||body.size()%4)return {};
 DWORD length=0;
 constexpr DWORD flags=CRYPT_STRING_BASE64|CRYPT_STRING_STRICT;
 const auto size=static_cast<DWORD>(body.size());
 if(!CryptStringToBinaryA(body.data(),size,flags,nullptr,&length,nullptr,nullptr)||!length)return {};
 std::string utf8(length,'\0');
 if(!CryptStringToBinaryA(body.data(),size,flags,reinterpret_cast<BYTE*>(utf8.data()),&length,nullptr,nullptr)||
    utf8.find('\0')!=utf8.npos||utf8.find("DASTE2|")!=utf8.npos||base64(utf8)!=body)return {};
 const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,utf8.data(),static_cast<int>(utf8.size()),nullptr,0);
 if(count<=0||(count+1)*sizeof(wchar_t)>maxTextBytes)return {};
 std::wstring text(count,L'\0');
 if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,utf8.data(),static_cast<int>(utf8.size()),text.data(),count))return {};
 return text;
}

std::string encodeText(const ClipboardPayload& payload){
 const auto projected=projectAutoPayload(payload,false);
 if(!projected)return {};
 const auto& bytes=projected->formats().front().bytes;
 // GlobalSize can include allocation padding after the CF_UNICODETEXT NUL.
 // Validate and send only the terminated text that Windows would paste.
 std::span<const std::uint8_t> text;
 for(std::size_t offset=0;offset+1<bytes.size();offset+=2){
  if(!bytes[offset]&&!bytes[offset+1]){text=std::span(bytes).first(offset+2);break;}
 }
 if(!core::validText(text))return {};
 std::wstring wide(text.size()/2-1,L'\0');
 std::memcpy(wide.data(),bytes.data(),wide.size()*sizeof(wchar_t));
 const int count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.data(),static_cast<int>(wide.size()),nullptr,0,nullptr,nullptr);
 if(count<=0)return {};
 std::string utf8(count,'\0');
 if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.data(),static_cast<int>(wide.size()),utf8.data(),count,nullptr,nullptr))return {};
 return base64(utf8);
}

struct GlobalMemory {
 HGLOBAL value=nullptr;
 explicit GlobalMemory(const void* data,std::size_t size):value(GlobalAlloc(GMEM_MOVEABLE,size)){
  if(auto* bytes=GlobalLock(value)){std::memcpy(bytes,data,size);GlobalUnlock(value);}
  else if(value){GlobalFree(value);value=nullptr;}
 }
 ~GlobalMemory(){if(value)GlobalFree(value);}
 bool assign(UINT format){
  if(!value||!SetClipboardData(format,value))return false;
  value=nullptr;
  return true;
 }
};

bool setClipboard(const std::wstring& text,DWORD& sequence){
 const auto ignore=RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
 const auto exclude=RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
 const auto cloud=RegisterClipboardFormatW(L"CanUploadToCloudClipboard");
 const DWORD zero=0,one=1;
 GlobalMemory contents(text.c_str(),(text.size()+1)*sizeof(wchar_t));
 GlobalMemory viewerIgnore(&one,sizeof(one)),monitorExclude(&one,sizeof(one)),cloudDisabled(&zero,sizeof(zero));
 if(!ignore||!exclude||!cloud||!contents.value||!viewerIgnore.value||!monitorExclude.value||!cloudDisabled.value)return false;
 // All data is rendered immediately. Destroy the owner window after closing
 // the clipboard so it has no message-pump obligations between requests.
 HWND owner=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
 if(!owner)return false;
 bool written=false;
 if(OpenClipboard(owner)){
  written=EmptyClipboard()&&viewerIgnore.assign(ignore)&&monitorExclude.assign(exclude)&&cloudDisabled.assign(cloud)&&contents.assign(CF_UNICODETEXT);
  if(written)sequence=GetClipboardSequenceNumber();
  CloseClipboard();
 }
 DestroyWindow(owner);
 return written;
}

void reply(HANDLE queue,HTTP_REQUEST_ID id,USHORT status,const char* reason,std::string_view body={},bool disconnect=false){
 HTTP_RESPONSE response{};
 response.StatusCode=status;
 response.pReason=reason;
 response.ReasonLength=static_cast<USHORT>(std::strlen(reason));
 response.Headers.KnownHeaders[HttpHeaderCacheControl]={8,"no-store"};
 response.Headers.KnownHeaders[HttpHeaderContentType]={16,"application/json"};
 HTTP_DATA_CHUNK chunk{};
 if(!body.empty()){
  chunk.DataChunkType=HttpDataChunkFromMemory;
  chunk.FromMemory.pBuffer=const_cast<char*>(body.data());
  chunk.FromMemory.BufferLength=static_cast<ULONG>(body.size());
  response.EntityChunkCount=1;
  response.pEntityChunks=&chunk;
 }
 ULONG sent=0;
 HttpSendHttpResponse(queue,id,disconnect?HTTP_SEND_RESPONSE_FLAG_DISCONNECT:0,&response,nullptr,&sent,nullptr,0,nullptr,nullptr);
}

std::string_view requestHeader(const HTTP_REQUEST& request,const char* name){
 std::string_view value;
 for(USHORT index=0;index<request.Headers.UnknownHeaderCount;++index){
  const auto& header=request.Headers.pUnknownHeaders[index];
  if(header.NameLength!=std::strlen(name)||_strnicmp(header.pName,name,header.NameLength)!=0)continue;
  if(!value.empty()||!header.RawValueLength)return {};
  value={header.pRawValue,header.RawValueLength};
 }
 return value;
}
}

struct WindowsMobileClipboard::State {
 HTTP_SERVER_SESSION_ID session=0;
 HTTP_URL_GROUP_ID group=0;
 HANDLE queue=nullptr;
 bool initialized=false;
 std::atomic_bool running{false};
 std::thread worker;
 CapturePolicy policy;
 core::Bytes key;
 std::mutex mutex;
 struct Clip {std::string id,text;Clock::time_point expires;};
 Clip latest;
 std::array<Clip,8> sent{};
 std::size_t nextSent=0;
 std::uint64_t revision=0;
 std::string sessionId;
 std::string lastInbound;
 DWORD inboundSequence=0;
 std::array<std::string,64> inboundEvents;
 std::size_t nextInbound=0;

 ~State(){
  running=false;
  if(group)HttpCloseUrlGroup(group);
  if(queue)HttpShutdownRequestQueue(queue);
  if(worker.joinable()){
   CancelSynchronousIo(worker.native_handle());
   worker.join();
  }
  if(queue)HttpCloseRequestQueue(queue);
  if(session)HttpCloseServerSession(session);
  if(initialized)HttpTerminate(HTTP_INITIALIZE_SERVER,nullptr);
  if(!key.empty())SecureZeroMemory(key.data(),key.size());
 }

 bool authorized(const HTTP_REQUEST& request)const noexcept{
  if(!request.pSslInfo)return false;
  constexpr std::string_view prefix="Bearer ";
  const auto& header=request.Headers.KnownHeaders[HttpHeaderAuthorization];
  if(!header.pRawValue||header.RawValueLength!=prefix.size()+key.size()||
     std::string_view(header.pRawValue,prefix.size())!=prefix)return false;
  unsigned difference=0;
  const auto* token=header.pRawValue+prefix.size();
  for(std::size_t index=0;index<key.size();++index)difference|=static_cast<unsigned char>(token[index])^key[index];
  return difference==0;
 }

 std::optional<std::string> body(HTTP_REQUEST_ID id,std::size_t limit){
  std::array<char,8192> block{};
  std::string result;
  while(running){
   ULONG count=0;
   const auto code=HttpReceiveRequestEntityBody(queue,id,0,block.data(),static_cast<ULONG>(block.size()),&count,nullptr);
   if(count>limit-result.size()||(code!=NO_ERROR&&code!=ERROR_HANDLE_EOF))return {};
   result.append(block.data(),count);
   if(code==ERROR_HANDLE_EOF)return result;
   if(!count)return {};
  }
  return {};
 }

 std::string pull(){
  std::lock_guard lock(mutex);
  if(latest.text.empty()||Clock::now()>=latest.expires)return R"({"id":"","base64":""})";
  const bool seen=std::any_of(sent.begin(),sent.end(),[&](const Clip& clip){return clip.id==latest.id;});
  if(!seen){sent[nextSent]=latest;nextSent=(nextSent+1)%sent.size();}
  return "{\"id\":\""+latest.id+"\",\"base64\":\""+latest.text+"\"}";
 }

 bool echo(std::string_view text){
  const auto now=Clock::now();
  std::lock_guard lock(mutex);
  return std::any_of(sent.begin(),sent.end(),[&](const Clip& clip){return now<clip.expires&&clip.text==text;});
 }

 void handle(const HTTP_REQUEST& request){
  const auto id=request.RequestId;
  if(!authorized(request)){reply(queue,id,403,"Forbidden",{},true);return;}
  if(request.CookedUrl.QueryStringLength){reply(queue,id,400,"Bad Request",{},true);return;}
  const std::wstring_view path(request.CookedUrl.pAbsPath,request.CookedUrl.AbsPathLength/sizeof(wchar_t));
  if(request.Verb==HttpVerbGET&&path==L"/daste-mobile/v1/pull"&&!(request.Flags&HTTP_REQUEST_FLAG_MORE_ENTITY_BODY_EXISTS)){
   reply(queue,id,200,"OK",pull());
  }else if(request.Verb==HttpVerbPOST&&path==L"/daste-mobile/v1/ack"){
   const auto ack=requestHeader(request,"X-Daste-Clip");
   if(ack.empty()||ack.size()>53){
    reply(queue,id,400,"Bad Request",{},true);return;
   }
   if(request.Flags&HTTP_REQUEST_FLAG_MORE_ENTITY_BODY_EXISTS){
    const auto payload=body(id,2);
    if(!payload||(!payload->empty()&&*payload!="{}")){reply(queue,id,400,"Bad Request",{},true);return;}
   }
   {
    std::lock_guard lock(mutex);
    if(latest.id==ack)latest={};
   }
   reply(queue,id,200,"OK",R"({"ok":true})");
  }else if(request.Verb==HttpVerbPOST&&path==L"/daste-mobile/v1/push"){
   const auto event=requestHeader(request,"X-Daste-Event");
   if(event.size()!=64||!std::all_of(event.begin(),event.end(),[](char c){return (c>='a'&&c<='f')||(c>='A'&&c<='F')||(c>='0'&&c<='9');})){
    reply(queue,id,400,"Bad Request",{},true);return;
   }
   auto encoded=body(id,maxBodyBytes);
   if(!encoded){reply(queue,id,413,"Content Too Large",{},true);return;}
   const auto text=decodeText(*encoded);
   if(!text){reply(queue,id,400,"Bad Request");return;}
   const bool replay=std::find(inboundEvents.begin(),inboundEvents.end(),event)!=inboundEvents.end();
   if(!replay&&!echo(*encoded)&&(*encoded!=lastInbound||inboundSequence!=GetClipboardSequenceNumber())){
    std::uint64_t previousRevision=0;
    {
     std::lock_guard lock(mutex);
     previousRevision=revision;
    }
    if(!running||!setClipboard(*text,inboundSequence)){reply(queue,id,503,"Clipboard Busy");return;}
    lastInbound=std::move(*encoded);
    // A successful phone copy supersedes a previously pending Windows value.
    // Preserve a new local capture published concurrently with this write.
    std::lock_guard lock(mutex);
    if(revision==previousRevision)latest={};
   }
   if(!replay){inboundEvents[nextInbound]=event;nextInbound=(nextInbound+1)%inboundEvents.size();}
   reply(queue,id,200,"OK",R"({"ok":true})");
  }else reply(queue,id,404,"Not Found",{},true);
 }

 void serve() noexcept{
  alignas(HTTP_REQUEST) std::array<std::byte,16384> buffer{};
  auto* request=reinterpret_cast<HTTP_REQUEST*>(buffer.data());
  while(running){
   request->RequestId=HTTP_NULL_ID;
   ULONG received=0;
   const auto code=HttpReceiveHttpRequest(queue,HTTP_NULL_ID,0,request,static_cast<ULONG>(buffer.size()),&received,nullptr);
   if(!running)break;
   if(code==ERROR_MORE_DATA){
    if(!request->RequestId)break;
    reply(queue,request->RequestId,431,"Request Header Fields Too Large",{},true);
    continue;
   }
   if(code==ERROR_CONNECTION_INVALID)continue;
   if(code!=NO_ERROR)break;
   try{handle(*request);}catch(...){reply(queue,request->RequestId,500,"Internal Server Error",{},true);}
  }
  running=false;
 }
};

WindowsMobileClipboard::WindowsMobileClipboard()=default;
// The host joins its capture worker before destroying the mobile service.
WindowsMobileClipboard::~WindowsMobileClipboard()=default;

std::wstring WindowsMobileClipboard::keyPath(){
 PWSTR path=nullptr;
 if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&path)))return {};
 const std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> holder(path,CoTaskMemFree);
 return std::wstring(path)+L"\\Daste\\MobileSync.key";
}

std::wstring WindowsMobileClipboard::pair(){
 const auto path=keyPath();
 if(path.empty())return {};
 const auto dir=path.substr(0,path.find_last_of(L'\\'));
 if(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return {};
 auto random=randomHex<32>();
 if(random.empty())return {};
 const auto token=std::string(keyPrefix)+random;
 const auto encrypted=WindowsPayloadProtector{}.protect({token.begin(),token.end()});
 if(!encrypted)return {};
 const auto nonce=randomHex<16>();
 if(nonce.empty())return {};
 const auto temporary=path+L"."+std::wstring(nonce.begin(),nonce.end())+L".tmp";
 HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE)return {};
 DWORD written=0;
 const bool ok=WriteFile(file,encrypted->data(),static_cast<DWORD>(encrypted->size()),&written,nullptr)&&written==encrypted->size()&&FlushFileBuffers(file);
 CloseHandle(file);
 if(!ok||!MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
  DeleteFileW(temporary.c_str());
  return {};
 }
 return {token.begin(),token.end()};
}

bool WindowsMobileClipboard::start(const std::wstring& authority,CapturePolicy policy,const std::wstring& keyFile){
 if(state_||!validAuthority(authority)||policy.allowed.empty())return false;
 auto key=loadKey(keyFile);
 if(!key)return false;
 auto state=std::make_unique<State>();
 state->key=std::move(*key);
 state->policy=std::move(policy);
 state->sessionId=randomHex<16>();
 if(state->sessionId.empty())return false;
 constexpr HTTPAPI_VERSION version=HTTPAPI_VERSION_2;
 if(HttpInitialize(version,HTTP_INITIALIZE_SERVER,nullptr)!=NO_ERROR)return false;
 state->initialized=true;
 if(HttpCreateServerSession(version,&state->session,0)!=NO_ERROR||
    HttpCreateRequestQueue(version,nullptr,nullptr,0,&state->queue)!=NO_ERROR||
    HttpCreateUrlGroup(state->session,&state->group,0)!=NO_ERROR)return false;
 HTTP_BINDING_INFO binding{};
 binding.Flags.Present=1;
 binding.RequestQueueHandle=state->queue;
 HTTP_TIMEOUT_LIMIT_INFO timeouts{};
 timeouts.Flags.Present=1;
 timeouts.EntityBody=10;
 timeouts.DrainEntityBody=5;
 timeouts.RequestQueue=10;
 timeouts.IdleConnection=15;
 timeouts.HeaderWait=10;
 timeouts.MinSendRate=1024;
 ULONG requestLimit=10;
 const auto prefix=L"https://"+authority+L"/daste-mobile/";
 if(HttpSetUrlGroupProperty(state->group,HttpServerBindingProperty,&binding,sizeof(binding))!=NO_ERROR||
    HttpSetUrlGroupProperty(state->group,HttpServerTimeoutsProperty,&timeouts,sizeof(timeouts))!=NO_ERROR||
    HttpSetRequestQueueProperty(state->queue,HttpServerQueueLengthProperty,&requestLimit,sizeof(requestLimit),0,nullptr)!=NO_ERROR||
    HttpAddUrlToUrlGroup(state->group,prefix.c_str(),0,0)!=NO_ERROR)return false;
 state->running=true;
 state->worker=std::thread([ptr=state.get()]{ptr->serve();});
 state_=std::move(state);
 active_.store(state_.get());
 return true;
}

void WindowsMobileClipboard::publish(const CaptureSource& source,const ClipboardPayload& payload) noexcept{
 try{
  auto* state=active_.load();
  if(!state||!state->running||!sourceAllowed(state->policy,source))return;
  auto text=encodeText(payload);
  if(text.empty())return;
  std::lock_guard lock(state->mutex);
  if(state->latest.text==text&&Clock::now()<state->latest.expires)return;
  state->latest={state->sessionId+"-"+std::to_string(++state->revision),std::move(text),Clock::now()+lifetime};
 }catch(...){}
}
}
