// Separate from the Ditto/MFC PCH and the C++17 UI.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "WindowsPeerConnectionJob.h"
#include "WindowsSyncService.h"
#include "WindowsPairingInvite.h"
#include "../Adapters/WindowsNativeTrialArchive.h"
namespace dk::sync {
std::optional<std::string> randomInviteSecret(){return win::createInviteSecret();}
std::wstring suggestedSyncAddress(){return win::defaultSyncAddress();}
InviteResult runPairingInvite(const InviteRequest& r,const std::shared_ptr<InviteControl>& c)noexcept{return win::runWindowsPairingInvite(r,c);}
PeerConnectionResult runPeerConnection(const PeerConnectionRequest& request,
    const std::shared_ptr<PeerConnectionControl>& control) noexcept {
 return win::runWindowsPeerConnectionJob(request,control);
}
SyncServiceResult runSyncService(const SyncServiceRequest& request,const std::shared_ptr<SyncServiceControl>& control) noexcept {
 return win::runWindowsSyncService(request,control);
}
}

namespace dk::app {
NativeArchiveResult prepareNativeTrialArchive(const std::wstring& source)noexcept{return nativeTrialArchive(source,false);}
NativeArchiveResult rollbackNativeTrialArchive(const std::wstring& source)noexcept{return nativeTrialArchive(source,true);}
std::shared_ptr<IHistoryReadSession> openNativeArchiveReader(const std::wstring& source)noexcept{try{return std::make_shared<NativeArchiveReadSession>(source);}catch(...){return {};}}
}
