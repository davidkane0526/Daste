#pragma once
#include "../Storage/NativeSettingsStore.h"
#include "../Storage/NativeEngineCompatibility.h"
#include "../Adapters/Win32NativeShell.h"
#include "../Adapters/Win32StartupPort.h"
#include "Win32NativeRuntime.h"
namespace dk::app {
// Own concrete platform adapters without MFC. UI actions are host-supplied.
// Capture status only reflects actual native worker activation, not requested
// settings. A host must perform a gated restart to change capture state.
class NativeCaptureStatus final:public ICaptureControl{
 std::atomic_bool requested_{false};bool connected_=false;
public:
 bool requested()override{return requested_.load();}
 const std::atomic_bool* captureEnabled()const noexcept{return &requested_;}
 bool connected()override{return connected_;}
 void setRequested(bool enabled)override{requested_.store(enabled);}
 void connected(bool value)noexcept{connected_=value;}
};
class Win32NativePlatform{
 NativeSettingsStore settings_;
 NativeHistoryLocation location_;
 NativeEngineCompatibility engine_;
 NativeCaptureStatus status_;
 win32::StartupPort startup_;
 win32::NativeShell shell_;
 win32::Win32ClipboardPayloadWriter writer_;
public:
 Win32NativePlatform(const std::string& path,std::u16string nativePath):settings_(path),location_(std::move(nativePath)),engine_(path,settings_),shell_(settings_,path){}
 NativeBackendPorts ports()noexcept{return {settings_,location_,shell_.shortcuts(),startup_,status_,engine_,writer_};}
 NativeCaptureStatus& captureStatus()noexcept{return status_;}
 win32::NativeShell& shell()noexcept{return shell_;}
};
}
