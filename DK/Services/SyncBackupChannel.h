#pragma once
#include "SyncDeviceConfig.h"
#include <optional>
#include <utility>
#include <vector>

namespace dk::sync {
// A second saved path to a paired device. It lives in its own profile record,
// so the startup and remembered-device records keep their exact format and an
// older Daste reads them unchanged (it simply ignores this record).
// address is the relay endpoint name (port 0: the current relay settings), or
// a private IPv4 and port with the same meaning as the main address: this
// computer's own address when it listens, the other computer's when it
// connects. The two paths of one device are always of different kinds.
struct BackupChannel{core::DeviceIdentity peer;std::wstring address;std::uint16_t port=0;};
inline constexpr const wchar_t* backupChannelsKey=L"DasteSyncBackupChannelsV1";
inline bool backupChannelValid(const BackupChannel& b){
 if(!core::validIdentity(b.peer))return false;
 return relayEndpoint(b.address)?b.port==0:privateIpv4(b.address)&&b.port!=0;
}
inline bool backupFits(const SyncServiceRequest& r,std::wstring_view address)noexcept{
 return !address.empty()&&relayEndpoint(r.address)!=relayEndpoint(address);
}
inline std::wstring encodeBackupChannels(const std::vector<BackupChannel>& entries){
 if(entries.empty()||entries.size()>8)return {};
 std::wstring out=L"B1";
 for(std::size_t i=0;i<entries.size();++i){
  const auto& b=entries[i];
  if(!backupChannelValid(b))return {};
  for(std::size_t j=0;j<i;++j)if(entries[j].peer.id==b.peer.id||entries[j].peer.pin==b.peer.pin)return {};
  out+=L"|"+startupWide(b.peer.id)+L"|"+startupWide(b.peer.pin)+L"|"+b.address+L"|"+std::to_wstring(b.port);
 }
 return out;
}
// Strict: any malformed entry discards the whole record (no partial trust).
inline std::vector<BackupChannel> decodeBackupChannels(std::wstring_view s){
 if(s.empty()||s.size()>4096)return {};
 std::vector<std::wstring_view> f;
 for(;;){const auto p=s.find(L'|');f.push_back(s.substr(0,p));if(p==s.npos)break;s.remove_prefix(p+1);if(f.size()>33)return {};}
 if(f[0]!=L"B1"||f.size()<5||(f.size()-1)%4)return {};
 std::vector<BackupChannel> out;
 for(std::size_t i=1;i<f.size();i+=4){
  BackupChannel b{{startupAscii(f[i]),startupAscii(f[i+1])},std::wstring(f[i+2]),0};
  const auto port=f[i+3];unsigned n=0;
  if(port.empty()||port.size()>5||(port.size()>1&&port.front()==L'0'))return {};
  for(auto c:port){if(c<L'0'||c>L'9')return {};n=n*10+unsigned(c-L'0');}
  if(n>65535)return {};
  b.port=static_cast<std::uint16_t>(n);
  if(!backupChannelValid(b))return {};
  for(const auto& x:out)if(x.peer.id==b.peer.id||x.peer.pin==b.peer.pin)return {};
  out.push_back(std::move(b));
 }
 return out;
}
inline const BackupChannel* backupFor(const std::vector<BackupChannel>& entries,const core::DeviceIdentity& peer){
 for(const auto& b:entries)if(b.peer==peer)return &b;
 return nullptr;
}
// Attach a saved backup path to a request if it fits that request's main path.
inline void applyBackup(SyncServiceRequest& r,const BackupChannel* b){
 r.backupAddress.clear();r.backupPort=0;
 if(b&&b->peer==r.peer&&backupFits(r,b->address)){r.backupAddress=b->address;r.backupPort=b->port;}
}
// "100.64.1.2:51820" typed by the user for the other computer's direct path.
inline std::optional<std::pair<std::wstring,std::uint16_t>> parseDirectEndpoint(std::wstring_view s){
 while(!s.empty()&&s.front()==L' ')s.remove_prefix(1);
 while(!s.empty()&&s.back()==L' ')s.remove_suffix(1);
 const auto colon=s.rfind(L':');if(colon==s.npos)return std::nullopt;
 const auto address=s.substr(0,colon),port=s.substr(colon+1);
 if(!privateIpv4(address)||port.empty()||port.size()>5)return std::nullopt;
 unsigned n=0;for(auto c:port){if(c<L'0'||c>L'9')return std::nullopt;n=n*10+unsigned(c-L'0');}
 if(!n||n>65535)return std::nullopt;
 return std::pair{std::wstring(address),static_cast<std::uint16_t>(n)};
}
// Every direct address and port this request listens on (main and backup).
inline std::vector<std::pair<std::wstring,std::uint16_t>> directListeners(const SyncServiceRequest& r){
 std::vector<std::pair<std::wstring,std::uint16_t>> out;
 if(r.role!=PeerConnectionRole::listen)return out;
 if(!relayEndpoint(r.address)&&r.port)out.emplace_back(r.address,r.port);
 if(!r.backupAddress.empty()&&!relayEndpoint(r.backupAddress)&&r.backupPort)out.emplace_back(r.backupAddress,r.backupPort);
 return out;
}
inline bool sharesDirectListener(const SyncServiceRequest& a,const SyncServiceRequest& b){
 for(const auto& x:directListeners(a))for(const auto& y:directListeners(b))if(x==y)return true;
 return false;
}
}
