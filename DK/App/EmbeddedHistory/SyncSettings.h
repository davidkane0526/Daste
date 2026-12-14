// Part of EmbeddedHistory.h: secure sync settings, live sync, pairing and invitations.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
#include "../../UI/SyncStatusText.h"
namespace dk_native {
// Native setup and encrypted sync options.
bool syncReadOnly(int i){
 if(settingsPage==displayPage)return i<6;
 if(settingsPage==syncPage)return false;
 if(settingsPage==syncDevicesPage)return false;
 if(settingsPage==syncDetailsPage)return false;
 return false;
}
bool syncToggle(int i,bool& on){
 if(settingsPage==syncPage&&i==3){
  on=std::any_of(liveSync.workers().begin(),liveSync.workers().end(),[](const auto& w){
   using P=dk::sync::SyncServicePhase;
   const auto phase=w->phase();
   return w->request().automaticTextTransfer&&phase!=P::stopping&&phase!=P::stopped&&phase!=P::failed&&phase!=P::denied;
  });
  return true;
 }
 if(settingsPage==syncPage&&i==4){on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncReceiveToClipboard",0)!=0;return true;}
 if(settingsPage==syncDetailsPage){
  switch(i){
  case 1:return false;
  case 2:on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncNotifyOnReceive",0)!=0;return true;
  case 3:on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncAppendSender",1)!=0;return true;
  case 4:on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncErrorLog",0)!=0;return true;
  default:return false;
  }
 }
 return false;
}
std::uint16_t defaultSyncPort(){
 const auto raw=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeDefaultSyncPort",42620);
 return static_cast<std::uint16_t>(raw<1?42620:raw>65534?65534:raw);
}
std::wstring defaultSyncPortText(){return std::to_wstring(defaultSyncPort());}
std::wstring livePhaseText(dk::sync::SyncServicePhase phase){
 using S=dk::sync::SyncServicePhase;
 switch(phase){
 case S::starting:return tr(L"Preparing connection...");
 case S::listening:return tr(L"Listening");
 case S::connecting:return tr(L"Connecting...");
 case S::authenticating:return tr(L"Authenticating device...");
 case S::online:return tr(L"Online");
 case S::backoff:return tr(L"Reconnecting...");
 case S::stopping:return tr(L"Stopping background connection...");
 case S::stopped:return tr(L"Background connection stopped");
 case S::denied:return tr(L"Connection denied");
 case S::failed:return tr(L"Connection failed");
 default:return tr(L"Off");
 }
}
using SyncState=dk::sync::SyncState;
struct PeerObservation {
 dk::sync::SyncProgress progress;
 std::uint64_t sent=0,received=0,rejected=0;
 dk::sync::SyncIssue issue=dk::sync::SyncIssue::none;
 dk::sync::SyncFault fault=dk::sync::SyncFault::none;
};
std::unordered_map<std::string,PeerObservation> syncObservations;
std::unordered_map<std::string,SyncState> syncFailures;
SyncState lastSyncFailure=SyncState::off,lastSyncNotice=SyncState::off;
ULONGLONG lastNoticeTime=0;
std::int64_t manualReceiveBaseline=0;
void announceSync(SyncState code){
 if(code==SyncState::off)return;
 const auto now=GetTickCount64();
 if(code==lastSyncNotice&&now-lastNoticeTime<15000)return;
 lastSyncNotice=code;lastNoticeTime=now;
 const bool zh=dk::panel::PanelProfile::GetProfileLong(L"DasteLanguage",1)==1;
 const auto copy=dk::sync::syncCopy(code,zh);
 dk::panel::services().notifySyncStatus(copy.title,copy.help);
 if(panel&&IsWindow(panel)&&IsWindowVisible(panel)&&settingsOpen&&settingsPage==syncPage){
  status=copy.title;InvalidateRect(panel,nullptr,FALSE);
 }
}
void rememberSyncFailure(const std::string& peer,SyncState code){
 if(!peer.empty()){
  if(syncFailures.size()>=8&&!syncFailures.count(peer))syncFailures.clear();
  syncFailures[peer]=code;
 }
 lastSyncFailure=code;announceSync(code);
}
dk::sync::SyncSample liveSample(const dk::sync::SyncServiceOwner& w){
 const auto diagnostic=dk::sync::autoCaptureMailbox.diagnostic();
 const auto it=syncObservations.find(w.request().peer.id);
 const bool rejected=it!=syncObservations.end()&&diagnostic.rejected>it->second.rejected&&
  diagnostic.issue!=dk::sync::CaptureIssue::queued&&!w.sent()&&!w.received();
 return {w.phase(),w.fault(),w.issue(),w.sent(),w.received(),w.pending(),w.request().queueNewNotepadText,
  w.request().automaticTextTransfer,dk::panel::backend().captureControl().requested(),rejected};
}
std::wstring liveSyncStatus(){
 using namespace dk::sync;
 if(!liveSync.active()){
  if(lastSyncFailure!=SyncState::off)return syncCopy(lastSyncFailure,language!=0).title;
  return livePhaseText(liveSync.phase());
 }
 std::uint64_t pending=0;const auto& workers=liveSync.workers();
 auto state=syncState(liveSample(*workers.front()));
 for(const auto& w:workers){
  pending+=w->pending();
  if(w->phase()!=SyncServicePhase::online)state=syncState(liveSample(*w));
 }
 std::wstring label=syncCopy(state,language!=0).title;
 if(workers.size()>1)label+=L" · "+std::to_wstring(liveSync.online())+L"/"+std::to_wstring(workers.size());
 if(pending)label+=L" · "+std::wstring(tr(L"Pending"))+L" "+std::to_wstring(pending);
 return label;
}
std::wstring liveIssueText(dk::sync::SyncIssue issue){
 using I=dk::sync::SyncIssue;
 switch(issue){
 case I::sourceChanged:return tr(L"Source record changed or unavailable");
 case I::queueRejected:return tr(L"Queue rejected or full");
 case I::unsupportedFormat:return tr(L"Unsupported automatic format");
 case I::quarantined:return tr(L"Waiting for history commit");
 case I::storageError:return tr(L"Local storage error");
 case I::transport:return tr(L"Connection interrupted");
 default:return tr(L"None");
 }
}
std::wstring syncAdvice(SyncState code){
 const auto copy=dk::sync::syncCopy(code,language!=0);
 return std::wstring(copy.title)+L"\n"+copy.help;
}
std::wstring routeText(const dk::sync::SyncServiceRequest&,dk::sync::SyncChannelKind,bool);
std::wstring liveSyncDetails(){
 std::wstring result;
 if(!liveSync.active()&&lastSyncFailure==SyncState::off)
  result=syncAdvice(liveSync.phase()==dk::sync::SyncServicePhase::stopped?SyncState::stopped:SyncState::off)+L"\n\n";
 if(lastSyncFailure!=SyncState::off)result+=syncAdvice(lastSyncFailure)+L"\n\n";
 for(const auto& w:liveSync.workers()){
  const auto& r=w->request();
  result+=wide(r.peer.id)+L"\n"+routeText(r,w->channel(),w->phase()==dk::sync::SyncServicePhase::online)+L"\n"+livePhaseText(w->phase())+
   L" · "+tr(L"Pending")+L" "+std::to_wstring(w->pending())+L" · "+tr(L"Sent")+L" "+std::to_wstring(w->sent())+
   L" · "+tr(L"Received")+L" "+std::to_wstring(w->received())+L"\n"+tr(L"Skipped")+L" "+std::to_wstring(w->skipped())+
   L" · "+liveIssueText(w->issue())+L"\n"+syncAdvice(dk::sync::syncState(liveSample(*w)))+L"\n\n";
 }
 result+=language?L"本机剪贴板监听：":L"Local clipboard listener: ";
 result+=!nativeCaptureActive()?(language?L"未就绪":L"unavailable"):dk::panel::backend().captureControl().requested()?
  (language?L"运行中":L"running"):(language?L"记录已暂停":L"capture paused");
 return result+L"\n";
}
std::vector<dk::sync::SyncServiceRequest> loadStartupSync(){
 if(!persistSyncProfile())return {};
 const auto value=dk::panel::PanelProfile::GetProfileString(L"DasteNativeSyncStartupV2",L"");
 return dk::sync::decodeStartupSync(std::wstring_view(value.c_str(),value.size()),false,dk::sync::HistoryBackendKind::native);
}
bool saveSyncEntries(const wchar_t* key,const std::vector<dk::sync::SyncServiceRequest>& entries,bool remembered){
 if(!persistSyncProfile())return entries.empty();
 const auto value=dk::sync::encodeStartupSync(entries);
 // A successful write must also be readable on the next start.
 const bool valid=entries.empty()||dk::sync::decodeStartupSync(value,remembered,dk::sync::HistoryBackendKind::native).size()==entries.size();
 if(valid&&dk::panel::PanelProfile::SetProfileString(key,value))return true;
 announceSync(SyncState::saveFailed);return false;
}
bool saveStartupSync(const std::vector<dk::sync::SyncServiceRequest>& entries){
 return saveSyncEntries(L"DasteNativeSyncStartupV2",entries,false);
}
bool clearStartupSync(){return saveStartupSync({});}
std::vector<dk::sync::SyncServiceRequest> rememberedSync(){
 if(!persistSyncProfile())return {};
 const auto value=dk::panel::PanelProfile::GetProfileString(L"DasteNativeSyncRememberedV2",L"");
 return dk::sync::decodeStartupSync(std::wstring_view(value.c_str(),value.size()),true,dk::sync::HistoryBackendKind::native);
}
bool saveRememberedSync(const std::vector<dk::sync::SyncServiceRequest>& entries){
 return saveSyncEntries(L"DasteNativeSyncRememberedV2",entries,true);
}
std::vector<dk::sync::SyncServiceRequest> pendingSyncRestarts;
 void forgetStartupPeer(const dk::core::DeviceIdentity& peer){
 auto entries=loadStartupSync();
 entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& r){return r.peer==peer;}),entries.end());
 saveStartupSync(entries);
}
bool saveBackup(const dk::core::DeviceIdentity& peer,const std::optional<dk::sync::BackupChannel>& backup);
void forgetRememberedPeer(const dk::core::DeviceIdentity& peer){
 saveBackup(peer,std::nullopt);
 auto entries=rememberedSync();entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& r){return r.peer==peer;}),entries.end());saveRememberedSync(entries);
 pendingSyncRestarts.erase(std::remove_if(pendingSyncRestarts.begin(),pendingSyncRestarts.end(),[&](const auto& r){return r.peer==peer;}),pendingSyncRestarts.end());
}
// The user's relay server. Saved peers reached through it store only the
// "relay" endpoint name; the current host, port and key are filled in at start.
struct RelaySettings{std::wstring host;std::uint16_t port=0;std::string key;};
std::optional<RelaySettings> savedRelay(){
 const auto host=dk::panel::PanelProfile::GetProfileString(L"DasteSyncRelayHost",L"");
 const auto port=dk::panel::PanelProfile::GetProfileLong(L"DasteSyncRelayPort",0);
 const auto key=dk::panel::PanelProfile::GetProfileString(L"DasteSyncRelayKey",L"");
 RelaySettings r{std::wstring(host.c_str(),host.size()),static_cast<std::uint16_t>(port>0&&port<=65535?port:0),{}};
 for(wchar_t c:std::wstring(key.c_str(),key.size())){if(c>0x7f)return std::nullopt;r.key.push_back(static_cast<char>(c));}
 if(!dk::sync::relayHostValid(r.host)||!r.port||!dk::core::validPin(r.key))return std::nullopt;
 return r;
}
bool saveRelay(const RelaySettings& r){
 if(!dk::sync::relayHostValid(r.host)||!r.port||!dk::core::validPin(r.key))return false;
 dk::panel::PanelProfile::SetProfileLong(L"DasteSyncRelayPort",r.port);
 return dk::panel::PanelProfile::SetProfileString(L"DasteSyncRelayHost",r.host)&&
        dk::panel::PanelProfile::SetProfileString(L"DasteSyncRelayKey",std::wstring(r.key.begin(),r.key.end()));
}
// Second path per device (Tailscale beside relay, or relay beside Tailscale).
std::vector<dk::sync::BackupChannel> savedBackups(){
 if(!persistSyncProfile())return {};
 const auto value=dk::panel::PanelProfile::GetProfileString(dk::sync::backupChannelsKey,L"");
 return dk::sync::decodeBackupChannels(std::wstring_view(value.c_str(),value.size()));
}
bool saveBackup(const dk::core::DeviceIdentity& peer,const std::optional<dk::sync::BackupChannel>& backup){
 if(!persistSyncProfile())return false;
 auto entries=savedBackups();
 const auto before=entries.size();
 entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& b){return b.peer==peer;}),entries.end());
 if(!backup&&entries.size()==before)return true;
 if(backup){if(!dk::sync::backupChannelValid(*backup)||backup->peer!=peer||entries.size()>=8)return false;entries.push_back(*backup);}
 const auto value=dk::sync::encodeBackupChannels(entries);
 if(!entries.empty()&&value.empty())return false;
 if(dk::panel::PanelProfile::SetProfileString(dk::sync::backupChannelsKey,value))return true;
 announceSync(SyncState::saveFailed);return false;
}
// Fill both paths of a request from the current settings. A backup through
// the relay is dropped (main path only) while no relay server is set up.
bool withChannels(dk::sync::SyncServiceRequest& request){
 const auto backups=savedBackups();
 dk::sync::applyBackup(request,dk::sync::backupFor(backups,request.peer));
 if(!dk::sync::relayEndpoint(request.address)&&!dk::sync::relayEndpoint(request.backupAddress))return true;
 const auto relay=savedRelay();
 if(!relay){
  if(dk::sync::relayEndpoint(request.address))return false;
  request.backupAddress.clear();request.backupPort=0;return true;
 }
 request.relayHost=relay->host;request.relayKey=relay->key;
 if(dk::sync::relayEndpoint(request.address))request.port=relay->port;
 else request.backupPort=relay->port;
 return true;
}
// Every listener this computer keeps (paused devices and backup paths
// included), so a new invitation or backup path never takes their port.
std::vector<dk::sync::SyncServiceRequest> reservedListeners(){
 const auto backups=savedBackups();
 auto out=rememberedSync();
 for(auto& r:out)dk::sync::applyBackup(r,dk::sync::backupFor(backups,r.peer));
 for(const auto& w:liveSync.workers())out.push_back(w->request());
 return out;
}
std::wstring pathName(const std::wstring& address,std::uint16_t port){
 if(dk::sync::relayEndpoint(address)){
  const auto relay=savedRelay();
  return std::wstring(language?L"中转服务器":L"Relay server")+(relay?L" "+relay->host:L"");
 }
 return std::wstring(language?L"Tailscale 直连 ":L"Tailscale direct ")+address+L":"+std::to_wstring(port);
}
// Both saved paths of a device, marking the one the live session uses.
std::wstring routeText(const dk::sync::SyncServiceRequest& r,dk::sync::SyncChannelKind active,bool online){
 using K=dk::sync::SyncChannelKind;
 auto line=[&](const std::wstring& address,std::uint16_t port,bool main){
  const auto kind=dk::sync::relayEndpoint(address)?K::relay:K::direct;
  std::wstring text=main?(language?L"主通道：":L"Main path: "):(language?L"备用通道：":L"Backup path: ");
  text+=pathName(address,port);
  if(online&&active==kind)text+=language?L"（正在使用）":L" (in use)";
  return text;
 };
 auto text=line(r.address,r.port,true)+L"\n";
 if(!r.backupAddress.empty())text+=line(r.backupAddress,r.backupPort,false);
 else text+=language?L"备用通道：未设置":L"Backup path: not set";
 return text;
}
bool savePeerStartup(const dk::sync::SyncServiceRequest& request,bool enabled){
 auto entries=loadStartupSync();entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& r){return r.peer==request.peer;}),entries.end());
 if(enabled){if(!dk::sync::startupValid(request)||entries.size()>=8)return false;
  for(const auto& r:entries)if(r.local!=request.local||r.historyDatabasePath!=request.historyDatabasePath||(r.role==dk::sync::PeerConnectionRole::listen&&request.role==r.role&&r.address==request.address&&r.port==request.port&&!dk::sync::relayEndpoint(r.address)))return false;
  entries.push_back(request);}
 return saveStartupSync(entries);
}
std::wstring captureIssueText(){
 using I=dk::sync::CaptureIssue;
 switch(dk::sync::autoCaptureMailbox.diagnostic().issue){
 case I::privacyMarker:return tr(L"Clipboard privacy marker");
 case I::unknownFormat:return tr(L"Unknown native clipboard format");
 case I::unknownOwner:return tr(L"Unknown clipboard owner");
 case I::appExcluded:return tr(L"Application or format not allowed");
 case I::formatOrSize:return tr(L"Clipboard format or size rejected");
 case I::staleObservation:return tr(L"Clipboard observation expired");
 case I::mailboxFull:return tr(L"Capture mailbox full");
 case I::queued:return tr(L"Capture accepted");
 case I::storageRejected:return tr(L"Capture storage rejected");
 default:return tr(L"None");
 }
}
std::wstring captureDetails(){
 const auto d=dk::sync::autoCaptureMailbox.diagnostic();
 return std::wstring(tr(L"Capture diagnostics"))+L"\n"+tr(L"Accepted")+L" "+std::to_wstring(d.accepted)+
   L" · "+tr(L"Rejected")+L" "+std::to_wstring(d.rejected)+L"\n"+captureIssueText();
}
void observeSyncPostActions(bool manualReceive=false){
 using namespace dk::sync;
 bool received=false,announcedReceive=false;
 std::uint64_t sentDelta=0;
 for(const auto& w:liveSync.workers()){
  const auto s=liveSample(*w);
  auto& obs=syncObservations[w->request().peer.id];
  if(s.sent>obs.sent){sentDelta+=s.sent-obs.sent;obs.sent=s.sent;}
  if(s.received>obs.received){received=true;obs.received=s.received;}
  auto notice=obs.progress.observe(s,GetTickCount64());
  if(notice==SyncState::firstReceived||notice==SyncState::firstBoth)announcedReceive=true;
  if(notice!=SyncState::off)announceSync(notice);
  if(s.fault!=obs.fault||s.issue!=obs.issue){
   obs.fault=s.fault;obs.issue=s.issue;
   if((s.fault!=SyncFault::none||s.issue!=SyncIssue::none)&&
      dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncErrorLog",0)!=0){
    const char* event=s.fault==SyncFault::handshake?"live_sync_verification_incomplete":
      s.fault==SyncFault::transport?"live_sync_transport_interrupted":
      s.fault==SyncFault::trust?"live_sync_denied":
      s.fault!=SyncFault::none?"live_sync_setup_error":
      s.issue==SyncIssue::storageError?"live_sync_storage_error":"live_sync_delivery_pending";
    dk::win32::tools::logSyncEvent(true,event);
   }
  }
 }
 if(sentDelta){
  const auto total=static_cast<std::uint64_t>((std::max)(0L,dk::panel::PanelProfile::GetProfileLong(L"DasteNativeTotalSyncSent",0)));
  dk::panel::PanelProfile::SetProfileLong(L"DasteNativeTotalSyncSent",static_cast<long>((std::min<std::uint64_t>)(INT32_MAX,total+sentDelta)));
 }
 // Never replay a previous process's last received clip at login, reconnect
 // or a settings refresh. Only a new durable receive can trigger the opt-in.
 if(!received&&!manualReceive)return;
 const auto lastReceived=static_cast<std::int64_t>(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeLastReceivedClipId",0));
 if(!received&&lastReceived==manualReceiveBaseline)return;
 const auto handled=static_cast<std::int64_t>(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeLastHandledSyncClipId",0));
 if(lastReceived>0&&lastReceived!=handled){
  dk::panel::PanelProfile::SetProfileLong(L"DasteNativeLastHandledSyncClipId",static_cast<long>(lastReceived));
  if(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncReceiveToClipboard",0)!=0){
   try{
    if(auto loader=dk::panel::backend().clipboardLoader(u""))
     loader->load({{lastReceived},dk::PasteMode::Original});
   }catch(...){}
  }
  if(!announcedReceive&&dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncNotifyOnReceive",0)!=0)
   dk::panel::services().notifySyncClipReceived(lastReceived);
 }
}
void showSyncActivity(HWND hwnd){
 const bool retry=std::any_of(liveSync.workers().begin(),liveSync.workers().end(),[](const auto& w){
  using P=dk::sync::SyncServicePhase;
  const auto phase=w->phase();
  return phase==P::connecting||phase==P::listening||phase==P::backoff||phase==P::authenticating;
 });
 auto message=liveSyncDetails()+captureDetails();
 if(retry)message+=language?L"\n\n后台会继续重连。现在重试未连接的设备？":L"\n\nBackground retries continue. Retry disconnected peers now?";
 const auto answer=prompt(hwnd,message.c_str(),tr(L"Sync status and queue"),retry?MB_YESNO|MB_DEFBUTTON2:MB_OK);
 if(retry&&answer==IDYES)liveSync.reconnect();
}
void stopLiveSync(){
 pendingSyncRestarts.clear();
 if(inviteControl)inviteControl->cancel();
 if(inviteHost)KillTimer(inviteHost,inviteTimer);
 inviteTask.drain();inviteControl.reset();inviteHost=nullptr;pendingInvite={};inviteDisplayPending=false;
 if(liveSyncTimer&&liveSyncHost)KillTimer(liveSyncHost,liveSyncTimer);
 liveSyncTimer=0;liveSyncHost=nullptr;liveSync.shutdown();
 syncObservations.clear();syncFailures.clear();lastSyncFailure=lastSyncNotice=SyncState::off;lastNoticeTime=0;
}
bool startLiveRequest(HWND owner,const dk::sync::SyncServiceRequest& request,bool interactive=true);
void CALLBACK liveSyncTick(HWND owner,UINT,UINT_PTR id,DWORD)noexcept{
 if(owner!=liveSyncHost||id!=liveSyncTimer||!liveSync.active())return;
 try{
  // The active history belongs to the host, not a visible panel or its path.
  const auto db=syncHistoryPath();
  for(const auto& w:liveSync.workers()){
   if(w->phase()==dk::sync::SyncServicePhase::stopping)continue;
   if(!nativeCaptureActive()||!dk::sameDatabasePath(db,w->request().historyDatabasePath)){
    w->cancel();rememberSyncFailure(w->request().peer.id,nativeCaptureActive()?SyncState::profile:SyncState::captureUnavailable);
   }
  }
  observeSyncPostActions();
  const bool empty=liveSync.poll([](const auto& request,auto phase,auto fault)noexcept{
   try{
    syncObservations.erase(request.peer.id);
    if(phase==dk::sync::SyncServicePhase::denied||phase==dk::sync::SyncServicePhase::failed){
     auto code=dk::sync::faultState(fault);
     if(code==SyncState::off)code=phase==dk::sync::SyncServicePhase::denied?SyncState::trust:SyncState::configuration;
     rememberSyncFailure(request.peer.id,code);
    }
   }catch(...){}
  });
  auto count=[&](const wchar_t* key,std::uint64_t value){SetPropW(owner,key,reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(value+1)));};
  count(L"Daste.SyncWorkers",liveSync.workers().size());count(L"Daste.SyncOnline",liveSync.online());
  count(L"Daste.SyncStatus",static_cast<std::uint64_t>(empty?lastSyncFailure:dk::sync::syncState(liveSample(*liveSync.workers().front()))));
  if(empty){KillTimer(owner,id);liveSyncTimer=0;liveSyncHost=nullptr;}
  for(auto it=pendingSyncRestarts.begin();it!=pendingSyncRestarts.end();){
   const bool active=std::any_of(liveSync.workers().begin(),liveSync.workers().end(),[&](const auto& w){return w->request().peer==it->peer;});
   if(active){++it;continue;}
   const auto request=*it;it=pendingSyncRestarts.erase(it);
   if(nativeCaptureActive()&&dk::sameDatabasePath(db,request.historyDatabasePath))startLiveRequest(owner,request);
  }
  if(panel&&IsWindow(panel)&&IsWindowVisible(panel)&&settingsOpen&&settingsPage>=syncPage&&settingsPage<=syncDetailsPage)
   InvalidateRect(panel,nullptr,FALSE);
 }catch(...){/* Keep the worker and timer alive if presenting status fails. */}
}
bool startLiveRequest(HWND owner,const dk::sync::SyncServiceRequest& saved,bool interactive){
 auto request=saved;
 if(!withChannels(request))return false;
 if(!owner||!IsWindow(owner)||request.historyBackend!=dk::sync::HistoryBackendKind::native||!nativeCaptureActive())return false;
 const bool fresh=!liveSync.active();
 if(!fresh&&owner!=liveSyncHost)return false;
 constexpr UINT_PTR timerId=0xDA57;
 if(fresh){
  if(!SetTimer(owner,timerId,250,liveSyncTick))return false;
  liveSyncHost=owner;liveSyncTimer=timerId;
 }
 if(!liveSync.start(request,dk::sync::runSyncService)){
  if(fresh){KillTimer(owner,timerId);liveSyncTimer=0;liveSyncHost=nullptr;}
  return false;
 }
 syncObservations[request.peer.id]=PeerObservation{dk::sync::SyncProgress(GetTickCount64(),interactive),0,0,dk::sync::autoCaptureMailbox.diagnostic().rejected};
 syncFailures.erase(request.peer.id);
 lastSyncFailure=syncFailures.empty()?SyncState::off:syncFailures.begin()->second;
 return true;
}
void restoreSyncService(HWND owner)noexcept{
 try{
  if(!persistSyncProfile()||!nativeCaptureActive()||!owner||!IsWindow(owner))return;
  const auto encoded=dk::panel::PanelProfile::GetProfileString(L"DasteNativeSyncStartupV2",L"");
  if(encoded.empty())return;
  const auto requests=dk::sync::decodeStartupSync(encoded,false,dk::sync::HistoryBackendKind::native);
  if(requests.empty()){rememberSyncFailure({},SyncState::configuration);return;}
  const auto db=syncHistoryPath();
  for(const auto& r:requests){
   if(!r.startupRestore||db!=r.historyDatabasePath){rememberSyncFailure(r.peer.id,SyncState::profile);continue;}
   if(!startLiveRequest(owner,r,false))rememberSyncFailure(r.peer.id,SyncState::configuration);
  }
 }catch(...){lastSyncFailure=SyncState::storage;}
}
std::wstring peerConnectionStatus(){
 using Phase=dk::sync::PeerConnectionPhase;
 using Mode=dk::sync::PeerConnectionMode;
 const bool rich=peerConnectionMode==Mode::sendPayload||peerConnectionMode==Mode::receivePayload;
 const auto phase=peerConnectionControl?peerConnectionControl->phase.load():peerConnectionLast;
 if(peerConnectionControl&&peerConnectionControl->stop.load())return tr(L"Cancelling connection...");
 switch(phase){
  case Phase::starting:return tr(L"Preparing connection...");
  case Phase::listening:return std::wstring(tr(L"Listening"))+L" : "+std::to_wstring(peerConnectionControl?peerConnectionControl->boundPort.load():peerConnectionPort);
  case Phase::connecting:return tr(L"Connecting...");
  case Phase::authenticating:return tr(L"Authenticating device...");
  case Phase::authenticated:return tr(L"Verified / disconnected");
  case Phase::transferring:return tr(rich?L"Transferring clip...":L"Transferring text...");
  case Phase::applied:return tr(rich?(peerConnectionMode==Mode::receivePayload?L"Clip saved to history":L"Clip delivered"):(peerConnectionMode==Mode::receiveText?L"Text saved to history":L"Text delivered"));
  case Phase::quarantined:return tr(rich?L"Clip pending history commit":L"Text pending history commit");
  case Phase::noPendingText:return tr(L"Retry later");
  case Phase::denied:return tr(L"Connection denied");
  case Phase::cancelled:return tr(L"Connection cancelled");
  case Phase::failed:return tr(L"Connection failed");
  default:return tr(L"Open transfer options");
 }
}
std::wstring syncSettingValue(int i){
 if(settingsPage==displayPage){
  const auto& d=displayInfo.capability;
  switch(i){
   case 0:return displayInfo.name[0]?std::wstring(displayInfo.name):tr(L"Unknown");
   case 1:
    if(d.signal==dk::display::HdrSignal::WideOnly)return language?L"仅广色域，不支持 HDR":L"WCG only, no HDR";
    return tr(!d.advancedKnown?L"Unknown":d.advancedSupported?L"Supported":L"Not supported");
   case 2:return tr(!d.advancedKnown?L"Unknown":d.advancedEnabled?L"On":L"Off");
   case 3:return d.color==dk::display::OutputColor::HDR10?L"HDR10 / PQ":d.color==dk::display::OutputColor::SDR?L"SDR / Rec.709":tr(d.color==dk::display::OutputColor::Other?L"Other color space":L"Unknown");
   case 4:return d.bitsPerColor?std::to_wstring(d.bitsPerColor)+L" bit":tr(L"Unknown");
   case 5:return d.whiteKnown?std::to_wstring(static_cast<unsigned long long>(d.whiteNits()+.5f))+L" nit":tr(L"Unknown");
   case 6:{
    std::wstring mode=language?(hdrPreference==0?L"关闭":hdrPreference==1?L"自动":L"开启"):(hdrPreference==0?L"Off":hdrPreference==1?L"Auto":L"On");
    if(hdrPreference==0)return mode+L" · SDR";
    if(dk::display::calibratedWhite(d)&&renderer.hdrActive()&&panel&&reinterpret_cast<INT_PTR>(GetPropW(panel,L"Daste.HdrOutput"))==2)return mode+L" · FP16 scRGB";
    using Signal=dk::display::HdrSignal;
    const wchar_t* reason=highContrast?(language?L"高对比度":L"High contrast"):!materialPreference?(language?L"材质已关闭":L"Material off"):!dk::display::hdrMaterial(materialMode)?(language?L"材质不支持":L"Material unsupported"):!d.advancedKnown||!d.topologyKnown?(language?L"显示器状态未知":L"Display unknown"):
      d.signal==Signal::WideOnly?(language?L"仅广色域，不支持 HDR":L"WCG only, no HDR"):
      d.signal==Signal::Unsupported||!d.advancedSupported?(language?L"显示器不支持 HDR":L"HDR unsupported"):
      d.signal==Signal::Limited?(language?L"系统策略限制":L"Limited by policy"):
      d.signal==Signal::Off?(language?L"Windows HDR 未开启":L"Windows HDR off"):
      d.signal==Signal::Inactive?(language?L"HDR 未生效":L"HDR inactive"):
      !d.advancedEnabled?(language?L"高级色彩未开启":L"Advanced Color off"):!d.hdrOutput()?(language?L"非 HDR10 输出":L"Not HDR10"):!dk::display::calibratedWhite(d)?(language?L"参考白或色深不符合条件":L"White/depth unavailable"):renderer.hdrBlocked()?(language?L"渲染失败，已回退":L"Renderer failed"):!dk::AcrylicLayer::allowed()?(language?L"系统透明效果不可用":L"Transparency unavailable"):(language?L"等待渲染":L"Pending");
    return mode+L" · SDR · "+reason;
   }
   case 7:return tr(L"Open");
  }
 }
 if(settingsPage==syncPage){
  switch(i){
   case 0:return inviteTask.valid()?(pendingInvite.listen?(language?L"等待另一台设备":L"Waiting for other device"):(language?L"正在配对":L"Pairing")):syncSettingsLoading?tr(L"Preparing local identity..."):syncSettingsReady?(language?L"创建或加入邀请":L"Create or join invitation"):tr(L"Local storage unavailable");
   case 1:return syncLocalName.empty()?tr(L"Not configured"):syncLocalName;
   case 2:return std::to_wstring(syncTrustedPeers.size())+L" · "+liveSyncStatus();
   case 3:return liveSyncStatus();
   case 4:return std::wstring(tr(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncReceiveToClipboard",0)?L"On":L"Off"));
   case 5:return liveSyncStatus()+L" · "+std::wstring(tr(L"Received"))+L" "+std::to_wstring(dk::panel::engineCompatibility().nativeSyncReceivedCount())+L" · "+tr(L"Sent")+L" "+std::to_wstring(dk::panel::engineCompatibility().nativeSyncSentCount());
   case 6:case 7:return tr(L"Open");
  }
 }else if(settingsPage==syncDevicesPage){
  switch(i){
   case 0:return std::to_wstring(syncTrustedPeers.size())+L" · "+liveSyncStatus();
   case 1:return tr(L"Add");
   case 2:case 3:return syncSetup.drafts().empty()?tr(L"No device drafts"):tr(L"Choose device");
   case 4:return syncTrustedPeers.empty()?tr(L"No trusted devices"):tr(L"Choose device");
   case 5:return tr(L"Current session only");
   case 6:return liveSync.active()||liveSync.phase()!=dk::sync::SyncServicePhase::idle?liveSyncStatus():peerConnectionStatus();
   case 7:return tr(L"Open");
  }
 }else if(settingsPage==syncDetailsPage){
  switch(i){
   case 0:return defaultSyncPortText();
   case 1:{const auto mode=dk::panel::PanelProfile::GetProfileLong(L"DasteSyncInviteImages",1);return mode==2?(language?L"文本、图片及安全富文本":L"Text, images and passive rich text"):tr(mode?L"Text and images":L"Text only");}
   case 2:case 3:case 4:{bool on=false;syncToggle(i,on);return tr(on?L"On":L"Off");}
   case 5:{auto v=dk::panel::PanelProfile::GetProfileString(L"DasteAutoAllowedApps",L"@all-known");return v==L"@all-known"?(language?L"所有可识别应用":L"All identified apps"):std::wstring(v.c_str());}
   case 6:{auto v=dk::panel::PanelProfile::GetProfileString(L"DasteAutoExcludedApps",L"");return v.empty()?(language?L"无":L"None"):std::wstring(v.c_str());}
   case 7:return tr(L"Open");
  }
 }
 return {};
}
bool syncInput(HWND hwnd,const wchar_t* title,const wchar_t* hint,const std::wstring& initial,std::wstring& out,int maxLength=128){
 dk::NameDialog d{tr(title),tr(title),tr(hint),tr(L"Apply"),tr(L"Cancel"),initial,palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 d.maxLength=maxLength;
 busy=true;const bool ok=d.run(hwnd);busy=false;
 if(ok)out=std::move(d.value);return ok;
}
int chooseSyncDraft(HWND hwnd){
 const auto& list=syncSetup.drafts();if(list.empty())return -1;
 HMENU menu=CreatePopupMenu();if(!menu)return -1;
 for(std::size_t i=0;i<list.size();++i){
  auto label=wide(list[i].name);for(auto& ch:label)if(ch==L'&')ch=L'+';
  label+=L" / "+wide(list[i].device.id);
  AppendMenuW(menu,MF_STRING,6800+i,label.c_str());
 }
 RECT r{};GetWindowRect(hwnd,&r);busy=true;
 auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);return id>=6800&&id-6800<list.size()?static_cast<int>(id-6800):-1;
}
void completeSyncSettings(HWND hwnd){
 if(!syncSettingsTask.valid()||syncSettingsTask.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
 KillTimer(hwnd,syncSettingsTimer);syncSettingsLoading=false;
 try{
  auto result=syncSettingsTask.get();
  std::wstring active=syncHistoryPath();
  std::wstring activePath(active.c_str(),active.size());
  if(!result.ready||!dk::sameDatabasePath(result.historyDatabasePath,activePath)){
   syncSettingsReady=false;syncDeviceId.clear();syncCertificatePin.clear();syncTrustedPeers.clear();syncEnabled=false;syncReceiveToClipboard=false;
   RemovePropW(hwnd,L"Daste.SyncIdentityReady");RemovePropW(hwnd,L"Daste.SyncDeviceIdLength");RemovePropW(hwnd,L"Daste.SyncCertificatePinLength");RemovePropW(hwnd,L"Daste.SyncDisplayNameLength");
   RemovePropW(hwnd,L"Daste.SyncEnabledState");RemovePropW(hwnd,L"Daste.ReceiveClipboardState");
  }else{
   syncSettingsReady=true;syncDeviceId=std::move(result.deviceId);syncCertificatePin=std::move(result.certificatePin);syncTrustedPeers=std::move(result.trustedPeers);syncLocalName=wide(result.displayName);
   syncEnabled=result.preferences.enabled;syncReceiveToClipboard=result.preferences.receiveToClipboard;
   SetPropW(hwnd,L"Daste.SyncIdentityReady",reinterpret_cast<HANDLE>(INT_PTR(1)));
   SetPropW(hwnd,L"Daste.SyncDeviceIdLength",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(syncDeviceId.size())));
   SetPropW(hwnd,L"Daste.SyncCertificatePinLength",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(syncCertificatePin.size())));
   SetPropW(hwnd,L"Daste.SyncDisplayNameLength",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(syncLocalName.size())));
   SetPropW(hwnd,L"Daste.SyncEnabledState",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(syncEnabled?2:1)));
   SetPropW(hwnd,L"Daste.ReceiveClipboardState",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(syncReceiveToClipboard?2:1)));
   if(result.trustChangeRequested&&result.trustChangeSucceeded){
    bool stillTrusted=false;for(const auto& entry:syncTrustedPeers)if(entry.device==peerConnectionPeer)stillTrusted=true;
    if(!stillTrusted){if(peerConnectionControl)peerConnectionControl->cancel();peerConnectionLast=dk::sync::PeerConnectionPhase::idle;}
    for(const auto& w:liveSync.workers())
     if(std::none_of(syncTrustedPeers.begin(),syncTrustedPeers.end(),[&](const auto& p){return p.device==w->request().peer;}))w->cancel();
    auto startup=loadStartupSync();
    startup.erase(std::remove_if(startup.begin(),startup.end(),[&](const auto& r){return std::none_of(syncTrustedPeers.begin(),syncTrustedPeers.end(),[&](const auto& p){return p.device==r.peer;});}),startup.end());
    saveStartupSync(startup);
   }
   if(result.trustChangeRequested)prompt(hwnd,tr(result.trustChangeSucceeded?L"Device trust updated. Transport remains disconnected.":L"Device trust change rejected."),L"Daste",MB_OK);
  }
 }catch(...){
  syncSettingsReady=false;syncDeviceId.clear();syncCertificatePin.clear();syncTrustedPeers.clear();syncEnabled=false;syncReceiveToClipboard=false;
  RemovePropW(hwnd,L"Daste.SyncIdentityReady");RemovePropW(hwnd,L"Daste.SyncDeviceIdLength");RemovePropW(hwnd,L"Daste.SyncCertificatePinLength");RemovePropW(hwnd,L"Daste.SyncDisplayNameLength");
  RemovePropW(hwnd,L"Daste.SyncEnabledState");RemovePropW(hwnd,L"Daste.ReceiveClipboardState");
 }
 InvalidateRect(hwnd,nullptr,FALSE);
}
void loadSyncSettings(HWND hwnd,const std::string& renameTo,dk::sync::win::WindowsSyncSettingsRequest request){
 if(syncSettingsTask.valid()){
  if(syncSettingsTask.wait_for(std::chrono::milliseconds(0))==std::future_status::ready)completeSyncSettings(hwnd);
  else{
   if(!renameTo.empty()||request.candidate||request.revokePeer)prompt(hwnd,tr(L"Sync storage is busy. Try again shortly."),L"Daste",MB_OK);
   else SetTimer(hwnd,syncSettingsTimer,100,nullptr);
   return;
  }
 }
 std::wstring current=syncHistoryPath();
 request.historyDatabasePath.assign(current.c_str(),current.size());
 if(!sameDatabase())return;
 request.sidecarDatabasePath=nativeSidecar();
 request.defaultDisplayName=syncLocalName.empty()?"Windows PC":utf8(syncLocalName);
 request.renameDisplayName=renameTo;
 syncSettingsLoading=true;syncSettingsReady=false;
 RemovePropW(hwnd,L"Daste.SyncIdentityReady");
 if(!syncSettingsTask.start([request]() {if(!dk::app::prepareNativeTrialSync(request.historyDatabasePath,request.sidecarDatabasePath))return dk::sync::win::WindowsSyncSettingsResult{};return dk::sync::win::runWindowsSyncSettingsJob(request);})){
  syncSettingsLoading=false;syncSettingsReady=false;
  prompt(hwnd,tr(L"Could not start local sync storage."),L"Daste",MB_OK|MB_ICONWARNING);
  return;
 }
 SetTimer(hwnd,syncSettingsTimer,100,nullptr);
 InvalidateRect(hwnd,nullptr,FALSE);
}
void pollPeerConnection(HWND hwnd){
 if(!peerConnectionTask.valid())return;
 std::wstring active=syncHistoryPath();
 std::wstring current(active.c_str(),active.size());
 if((!sameDatabase()||!dk::sameDatabasePath(current,peerConnectionHistoryPath))&&peerConnectionControl)peerConnectionControl->cancel();
 if(peerConnectionTask.wait_for(std::chrono::milliseconds(0))==std::future_status::ready){
  KillTimer(hwnd,peerConnectionTimer);
  try{auto result=peerConnectionTask.get();peerConnectionLast=result.phase;if(result.boundPort)peerConnectionPort=result.boundPort;}
  catch(...){peerConnectionLast=dk::sync::PeerConnectionPhase::failed;}
  if(!dk::sameDatabasePath(current,peerConnectionHistoryPath))peerConnectionLast=dk::sync::PeerConnectionPhase::cancelled;
  peerConnectionControl.reset();
  if(peerConnectionLast==dk::sync::PeerConnectionPhase::applied&&(peerConnectionMode==dk::sync::PeerConnectionMode::sendText||peerConnectionMode==dk::sync::PeerConnectionMode::sendPayload))
   dk::panel::PanelProfile::SetProfileLong(L"DasteNativeTotalSyncSent",dk::panel::PanelProfile::GetProfileLong(L"DasteNativeTotalSyncSent",0)+1);
  if(dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncErrorLog",0)!=0){
   if(peerConnectionLast==dk::sync::PeerConnectionPhase::denied)dk::win32::tools::logSyncEvent(true,"manual_transfer_denied");
   else if(peerConnectionLast==dk::sync::PeerConnectionPhase::failed)dk::win32::tools::logSyncEvent(true,"manual_transfer_failed");
  }
  observeSyncPostActions(peerConnectionMode==dk::sync::PeerConnectionMode::receiveText||peerConnectionMode==dk::sync::PeerConnectionMode::receivePayload);
  if((peerConnectionMode==dk::sync::PeerConnectionMode::receiveText||peerConnectionMode==dk::sync::PeerConnectionMode::receivePayload)&&dk::sameDatabasePath(current,peerConnectionHistoryPath)){
   // Even a lost ACK or late cancellation can follow a successful commit.
   historyDirty=true;scheduleHistoryRefresh(hwnd,90);
  }
  if(peerConnectionMode!=dk::sync::PeerConnectionMode::probe){
   status=peerConnectionStatus();
   if(historyDirty)operationNotice=status;
  }
 }else if(peerConnectionMode!=dk::sync::PeerConnectionMode::probe){
  status=peerConnectionStatus();
 }
 if(IsWindowVisible(hwnd))InvalidateRect(hwnd,nullptr,FALSE);
}
void startPeerConnection(HWND hwnd,dk::sync::PeerConnectionMode mode=dk::sync::PeerConnectionMode::probe,
                         std::int64_t clipId=0,std::int64_t crc=0,const std::wstring& summary={},bool persistent=false,bool autoQueue=false,bool autoTransfer=false,bool autoImages=false){
 if(!sameDatabase()||!nativeCaptureActive())return;
 using namespace dk::sync;
 const bool sending=mode==PeerConnectionMode::sendText||mode==PeerConnectionMode::sendPayload;
 const bool receiving=mode==PeerConnectionMode::receiveText||mode==PeerConnectionMode::receivePayload;
 const bool rich=mode==PeerConnectionMode::sendPayload||mode==PeerConnectionMode::receivePayload;
 if(liveSync.active()&&!persistent){
  prompt(hwnd,tr(L"Stop the background connection before manual transfer."),L"Daste",MB_OK);return;
 }
 if(peerConnectionTask.valid()){
  if(sending){
   prompt(hwnd,tr(L"Another device operation is running."),L"Daste",MB_OK);return;
  }
  if(peerConnectionControl)peerConnectionControl->cancel();
  InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 if(!syncSettingsReady||syncSettingsLoading||syncTrustedPeers.empty()){
  if(!syncSettingsLoading)loadSyncSettings(hwnd);
  prompt(hwnd,tr(L"Open Secure sync settings and trust a device on both computers before transfer. If loading, retry when ready."),L"Daste",MB_OK);return;
 }
 std::wstring initialDb=syncHistoryPath();
 const std::wstring initialHistory(initialDb.c_str(),initialDb.size());
 if(sending&&(!sameDatabase()||clipId<=0))return;
 const auto peers=syncTrustedPeers;
 const dk::core::DeviceIdentity local{syncDeviceId,syncCertificatePin};
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(std::size_t i=0;i<peers.size();++i){
  auto label=wide(peers[i].name);for(auto& ch:label)if(ch==L'&')ch=L'+';
  label+=L" / "+wide(peers[i].device.id);
  AppendMenuW(menu,MF_STRING,6950+i,label.c_str());
 }
 RECT rect{};GetWindowRect(hwnd,&rect);busy=true;
 auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,rect.left+24,rect.top+120,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);
 if(selected<6950||selected-6950>=peers.size())return;
 const auto peer=peers[selected-6950].device;
 const auto peerName=wide(peers[selected-6950].name);
 bool listen=receiving;
 if(mode==PeerConnectionMode::probe){
  const auto role=prompt(hwnd,tr(L"Yes: listen on this computer. No: connect to the other computer. Cancel: do nothing."),tr(persistent?L"Start background connection":L"Connection test"),MB_YESNOCANCEL|MB_DEFBUTTON3|MB_ICONQUESTION);
  if(role!=IDYES&&role!=IDNO)return;
  listen=role==IDYES;
 }
 std::wstring address,portText;
 // Remember endpoint only, scoped to exact local/peer identities, role and
 // history path. No persisted service permission or automatic startup.
 std::wstring defaultAddress=peerConnectionAddress;
 std::wstring defaultPort=peerConnectionPort?std::to_wstring(peerConnectionPort):defaultSyncPortText();
 const auto endpointKey=wide(local.id+"/"+local.pin+"/"+peer.id+"/"+peer.pin)+(listen?L"/listen/":L"/connect/")+initialHistory;
 if(persistent){
  const auto saved=dk::panel::PanelProfile::GetProfileString(L"DasteLiveEndpointKey",L"");
  if(std::wstring(saved.c_str(),saved.size())==endpointKey){
   const auto a=dk::panel::PanelProfile::GetProfileString(L"DasteLiveEndpointAddress",L"");
   const auto p=dk::panel::PanelProfile::GetProfileString(L"DasteLiveEndpointPort",defaultSyncPortText().c_str());
   defaultAddress=a.c_str();defaultPort=p.c_str();
  }
 }
 const auto remembered=rememberedSync();
 const auto* savedPeer=rememberedPeer(remembered,local,peer,initialHistory);
 if(savedPeer&&savedPeer->role==(listen?PeerConnectionRole::listen:PeerConnectionRole::connect)){
  defaultAddress=savedPeer->address;defaultPort=std::to_wstring(savedPeer->port);
 }
 if(listen&&defaultAddress.empty())defaultAddress=suggestedSyncAddress();
 if(!syncInput(hwnd,listen?L"Local IPv4 address":L"Remote IP address",
     listen?L"Use this computer\'s Tailscale or LAN IPv4 address. Do not use 0.0.0.0.":L"Enter the listening computer\'s IP address.",
     defaultAddress,address))return;
 if(!syncInput(hwnd,L"Connection port",L"Enter the same port on both computers.",defaultPort,portText))return;
 unsigned int port=0;
 if(portText.empty()||portText.size()>5){prompt(hwnd,tr(L"Invalid connection endpoint."),L"Daste",MB_OK);return;}
 for(wchar_t ch:portText){
  if(ch<L'0'||ch>L'9'){prompt(hwnd,tr(L"Invalid connection endpoint."),L"Daste",MB_OK);return;}
  port=port*10+static_cast<unsigned int>(ch-L'0');
 }
 if(!port||port>65535||address.empty()||address.size()>64||(persistent&&!privateIpv4(address))){prompt(hwnd,tr(L"Invalid connection endpoint."),L"Daste",MB_OK);return;}
 AutoCapturePolicy capturePolicy;
 if(autoQueue){
  std::wstring allow,exclude;
  const auto savedAllow=dk::panel::PanelProfile::GetProfileString(L"DasteAutoAllowedApps",L"notepad.exe");
  const auto savedExclude=dk::panel::PanelProfile::GetProfileString(L"DasteAutoExcludedApps",L"");
  if(!syncInput(hwnd,L"Automatic sync allowed apps",L"Exact executable names separated by semicolons, e.g. notepad.exe;wordpad.exe",savedPeer?savedPeer->capturePolicy.allowed:std::wstring(savedAllow.c_str()),allow))return;
  if(!syncInput(hwnd,L"Automatic sync excluded apps",L"Excluded executable names separated by semicolons. Exclusions override allowed apps.",savedPeer?savedPeer->capturePolicy.excluded:std::wstring(savedExclude.c_str()),exclude))return;
  capturePolicy={allow,exclude,autoImages};
  if(!autoPolicyValid(capturePolicy)){prompt(hwnd,tr(L"Invalid application list."),L"Daste",MB_OK);return;}
 }
 const auto* title=autoImages?L"Start automatic text and image sync":autoTransfer?L"Start automatic text sync":autoQueue?L"Queue new Notepad text":persistent?L"Start background connection":rich?(sending?L"Send image or rich text":L"Receive one rich clip"):(sending?L"Send text to device":receiving?L"Receive one text clip":L"Connection test");
 // The visible summary may be truncated; explicitly say this is the full
 // selected text record, not merely the summary shown in the confirmation.
 std::wstring message=std::wstring(tr(title))+L": "+peerName+L"\n"+address+L":"+std::to_wstring(port)+L"\n";
 if(sending){
  auto excerpt=summary.substr(0,160);if(summary.size()>160)excerpt+=L"...";
  message+=excerpt+L"\n"+tr(rich?L"Send all supported formats of this clip? Choose Receive one rich clip on the other device. Unsupported formats are rejected; no automatic conversion.":L"Send the entire selected plain-text clip to this trusted device? Do not send passwords or sensitive text.");
 }else if(receiving){
  message+=tr(rich?L"Allow one image or rich-text clip from this trusted device? It will be saved to history only, without changing your system clipboard.":L"Allow one text clip from this trusted device to be saved in your history? Your system clipboard will not change.");
 }else message+=tr(autoImages?L"Automatically send supported text and images from allowed apps and receive them into history? Both devices must select this mode. Previously queued automatic clips may be sent.":autoTransfer?L"Automatically send plain text from allowed apps and pending automatic text for this device, and receive text into history? Do not copy secrets.":autoQueue?L"Queue new text from allowed apps for this device? No automatic transfer in this mode.":persistent?L"Keep an encrypted connection to this device until stopped or Daste exits? Only connection status is exchanged. Clipboard synchronization is not enabled.":L"One-time encrypted connection test. No clipboard data will be sent. Click the connection row again to cancel.");
 if(autoQueue)message+=L"\n"+std::wstring(tr(L"Automatic sync allowed apps"))+L": "+capturePolicy.allowed+L"\n"+tr(L"Automatic sync excluded apps")+L": "+capturePolicy.excluded;
 if(prompt(hwnd,message.c_str(),tr(title),MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
 if(!IsWindow(hwnd)||!syncSettingsReady||syncSettingsLoading||peerConnectionTask.valid()||(!persistent&&liveSync.active()))return;
 if(local.id!=syncDeviceId||local.pin!=syncCertificatePin||
    std::none_of(syncTrustedPeers.begin(),syncTrustedPeers.end(),[&](const auto& p){return p.device==peer;}))return;
 std::wstring active=syncHistoryPath();
 PeerConnectionRequest request;
 request.historyDatabasePath.assign(active.c_str(),active.size());
 if(!dk::sameDatabasePath(initialHistory,request.historyDatabasePath))return;
 if(sending&&(!sameDatabase()||selection.size()!=1||layout.selected>=page.rows.size()||
    page.rows[layout.selected].id!=clipId||page.rows[layout.selected].crc!=crc))return;
 request.mode=mode;request.selectedClipId=clipId;request.expectedCrc=crc;
 request.address=address;request.port=static_cast<std::uint16_t>(port);
 request.role=listen?PeerConnectionRole::listen:PeerConnectionRole::connect;
 request.local=local;request.peer=peer;request.explicitlyConfirmed=true;
 request.historyBackend=HistoryBackendKind::native;request.sidecarDatabasePath=nativeSidecar();
 if(persistent){
  if(!host||!IsWindow(host))return;
  SyncServiceRequest live{request.historyDatabasePath,request.sidecarDatabasePath,request.address,request.port,request.role,request.local,request.peer,true,autoQueue,autoTransfer,capturePolicy};live.historyBackend=request.historyBackend;
  if(!startLiveRequest(host,live)){
   prompt(hwnd,tr(L"Could not start background connection. Check duplicate peer or listener port."),L"Daste",MB_OK);return;
  }
  if(autoTransfer&&persistSyncProfile()){
   auto remembered=rememberedSync();
   remembered.erase(std::remove_if(remembered.begin(),remembered.end(),[&](const auto& r){return r.peer==live.peer||r.local!=live.local||r.historyDatabasePath!=live.historyDatabasePath;}),remembered.end());
   if(startupValid(live)&&remembered.size()<8)remembered.push_back(live);
   saveRememberedSync(remembered);
   const bool resume=persistSyncProfile()&&prompt(hwnd,tr(L"Allow this exact device and application policy to resume automatic sync whenever Daste starts? Previously queued automatic clips may be sent."),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES;
   auto saved=loadStartupSync();
   saved.erase(std::remove_if(saved.begin(),saved.end(),[&](const auto& r){return r.peer==live.peer||r.local!=live.local||r.historyDatabasePath!=live.historyDatabasePath;}),saved.end());
   if(resume&&startupValid(live)&&saved.size()<8)saved.push_back(live);
   saveStartupSync(saved);
  }
  InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 if(receiving)manualReceiveBaseline=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeLastReceivedClipId",0);
 auto control=std::make_shared<PeerConnectionControl>();
 if(!SetTimer(hwnd,peerConnectionTimer,100,nullptr)){
  prompt(hwnd,tr(L"Could not start connection test."),L"Daste",MB_OK|MB_ICONWARNING);return;
 }
 if(!peerConnectionTask.start([request,control]{return runPeerConnection(request,control);})){
  KillTimer(hwnd,peerConnectionTimer);
  prompt(hwnd,tr(L"Could not start connection test."),L"Daste",MB_OK|MB_ICONWARNING);return;
 }
 peerConnectionControl=std::move(control);
 peerConnectionLast=PeerConnectionPhase::starting;peerConnectionMode=mode;
 if(mode!=PeerConnectionMode::probe)status=peerConnectionStatus();
 peerConnectionHistoryPath=request.historyDatabasePath;
 peerConnectionPeer=peer;peerConnectionAddress=address;peerConnectionPort=request.port;
 InvalidateRect(hwnd,nullptr,FALSE);
}
bool resumeRememberedPeer(HWND hwnd,const dk::sync::SyncServiceRequest& request){
 if(!syncSettingsReady||syncSettingsLoading||!sameDatabase()||!nativeCaptureActive()||!host||!IsWindow(host)||
    !dk::sync::startupValid(request)||request.local!=dk::core::DeviceIdentity{syncDeviceId,syncCertificatePin}||
    !dk::sameDatabasePath(syncHistoryPath(),request.historyDatabasePath)||
    std::none_of(syncTrustedPeers.begin(),syncTrustedPeers.end(),[&](const auto& p){return p.device==request.peer;}))return false;
 return startLiveRequest(host,request);
}
void toggleRememberedSync(HWND hwnd){
 if(liveSync.active()){
  bool automatic=false;syncToggle(3,automatic);
  if(!automatic){
   prompt(hwnd,language?L"当前为连接测试、只入队或正在停止。请在高级设置中停止原连接后，再开启自动同步。":L"A test or queue-only connection is active or stopping. Stop it in Advanced settings before enabling automatic sync.",L"Daste",MB_OK);
   return;
  }
  if(!confirmOption(hwnd,language?L"暂停全部设备同步，并关闭启动时自动恢复？已配对设备保留。":L"Pause all device sync and disable startup resumption? Trusted devices are retained."))return;
  pendingSyncRestarts.clear();liveSync.cancel();dk::sync::autoCaptureMailbox.invalidatePending();
  if(!clearStartupSync())prompt(hwnd,syncAdvice(SyncState::saveFailed).c_str(),L"Daste",MB_OK|MB_ICONWARNING);
  syncFailures.clear();lastSyncFailure=SyncState::off;return;
 }
 if(!syncSettingsReady||syncSettingsLoading){prompt(hwnd,tr(L"Local certificate unavailable."),L"Daste",MB_OK);return;}
 const auto saved=rememberedSync();if(saved.empty()){prompt(hwnd,language?L"请先通过添加设备完成配对。":L"Use Add device to pair first.",L"Daste",MB_OK);return;}
 if(!confirmOption(hwnd,language?L"恢复已配对设备的自动同步及启动恢复？先前排队的条目可能被发送。":L"Resume automatic sync and startup reconnection for paired devices? Previously queued clips may be sent."))return;
 unsigned started=0;for(const auto& r:saved)if(resumeRememberedPeer(hwnd,r)){++started;savePeerStartup(r,true);}
 if(!started)prompt(hwnd,language?L"无法恢复同步，请检查设备和网络。":L"Could not resume sync; check devices and network.",L"Daste",MB_OK);
}
bool editRelaySettings(HWND hwnd);
// Add, change or remove a device's second path. Both computers keep the
// same role on both paths; only the route differs.
bool editBackupChannel(HWND hwnd,const dk::sync::SyncServiceRequest& main){
 using namespace dk::sync;
 if(!persistSyncProfile()){prompt(hwnd,language?L"需要开启“保存同步设置”才能保存备用通道。":L"Turn on saving sync settings to keep a backup path.",L"Daste",MB_OK);return false;}
 const auto backups=savedBackups();
 const auto* current=backupFor(backups,main.peer);
 const bool viaRelay=!relayEndpoint(main.address);
 const bool listening=main.role==PeerConnectionRole::listen;
 HMENU menu=CreatePopupMenu();if(!menu)return false;
 std::wstring state=current?pathName(current->address,current->port):std::wstring(language?L"未设置":L"Not set");
 AppendMenuW(menu,MF_STRING|MF_GRAYED,0,((language?L"备用通道：":L"Backup path: ")+state).c_str());
 AppendMenuW(menu,MF_STRING|(viaRelay&&current?MF_GRAYED:0),7120,viaRelay?(language?L"经中转服务器作为备用":L"Use the relay server as backup"):
  (current?(language?L"修改 Tailscale 直连地址":L"Change Tailscale direct address"):(language?L"添加 Tailscale 直连作为备用":L"Add Tailscale direct as backup")));
 AppendMenuW(menu,MF_STRING|(current?0:MF_GRAYED),7121,language?L"关闭备用通道":L"Remove backup path");
 RECT rc{};GetWindowRect(hwnd,&rc);busy=true;
 const auto choice=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,rc.left+24,rc.top+120,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);
 if(choice==7121&&current){
  if(!confirmOption(hwnd,language?L"关闭这台设备的备用通道？之后只走主通道。":L"Remove this device's backup path? Only the main path is used afterwards."))return false;
  return saveBackup(main.peer,std::nullopt);
 }
 if(choice!=7120)return false;
 BackupChannel next{main.peer,{},0};
 std::wstring done;
 if(viaRelay){
  if(current)return false;
  if(!savedRelay()&&(!editRelaySettings(hwnd)||!savedRelay()))return false;
  if(!confirmOption(hwnd,language?L"为这台设备加上经中转服务器的备用通道？Tailscale 连不上时会自动改走服务器。":L"Add the relay server as this device's backup path? When Tailscale cannot connect, sync switches to the server automatically."))return false;
  next.address=relayEndpointName;
  done=language?L"已加上经中转服务器的备用通道。\n另一台电脑也要为本机加上同样的备用通道，并填同一个中转服务器。":L"Relay backup path added.\nOn the other computer, add the same backup path for this device, with the same relay server.";
 }else if(listening){
  std::wstring address=current?current->address:suggestedSyncAddress();
  if(!syncInput(hwnd,language?L"本机的 Tailscale 地址":L"This computer's Tailscale address",language?L"填本机的 Tailscale 或局域网 IPv4，例如 100.64.1.2。不要填 0.0.0.0。":L"This computer's Tailscale or LAN IPv4, e.g. 100.64.1.2. Do not use 0.0.0.0.",address,address,15))return false;
  if(!privateIpv4(address)){prompt(hwnd,tr(L"Invalid connection endpoint."),L"Daste",MB_OK);return false;}
  const unsigned port=current?current->port:nextInvitationPort(defaultSyncPort(),reservedListeners());
  if(!port||port>65534){prompt(hwnd,tr(L"Invalid connection endpoint."),L"Daste",MB_OK);return false;}
  next.address=address;next.port=static_cast<std::uint16_t>(port);
  done=(language?L"已保存 Tailscale 直连备用通道。\n在另一台电脑上，为本机添加 Tailscale 直连备用通道时填写：\n":L"Tailscale direct backup path saved.\nOn the other computer, add a Tailscale direct backup path for this device and enter:\n")+address+L":"+std::to_wstring(port);
 }else{
  std::wstring text=current?current->address+L":"+std::to_wstring(current->port):L"";
  if(!syncInput(hwnd,language?L"另一台电脑的 Tailscale 地址":L"Other computer's Tailscale address",language?L"填另一台电脑上显示的地址和端口，例如 100.64.1.2:52000":L"Enter the address and port shown on the other computer, e.g. 100.64.1.2:52000",text,text,21))return false;
  const auto parsed=parseDirectEndpoint(text);
  if(!parsed){prompt(hwnd,tr(L"Invalid connection endpoint."),L"Daste",MB_OK);return false;}
  next.address=parsed->first;next.port=parsed->second;
  done=language?L"已保存 Tailscale 直连备用通道。":L"Tailscale direct backup path saved.";
 }
 auto check=main;check.backupAddress=next.address;check.backupPort=next.port;
 for(const auto& other:reservedListeners())if(other.peer!=main.peer&&sharesDirectListener(other,check)){
  prompt(hwnd,language?L"这个地址和端口已被另一台设备使用。":L"This address and port are already used by another device.",L"Daste",MB_OK);return false;
 }
 if(!saveBackup(main.peer,next))return false;
 prompt(hwnd,done.c_str(),L"Daste",MB_OK);
 return true;
}
void manageSyncDevices(HWND hwnd){
 using namespace dk::sync;
 const auto peers=syncTrustedPeers;
 if(peers.empty()){prompt(hwnd,tr(L"No trusted devices"),L"Daste",MB_OK);return;}
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(std::size_t i=0;i<peers.size();++i){
  auto label=wide(peers[i].name);for(auto& c:label)if(c==L'&')c=L'+';
  auto w=std::find_if(liveSync.workers().begin(),liveSync.workers().end(),[&](const auto& w){return w->request().peer==peers[i].device;});
  label+=L" · "+(w==liveSync.workers().end()?std::wstring(tr(L"Off")):livePhaseText((*w)->phase()));
  AppendMenuW(menu,MF_STRING,7100+i,label.c_str());
 }
 RECT r{};GetWindowRect(hwnd,&r);busy=true;
 auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);
 if(selected<7100||selected-7100>=peers.size())return;
 const auto peer=peers[selected-7100].device;
 if(std::none_of(syncTrustedPeers.begin(),syncTrustedPeers.end(),[&](const auto& p){return p.device==peer;}))return;
 auto info=wide(peers[selected-7100].name)+L"\n"+wide(peer.id)+L"\n"+wide(peer.pin)+L"\n";
 const auto live=std::find_if(liveSync.workers().begin(),liveSync.workers().end(),[&](const auto& w){return w->request().peer==peer;});
 const bool active=live!=liveSync.workers().end();
 auto saved=rememberedSync();auto at=std::find_if(saved.begin(),saved.end(),[&](const auto& r){return r.peer==peer;});
 const bool configured=at!=saved.end();
 auto startup=loadStartupSync();const bool autoStart=std::any_of(startup.begin(),startup.end(),[&](const auto& r){return r.peer==peer;});
 if(active){const auto& w=*live;info+=livePhaseText(w->phase())+L"\n"+routeText(w->request(),w->channel(),w->phase()==SyncServicePhase::online)+L"\n"+tr(L"Pending")+L" "+std::to_wstring(w->pending())+L" · "+liveIssueText(w->issue())+L"\n";}
 else if(configured){auto shown=*at;withChannels(shown);info+=routeText(shown,SyncChannelKind::none,false)+L"\n";}
 if(active)info+=syncAdvice(syncState(liveSample(**live)))+L"\n";
 else if(auto failure=syncFailures.find(peer.id);failure!=syncFailures.end())info+=syncAdvice(failure->second)+L"\n";
 info+=captureDetails();
 HMENU actions=CreatePopupMenu();if(!actions)return;
 AppendMenuW(actions,MF_STRING|MF_GRAYED,0,(wide(peers[selected-7100].name)+L" · "+(active?livePhaseText((*live)->phase()):std::wstring(tr(L"Off")))).c_str());
 AppendMenuW(actions,MF_STRING|(!active&&!configured?MF_GRAYED:0),7110,active?(language?L"暂停同步":L"Pause sync"):(language?L"恢复同步":L"Resume sync"));
 AppendMenuW(actions,MF_STRING|(configured?0:MF_GRAYED)|(autoStart?MF_CHECKED:0),7112,language?L"启动时自动连接":L"Reconnect on startup");
 AppendMenuW(actions,MF_STRING|(configured?0:MF_GRAYED),7113,language?L"应用当前同步应用范围":L"Apply current app scope");
 AppendMenuW(actions,MF_STRING|(active?0:MF_GRAYED),7111,tr(L"Clear this device automatic queue"));
 AppendMenuW(actions,MF_STRING,7114,language?L"连接详情":L"Connection details");
 AppendMenuW(actions,MF_STRING|(configured?0:MF_GRAYED),7117,language?L"备用通道…":L"Backup path…");
 if(active&&(*live)->phase()!=SyncServicePhase::online)
  AppendMenuW(actions,MF_STRING,7116,language?L"立即重试连接":L"Retry connection now");
 AppendMenuW(actions,MF_SEPARATOR,0,nullptr);
 AppendMenuW(actions,MF_STRING,7115,language?L"移除设备":L"Remove device");
 busy=true;auto action=styledMenu(hwnd,actions,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);busy=false;DestroyMenu(actions);
 if(action==7110){
  if(active&&confirmOption(hwnd,L"Stop this device and disable its startup sync?")){forgetStartupPeer(peer);pendingSyncRestarts.erase(std::remove_if(pendingSyncRestarts.begin(),pendingSyncRestarts.end(),[&](const auto& r){return r.peer==peer;}),pendingSyncRestarts.end());liveSync.cancelPeer(peer);autoCaptureMailbox.invalidatePending();}
  else if(!active&&configured&&confirmOption(hwnd,language?L"恢复该设备同步？先前排队的条目可能被发送。":L"Resume this device? Previously queued clips may be sent.")){if(!resumeRememberedPeer(hwnd,*at))prompt(hwnd,language?L"无法恢复连接。":L"Could not resume connection.",L"Daste",MB_OK);}
 }else if(action==7111&&active&&confirmOption(hwnd,L"Clear this device's pending automatic deliveries? Manual queue and history remain.")){autoCaptureMailbox.invalidatePending();if(!liveSync.purgePeer(peer))prompt(hwnd,tr(L"Start this device service to clear its queue."),L"Daste",MB_OK);}
 else if(action==7112&&configured){if(!savePeerStartup(*at,!autoStart))prompt(hwnd,language?L"启动连接配置冲突。":L"Startup connection configuration conflicts.",L"Daste",MB_OK);}
 else if(action==7113&&configured){
  auto updated=*at;updated.capturePolicy.allowed=dk::panel::PanelProfile::GetProfileString(L"DasteAutoAllowedApps",L"@all-known").c_str();updated.capturePolicy.excluded=dk::panel::PanelProfile::GetProfileString(L"DasteAutoExcludedApps",L"").c_str();
  if(!autoPolicyValid(updated.capturePolicy))return;
  std::wstring question=language?L"应用新的发送范围并保留已授权格式模式？此前排队的条目可能被发送。\n":L"Apply the new send scope while retaining the negotiated format mode? Previously queued clips may be sent.\n";
  question+=updated.capturePolicy.allowed==allKnownSyncApps?(language?L"所有可识别应用":L"All identified applications"):updated.capturePolicy.allowed;
  question+=L"\n"+std::wstring(tr(L"Automatic sync excluded apps"))+L": "+updated.capturePolicy.excluded;
  if(!confirmOption(hwnd,question.c_str()))return;
  *at=updated;if(!saveRememberedSync(saved)||(autoStart&&!savePeerStartup(updated,true)))return;
  if(active){pendingSyncRestarts.erase(std::remove_if(pendingSyncRestarts.begin(),pendingSyncRestarts.end(),[&](const auto& r){return r.peer==peer;}),pendingSyncRestarts.end());pendingSyncRestarts.push_back(updated);liveSync.cancelPeer(peer);autoCaptureMailbox.invalidatePending();}
 }else if(action==7114)prompt(hwnd,info.c_str(),tr(L"Manage sync devices"),MB_OK);
 else if(action==7117&&configured){
  // Restart a running device so it picks up the new paths at once.
  if(editBackupChannel(hwnd,*at)&&active){
   pendingSyncRestarts.erase(std::remove_if(pendingSyncRestarts.begin(),pendingSyncRestarts.end(),[&](const auto& r){return r.peer==peer;}),pendingSyncRestarts.end());
   pendingSyncRestarts.push_back(*at);liveSync.cancelPeer(peer);
  }
 }
 else if(action==7116){
  for(const auto& w:liveSync.workers())if(w->request().peer==peer)w->reconnect();
 }
 else if(action==7115&&syncSettingsReady&&!syncSettingsLoading&&confirmOption(hwnd,L"Revoke this trusted device and discard its pending transfers?")){
  forgetStartupPeer(peer);forgetRememberedPeer(peer);liveSync.cancelPeer(peer);autoCaptureMailbox.invalidatePending();
  syncFailures.erase(peer.id);lastSyncFailure=syncFailures.empty()?SyncState::off:syncFailures.begin()->second;
  dk::sync::win::WindowsSyncSettingsRequest request;request.revokePeer=peer;request.expectedLocal={syncDeviceId,syncCertificatePin};request.explicitlyConfirmed=true;
  loadSyncSettings(hwnd,{},std::move(request));
 }
 InvalidateRect(hwnd,nullptr,FALSE);
}
// The same background connection and saved policy are used after enrollment.
void CALLBACK inviteTick(HWND owner,UINT,UINT_PTR id,DWORD){
 using namespace dk::sync;
 if(owner!=inviteHost||id!=inviteTimer||!inviteTask.valid())return;
 const auto db=syncHistoryPath();const std::wstring current(db.c_str(),db.size());
 if((!nativeCaptureActive()||!dk::sameDatabasePath(current,pendingInvite.historyDatabasePath))&&inviteControl)inviteControl->cancel();
 if(inviteTask.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready){
  if(inviteControl&&inviteControl->phase.load()==InvitePhase::listening&&inviteControl->boundPort.load()==invitePort(pendingInvite.invitation)){
   inviteStatus=tr(L"Invitation waiting for the other device.");
   if(inviteDisplayPending&&panel&&IsWindow(panel)&&IsWindowVisible(panel)&&!busy&&!modalDepth){
    inviteDisplayPending=false;const auto code=encodeInvite(pendingInvite.invitation,inviteNow());std::wstring ignored;
    if(!code.empty())syncInput(panel,L"Secret invitation (7 days)",L"Send privately to your other computer. Keep Daste running. The code is one-use. Closing this window keeps it active; use Cancel invitation to revoke.",code,ignored,512);
   }
  }
  return;
 }
 KillTimer(owner,inviteTimer);inviteHost=nullptr;inviteDisplayPending=false;
 InviteResult result;try{result=inviteTask.get();}catch(...){}
 const auto fault=inviteControl?inviteControl->fault.load():SyncFault::none;
 inviteControl.reset();
 const auto request=pendingInvite;pendingInvite={};
 if(result.phase==InvitePhase::paired&&nativeCaptureActive()&&dk::sameDatabasePath(current,request.historyDatabasePath)){
  SyncServiceRequest live{request.historyDatabasePath,request.sidecarDatabasePath,request.invitation.relay?std::wstring(relayEndpointName):request.invitation.address,request.invitation.port,
   request.listen?PeerConnectionRole::listen:PeerConnectionRole::connect,request.local,result.peer,true,true,true,invitePolicy};live.historyBackend=HistoryBackendKind::native;
  // A joiner learns the relay from the invitation and keeps it for later starts.
  if(request.invitation.relay&&!request.listen)saveRelay({request.invitation.address,request.invitation.port,request.invitation.relayKey});
  // Enrollment succeeded independently of starting the worker. Preserve its
  // exact authorization/endpoint so a transient start failure can be retried.
  if(persistSyncProfile()&&startupValid(live)){
   dk::panel::PanelProfile::SetProfileString(L"DasteAutoAllowedApps",std::wstring(invitePolicy.allowed.c_str()));
   dk::panel::PanelProfile::SetProfileString(L"DasteAutoExcludedApps",std::wstring(invitePolicy.excluded.c_str()));
   auto entries=rememberedSync();entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& r){return r.peer==live.peer||r.local!=live.local||r.historyDatabasePath!=live.historyDatabasePath;}),entries.end());
   if(entries.size()<8){entries.push_back(live);saveRememberedSync(entries);}
   savePeerStartup(live,inviteResume);
  }
  if(startLiveRequest(owner,live))inviteStatus=tr(L"Paired. Automatic encrypted sync starting.");
  else{inviteStatus=tr(L"Paired, but sync could not start. Open device management.");rememberSyncFailure(live.peer.id,SyncState::configuration);}
  if(panel&&IsWindow(panel)&&!syncSettingsLoading)loadSyncSettings(panel);
 }else if(result.phase==InvitePhase::cancelled)inviteStatus=tr(L"Invitation cancelled.");
 else{
  const auto reason=result.phase==InvitePhase::expired?SyncState::inviteExpired:
   fault!=SyncFault::none?faultState(fault):SyncState::inviteFailed;
  inviteStatus=syncAdvice(reason);rememberSyncFailure({},reason);
 }
 if(panel&&IsWindow(panel)&&IsWindowVisible(panel)){status=inviteStatus;InvalidateRect(panel,nullptr,FALSE);}
}
bool editRelaySettings(HWND hwnd){
 const auto current=savedRelay();
 std::wstring host=current?current->host:L"",portText=current?std::to_wstring(current->port):L"7443",keyText=current?std::wstring(current->key.begin(),current->key.end()):L"";
 if(!syncInput(hwnd,language?L"中转服务器地址":L"Relay server address",language?L"填服务器的域名或公网 IP，例如 relay.example.com":L"Domain or public IP of your relay server, e.g. relay.example.com",host,host,100))return false;
 for(auto& c:host)c=dk::sync::autoLower(c);
 while(!host.empty()&&host.back()==L' ')host.pop_back();
 if(!syncInput(hwnd,language?L"中转服务器端口":L"Relay server port",language?L"安装脚本默认使用 7443":L"The install script uses 7443 by default",portText,portText,5))return false;
 if(!syncInput(hwnd,language?L"中转访问密钥":L"Relay access key",language?L"服务器安装完成时显示的 64 位密钥":L"The 64-character key shown when the server was installed",keyText,keyText,64))return false;
 RelaySettings r{host,0,{}};
 unsigned port=0;bool digits=!portText.empty()&&portText.size()<=5;
 for(wchar_t c:portText){if(c<L'0'||c>L'9'){digits=false;break;}port=port*10+static_cast<unsigned>(c-L'0');}
 if(digits&&port&&port<=65535)r.port=static_cast<std::uint16_t>(port);
 for(wchar_t c:keyText){if(c>0x7f){r.key.clear();break;}r.key.push_back(static_cast<char>(c>=L'A'&&c<=L'F'?c-L'A'+L'a':c));}
 if(!saveRelay(r)){prompt(hwnd,language?L"中转服务器设置无效：请检查地址、端口和 64 位密钥。":L"Invalid relay settings. Check the address, port and 64-character key.",L"Daste",MB_OK);return false;}
 prompt(hwnd,language?L"中转服务器已保存。已配对的“经服务器”设备下次连接时使用新设置。":L"Relay server saved. Devices paired through the server use it on their next connection.",L"Daste",MB_OK);
 return true;
}
void startInvitation(HWND hwnd,bool listen,bool viaRelay=false){
 if(!sameDatabase()||!nativeCaptureActive())return;
 using namespace dk::sync;
 if(inviteTask.valid()){prompt(hwnd,tr(L"An invitation is already active. Cancel it first."),L"Daste",MB_OK);return;}
 if(listen&&rememberedSync().size()>=8){prompt(hwnd,language?L"已达到 8 台设备上限，请先移除不使用的设备。":L"Eight-device limit reached. Remove an unused device first.",L"Daste",MB_OK);return;}
 if(!host||!IsWindow(host)||!syncSettingsReady||syncSettingsLoading||!dk::core::validIdentity({syncDeviceId,syncCertificatePin})){
  if(!syncSettingsLoading)loadSyncSettings(hwnd);
  prompt(hwnd,tr(L"Device identity is not ready. Retry after loading."),L"Daste",MB_OK);return;
 }
 const auto db=syncHistoryPath();
 InviteRequest r;r.historyDatabasePath.assign(db.c_str(),db.size());r.local={syncDeviceId,syncCertificatePin};r.listen=listen;r.confirmed=true;r.sidecarDatabasePath=nativeSidecar();
 std::wstring code;
 if(listen){
  std::wstring address;unsigned port=0;std::string relayKey;
  if(viaRelay){
   auto relay=savedRelay();
   if(!relay&&(!editRelaySettings(hwnd)||!(relay=savedRelay())))return;
   address=relay->host;port=relay->port;relayKey=relay->key;
  }else{
   address=suggestedSyncAddress();
   if(!privateIpv4(address)&&!syncInput(hwnd,L"Local IPv4 address",L"Use this computer's Tailscale or LAN IPv4 address. Do not use 0.0.0.0.",address, address,15))return;
   port=nextInvitationPort(defaultSyncPort(),reservedListeners());
   if(!privateIpv4(address)||!port||port>65534){prompt(hwnd,tr(L"Invalid connection endpoint."),L"Daste",MB_OK);return;}
  }
  auto secret=randomInviteSecret();if(!secret){prompt(hwnd,tr(L"Could not generate secure invitation."),L"Daste",MB_OK);return;}
  const auto mode=dk::panel::PanelProfile::GetProfileLong(L"DasteSyncInviteImages",1);
  const bool images=mode!=0;
  r.invitation={r.local,address,static_cast<std::uint16_t>(port),inviteNow()+inviteLifetime,*secret,images,mode==2,viaRelay,relayKey};
  code=encodeInvite(r.invitation,inviteNow());if(code.empty())return;
 }else{
  if(!syncInput(hwnd,L"Join invitation",L"Paste the secret invitation from your other computer.",L"",code,512))return;
  auto decoded=decodeInvite(code,inviteNow());if(!decoded){prompt(hwnd,tr(L"Invalid or expired invitation."),L"Daste",MB_OK);return;}
  r.invitation=std::move(*decoded);
  if(r.invitation.inviter.id==r.local.id||r.invitation.inviter.pin==r.local.pin){prompt(hwnd,tr(L"Cannot pair this device with itself."),L"Daste",MB_OK);return;}
 }
 // Explicitly authorize identified applications or the user's saved exact allowlist.
 const auto savedAllow=dk::panel::PanelProfile::GetProfileString(L"DasteAutoAllowedApps",L"@all-known");
 const auto savedExclude=dk::panel::PanelProfile::GetProfileString(L"DasteAutoExcludedApps",L"");
 AutoCapturePolicy policy;policy.allowed=savedAllow.c_str();policy.excluded=savedExclude.c_str();
 policy.images=r.invitation.images;policy.richText=r.invitation.richText;
 if(!autoPolicyValid(policy)){prompt(hwnd,tr(L"Invalid application list."),L"Daste",MB_OK);return;}
 std::wstring consent=tr(L"Authorize one trusted device and automatic bidirectional sync to history?")+
  std::wstring(L"\n")+(r.invitation.relay?(language?L"经中转服务器 ":L"Through relay server "):L"")+r.invitation.address+L":"+std::to_wstring(r.invitation.port)+L"\n"+tr(L"Automatic sync allowed apps")+L": "+(policy.allowed==allKnownSyncApps?(language?L"所有可识别的应用（隐私与排除规则仍有效）":L"All identified applications (privacy and exclusion rules still apply)"):policy.allowed)+L"\n"+tr(L"Automatic sync excluded apps")+L": "+policy.excluded+L"\n"+(policy.richText?(language?L"文本、图片及安全富文本（双方须使用新版本）":L"Text, images and passive rich text (both devices require the new version)"):tr(policy.images?L"Text and images":L"Text only"));
 const bool resume=persistSyncProfile();
 if(resume)consent+=language?L"\n启动 Daste 时自动恢复此设备的同步，可能发送先前排队的条目。":L"\nResume sync for this device at Daste startup; previously queued clips may be sent.";
 if(prompt(hwnd,consent.c_str(),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
 const auto active=syncHistoryPath();
 if(!IsWindow(host)||!dk::sameDatabasePath(r.historyDatabasePath,std::wstring(active.c_str(),active.size()))||
    r.local!=dk::core::DeviceIdentity{syncDeviceId,syncCertificatePin})return;
 auto control=std::make_shared<InviteControl>();
 if(!SetTimer(host,inviteTimer,250,inviteTick)){prompt(hwnd,tr(L"Could not start pairing."),L"Daste",MB_OK);return;}
 inviteHost=host;pendingInvite=r;invitePolicy=policy;inviteResume=resume;inviteControl=control;
 if(!inviteTask.start([r,control]{return runPairingInvite(r,control);})){
  KillTimer(host,inviteTimer);inviteHost=nullptr;inviteControl.reset();pendingInvite={};prompt(hwnd,tr(L"Could not start pairing."),L"Daste",MB_OK);return;
 }
 inviteDisplayPending=listen;inviteStatus=tr(listen?L"Starting invitation listener.":L"Connecting to invitation.");
 InvalidateRect(hwnd,nullptr,FALSE);
}
void invitationStatus(HWND hwnd){
 if(inviteTask.valid()&&pendingInvite.listen&&inviteControl&&inviteControl->phase.load()==dk::sync::InvitePhase::listening&&inviteControl->boundPort.load()==dk::sync::invitePort(pendingInvite.invitation)){
  inviteDisplayPending=false;
  const auto code=dk::sync::encodeInvite(pendingInvite.invitation,dk::sync::inviteNow());
  if(!code.empty()){std::wstring ignored;syncInput(hwnd,L"Secret invitation (7 days)",L"Send privately to your other computer. Keep Daste running. The code is one-use. Closing this window keeps it active; use Cancel invitation to revoke.",code,ignored,512);return;}
 }
 prompt(hwnd,inviteStatus.empty()?tr(L"No active invitation."):inviteStatus.c_str(),L"Daste",MB_OK);
}

void chooseDeviceTransfer(HWND hwnd){
 using namespace dk::sync;
 if(peerConnectionTask.valid()){
  if(peerConnectionControl)peerConnectionControl->cancel();
  InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 HMENU menu=CreatePopupMenu();if(!menu)return;
 const bool active=liveSync.active();
 AppendMenuW(menu,MF_STRING|(inviteTask.valid()?MF_GRAYED:0),6983,tr(L"Create invitation"));
 AppendMenuW(menu,MF_STRING|(inviteTask.valid()?MF_GRAYED:0),6990,language?L"创建经服务器的邀请（不在同一网络时用）":L"Create invitation through server (different networks)");
 AppendMenuW(menu,MF_STRING|(inviteTask.valid()?MF_GRAYED:0),6984,tr(L"Join invitation"));
 AppendMenuW(menu,MF_STRING,6985,tr(L"Invitation status"));
 AppendMenuW(menu,MF_STRING,6991,language?L"中转服务器设置":L"Relay server settings");
 AppendMenuW(menu,MF_STRING|(inviteTask.valid()?0:MF_GRAYED),6986,tr(L"Cancel invitation"));
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING|(active?MF_GRAYED:0),6970,tr(L"Connection test"));
 AppendMenuW(menu,MF_STRING|(active?MF_GRAYED:0),6971,tr(L"Receive one text clip"));
 AppendMenuW(menu,MF_STRING|(active?MF_GRAYED:0),6972,tr(L"Receive one rich clip"));
 AppendMenuW(menu,MF_STRING,6973,tr(L"Start background connection"));
 AppendMenuW(menu,MF_STRING,6974,tr(L"Queue new Notepad text"));
 AppendMenuW(menu,MF_STRING,6975,tr(L"Start automatic text sync"));
 AppendMenuW(menu,MF_STRING,6976,tr(L"Start automatic text and image sync"));
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING,6977,tr(L"Sync status and queue"));
 AppendMenuW(menu,MF_STRING|(active?0:MF_GRAYED),6978,tr(L"Clear pending automatic queues"));
 AppendMenuW(menu,MF_STRING|(active?0:MF_GRAYED),6979,tr(L"Stop all background connections"));
 if(persistSyncProfile())AppendMenuW(menu,MF_STRING,6980,tr(L"Disable sync on startup"));
 AppendMenuW(menu,MF_STRING,6981,tr(L"Manage sync devices"));
 AppendMenuW(menu,MF_STRING,6982,tr(L"Capture diagnostics"));
 RECT r{};GetWindowRect(hwnd,&r);busy=true;
 const auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);
 if(selected==6983)startInvitation(hwnd,true);
 else if(selected==6984)startInvitation(hwnd,false);
 else if(selected==6990)startInvitation(hwnd,true,true);
 else if(selected==6991)editRelaySettings(hwnd);
 else if(selected==6985)invitationStatus(hwnd);
 else if(selected==6986&&inviteControl&&confirmOption(hwnd,L"Cancel this invitation?"))inviteControl->cancel();
 else if(selected==6970)startPeerConnection(hwnd);
 else if(selected==6971)startPeerConnection(hwnd,PeerConnectionMode::receiveText);
 else if(selected==6972)startPeerConnection(hwnd,PeerConnectionMode::receivePayload);
 else if(selected==6973)startPeerConnection(hwnd,PeerConnectionMode::probe,0,0,{},true);
 else if(selected==6974)startPeerConnection(hwnd,PeerConnectionMode::probe,0,0,{},true,true);
 else if(selected==6975)startPeerConnection(hwnd,PeerConnectionMode::probe,0,0,{},true,true,true);
 else if(selected==6976)startPeerConnection(hwnd,PeerConnectionMode::probe,0,0,{},true,true,true,true);
 else if(selected==6977)showSyncActivity(hwnd);
 else if(selected==6978&&liveSync.active()){
  if(prompt(hwnd,tr(L"Clear pending automatic deliveries for active peers? Local history and manual queues are unchanged. New copies may still be queued."),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES){autoCaptureMailbox.invalidatePending();liveSync.purge();}
 }else if(selected==6979&&liveSync.active()){
  if(prompt(hwnd,tr(!persistSyncProfile()?L"Stop native trial connections?":L"Stop all background connections and disable sync on startup?"),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES){pendingSyncRestarts.clear();clearStartupSync();liveSync.cancel();autoCaptureMailbox.invalidatePending();syncFailures.clear();lastSyncFailure=SyncState::off;}
 }else if(selected==6980){if(clearStartupSync())prompt(hwnd,tr(L"Sync on startup disabled."),L"Daste",MB_OK);}
 else if(selected==6981)manageSyncDevices(hwnd);
 else if(selected==6982)prompt(hwnd,captureDetails().c_str(),tr(L"Capture diagnostics"),MB_OK);
 InvalidateRect(hwnd,nullptr,FALSE);
}
void syncSetupSetting(HWND hwnd,int choice){
 if(syncReadOnly(choice))return;
 if(settingsPage==syncPage){
  if(choice==0){
   HMENU menu=CreatePopupMenu();if(!menu)return;
   AppendMenuW(menu,MF_STRING|(inviteTask.valid()?MF_GRAYED:0),6983,tr(L"Create invitation"));
   AppendMenuW(menu,MF_STRING|(inviteTask.valid()?MF_GRAYED:0),6990,language?L"创建经服务器的邀请（不在同一网络时用）":L"Create invitation through server (different networks)");
 AppendMenuW(menu,MF_STRING|(inviteTask.valid()?MF_GRAYED:0),6984,tr(L"Join invitation"));
   AppendMenuW(menu,MF_STRING,6985,tr(L"Invitation status"));
 AppendMenuW(menu,MF_STRING,6991,language?L"中转服务器设置":L"Relay server settings");
   AppendMenuW(menu,MF_STRING|(inviteTask.valid()?0:MF_GRAYED),6986,tr(L"Cancel invitation"));
   RECT r{};GetWindowRect(hwnd,&r);busy=true;auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
   if(selected==6983)startInvitation(hwnd,true);else if(selected==6990)startInvitation(hwnd,true,true);else if(selected==6991)editRelaySettings(hwnd);else if(selected==6984)startInvitation(hwnd,false);else if(selected==6985)invitationStatus(hwnd);else if(selected==6986&&inviteControl&&confirmOption(hwnd,L"Cancel this invitation?"))inviteControl->cancel();
   return;
  }
  if(choice==1){
   std::wstring name;
   if(syncInput(hwnd,L"Local device name",L"Choose a device label, not a credential.",syncLocalName,name)){
    const auto encoded=utf8(name);
    if(!dk::core::validDeviceName(encoded)){prompt(hwnd,tr(L"Invalid device information."),L"Daste",MB_OK);return;}
    if(syncSettingsLoading){prompt(hwnd,tr(L"Sync storage is busy. Try again shortly."),L"Daste",MB_OK);return;}
    if(name!=syncLocalName)loadSyncSettings(hwnd,encoded);
   }
  }else if(choice==2)manageSyncDevices(hwnd);
  else if(choice==3)toggleRememberedSync(hwnd);
  else if(choice==4){
   const bool on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncReceiveToClipboard",0)!=0;
   if(!on&&!confirmOption(hwnd,language?L"将接收到的可信设备同步条目自动写入本机系统剪贴板？":L"Automatically place incoming synchronized clips onto this computer's system clipboard?"))return;
   dk::panel::PanelProfile::SetProfileLong(L"DasteNativeSyncReceiveToClipboard",!on);
  }
  else if(choice==5)showSyncActivity(hwnd);
  else if(choice==6){
   HMENU menu=CreatePopupMenu();if(!menu)return;
   AppendMenuW(menu,MF_STRING,6987,tr(L"Sync details"));AppendMenuW(menu,MF_STRING,6988,tr(L"Pairing preparation"));AppendMenuW(menu,MF_STRING,6989,tr(L"Local device ID"));
   RECT r{};GetWindowRect(hwnd,&r);busy=true;auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
   if(selected==6987)goSettingsPage(hwnd,syncDetailsPage);else if(selected==6988)goSettingsPage(hwnd,syncDevicesPage);else if(selected==6989){

   if(!syncSettingsReady||syncSettingsLoading||!dk::core::validPin(syncCertificatePin)){prompt(hwnd,tr(L"Local certificate unavailable."),L"Daste",MB_OK);return;}
   std::wstring info=std::wstring(tr(L"Local device ID"))+L": "+wide(syncDeviceId)+L"\n"+tr(L"Certificate fingerprint")+L":\n";
   for(std::size_t n=0;n<syncCertificatePin.size();n+=16)info+=wide(syncCertificatePin.substr(n,16))+L"\n";
   info+=tr(L"Verify the full fingerprint on both devices.");prompt(hwnd,info.c_str(),L"Daste",MB_OK);
   std::wstring ignored;syncInput(hwnd,L"Public pairing code",L"Copy this code to the other device. It is not a secret and does not grant trust.",dk::sync::pairingCode({syncDeviceId,syncCertificatePin}),ignored,210);return;
   }
  }
  else if(choice==7)goSettingsPage(hwnd,systemPage);
  return;
 }
 if(settingsPage==syncDetailsPage){
  if(choice==0){auto v=editCoreNumber(hwnd,L"Default sync port",defaultSyncPort(),65534);if(v>=1)dk::panel::PanelProfile::SetProfileLong(L"DasteNativeDefaultSyncPort",v);return;}
  if(choice==1){
   HMENU menu=CreatePopupMenu();if(!menu)return;
   const auto mode=dk::panel::PanelProfile::GetProfileLong(L"DasteSyncInviteImages",1);
   const wchar_t* names[]={language?L"仅文本":L"Text only",language?L"文本和图片":L"Text and images",language?L"文本、图片及安全富文本":L"Text, images and passive rich text"};
   for(int i=0;i<3;++i)AppendMenuW(menu,MF_STRING|(mode==i?MF_CHECKED:0),7290+i,names[i]);
   RECT r{};GetWindowRect(hwnd,&r);busy=true;auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
   if(selected>=7290&&selected<=7292)dk::panel::PanelProfile::SetProfileLong(L"DasteSyncInviteImages",selected-7290);return;
  }
  if(choice==2){dk::panel::PanelProfile::SetProfileLong(L"DasteNativeSyncNotifyOnReceive",!dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncNotifyOnReceive",0));return;}
  if(choice==3){dk::panel::PanelProfile::SetProfileLong(L"DasteNativeSyncAppendSender",!dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncAppendSender",1));return;}
  if(choice==4){
   const bool on=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeSyncErrorLog",0)!=0;
   if(!on&&!confirmOption(hwnd,language?L"将同步错误码和时间戳记录到本机 sync.log？不包含任何剪贴板内容或密钥。":L"Log sync error codes and timestamps locally to sync.log? Clipboard content and keys are excluded."))return;
   dk::panel::PanelProfile::SetProfileLong(L"DasteNativeSyncErrorLog",!on);return;
  }
  if(choice==5||choice==6){
   const auto key=choice==5?L"DasteAutoAllowedApps":L"DasteAutoExcludedApps";
   auto initial=dk::panel::PanelProfile::GetProfileString(key,choice==5?L"@all-known":L"");
   std::wstring value;
   if(!syncInput(hwnd,choice==5?L"Automatic sync allowed apps":L"Automatic sync excluded apps",
     choice==5?(language?L"@all-known 表示所有可识别应用，也可以输入以分号分隔的 exe 名称。仅用于新邀请。":L"@all-known means all identified apps, or use semicolon-separated exe names. Applies to new invitations."):
     (language?L"输入以分号分隔的 exe 名称。仅用于新邀请。":L"Semicolon-separated exe names. Applies to new invitations."),initial.c_str(),value))return;
   dk::sync::AutoCapturePolicy policy;
   policy.allowed=choice==5?value:std::wstring(dk::panel::PanelProfile::GetProfileString(L"DasteAutoAllowedApps",L"@all-known").c_str());
   policy.excluded=choice==6?value:std::wstring(dk::panel::PanelProfile::GetProfileString(L"DasteAutoExcludedApps",L"").c_str());
   if(!dk::sync::autoPolicyValid(policy)){prompt(hwnd,tr(L"Invalid application list."),L"Daste",MB_OK);return;}
   dk::panel::PanelProfile::SetProfileString(key,value);return;
  }
  if(choice==7){goSettingsPage(hwnd,syncPage);return;}
  return;
 }
 if(choice==7){goSettingsPage(hwnd,syncPage);return;}
 if(choice==6){chooseDeviceTransfer(hwnd);return;}
 if(choice==0){manageSyncDevices(hwnd);return;}
 if(choice==1){
  if(syncSetup.drafts().size()>=dk::core::SyncSetup::limit){prompt(hwnd,tr(L"Device draft limit reached."),L"Daste",MB_OK);return;}
  std::wstring name,code;
  if(!syncInput(hwnd,L"Remote device name",L"Choose a device label, not a credential.",L"",name)||
     !syncInput(hwnd,L"Public pairing code",L"Paste the public pairing code from the other device.",L"",code,210))return;
  const auto identity=dk::sync::parsePairingCode(code);
  if(!identity||!syncSetup.add({*identity,utf8(name)})){
   prompt(hwnd,tr(L"Invalid or duplicate device information."),L"Daste",MB_OK|MB_ICONWARNING);return;
  }
  prompt(hwnd,tr(L"Device draft saved for this session. Pairing and transfer are not active."),L"Daste",MB_OK);return;
 }
 if(choice==5){if(!syncSetup.drafts().empty()&&confirmOption(hwnd,L"Clear all device drafts for this session?"))syncSetup.clear();return;}
 if(choice==4){
  if(!syncSettingsReady||syncSettingsLoading||syncTrustedPeers.empty())return;
  const auto peers=syncTrustedPeers;
  HMENU menu=CreatePopupMenu();if(!menu)return;
  for(std::size_t i=0;i<peers.size();++i){
   auto label=wide(peers[i].name);for(auto& ch:label)if(ch==L'&')ch=L'+';
   label+=L" / "+wide(peers[i].device.id);AppendMenuW(menu,MF_STRING,6900+i,label.c_str());
  }
  RECT r{};GetWindowRect(hwnd,&r);busy=true;
  auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);
  busy=false;DestroyMenu(menu);
  if(selected<6900||selected-6900>=peers.size())return;
  const auto peer=peers[selected-6900].device;
  if(!confirmOption(hwnd,L"Revoke this trusted device and discard its pending transfers?"))return;
  forgetStartupPeer(peer);forgetRememberedPeer(peer);liveSync.cancelPeer(peer);dk::sync::autoCaptureMailbox.invalidatePending();
  dk::sync::win::WindowsSyncSettingsRequest request;
  request.revokePeer=peer;request.expectedLocal={syncDeviceId,syncCertificatePin};request.explicitlyConfirmed=true;
  loadSyncSettings(hwnd,{},std::move(request));return;
 }
 if(choice<2||choice>3)return;
 int index=chooseSyncDraft(hwnd);if(index<0)return;
 const auto draft=syncSetup.drafts()[static_cast<std::size_t>(index)];
 if(choice==2){
  std::wstring info=std::wstring(tr(L"Remote device name"))+L": "+wide(draft.name)+L"\n"+tr(L"Remote device ID")+L": "+wide(draft.device.id)+L"\n"+tr(L"Certificate fingerprint")+L":\n";
  for(std::size_t n=0;n<draft.device.pin.size();n+=16){info+=wide(draft.device.pin.substr(n,16));info+=L"\n";}
  if(!syncSettingsReady||syncSettingsLoading||!dk::core::validPin(syncCertificatePin)){prompt(hwnd,tr(L"Local certificate unavailable."),L"Daste",MB_OK);return;}
  const auto started=dk::core::PairingSession::Clock::now();
  info+=tr(L"Verify the ID and full fingerprint directly on the other device. Trust does not start transfer.");
  if(prompt(hwnd,info.c_str(),tr(L"Verify and trust device"),MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
  std::wstring verifiedId,verifiedPin;
  if(!syncInput(hwnd,L"Remote device ID",L"Enter the ID from the other device.",L"",verifiedId)||
     !syncInput(hwnd,L"Certificate fingerprint",L"Enter the full 64-character SHA-256 fingerprint.",L"",verifiedPin))return;
  auto p=utf8(verifiedPin);for(char& ch:p)if(ch>='A'&&ch<='F')ch=char(ch-'A'+'a');
  dk::sync::win::WindowsSyncSettingsRequest request;
  request.candidate=draft;request.independentlyVerified={utf8(verifiedId),std::move(p)};
  request.expectedLocal={syncDeviceId,syncCertificatePin};request.pairingStarted=started;request.explicitlyConfirmed=true;
  loadSyncSettings(hwnd,{},std::move(request));return;
 }
 if(choice==3){std::wstring name;if(syncInput(hwnd,L"Rename device draft",L"Choose a device label, not a credential.",wide(draft.name),name)&&!syncSetup.rename(static_cast<std::size_t>(index),utf8(name)))prompt(hwnd,tr(L"Invalid device information."),L"Daste",MB_OK);}

}

} // namespace dk_native
