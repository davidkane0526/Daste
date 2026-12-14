#pragma once
#ifndef _WIN32
#error Windows-only TCP primitives
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mstcpip.h>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <algorithm>
#include <atomic>
#include <memory>
#pragma comment(lib,"ws2_32.lib")
namespace dk::sync::win {
// Experimental raw transport for TLS tokens/records only. No clipboard caller.
class WinsockRuntime {
 bool ok_=false;
public:
 WinsockRuntime(){WSADATA data{};ok_=WSAStartup(MAKEWORD(2,2),&data)==0;if(ok_&&data.wVersion!=MAKEWORD(2,2)){WSACleanup();ok_=false;}}
 ~WinsockRuntime(){if(ok_)WSACleanup();}
 WinsockRuntime(const WinsockRuntime&)=delete;
 WinsockRuntime& operator=(const WinsockRuntime&)=delete;
 bool ok()const noexcept{return ok_;}
};
class TcpSocket {
 SOCKET s_=INVALID_SOCKET;
 std::shared_ptr<const std::atomic_bool> stop_;
 explicit TcpSocket(SOCKET s,std::shared_ptr<const std::atomic_bool> stop={}):s_(s),stop_(std::move(stop)){}
 bool cancelled()const noexcept{return stop_&&stop_->load();}
 using Clock=std::chrono::steady_clock;
 bool nonblocking(){u_long on=1;return ioctlsocket(s_,FIONBIO,&on)==0;}
 bool wait(bool writing,Clock::time_point deadline,bool* failed=nullptr){
  if(s_==INVALID_SOCKET||cancelled())return false;
  for(;;){
   if(cancelled())return false;
   auto left=std::chrono::duration_cast<std::chrono::microseconds>(deadline-Clock::now()).count();
   if(left<=0)return false;
   left=(std::min)(left,static_cast<decltype(left)>(stop_?100000:1000000));
   timeval tv{static_cast<long>(left/1000000),static_cast<long>(left%1000000)};
   fd_set ready,errors;FD_ZERO(&ready);FD_ZERO(&errors);FD_SET(s_,&ready);FD_SET(s_,&errors);
   int n=select(0,writing?nullptr:&ready,writing?&ready:nullptr,&errors,&tv);
   if(n==SOCKET_ERROR||FD_ISSET(s_,&errors)){if(failed)*failed=true;return false;}
   if(n>0&&FD_ISSET(s_,&ready))return !cancelled();
  }
 }
public:
 using Deadline=Clock::time_point;
 TcpSocket()=default;
 ~TcpSocket(){close();}
 TcpSocket(const TcpSocket&)=delete;
 TcpSocket& operator=(const TcpSocket&)=delete;
 TcpSocket(TcpSocket&& o)noexcept:s_(std::exchange(o.s_,INVALID_SOCKET)),stop_(std::move(o.stop_)){}
 TcpSocket& operator=(TcpSocket&& o)noexcept{if(this!=&o){close();s_=std::exchange(o.s_,INVALID_SOCKET);stop_=std::move(o.stop_);}return *this;}
 void close()noexcept{if(s_!=INVALID_SOCKET){closesocket(s_);s_=INVALID_SOCKET;}}
 static std::optional<TcpSocket> connectNumeric(const std::wstring& address,std::uint16_t port,Deadline deadline,std::shared_ptr<const std::atomic_bool> stop={}){
  if(!port||address.empty()||Clock::now()>=deadline||(stop&&stop->load()))return {};
  sockaddr_storage storage{};int length=0;
  auto* a=reinterpret_cast<sockaddr_in*>(&storage);auto* b=reinterpret_cast<sockaddr_in6*>(&storage);
  if(InetPtonW(AF_INET,address.c_str(),&a->sin_addr)==1){a->sin_family=AF_INET;a->sin_port=htons(port);length=sizeof(*a);}
  else if(InetPtonW(AF_INET6,address.c_str(),&b->sin6_addr)==1){b->sin6_family=AF_INET6;b->sin6_port=htons(port);length=sizeof(*b);}
  else return {};
  TcpSocket out(socket(storage.ss_family,SOCK_STREAM,IPPROTO_TCP),std::move(stop));
  if(out.s_==INVALID_SOCKET||!out.nonblocking())return {};
  if(::connect(out.s_,reinterpret_cast<sockaddr*>(&storage),length)==SOCKET_ERROR){
   if(WSAGetLastError()!=WSAEWOULDBLOCK||!out.wait(true,deadline))return {};
   int err=0,n=sizeof(err);if(getsockopt(out.s_,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&err),&n)!=0||err)return {};
  }
  if(out.cancelled())return {};
  return out;
 }
 // Relay only: resolve a DNS name or numeric address and try each result.
 // Name resolution itself cannot be cancelled; the connect step can.
 static std::optional<TcpSocket> connectHost(const std::wstring& host,std::uint16_t port,Deadline deadline,std::shared_ptr<const std::atomic_bool> stop={}){
  if(!port||host.empty()||host.size()>253||Clock::now()>=deadline||(stop&&stop->load()))return {};
  IN_ADDR v4{};IN6_ADDR v6{};
  if(InetPtonW(AF_INET,host.c_str(),&v4)==1||InetPtonW(AF_INET6,host.c_str(),&v6)==1)return connectNumeric(host,port,deadline,stop);
  ADDRINFOW hints{};hints.ai_family=AF_UNSPEC;hints.ai_socktype=SOCK_STREAM;hints.ai_protocol=IPPROTO_TCP;
  ADDRINFOW* found=nullptr;
  if(GetAddrInfoW(host.c_str(),nullptr,&hints,&found)!=0||!found)return {};
  struct Free{ADDRINFOW* p;~Free(){if(p)FreeAddrInfoW(p);}} release{found};
  for(auto* a=found;a&&Clock::now()<deadline&&!(stop&&stop->load());a=a->ai_next){
   wchar_t text[64]{};
   if(a->ai_family==AF_INET){if(!InetNtopW(AF_INET,&reinterpret_cast<sockaddr_in*>(a->ai_addr)->sin_addr,text,64))continue;}
   else if(a->ai_family==AF_INET6){if(!InetNtopW(AF_INET6,&reinterpret_cast<sockaddr_in6*>(a->ai_addr)->sin6_addr,text,64))continue;}
   else continue;
   if(auto s=connectNumeric(text,port,deadline,stop))return s;
  }
  return {};
 }
 // Long-lived relay waits: ask the OS to probe an idle connection.
 bool keepAlive()noexcept{
  if(s_==INVALID_SOCKET)return false;
  BOOL on=TRUE;if(setsockopt(s_,SOL_SOCKET,SO_KEEPALIVE,reinterpret_cast<const char*>(&on),sizeof(on))!=0)return false;
  tcp_keepalive k{1,30000,5000};DWORD n=0;
  return WSAIoctl(s_,SIO_KEEPALIVE_VALS,&k,sizeof(k),nullptr,0,&n,nullptr,nullptr)==0;
 }
 // Relay preamble only: one byte. 1 = byte read, 0 = deadline passed with the
 // socket still open, -1 = closed, failed or cancelled (socket closed).
 int readByte(std::uint8_t& out,Deadline deadline){
  if(s_==INVALID_SOCKET)return -1;
  bool failed=false;
  while(wait(false,deadline,&failed)){
   char c=0;const int n=recv(s_,&c,1,0);
   if(n==SOCKET_ERROR&&WSAGetLastError()==WSAEWOULDBLOCK)continue;
   if(n<=0){close();return -1;}
   out=static_cast<std::uint8_t>(c);return 1;
  }
  if(failed||cancelled()){close();return -1;}
  return 0;
 }
 // Explicit IPv4 interface only: never bind to all adapters. Port zero is for fixtures.
 static std::optional<TcpSocket> listenNumeric(const std::wstring& address,std::uint16_t port,std::shared_ptr<const std::atomic_bool> stop={},int* bindError=nullptr){
  if(bindError)*bindError=0;
  sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(port);
  if(InetPtonW(AF_INET,address.c_str(),&a.sin_addr)!=1||(stop&&stop->load()))return {};
  const auto host=ntohl(a.sin_addr.s_addr);
  if((host>>24)==0||(host>>24)>=224)return {}; // No wildcard, broadcast or multicast.
  TcpSocket out(socket(AF_INET,SOCK_STREAM,IPPROTO_TCP),std::move(stop));if(out.s_==INVALID_SOCKET||!out.nonblocking())return {};
  BOOL exclusive=TRUE;if(setsockopt(out.s_,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&exclusive),sizeof(exclusive))!=0)return {};
  if(bind(out.s_,reinterpret_cast<sockaddr*>(&a),sizeof(a))!=0||listen(out.s_,4)!=0){
   if(bindError)*bindError=WSAGetLastError();
   return {};
  }
  if(out.cancelled())return {};
  return out;
 }
 static std::optional<TcpSocket> listenLoopback(std::uint16_t port=0){return listenNumeric(L"127.0.0.1",port);}
 std::uint16_t localPort()const{
  sockaddr_in a{};int n=sizeof(a);return getsockname(s_,reinterpret_cast<sockaddr*>(&a),&n)==0&&a.sin_family==AF_INET?ntohs(a.sin_port):0;
 }
 std::optional<TcpSocket> acceptOne(Deadline deadline,bool* broken=nullptr){
  if(broken)*broken=false;
  while(wait(false,deadline,broken)){
   TcpSocket out(accept(s_,nullptr,nullptr),stop_);
   if(out.s_!=INVALID_SOCKET){if(!out.nonblocking()||out.cancelled())return {};return out;}
   const auto error=WSAGetLastError();
   if(error!=WSAEWOULDBLOCK){
    if(broken&&error!=WSAECONNRESET&&error!=WSAECONNABORTED)*broken=true;
    return {};
   }
  }
  return {};
 }
 // Failure closes the socket because partial token/record writes cannot be safely retried.
 bool sendAll(std::span<const std::uint8_t> bytes,Deadline deadline){
  if(bytes.size()>256*1024){close();return false;}
  while(!bytes.empty()){
   if(!wait(true,deadline)){close();return false;}
   int n=send(s_,reinterpret_cast<const char*>(bytes.data()),static_cast<int>(bytes.size()),0);
   if(n==SOCKET_ERROR&&WSAGetLastError()==WSAEWOULDBLOCK)continue;
   if(n<=0){close();return false;}bytes=bytes.subspan(static_cast<std::size_t>(n));
  }
  return true;
 }
 // nullopt = I/O failure/timeout, zero = EOF; both close the socket.
 std::optional<std::size_t> receive(std::span<std::uint8_t> bytes,Deadline deadline){
  if(bytes.empty()||bytes.size()>256*1024){close();return {};}
  while(wait(false,deadline)){
   int n=recv(s_,reinterpret_cast<char*>(bytes.data()),static_cast<int>(bytes.size()),0);
   if(n==SOCKET_ERROR&&WSAGetLastError()==WSAEWOULDBLOCK)continue;
   if(n==SOCKET_ERROR){close();return {};}
   if(!n)close();return static_cast<std::size_t>(n);
  }
  close();return {};
 }
};
}
