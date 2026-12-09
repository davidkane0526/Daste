#pragma once
#include "NativeBackend.h"
#include "../Adapters/Win32NativeCaptureSession.h"
#include "../Adapters/Win32ClipboardPayloadWriter.h"
namespace dk::app {
// Native composition candidate, not a second executable. Owner thread owns
// OLE and the writer; the supplied UI consumes the same IApplicationBackend.
// No implicit listener, no legacy profile reuse. UI and services must drain
// before stop/destruction; true authorization is necessary but not a claim
// that legacy capture has been stopped.
class Win32NativeRuntime{
 std::string path_;
 win32::Win32ClipboardPayloadWriter writer_;
 BackendOwner backend_;
 NativeHistoryStore captureStore_;
 win32::NativeCaptureSession capture_;
public:
 Win32NativeRuntime(std::string path,NativeBackendPorts ports,sync::CapturePolicy policy,
                    void(*notify)(void*,std::int64_t)noexcept=nullptr,void* context=nullptr,
                    sync::ICaptureCommitPort* sync=nullptr)
 :path_(std::move(path)),
  backend_(std::make_unique<NativeBackend>(path_,NativeBackendPorts{ports.settings,ports.location,ports.shortcuts,ports.startup,ports.capture,ports.engine,writer_})),
  captureStore_(path_),capture_(captureStore_,std::move(policy),notify,context,sync,path_){}
 IApplicationBackend& backend()noexcept{return backend_.backend();}
 bool start(bool explicitlyAuthorized,bool legacyListenerStopped)noexcept{return explicitlyAuthorized&&legacyListenerStopped&&capture_.start(true);}
 bool pump()noexcept{return capture_.pump();}
 bool stop()noexcept{return capture_.stop();}
};
}
