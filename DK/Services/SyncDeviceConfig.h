#pragma once
#include "StartupSyncConfig.h"
namespace dk::sync {
// Public certificate identity, not a secret, credential or trust grant.
inline std::wstring pairingCode(const core::DeviceIdentity& identity){
 if(!core::validIdentity(identity))return {};
 return L"DASTE1:"+startupWide(identity.id)+L":"+startupWide(identity.pin);
}
inline std::optional<core::DeviceIdentity> parsePairingCode(std::wstring_view code){
 if(code.substr(0,7)!=L"DASTE1:")return {};
 code.remove_prefix(7);const auto i=code.find(L':');if(i==code.npos)return {};
 core::DeviceIdentity d{startupAscii(code.substr(0,i)),startupAscii(code.substr(i+1))};
 for(auto& c:d.pin)if(c>='A'&&c<='F')c=static_cast<char>(c-'A'+'a');
 if(!core::validIdentity(d))return {};
 return d;
}
// Strict canonical private LAN, loopback and Tailscale (RFC6598) IPv4 parser.
inline bool privateIpv4(std::wstring_view s)noexcept{
 unsigned octets[4]{};
 for(unsigned i=0;i<4;++i){
  auto p=s.find(L'.');auto part=s.substr(0,p);
  if(part.empty()||part.size()>3||(part.size()>1&&part.front()==L'0')||(i==3)!=(p==s.npos))return false;
  for(auto c:part){if(c<L'0'||c>L'9')return false;octets[i]=octets[i]*10+unsigned(c-L'0');}
  if(octets[i]>255)return false;
  if(p!=s.npos)s.remove_prefix(p+1);
 }
 return octets[0]==10||octets[0]==127||(octets[0]==100&&octets[1]>=64&&octets[1]<=127)||(octets[0]==172&&octets[1]>=16&&octets[1]<=31)||(octets[0]==192&&octets[1]==168);
}
inline const SyncServiceRequest* rememberedPeer(const std::vector<SyncServiceRequest>& entries,const core::DeviceIdentity& local,const core::DeviceIdentity& peer,std::wstring_view history){
 for(const auto& r:entries)if(r.local==local&&r.peer==peer&&r.historyDatabasePath==history)return &r;
 return nullptr;
}
}
