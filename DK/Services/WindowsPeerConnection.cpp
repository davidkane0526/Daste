// Separate from the Ditto/MFC PCH and the C++17 UI.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "WindowsPeerConnectionJob.h"
namespace dk::sync {
PeerConnectionResult runPeerConnection(const PeerConnectionRequest& request,
    const std::shared_ptr<PeerConnectionControl>& control) noexcept {
 return win::runWindowsPeerConnectionJob(request,control);
}
}
