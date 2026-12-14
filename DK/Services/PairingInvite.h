#pragma once
#include "SyncDeviceConfig.h"
#include <chrono>
#include <array>
#include <optional>
namespace dk::sync {
// Public endpoint and certificate pin plus a SECRET one-use 256-bit bearer.
// The inviter must keep Daste running; no secret is written to a profile.
inline constexpr std::int64_t inviteLifetime=7*24*60*60;
inline std::int64_t inviteNow() noexcept {
 return std::chrono::duration_cast<std::chrono::seconds>(
  std::chrono::system_clock::now().time_since_epoch()).count();
}
struct PairingInvite {
 core::DeviceIdentity inviter;
 std::wstring address;
 std::uint16_t port=0;
 std::int64_t expires=0;
 std::string secret;
 bool images=false;
 bool richText=false;
 // Through the user's relay server: address/port are the relay host and port,
 // relayKey its access key. Both devices dial out; no local listener.
 bool relay=false;
 std::string relayKey;
};
// The pairing listener is distinct from the persistent sync port. This
// avoids same-port TIME_WAIT and keeps invitation traffic out of sync.
inline std::uint16_t invitePort(const PairingInvite& i)noexcept{return i.relay?i.port:i.port<65535?static_cast<std::uint16_t>(i.port+1):0;}
// Allocate a pair of adjacent ports. Reserve both for every remembered
// listener (including paused peers), so a new invite cannot steal its endpoint.
inline std::uint16_t nextInvitationPort(unsigned preferred,const std::vector<SyncServiceRequest>& existing)noexcept{
 if(preferred<1||preferred>65534)return 0;
 for(unsigned offset=0;offset<65534;++offset){
  const unsigned p=1+(preferred-1+offset)%65534;bool conflict=false;
  for(const auto& r:existing)if(r.role==PeerConnectionRole::listen){
   // A direct backup path listens too (SyncServiceRequest::backupPort).
   for(const unsigned used:{unsigned(r.port),r.backupAddress.empty()||r.backupAddress==L"relay"?0u:unsigned(r.backupPort)}){
    if(used&&p<=used+1&&used<=p+1){conflict=true;break;}
   }
   if(conflict)break;
  }
  if(!conflict)return static_cast<std::uint16_t>(p);
 }
 return 0;
}
inline bool inviteValid(const PairingInvite& i,std::int64_t now) noexcept{
 const bool endpoint=i.relay?relayHostValid(i.address)&&core::validPin(i.relayKey)&&i.relayKey!=i.secret&&i.relayKey!=i.inviter.pin:
  privateIpv4(i.address)&&i.relayKey.empty();
 return (!i.richText||i.images)&&core::validIdentity(i.inviter)&&endpoint&&i.port&&invitePort(i)&&
  core::validPin(i.secret)&&i.secret!=i.inviter.pin&&now>0&&i.expires>now&&
  i.expires-now<=inviteLifetime;
}
inline std::wstring encodeInvite(const PairingInvite& i,std::int64_t now){
 if(!inviteValid(i,now))return {};
 auto code=std::wstring(i.relay?L"DASTE3|":L"DASTE2|")+i.address+L"|"+std::to_wstring(i.port)+L"|"+std::to_wstring(i.expires)+
  L"|"+startupWide(i.inviter.id)+L"|"+startupWide(i.inviter.pin)+L"|"+startupWide(i.secret)+L"|"+(i.richText?L"2":i.images?L"1":L"0");
 if(i.relay)code+=L"|"+startupWide(i.relayKey);
 return code;
}
inline std::optional<PairingInvite> decodeInvite(std::wstring_view code,std::int64_t now){
 if(code.size()>512)return {};
 const bool relay=code.substr(0,7)==L"DASTE3|";
 std::array<std::wstring_view,9> f{};
 const std::size_t count=relay?9:8;
 for(std::size_t n=0;n<count;++n){
  const auto p=code.find(L'|');
  if((n+1==count)!=(p==code.npos))return {};
  f[n]=code.substr(0,p);if(p!=code.npos)code.remove_prefix(p+1);
 }
 if(f[0]!=(relay?L"DASTE3":L"DASTE2")||f[2].empty()||f[2].size()>5||f[3].empty()||f[3].size()>12||(f[7]!=L"0"&&f[7]!=L"1"&&f[7]!=L"2"))return {};
 std::uint32_t port=0;std::int64_t expiry=0;
 for(auto c:f[2]){if(c<L'0'||c>L'9')return {};port=port*10+static_cast<unsigned>(c-L'0');}
 for(auto c:f[3]){if(c<L'0'||c>L'9')return {};expiry=expiry*10+static_cast<unsigned>(c-L'0');}
 if(!port||port>65535)return {};
 PairingInvite i{{startupAscii(f[4]),startupAscii(f[5])},std::wstring(f[1]),static_cast<std::uint16_t>(port),expiry,startupAscii(f[6]),f[7]!=L"0",f[7]==L"2",relay,relay?startupAscii(f[8]):std::string()};
 if(!inviteValid(i,now))return {};
 return i;
}
// Fixed-size comparison; no prefix-based early exit for well-formed secrets.
inline bool inviteSecretMatches(std::string_view a,std::string_view b)noexcept{
 if(a.size()!=64||b.size()!=64)return false;
 unsigned diff=0;for(std::size_t n=0;n<64;++n)diff|=static_cast<unsigned char>(a[n])^static_cast<unsigned char>(b[n]);return diff==0;
}
enum class InvitePhase { idle, starting, listening, connecting, paired, expired, cancelled, failed, denied };
struct InviteControl {
 std::atomic<SyncFault> fault{SyncFault::none};
 std::atomic_bool stop{false};
 std::atomic<InvitePhase> phase{InvitePhase::idle};
 std::atomic<std::uint16_t> boundPort{0};
 void cancel()noexcept{stop.store(true);}
};
struct InviteRequest {
 std::wstring historyDatabasePath,sidecarDatabasePath;
 core::DeviceIdentity local;
 PairingInvite invitation;
 bool listen=false,confirmed=false;
};
struct InviteResult {InvitePhase phase=InvitePhase::failed;core::DeviceIdentity peer;};
std::optional<std::string> randomInviteSecret();
std::wstring suggestedSyncAddress();
InviteResult runPairingInvite(const InviteRequest&,const std::shared_ptr<InviteControl>&)noexcept;
}
