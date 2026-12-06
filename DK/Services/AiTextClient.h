#pragma once
#include "AiTextContract.h"
#include <windows.h>
#include <winhttp.h>
#include <mutex>
#include <memory>
#include <thread>
#pragma comment(lib,"winhttp.lib")
namespace dk {
struct AiConfig{
 std::wstring endpoint,model,key;
 bool ready()const{return !endpoint.empty()&&aiModelValid(model)&&aiKeyValid(key);}
 void clear(){if(!key.empty())SecureZeroMemory(key.data(),key.size()*sizeof(wchar_t));key.clear();endpoint.clear();model.clear();}
 ~AiConfig(){clear();}
};
struct AiEndpoint{std::wstring host,path;INTERNET_PORT port=443;};
inline bool parseAiEndpoint(std::wstring_view url,AiEndpoint& result){
 if(url.size()>1024||url.substr(0,8)!=L"https://"||url.find_first_of(L"\r\n\t #?\\")!=url.npos||url.find(L'@')!=url.npos)return false;
 URL_COMPONENTS p{};p.dwStructSize=sizeof(p);p.dwHostNameLength=p.dwUrlPathLength=p.dwExtraInfoLength=DWORD(-1);
 if(!WinHttpCrackUrl(url.data(),DWORD(url.size()),0,&p)||p.nScheme!=INTERNET_SCHEME_HTTPS||!p.dwHostNameLength||!p.dwUrlPathLength||p.dwExtraInfoLength)return false;
 AiEndpoint out;out.host.assign(p.lpszHostName,p.dwHostNameLength);out.path.assign(p.lpszUrlPath,p.dwUrlPathLength);out.port=p.nPort;
 if(out.path.size()<17||out.path.substr(out.path.size()-17)!=L"/chat/completions")return false;
 result=std::move(out);return true;
}
struct AiHandle{HINTERNET h=nullptr;~AiHandle(){if(h)WinHttpCloseHandle(h);}};
struct AiResult{unsigned status=0;std::wstring text;};
inline AiResult requestAiText(const AiConfig& config,std::wstring_view selected,int operation){
 AiResult result;AiEndpoint ep;
 if(!config.ready()||!parseAiEndpoint(config.endpoint,ep))return result;
 auto body=aiRequestBody(config.model,selected,operation);if(body.empty())return result;
 const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,body.data(),int(body.size()),nullptr,0,nullptr,nullptr);
 if(n<=0||n>131072)return result;
 std::string payload(n,'\0');if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,body.data(),int(body.size()),payload.data(),n,nullptr,nullptr)!=n)return result;
 AiHandle session{WinHttpOpen(L"Daste-AI/88",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0)};
 if(!session.h||!WinHttpSetTimeouts(session.h,5000,5000,10000,20000))return result;
 AiHandle connection{WinHttpConnect(session.h,ep.host.c_str(),ep.port,0)};
 if(!connection.h)return result;
 AiHandle request{WinHttpOpenRequest(connection.h,L"POST",ep.path.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE)};
 if(!request.h)return result;
 DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER,disabled=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
 if(!WinHttpSetOption(request.h,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy))||!WinHttpSetOption(request.h,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled)))return result;
 std::wstring headers=L"Content-Type: application/json\r\nAccept: application/json\r\nCache-Control: no-store\r\n";
 if(!config.key.empty())headers+=L"Authorization: Bearer "+config.key+L"\r\n";
 const bool sent=WinHttpSendRequest(request.h,headers.c_str(),DWORD(headers.size()),payload.data(),DWORD(payload.size()),DWORD(payload.size()),0)!=FALSE;
 SecureZeroMemory(headers.data(),headers.size()*sizeof(wchar_t));
 if(!sent||!WinHttpReceiveResponse(request.h,nullptr))return result;
 DWORD status=0,size=sizeof(status);
 if(!WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX))return result;
 result.status=status;if(status!=200)return result;
 std::string response;char buffer[4096];auto start=GetTickCount64();
 for(;;){DWORD read=0;if(GetTickCount64()-start>30000||!WinHttpReadData(request.h,buffer,sizeof(buffer),&read))return result;if(!read)break;if(read>262144-response.size())return result;response.append(buffer,read);}
 if(response.empty())return result;
 const int chars=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,response.data(),int(response.size()),nullptr,0);
 if(chars<=0||chars>65536)return result;
 std::wstring wide(chars,L'\0');
 if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,response.data(),int(response.size()),wide.data(),chars)!=chars)return result;
 aiResponseText(wide,result.text);return result;
}
// Detached job owns no UI handles and never writes clipboard/history.
// Discarding the UI reference suppresses delivery; it cannot recall sent text.
struct AiJob{std::mutex mutex;bool done=false;AiResult result;};
inline std::shared_ptr<AiJob> startAiText(const AiConfig& config,std::wstring selected,int operation){
 auto job=std::make_shared<AiJob>();
 try{std::thread([job,config,selected=std::move(selected),operation]() mutable {
  AiResult value;try{value=requestAiText(config,selected,operation);}catch(...){}
  config.clear();if(!selected.empty())SecureZeroMemory(selected.data(),selected.size()*sizeof(wchar_t));
  std::lock_guard<std::mutex> lock(job->mutex);job->result=std::move(value);job->done=true;
 }).detach();}catch(...){return {};}
 return job;
}
}
