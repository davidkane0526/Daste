#pragma once

#include "WindowsStandaloneSync.h"
#include "SettingsResource.h"
#include "../Services/BackgroundTask.h"
#include "../Services/WindowsSyncSettingsJob.h"

namespace dk::standalone {

class SyncDialog {
    using SettingsRequest=sync::win::WindowsSyncSettingsRequest;
    using SettingsResult=sync::win::WindowsSyncSettingsResult;
    using Phase=sync::SyncServicePhase;
    std::wstring path_;
    std::int64_t clip_;
    std::function<void()> committed_;
    BackgroundTaskGate settingsGate_,sessionGate_;
    BackgroundTaskSlot<SettingsResult> settings_{settingsGate_};
    BackgroundTaskSlot<sync::SyncServiceResult> session_{sessionGate_};
    std::shared_ptr<sync::SyncServiceControl> control_;
    SettingsResult identity_;
    static constexpr UINT_PTR timer=1;

    static std::wstring field(HWND dialog,int id,int limit) {
        std::wstring value(static_cast<std::size_t>(limit)+1,L'\0');
        value.resize(GetDlgItemTextW(dialog,id,value.data(),limit+1));return value;
    }
    static void status(HWND dialog,const wchar_t* message) {
        SetDlgItemTextW(dialog,IDC_SYNC_STATUS,message);
    }
    core::DeviceIdentity own() const {return {identity_.deviceId,identity_.certificatePin};}
    const core::PairCandidate* selected(HWND dialog) const {
        const auto index=SendDlgItemMessageW(dialog,IDC_TRUSTED_PEER,CB_GETCURSEL,0,0);
        return index>=0&&static_cast<std::size_t>(index)<identity_.trustedPeers.size()?&identity_.trustedPeers[index]:nullptr;
    }
    void enable(HWND dialog) const {
        const bool ready=identity_.ready&&!settings_.valid(),running=session_.valid();
        EnableWindow(GetDlgItem(dialog,IDC_PAIR_PEER),ready&&!running);
        EnableWindow(GetDlgItem(dialog,IDC_REVOKE_PEER),ready&&selected(dialog));
        for(const auto id:{IDC_SYNC_CONNECT,IDC_SYNC_LISTEN})
            EnableWindow(GetDlgItem(dialog,id),ready&&!running&&selected(dialog));
        EnableWindow(GetDlgItem(dialog,IDC_SYNC_STOP),running);
        EnableWindow(GetDlgItem(dialog,IDC_SYNC_PURGE),running);
        EnableWindow(GetDlgItem(dialog,IDC_SYNC_AUTOMATIC),!running);
        EnableWindow(GetDlgItem(dialog,IDC_SYNC_IMAGES),!running);
        const bool editPolicy=!running&&IsDlgButtonChecked(dialog,IDC_SYNC_AUTOMATIC)==BST_CHECKED;
        EnableWindow(GetDlgItem(dialog,IDC_SYNC_ALLOWED),editPolicy);
        EnableWindow(GetDlgItem(dialog,IDC_SYNC_EXCLUDED),editPolicy);
    }
    bool load(HWND dialog,SettingsRequest request={}) {
        request.historyDatabasePath=path_;
        request.sidecarDatabasePath=path_+L".sync.db";
        if(!settings_.start([request=std::move(request)]{return sync::win::runWindowsSyncSettingsJob(request);})){
            status(dialog,L"Could not start the device settings task.");return false;
        }
        enable(dialog);return true;
    }
    void pair(HWND dialog) {
        if(!identity_.ready||settings_.valid()||session_.valid())return;
        const auto candidate=sync::parsePairingCode(field(dialog,IDC_PEER_PAIR_CODE,210));
        auto pin=sync::startupAscii(field(dialog,IDC_VERIFIED_PIN,64));
        for(auto& c:pin)if(c>='A'&&c<='F')c=static_cast<char>(c-'A'+'a');
        if(!candidate||candidate->pin!=pin){
            status(dialog,L"Compare the device ID and enter the matching fingerprint from the other device.");return;
        }
        const auto question=L"Trust this device only if its other screen shows the same device ID and full fingerprint.\n\n"
            +sync::startupWide(candidate->id)+L"\n"+sync::startupWide(pin);
        const auto started=core::PairingSession::Clock::now();
        if(MessageBoxW(dialog,question.c_str(),L"Verify paired device",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
        SettingsRequest request;
        request.candidate=core::PairCandidate{*candidate,"Paired Windows device"};
        request.independentlyVerified={candidate->id,std::move(pin)};
        request.expectedLocal=own();request.explicitlyConfirmed=true;request.pairingStarted=started;
        load(dialog,std::move(request));
    }
    void revoke(HWND dialog) {
        const auto* peer=selected(dialog);
        if(!identity_.ready||settings_.valid()||!peer)return;
        if(MessageBoxW(dialog,L"Revoke trust for this device?",L"Secure clipboard sync",
                       MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
        if(control_)control_->cancel();
        SettingsRequest request;request.expectedLocal=own();request.revokePeer=peer->device;request.explicitlyConfirmed=true;
        load(dialog,std::move(request));
    }
    void start(HWND dialog,bool listen) {
        const auto* peer=selected(dialog);
        if(!identity_.ready||settings_.valid()||session_.valid()||!peer)return;
        const auto address=field(dialog,IDC_SYNC_ADDRESS,15);
        BOOL validPort=FALSE;
        const auto port=GetDlgItemInt(dialog,IDC_SYNC_PORT,&validPort,FALSE);
        if(!sync::privateIpv4(address)||!validPort||!port||port>65535){
            status(dialog,L"Enter a private IPv4 address and a port from 1 to 65535.");return;
        }
        const auto selectedClip=listen?0:clip_;
        std::wstring consent=selectedClip?
            L"Send the selected clip and allow this paired device to add clips to your history during this session?"
            :L"Allow this paired device to add clips to your history and resume queued transfers during this session?";
        const bool automatic=IsDlgButtonChecked(dialog,IDC_SYNC_AUTOMATIC)==BST_CHECKED;
        sync::AutoCapturePolicy policy;
        policy.images=IsDlgButtonChecked(dialog,IDC_SYNC_IMAGES)==BST_CHECKED;
        if(automatic){
            policy.allowed=field(dialog,IDC_SYNC_ALLOWED,128);
            policy.excluded=field(dialog,IDC_SYNC_EXCLUDED,128);
            if(!sync::autoPolicyValid(policy)){
                status(dialog,L"Separate .exe application names with semicolons.");return;
            }
            consent+=L"\n\nNew supported clips from "+policy.allowed+L" will be sent automatically.";
            if(!policy.excluded.empty())consent+=L" Excluded: "+policy.excluded+L".";
        }
        if(MessageBoxW(dialog,consent.c_str(),L"Start encrypted sync",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
        sync::SyncServiceRequest request;
        request.historyDatabasePath=path_;request.sidecarDatabasePath=path_+L".sync.db";
        request.address=address;request.port=static_cast<std::uint16_t>(port);
        request.role=listen?sync::PeerConnectionRole::listen:sync::PeerConnectionRole::connect;
        request.local=own();request.peer=peer->device;
        request.explicitlyConfirmed=true;request.automaticTextTransfer=true;
        request.queueNewNotepadText=automatic;
        request.capturePolicy=std::move(policy);
        control_=std::make_shared<sync::SyncServiceControl>();
        if(!session_.start([request,control=control_,selectedClip,committed=committed_]{
            return runStandaloneSync(request,control,selectedClip,committed);
        })){control_.reset();status(dialog,L"Could not start the sync session.");}
        else status(dialog,L"Starting pinned TLS session...");
        enable(dialog);
    }
    void poll(HWND dialog) {
        using namespace std::chrono_literals;
        if(settings_.valid()&&settings_.wait_for(0ms)==std::future_status::ready){
            try{identity_=settings_.get();}catch(...){identity_={};}
            const auto code=sync::pairingCode(own());
            SetDlgItemTextW(dialog,IDC_OWN_PAIR_CODE,code.c_str());
            SendDlgItemMessageW(dialog,IDC_TRUSTED_PEER,CB_RESETCONTENT,0,0);
            for(const auto& peer:identity_.trustedPeers){
                const auto label=sync::startupWide(peer.device.id);
                SendDlgItemMessageW(dialog,IDC_TRUSTED_PEER,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
            }
            if(!identity_.trustedPeers.empty())SendDlgItemMessageW(dialog,IDC_TRUSTED_PEER,CB_SETCURSEL,0,0);
            if(!identity_.ready)status(dialog,L"Device identity or trust storage is unavailable.");
            else if(identity_.trustChangeRequested)status(dialog,identity_.trustChangeSucceeded?L"Device trust updated.":L"Device trust was unchanged.");
            else status(dialog,L"Pair both devices before connecting.");
            enable(dialog);
        }
        if(session_.valid()&&session_.wait_for(0ms)==std::future_status::ready){
            auto phase=Phase::failed;
            try{phase=session_.get().phase;}catch(...){}
            control_.reset();enable(dialog);
            status(dialog,phase==Phase::stopped?L"Sync stopped.":L"Sync could not establish authorized transfer.");
        }
        if(control_){
            switch(control_->phase.load()){
            case Phase::listening:status(dialog,L"Listening for the paired device over pinned TLS.");break;
            case Phase::online:{
                const auto message=L"Encrypted session. Sent: "+std::to_wstring(control_->sentClips.load())+
                    L"  Received: "+std::to_wstring(control_->receivedClips.load())+
                    L"  Pending: "+std::to_wstring(control_->pendingClips.load());
                status(dialog,message.c_str());break;
            }
            case Phase::backoff:status(dialog,L"Connection interrupted. Retrying the paired device.");break;
            default:break;
            }
        }
    }
    static INT_PTR CALLBACK proc(HWND dialog,UINT message,WPARAM w,LPARAM l) {
        auto* self=reinterpret_cast<SyncDialog*>(GetWindowLongPtrW(dialog,DWLP_USER));
        if(message==WM_INITDIALOG){
            self=reinterpret_cast<SyncDialog*>(l);
            SetWindowLongPtrW(dialog,DWLP_USER,reinterpret_cast<LONG_PTR>(self));
            SendDlgItemMessageW(dialog,IDC_PEER_PAIR_CODE,EM_SETLIMITTEXT,210,0);
            SendDlgItemMessageW(dialog,IDC_VERIFIED_PIN,EM_SETLIMITTEXT,64,0);
            SendDlgItemMessageW(dialog,IDC_SYNC_ADDRESS,EM_SETLIMITTEXT,15,0);
            SendDlgItemMessageW(dialog,IDC_SYNC_PORT,EM_SETLIMITTEXT,5,0);
            SendDlgItemMessageW(dialog,IDC_SYNC_ALLOWED,EM_SETLIMITTEXT,128,0);
            SendDlgItemMessageW(dialog,IDC_SYNC_EXCLUDED,EM_SETLIMITTEXT,128,0);
            SetDlgItemTextW(dialog,IDC_SYNC_ALLOWED,L"notepad.exe");
            SetDlgItemInt(dialog,IDC_SYNC_PORT,37941,FALSE);
            if(self->clip_)SetDlgItemTextW(dialog,IDC_SYNC_CONNECT,L"Send and connect");
            if(!SetTimer(dialog,timer,200,nullptr)){EndDialog(dialog,IDCANCEL);return TRUE;}
            self->enable(dialog);self->load(dialog);return TRUE;
        }
        if(!self)return FALSE;
        if(message==WM_TIMER&&w==timer){self->poll(dialog);return TRUE;}
        if(message==WM_CLOSE||(message==WM_COMMAND&&LOWORD(w)==IDCANCEL)){
            if(self->control_)self->control_->cancel();
            KillTimer(dialog,timer);EndDialog(dialog,IDCANCEL);return TRUE;
        }
        if(message==WM_COMMAND){
            switch(LOWORD(w)){
            case IDC_PAIR_PEER:self->pair(dialog);return TRUE;
            case IDC_REVOKE_PEER:self->revoke(dialog);return TRUE;
            case IDC_SYNC_CONNECT:self->start(dialog,false);return TRUE;
            case IDC_SYNC_LISTEN:self->start(dialog,true);return TRUE;
            case IDC_SYNC_STOP:if(self->control_)self->control_->cancel();return TRUE;
            case IDC_SYNC_PURGE:
                if(self->control_&&MessageBoxW(dialog,L"Clear this device's queued clipboard transfers? A transfer already in progress may finish.",
                    L"Secure clipboard sync",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES&&self->control_){
                    sync::autoCaptureMailbox.invalidatePending();
                    self->control_->purgeAutomatic.store(true);
                }
                return TRUE;
            case IDC_TRUSTED_PEER:case IDC_SYNC_AUTOMATIC:self->enable(dialog);return TRUE;
            default:break;
            }
        }
        return FALSE;
    }
public:
    SyncDialog(std::wstring path,std::int64_t clip,std::function<void()> committed)
        :path_(std::move(path)),clip_(clip),committed_(std::move(committed)){}
    void run(HWND owner) {
        DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_SYNC),owner,proc,reinterpret_cast<LPARAM>(this));
        if(control_)control_->cancel();
        session_.drain();settings_.drain();
    }
};

}
