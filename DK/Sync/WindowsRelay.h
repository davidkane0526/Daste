#pragma once
#ifndef _WIN32
#error Windows-only relay client
#endif
#include "WindowsTcp.h"
#include "WindowsIdentity.h"
#include "../Core/DeviceIdentity.h"
#include <array>
#include <atomic>
#include <memory>
#include <bcrypt.h>
#include <string>
#include <string_view>
#pragma comment(lib,"bcrypt.lib")
namespace dk::sync::win {
// Client for the user's own relay server (server/relay/daste_relay.py).
// The relay only joins two outbound TCP connections. Daste's mutually pinned
// TLS runs end to end inside the joined stream, so the relay never sees
// clipboard plaintext and cannot stand in for either device. The access key
// only decides who may use the relay; it is proven by HMAC, never sent.
enum class RelayRole { listen, connect };
enum class RelayWait { paired, pending, failed, denied, noPeer };
struct RelayTarget { std::wstring host; std::uint16_t port=0; std::string key; };

inline std::optional<std::string> relayDigest(std::string_view key,std::string_view data){
 BCRYPT_ALG_HANDLE alg=nullptr;
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,key.empty()?0:BCRYPT_ALG_HANDLE_HMAC_FLAG)<0)return {};
 struct Close{BCRYPT_ALG_HANDLE a;~Close(){BCryptCloseAlgorithmProvider(a,0);}} close{alg};
 std::array<std::uint8_t,32> out{};
 const auto status=BCryptHash(alg,key.empty()?nullptr:reinterpret_cast<PUCHAR>(const_cast<char*>(key.data())),static_cast<ULONG>(key.size()),
  reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),static_cast<ULONG>(data.size()),out.data(),static_cast<ULONG>(out.size()));
 if(status<0)return {};
 return hex(out);
}
// Rooms are hashes, so the relay learns neither the invitation secret nor
// which certificate belongs to which device beyond this pairing.
inline std::optional<std::string> relaySyncRoom(const std::string& listenerPin,const std::string& connectorPin){
 return relayDigest({},"DASTE-RELAY-ROOM/1|sync|"+listenerPin+"|"+connectorPin);
}
inline std::optional<std::string> relayInviteRoom(const std::string& secret){
 return relayDigest({},"DASTE-RELAY-ROOM/1|invite|"+secret);
}
inline std::optional<std::string> relayMac(const std::string& key,const std::string& nonce,RelayRole role,const std::string& room){
 return relayDigest(key,"DASTE-RELAY/1|"+nonce+"|"+(role==RelayRole::listen?"L":"C")+"|"+room);
}
inline bool relaySendLine(TcpSocket& s,const std::string& line,TcpSocket::Deadline end){
 return s.sendAll(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(line.data()),line.size()),end);
}
inline std::optional<std::string> relayReadLine(TcpSocket& s,TcpSocket::Deadline end){
 std::string line;
 for(;;){
  std::uint8_t b=0;
  if(s.readByte(b,end)!=1){s.close();return {};}
  if(b=='\n')return line;
  if(b<32||b>126||line.size()>=128){s.close();return {};}
  line.push_back(static_cast<char>(b));
 }
}
// Connect and authenticate. Returns the socket waiting for its partner.
inline std::optional<TcpSocket> relayDial(const RelayTarget& t,RelayRole role,const std::string& room,
                                         TcpSocket::Deadline end,std::shared_ptr<const std::atomic_bool> stop={}){
 if(!core::validPin(t.key)||!core::validPin(room)||!t.port)return {};
 auto s=TcpSocket::connectHost(t.host,t.port,end,std::move(stop));
 if(!s)return {};
 s->keepAlive();
 if(!relaySendLine(*s,"DASTE-RELAY/1\n",end))return {};
 auto nonce=relayReadLine(*s,end);
 if(!nonce||nonce->size()!=70||nonce->rfind("NONCE ",0)!=0)return {};
 const auto value=nonce->substr(6);
 if(!core::validPin(value))return {};
 auto mac=relayMac(t.key,value,role,room);
 if(!mac||!relaySendLine(*s,std::string(role==RelayRole::listen?"L ":"C ")+room+" "+*mac+"\n",end))return {};
 return s;
}
// Wait for the relay to join the partner. Keepalive dots are skipped; no TLS
// byte is consumed because the preamble is read one byte at a time.
inline RelayWait relayAwait(TcpSocket& s,TcpSocket::Deadline end){
 std::string line;
 for(;;){
  std::uint8_t b=0;
  const int got=s.readByte(b,end);
  if(got==0){
   if(line.empty())return RelayWait::pending;
   // A partial PAIRED line never stays pending long; give it a moment.
   if(s.readByte(b,std::chrono::steady_clock::now()+std::chrono::seconds(5))!=1){s.close();return RelayWait::failed;}
  }else if(got<0)return RelayWait::failed;
  if(b=='.'&&line.empty())continue;
  if(b=='\n'){
   if(line=="PAIRED")return RelayWait::paired;
   s.close();
   if(line=="DENIED")return RelayWait::denied;
   if(line=="NO_PEER")return RelayWait::noPeer;
   return RelayWait::failed;
  }
  if(line.size()>=16){s.close();return RelayWait::failed;}
  line.push_back(static_cast<char>(b));
 }
}
}
