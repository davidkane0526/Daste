#pragma once
#include "WindowsTcp.h"
#include "SchannelHandshake.h"
#include "SecureChannel.h"
#include "TextStream.h"
#include "../Core/PairingSession.h"
namespace dk::sync::win {
// Experimental single-worker, mutually pinned session. No listener or database ownership.
// Gate must check current trusted peer, exact certificate pin and local opt-in; never a wire flag.
class WindowsTextSession {
 using Channel=SecureChannel<TcpSocket,SchannelHandshake>;
 core::DeviceIdentity local_,peer_;
 bool identityValid_;
 Channel channel_;
 wire::TextStream stream_;
 wire::Bytes pending_;
 bool identity(const wire::Message& m,bool outbound)const{
  if(m.kind==wire::Kind::Create)return m.origin==(outbound?local_.id:peer_.id);
  if(m.kind==wire::Kind::Ack)return m.origin==(outbound?peer_.id:local_.id);
  return false;
 }
public:
 using Deadline=Channel::Deadline;
 using TrustGate=std::function<bool(const core::DeviceIdentity&)>;
 WindowsTextSession(TcpSocket socket,bool server,PCCERT_CONTEXT cert,core::DeviceIdentity local,core::DeviceIdentity peer,TrustGate gate)
 :local_(std::move(local)),peer_(std::move(peer)),
  identityValid_(core::validIdentity(local_)&&core::validIdentity(peer_)&&local_.id!=peer_.id&&local_.pin!=peer_.pin&&certificatePin(cert)==std::optional<std::string>(local_.pin)),
  channel_(std::move(socket),std::make_unique<SchannelHandshake>(server,cert,peer_.pin),server,
    [this,gate=std::move(gate)]{return identityValid_&&gate&&gate(peer_);}){}
 WindowsTextSession(const WindowsTextSession&)=delete;
 WindowsTextSession& operator=(const WindowsTextSession&)=delete;
 void close()noexcept{channel_.close();if(!pending_.empty())SecureZeroMemory(pending_.data(),pending_.size());pending_.clear();stream_=wire::TextStream{};}
 ~WindowsTextSession(){close();}
 const core::DeviceIdentity& localIdentity()const noexcept{return local_;}
 const core::DeviceIdentity& peerIdentity()const noexcept{return peer_;}
 bool ready(){return identityValid_&&channel_.ready();}
 bool start(Deadline deadline){if(!identityValid_){close();return false;}return channel_.start(deadline);}
 bool send(const wire::Message& msg,Deadline deadline){
  try{
   if(!channel_.authorized()||!identity(msg,true)){close();return false;}
   auto b=wire::encode(msg);if(!b){close();return false;}
   struct Wipe{wire::Bytes& b;~Wipe(){if(!b.empty())SecureZeroMemory(b.data(),b.size());}} wipe{*b};
   if(channel_.send(*b,deadline))return true;
  }catch(...){}close();return false;
 }
 std::optional<wire::Message> receive(Deadline deadline){
  try{
   while(std::chrono::steady_clock::now()<deadline&&channel_.authorized()){
    if(pending_.empty()){auto b=channel_.receive(deadline);if(!b)break;pending_=std::move(*b);}
    auto result=stream_.feed(pending_);
    if(result.consumed>pending_.size()||!result.consumed||result.state==wire::TextStream::State::Failed)break;
    SecureZeroMemory(pending_.data(),result.consumed);
    pending_.erase(pending_.begin(),pending_.begin()+result.consumed);
    if(result.message){
     if(!identity(*result.message,false)||!channel_.authorized())break;
     return std::move(result.message);
    }
   }
  }catch(...){}close();return {};
 }
};
}
