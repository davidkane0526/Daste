#pragma once
#include "SyncServiceContract.h"
#include <vector>

namespace dk::sync {
// Strict single-line profile record. It is local configuration, not a trust
// grant: workers verify exact current identities, certificate and prior
// physical history binding before restoring any network or capture service.
inline std::wstring startupWide(const std::string& s){return {s.begin(),s.end()};}
inline std::string startupAscii(std::wstring_view s){
 std::string out;for(auto c:s){if(c<32||c>126)return {};out.push_back(static_cast<char>(c));}return out;
}
inline bool startupField(std::wstring_view s,std::size_t limit,bool empty=false){
 if((s.empty()&&!empty)||s.size()>limit)return false;
 for(auto c:s)if(c<32||c==L'|')return false;
 return true;
}
inline bool startupValid(const SyncServiceRequest& r){
 const bool native=r.historyBackend==HistoryBackendKind::native;
 if(native?r.sidecarDatabasePath!=r.historyDatabasePath+L".sync.db":(r.historyBackend!=HistoryBackendKind::ditto||!r.sidecarDatabasePath.empty()))return false;
 return r.explicitlyConfirmed&&r.queueNewNotepadText&&r.automaticTextTransfer&&
        startupField(r.historyDatabasePath,1024)&&startupField(r.address,15)&&r.port&&
        (r.role==PeerConnectionRole::connect||r.role==PeerConnectionRole::listen)&&
        core::validIdentity(r.local)&&core::validIdentity(r.peer)&&r.local.id!=r.peer.id&&r.local.pin!=r.peer.pin&&autoPolicyValid(r.capturePolicy);
}
inline std::wstring encodeStartupSync(const std::vector<SyncServiceRequest>& requests){
 if(requests.empty()||requests.size()>8)return {};
 const auto backend=requests.front().historyBackend;
 std::wstring result=backend==HistoryBackendKind::native?L"2":L"1";
 for(const auto& r:requests){
  if(!startupValid(r)||r.historyBackend!=backend)return {};
  for(const auto& field:std::vector<std::wstring>{r.historyDatabasePath,r.address,std::to_wstring(r.port),r.role==PeerConnectionRole::listen?L"L":L"C",startupWide(r.local.id),startupWide(r.local.pin),startupWide(r.peer.id),startupWide(r.peer.pin),r.capturePolicy.allowed,r.capturePolicy.excluded,r.capturePolicy.richText?L"2":r.capturePolicy.images?L"1":L"0"})result+=L"|"+field;
 }
 return result;
}
inline std::vector<SyncServiceRequest> decodeStartupSync(std::wstring_view s,bool allowPortReuse=false,HistoryBackendKind backend=HistoryBackendKind::ditto){
 if(s.empty()||s.size()>16384)return {};
 std::vector<std::wstring_view> fields;
 for(;;){const auto p=s.find(L'|');fields.push_back(s.substr(0,p));if(p==s.npos)break;s.remove_prefix(p+1);if(fields.size()>89)return {};}
 if(fields.empty()||fields[0]!=(backend==HistoryBackendKind::native?L"2":L"1")||(fields.size()-1)%11||fields.size()<12)return {};
 std::vector<SyncServiceRequest> out;
 for(std::size_t i=1;i<fields.size();i+=11){
  SyncServiceRequest r;
  r.historyDatabasePath=fields[i];r.address=fields[i+1];r.historyBackend=backend;
  if(backend==HistoryBackendKind::native)r.sidecarDatabasePath=r.historyDatabasePath+L".sync.db";
  auto port=fields[i+2];unsigned n=0;if(port.empty()||port.size()>5)return {};
  for(auto c:port){if(c<L'0'||c>L'9')return {};n=n*10+static_cast<unsigned>(c-L'0');}
  if(!n||n>65535)return {};r.port=static_cast<std::uint16_t>(n);
  if(fields[i+3]==L"L")r.role=PeerConnectionRole::listen;
  else if(fields[i+3]==L"C")r.role=PeerConnectionRole::connect;else return {};
  r.local={startupAscii(fields[i+4]),startupAscii(fields[i+5])};r.peer={startupAscii(fields[i+6]),startupAscii(fields[i+7])};
  r.capturePolicy.allowed=fields[i+8];r.capturePolicy.excluded=fields[i+9];
  if(fields[i+10]!=L"0"&&fields[i+10]!=L"1"&&fields[i+10]!=L"2")return {};
  r.capturePolicy.images=fields[i+10]!=L"0";r.capturePolicy.richText=fields[i+10]==L"2";
  r.explicitlyConfirmed=r.queueNewNotepadText=r.automaticTextTransfer=r.startupRestore=true;
  if(!startupValid(r))return {};
  for(const auto& x:out){
   if(x.local!=r.local||x.historyDatabasePath!=r.historyDatabasePath||x.peer.id==r.peer.id||x.peer.pin==r.peer.pin||
     (!allowPortReuse&&x.role==PeerConnectionRole::listen&&r.role==PeerConnectionRole::listen&&x.address==r.address&&x.port==r.port&&r.address!=L"relay"))return {};
  }
  out.push_back(std::move(r));
 }
 return out;
}
}
