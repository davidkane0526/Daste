#pragma once
#include "WindowsTcp.h"
#include "SchannelHandshake.h"
#include "SecureChannel.h"
#include "TextStream.h"
namespace dk::sync::win {
// Experimental single-worker, mutually pinned session. No listener or database ownership.
// Gate must check current trusted peer, exact certificate pin and local opt-in; never a wire flag.
class WindowsTextSession {
 using Channel=SecureChannel<TcpSocket,SchannelHandshake>;
 Channel channel_;
 std::string local_,peer_;
 wire::TextStream stream_;
 wire::Bytes pending_;
 bool identity(const wire::Message& m,bool outbound)const{
  if(m.kind==wire::Kind::Create)return m.origin==(outbound?local_:peer_);
  if(m.kind==wire::Kind::Ack)return m.origin==(outbound?peer_:local_);
  return false;
 }
public:
 using Deadline=Channel::Deadline;
 WindowsTextSession(TcpSocket socket,bool server,PCCERT_CONTEXT cert,std::string pin,std::string local,std::string peer,std::function<bool()> gate)
 :channel_(std::move(socket),std::make_unique<SchannelHandshake>(server,cert,std::move(pin)),server,std::move(gate)),local_(std::move(local)),peer_(std::move(peer)){}
 void close()noexcept{channel_.close();if(!pending_.empty())SecureZeroMemory(pending_.data(),pending_.size());pending_.clear();stream_=wire::TextStream{};}
 ~WindowsTextSession(){close();}
 bool start(Deadline deadline){if(!wire::id(local_)||!wire::id(peer_)||local_==peer_){close();return false;}return channel_.start(deadline);}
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
