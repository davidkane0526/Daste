#pragma once
#include "SyncTransportPort.h"
#include "../Sync/WindowsTcp.h"
#include "../Sync/SchannelHandshake.h"
#include "../Sync/SecureChannel.h"
#include <functional>
namespace dk::sync::win {
class WindowsAuthenticatedChannel final:public AuthenticatedChannelPort{
 SecureChannel<TcpSocket,SchannelHandshake> channel_;
public:
 WindowsAuthenticatedChannel(TcpSocket socket,PCCERT_CONTEXT cert,const std::string& pin,bool server,std::function<bool()> gate)
 :channel_(std::move(socket),std::make_unique<SchannelHandshake>(server,cert,pin),server,std::move(gate)){}
 bool start(Deadline end)override{return channel_.start(end);}
 bool ready()override{return channel_.ready();}
 bool send(std::span<const std::uint8_t> bytes,Deadline end)override{return channel_.send(bytes,end);}
 std::optional<wire::Bytes> receive(Deadline end)override{return channel_.receive(end);}
 void close()noexcept override{channel_.close();}
};
class WindowsSyncConnection final:public SyncConnectionPort{
 SyncFault listenerFault_=SyncFault::bindFailed;bool broken_=false;
 std::optional<TcpSocket> listener_;
 PCCERT_CONTEXT certificate_;
 std::string pin_;
 std::shared_ptr<const std::atomic_bool> stop_;
 std::function<bool()> gate_;
 std::unique_ptr<AuthenticatedChannelPort> wrap(std::optional<TcpSocket> socket,bool server){
  if(!socket||!gate_())return {};
  return std::make_unique<WindowsAuthenticatedChannel>(std::move(*socket),certificate_,pin_,server,gate_);
 }
public:
 WindowsSyncConnection(PCCERT_CONTEXT cert,std::string pin,std::shared_ptr<const std::atomic_bool> stop,std::function<bool()> gate)
 :certificate_(cert),pin_(std::move(pin)),stop_(std::move(stop)),gate_(std::move(gate)){}
 SyncFault listenerFault()const noexcept override{return listenerFault_;}
 bool lostListener()const noexcept override{return broken_;}
 void resetListener()noexcept override{listener_.reset();broken_=false;}
 std::optional<std::uint16_t> ensureListener(const RuntimeEndpoint& e)override{
  if(!gate_())return {};
  if(!listener_){
   int error=0;
   listener_=TcpSocket::listenNumeric(std::wstring(e.address.begin(),e.address.end()),e.port,stop_,&error);
   listenerFault_=error==WSAEADDRINUSE?SyncFault::portBusy:error==WSAEADDRNOTAVAIL?SyncFault::addressMissing:SyncFault::bindFailed;
  }
  if(!listener_)return {};
  const auto bound=listener_->localPort();if(!bound){resetListener();return {};}
  return bound;
 }
 std::unique_ptr<AuthenticatedChannelPort> accept(Deadline end)override{
  if(!listener_||!gate_())return {};
  return wrap(listener_->acceptOne(end,&broken_),true);
 }
 std::unique_ptr<AuthenticatedChannelPort> connect(const RuntimeEndpoint& e,Deadline end)override{
  if(!gate_())return {};
  return wrap(TcpSocket::connectNumeric(std::wstring(e.address.begin(),e.address.end()),e.port,end,stop_),false);
 }
};
}
