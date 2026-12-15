#pragma once
#include "SyncTransportPort.h"
#include "SyncDeviceConfig.h"
#include "../Sync/WindowsTcp.h"
#include "../Sync/SchannelHandshake.h"
#include "../Sync/SecureChannel.h"
#include "../Sync/WindowsRelay.h"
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
 std::atomic<SyncRouteState>* state_=nullptr;
 void state(SyncRouteState value)noexcept{if(state_)state_->store(value);}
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
 WindowsSyncConnection(PCCERT_CONTEXT cert,std::string pin,std::shared_ptr<const std::atomic_bool> stop,std::function<bool()> gate,std::atomic<SyncRouteState>* status=nullptr)
 :state_(status),certificate_(cert),pin_(std::move(pin)),stop_(std::move(stop)),gate_(std::move(gate)){}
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
  if(!listener_){state(listenerFault_==SyncFault::addressMissing?SyncRouteState::addressMissing:listenerFault_==SyncFault::portBusy?SyncRouteState::portBusy:SyncRouteState::unavailable);return {};}
  const auto bound=listener_->localPort();if(!bound){resetListener();state(SyncRouteState::unavailable);return {};}
  state(SyncRouteState::waiting);return bound;
 }
 std::unique_ptr<AuthenticatedChannelPort> accept(Deadline end)override{
  if(!listener_||!gate_())return {};
  auto result=wrap(listener_->acceptOne(end,&broken_),true);
  state(result?SyncRouteState::connecting:broken_?SyncRouteState::unavailable:SyncRouteState::waiting);return result;
 }
 std::unique_ptr<AuthenticatedChannelPort> connect(const RuntimeEndpoint& e,Deadline end)override{
  if(!gate_())return {};
  state(SyncRouteState::connecting);
  auto result=wrap(TcpSocket::connectNumeric(std::wstring(e.address.begin(),e.address.end()),e.port,end,stop_),false);
  if(!result)state(SyncRouteState::unavailable);return result;
 }
};
// Both devices dial out to the user's relay. The listening role keeps one
// authenticated waiting connection open; when the relay joins a partner it
// becomes the TLS server side of the usual pinned session.
class WindowsRelaySyncConnection final:public SyncConnectionPort{
 RelayTarget target_;std::string room_;
 SyncServiceControl* control_=nullptr;
 void state(SyncRouteState value)noexcept{if(control_)control_->relayState.store(value);}
 bool refresh(){
  if(control_){auto r=control_->relaySettings({target_.host,target_.port,target_.key});target_={std::move(r.host),r.port,std::move(r.key)};}
  if(!target_.port||!core::validPin(target_.key)||!relayHostValid(target_.host)){state(SyncRouteState::unconfigured);return false;}
  return true;
 }
 void waitState(RelayWait result){
  state(result==RelayWait::denied?SyncRouteState::authenticationFailed:
        result==RelayWait::pending||result==RelayWait::noPeer?SyncRouteState::waiting:
        result==RelayWait::paired?SyncRouteState::connecting:SyncRouteState::unavailable);
 }
 std::optional<TcpSocket> waiting_;bool broken_=false;
 PCCERT_CONTEXT certificate_;std::string pin_;
 std::shared_ptr<const std::atomic_bool> stop_;
 std::function<bool()> gate_;
 std::unique_ptr<AuthenticatedChannelPort> wrap(std::optional<TcpSocket> socket,bool server){
  if(!socket||!gate_())return {};
  return std::make_unique<WindowsAuthenticatedChannel>(std::move(*socket),certificate_,pin_,server,gate_);
 }
 bool dialWaiting(){
  if(!refresh())return false;
  state(SyncRouteState::connecting);
  waiting_=relayDial(target_,RelayRole::listen,room_,std::chrono::steady_clock::now()+std::chrono::seconds(2),stop_);
  if(!waiting_)state(SyncRouteState::unavailable);
  return waiting_.has_value();
 }
public:
 WindowsRelaySyncConnection(RelayTarget target,std::string room,PCCERT_CONTEXT cert,std::string pin,std::shared_ptr<const std::atomic_bool> stop,std::function<bool()> gate,SyncServiceControl* control=nullptr)
 :target_(std::move(target)),room_(std::move(room)),control_(control),certificate_(cert),pin_(std::move(pin)),stop_(std::move(stop)),gate_(std::move(gate)){}
 SyncFault listenerFault()const noexcept override{return SyncFault::transport;}
 bool lostListener()const noexcept override{return broken_;}
 void resetListener()noexcept override{waiting_.reset();broken_=false;}
 std::optional<std::uint16_t> ensureListener(const RuntimeEndpoint&)override{
  if(!gate_())return {};
  if(!waiting_&&!dialWaiting())return {};
  return target_.port;
 }
 std::unique_ptr<AuthenticatedChannelPort> accept(Deadline end)override{
  if(!gate_())return {};
  if(!waiting_&&!dialWaiting()){broken_=true;return {};}
  const auto result=relayAwait(*waiting_,end);waitState(result);
  if(result==RelayWait::pending)return {};
  if(result!=RelayWait::paired){waiting_.reset();broken_=true;return {};}
  auto joined=std::move(waiting_);waiting_.reset();
  return wrap(std::move(joined),true);
 }
 std::unique_ptr<AuthenticatedChannelPort> connect(const RuntimeEndpoint&,Deadline end)override{
  if(!gate_())return {};
  if(!refresh())return {};
  state(SyncRouteState::connecting);
  auto socket=relayDial(target_,RelayRole::connect,room_,end,stop_);
  if(!socket){state(SyncRouteState::unavailable);return {};}
  const auto result=relayAwait(*socket,end);waitState(result);
  if(result!=RelayWait::paired)return {};
  return wrap(std::move(socket),false);
 }
};
}
