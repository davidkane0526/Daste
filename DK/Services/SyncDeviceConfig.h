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
// A saved peer whose endpoint is the user's relay server. The actual host,
// port and access key are the current relay settings, supplied at start.
inline constexpr const wchar_t* relayEndpointName=L"relay";
inline bool relayEndpoint(std::wstring_view address)noexcept{return address==relayEndpointName;}
// Relay host: a lowercase DNS name or a numeric IPv4 address that is not a
// wildcard, multicast or broadcast address. Kept short for the invitation.
inline bool relayHostValid(std::wstring_view s)noexcept{
 if(s.empty()||s.size()>100||s.front()==L'.'||s.back()==L'.'||s.front()==L'-'||relayEndpoint(s))return false;
 bool digitsAndDots=true;std::size_t label=0;
 for(auto c:s){
  if(c==L'.'){if(!label)return false;label=0;continue;}
  if(!((c>=L'a'&&c<=L'z')||(c>=L'0'&&c<=L'9')||c==L'-'))return false;
  if(++label>63)return false;
  if(!(c>=L'0'&&c<=L'9'))digitsAndDots=false;
 }
 if(!digitsAndDots)return s.find(L'.')!=s.npos;
 unsigned octets[4]{};std::wstring_view v=s;
 for(unsigned i=0;i<4;++i){
  auto p=v.find(L'.');auto part=v.substr(0,p);
  if(part.empty()||part.size()>3||(part.size()>1&&part.front()==L'0')||(i==3)!=(p==v.npos))return false;
  for(auto c:part)octets[i]=octets[i]*10+unsigned(c-L'0');
  if(octets[i]>255)return false;
  if(p!=v.npos)v.remove_prefix(p+1);
 }
 return octets[0]!=0&&octets[0]<224;
}
inline const SyncServiceRequest* rememberedPeer(const std::vector<SyncServiceRequest>& entries,const core::DeviceIdentity& local,const core::DeviceIdentity& peer,std::wstring_view history){
 for(const auto& r:entries)if(r.local==local&&r.peer==peer&&r.historyDatabasePath==history)return &r;
 return nullptr;
}
}
