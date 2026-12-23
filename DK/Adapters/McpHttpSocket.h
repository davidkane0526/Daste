#pragma once
// No embedded web server, TLS keys, external bind, or network discovery.
// Only a local HTTP/1.1 endpoint with short, nonblocking, one-request sockets.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/random.h>
#endif
#endif
#include "McpHttpWire.h"
#include <chrono>
#include <cstring>

namespace dk::app::mcp_http {
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;
#ifdef _WIN32
using Handle=SOCKET;
constexpr auto invalid=INVALID_SOCKET;
inline bool retry()noexcept{const int e=WSAGetLastError();return e==WSAEWOULDBLOCK||e==WSAEINTR;}
inline bool nonblocking(Handle fd)noexcept{u_long flag=1;return !ioctlsocket(fd,FIONBIO,&flag);}
inline void closeFd(Handle fd)noexcept{closesocket(fd);}
inline void endOutput(Handle fd)noexcept{::shutdown(fd,SD_SEND);}
inline int waitSocket(Handle fd,bool output,int timeout=40)noexcept{
 WSAPOLLFD p{fd,short(output?POLLWRNORM:POLLRDNORM),0};
 return WSAPoll(&p,1,timeout);
}
#else
using Handle=int;
constexpr int invalid=-1;
inline bool retry()noexcept{return errno==EWOULDBLOCK||errno==EAGAIN||errno==EINTR;}
inline bool nonblocking(Handle fd)noexcept{
 auto flags=fcntl(fd,F_GETFL,0);
 if(flags<0||fcntl(fd,F_SETFL,flags|O_NONBLOCK)||fcntl(fd,F_SETFD,FD_CLOEXEC))return false;
#ifdef SO_NOSIGPIPE
 int on=1;if(setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&on,sizeof(on)))return false;
#endif
 return true;
}
inline void closeFd(Handle fd)noexcept{::close(fd);}
inline void endOutput(Handle fd)noexcept{::shutdown(fd,SHUT_WR);}
inline int waitSocket(Handle fd,bool output,int timeout=40)noexcept{
 pollfd p{fd,short(output?POLLOUT:POLLIN),0};
 return poll(&p,1,timeout);
}
#endif
struct Network {
 bool ready=true;
#ifdef _WIN32
 Network(){WSADATA data{};ready=WSAStartup(MAKEWORD(2,2),&data)==0;}
 ~Network(){if(ready)WSACleanup();}
#endif
};
struct Socket {
 Handle fd=invalid;
 explicit Socket(Handle handle=invalid):fd(handle){}
 Socket(const Socket&)=delete;
 Socket& operator=(const Socket&)=delete;
 ~Socket(){if(fd!=invalid)closeFd(fd);}
 bool listenLocal(unsigned port)noexcept{
#ifdef _WIN32
  fd=WSASocketW(AF_INET,SOCK_STREAM,IPPROTO_TCP,nullptr,0,WSA_FLAG_NO_HANDLE_INHERIT);
  constexpr int option=SO_EXCLUSIVEADDRUSE;
#else
  fd=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
  constexpr int option=SO_REUSEADDR;
#endif
  int on=1;
  if(fd==invalid||!nonblocking(fd)||
     setsockopt(fd,SOL_SOCKET,option,reinterpret_cast<const char*>(&on),sizeof(on)))return false;
  sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
  address.sin_port=htons(static_cast<unsigned short>(port));
  return !::bind(fd,reinterpret_cast<sockaddr*>(&address),sizeof(address))&&!::listen(fd,8);
 }
 bool peerOpen()const noexcept{
  char c{};
  // A second message, a half-close or an error cancels pending disclosure.
  return recv(fd,&c,1,MSG_PEEK)<0&&retry();
 }
 bool acceptLocal(const Socket& listener)noexcept{
  sockaddr_in from{};
#ifdef _WIN32
  int size=sizeof(from);
#else
  socklen_t size=sizeof(from);
#endif
  fd=::accept(listener.fd,reinterpret_cast<sockaddr*>(&from),&size);
#ifdef _WIN32
  if(fd!=invalid&&!SetHandleInformation(reinterpret_cast<HANDLE>(fd),HANDLE_FLAG_INHERIT,0))return false;
#endif
  return fd!=invalid&&from.sin_family==AF_INET&&from.sin_addr.s_addr==htonl(INADDR_LOOPBACK)&&nonblocking(fd);
 }
 template<class Valid>bool sendAll(View bytes,Valid valid,Clock::time_point until)const{
  while(!bytes.empty()&&valid()&&Clock::now()<until){
   const auto n=::send(fd,bytes.data(),static_cast<int>((std::min)(bytes.size(),std::size_t{8192})),
#ifdef MSG_NOSIGNAL
    MSG_NOSIGNAL
#else
    0
#endif
   );
   if(n>0){bytes.remove_prefix(std::size_t(n));continue;}
   if(n==0||!retry()||waitSocket(fd,true)<0)return false;
  }
  return bytes.empty();
 }
 // A refusal can be sent before the whole request was read. Closing with
 // unread input makes TCP reset the connection, and the peer may lose the
 // reply. End our side, then discard a bounded rest until the peer closes.
 template<class Valid>void discardRest(Valid valid)const{
  endOutput(fd);
  std::array<char,4096> chunk{};std::size_t total=0;
  const auto until=Clock::now()+1s;
  while(total<=maxWire&&valid()&&Clock::now()<until){
   const auto n=recv(fd,chunk.data(),static_cast<int>(chunk.size()),0);
   if(n>0){total+=std::size_t(n);continue;}
   if(n==0||!retry()||waitSocket(fd,false)<0)break;
  }
  selected_text::erase(chunk.data(),chunk.size());
 }
};
inline std::string nonce(){
 unsigned char bytes[32]{};
#ifdef _WIN32
 if(BCryptGenRandom(nullptr,bytes,sizeof(bytes),BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)return {};
#elif defined(__linux__)
 if(getrandom(bytes,sizeof(bytes),0)!=sizeof(bytes))return {};
#else
 arc4random_buf(bytes,sizeof(bytes));
#endif
 constexpr auto hex="0123456789abcdef";
 std::string text(64,'0');
 for(std::size_t i=0;i<sizeof(bytes);++i){text[2*i]=hex[bytes[i]>>4];text[2*i+1]=hex[bytes[i]&15];}
 selected_text::erase(reinterpret_cast<char*>(bytes),sizeof(bytes));return text;
}
inline bool validForwardedIp(View address,HttpScope scope)noexcept{
 if(localAddress(address,scope))return true;
 if(address.size()>=INET6_ADDRSTRLEN||address.empty())return false;
 char literal[INET6_ADDRSTRLEN]{};
 std::memcpy(literal,address.data(),address.size());
 unsigned char bytes[16]{};
 if(inet_pton(AF_INET6,literal,bytes)!=1)return false;
 constexpr unsigned char tail[]={0xfd,0x7a,0x11,0x5c,0xa1,0xe0};
 const bool tailscale=std::memcmp(bytes,tail,sizeof(tail))==0;
 return scope==HttpScope::tailscale?tailscale:!tailscale&&(bytes[0]&0xfe)==0xfc;
}
inline View reason(int code){
 switch(code){
  case 200:return "OK";case 202:return "Accepted";case 204:return "No Content";
  case 400:return "Bad Request";case 401:return "Unauthorized";case 403:return "Forbidden";
  case 404:return "Not Found";case 405:return "Method Not Allowed";case 406:return "Not Acceptable";
  case 408:return "Request Timeout";case 409:return "Conflict";case 411:return "Length Required";
  case 413:return "Content Too Large";case 415:return "Unsupported Media Type";
  case 417:return "Expectation Failed";case 429:return "Too Many Requests";
  case 431:return "Request Header Fields Too Large";default:return "Service Unavailable";
 }
}
struct Input {
 std::array<char,4096> chunk{};
 std::string head;
 Input(){head.reserve(headerLimit+chunk.size());}
 ~Input(){wipe(head);selected_text::erase(chunk.data(),chunk.size());}
};
template<class Valid,class Check>int receive(const Socket& socket,Request& req,Valid valid,Check check){
 Input input;std::size_t transferred=0;
 const auto until=Clock::now()+5s;
 while(Clock::now()<until&&valid()){
  const auto n=recv(socket.fd,input.chunk.data(),static_cast<int>(input.chunk.size()),0);
  if(n<0){if(!retry()||waitSocket(socket.fd,false)<0)return -1;continue;}
  if(n==0)return -1;
  transferred+=std::size_t(n);if(transferred>maxWire)return 413;
  View bytes(input.chunk.data(),std::size_t(n));
  if(!req.headers){
   input.head.append(bytes);
   const auto pos=input.head.find("\r\n\r\n");
   if(pos==View::npos){if(input.head.size()>=headerLimit)return 431;continue;}
   if(pos+4>headerLimit)return 431;
   const auto head=View(input.head).substr(0,pos+4);
   if(head.find("\r\n ")!=View::npos||head.find("\r\n\t")!=View::npos)return 400;
   if(!req.consume(head))return req.problem;
   if(int status=check(req))return status;
   bytes=View(input.head).substr(pos+4);
  }
  if(!bytes.empty()&&(req.complete||!req.consume(bytes)))return req.problem;
  if(req.complete)return 0;
 }
 return 408;
}
}
