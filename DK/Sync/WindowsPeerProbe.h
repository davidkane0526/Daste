#pragma once
#include "WindowsTcp.h"
#include "SchannelHandshake.h"
#include "SecureChannel.h"
#include "../Core/DeviceIdentity.h"
#include <functional>
#include <string_view>

namespace dk::sync::win {
// One-shot, worker-owned connectivity probe. Uses a distinct protocol, never
// the clipboard wire codec. A successful result is not a persistent online state.
// The caller must choose an exact already trusted peer and provide a live gate.
enum class PeerProbeResult { denied, failed, authenticated };
using PeerProbeGate=std::function<bool(const core::DeviceIdentity&)>;
inline PeerProbeResult probePeer(TcpSocket socket,bool server,PCCERT_CONTEXT cert,
    const core::DeviceIdentity& local,const core::DeviceIdentity& peer,
    PeerProbeGate gate,TcpSocket::Deadline deadline) {
 try {
  if(!core::validIdentity(local)||!core::validIdentity(peer)||local.id==peer.id||
     local.pin==peer.pin||certificatePin(cert)!=std::optional<std::string>(local.pin)||
     !gate||!gate(peer))return PeerProbeResult::denied;
  const auto end=(std::min)(deadline,std::chrono::steady_clock::now()+std::chrono::seconds(15));
  SecureChannel<TcpSocket,SchannelHandshake> channel(std::move(socket),
      std::make_unique<SchannelHandshake>(server,cert,peer.pin),server,[&]{return gate(peer);});
  if(!channel.start(end))return PeerProbeResult::failed;
  // Each message includes both identities in role order, bound to the pinned
  // certificate handshake. No untrusted ID is used for trust lookup.
  const auto& initiator=server?peer:local;
  const auto& responder=server?local:peer;
  const std::string context="DASTE-PROBE/1 "+initiator.id+" "+responder.id;
  const auto hello=context+" HELLO",reply=context+" REPLY",ack=context+" ACK";
  auto send=[&](const std::string& s){
   return channel.send(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(s.data()),s.size()),end);
  };
  auto receive=[&](const std::string& expected){
   std::size_t offset=0;
   while(offset<expected.size()){
    auto part=channel.receive(end);
    if(!part||part->empty()||part->size()>expected.size()-offset)return false;
    for(auto byte:*part)if(byte!=static_cast<std::uint8_t>(expected[offset++]))return false;
   }
   return true;
  };
  const bool success=server?(receive(hello)&&send(reply)&&receive(ack)):
                            (send(hello)&&receive(reply)&&send(ack));
  if(!success||!channel.ready())return PeerProbeResult::failed;
  return PeerProbeResult::authenticated;
 }catch(...){return PeerProbeResult::failed;}
}
}
