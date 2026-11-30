#pragma once
#ifndef _WIN32
#error Windows-only TCP primitives
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <algorithm>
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
 explicit TcpSocket(SOCKET s):s_(s){}
 using Clock=std::chrono::steady_clock;
 bool nonblocking(){u_long on=1;return ioctlsocket(s_,FIONBIO,&on)==0;}
 bool wait(bool writing,Clock::time_point deadline){
  if(s_==INVALID_SOCKET)return false;
  for(;;){
   auto left=std::chrono::duration_cast<std::chrono::microseconds>(deadline-Clock::now()).count();
   if(left<=0)return false;
   left=(std::min)(left,static_cast<decltype(left)>(1000000));
   timeval tv{static_cast<long>(left/1000000),static_cast<long>(left%1000000)};
   fd_set ready,errors;FD_ZERO(&ready);FD_ZERO(&errors);FD_SET(s_,&ready);FD_SET(s_,&errors);
   int n=select(0,writing?nullptr:&ready,writing?&ready:nullptr,&errors,&tv);
   if(n==SOCKET_ERROR||FD_ISSET(s_,&errors))return false;
   if(n>0&&FD_ISSET(s_,&ready))return true;
  }
 }
public:
 using Deadline=Clock::time_point;
 TcpSocket()=default;
 ~TcpSocket(){close();}
 TcpSocket(const TcpSocket&)=delete;
 TcpSocket& operator=(const TcpSocket&)=delete;
 TcpSocket(TcpSocket&& o)noexcept:s_(std::exchange(o.s_,INVALID_SOCKET)){}
 TcpSocket& operator=(TcpSocket&& o)noexcept{if(this!=&o){close();s_=std::exchange(o.s_,INVALID_SOCKET);}return *this;}
 void close()noexcept{if(s_!=INVALID_SOCKET){closesocket(s_);s_=INVALID_SOCKET;}}
 static std::optional<TcpSocket> connectNumeric(const std::wstring& address,std::uint16_t port,Deadline deadline){
  if(!port||address.empty()||Clock::now()>=deadline)return {};
  sockaddr_storage storage{};int length=0;
  auto* a=reinterpret_cast<sockaddr_in*>(&storage);auto* b=reinterpret_cast<sockaddr_in6*>(&storage);
  if(InetPtonW(AF_INET,address.c_str(),&a->sin_addr)==1){a->sin_family=AF_INET;a->sin_port=htons(port);length=sizeof(*a);}
  else if(InetPtonW(AF_INET6,address.c_str(),&b->sin6_addr)==1){b->sin6_family=AF_INET6;b->sin6_port=htons(port);length=sizeof(*b);}
  else return {};
  TcpSocket out(socket(storage.ss_family,SOCK_STREAM,IPPROTO_TCP));
  if(out.s_==INVALID_SOCKET||!out.nonblocking())return {};
  if(::connect(out.s_,reinterpret_cast<sockaddr*>(&storage),length)==SOCKET_ERROR){
   if(WSAGetLastError()!=WSAEWOULDBLOCK||!out.wait(true,deadline))return {};
   int err=0,n=sizeof(err);if(getsockopt(out.s_,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&err),&n)!=0||err)return {};
  }
  return out;
 }
 // Only loopback listener for synthetic transport tests. No LAN listener in this revision.
 static std::optional<TcpSocket> listenLoopback(std::uint16_t port=0){
  TcpSocket out(socket(AF_INET,SOCK_STREAM,IPPROTO_TCP));if(out.s_==INVALID_SOCKET||!out.nonblocking())return {};
  BOOL exclusive=TRUE;if(setsockopt(out.s_,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&exclusive),sizeof(exclusive))!=0)return {};
  sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);
  if(bind(out.s_,reinterpret_cast<sockaddr*>(&a),sizeof(a))!=0||listen(out.s_,4)!=0)return {};
  return out;
 }
 std::uint16_t localPort()const{
  sockaddr_in a{};int n=sizeof(a);return getsockname(s_,reinterpret_cast<sockaddr*>(&a),&n)==0&&a.sin_family==AF_INET?ntohs(a.sin_port):0;
 }
 std::optional<TcpSocket> acceptOne(Deadline deadline){
  while(wait(false,deadline)){
   TcpSocket out(accept(s_,nullptr,nullptr));
   if(out.s_!=INVALID_SOCKET){if(!out.nonblocking())return {};return out;}
   if(WSAGetLastError()!=WSAEWOULDBLOCK)return {};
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
