#pragma once
#include <windows.h>
#include <d3d11.h>
#include <d2d1.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <atomic>
#include <cwchar>
namespace dk::display {
// Which device draws the panel, menus and dialogs. The user chooses automatic or
// gpu in Settings > Layout; DASTE_RENDER_DEVICE overrides that for comparisons:
// "gpu" always asks for hardware, "warp" never does.
enum class RenderDevice { automatic, gpu, warp };
inline RenderDevice parseRenderDevice(const wchar_t* value)noexcept{
 if(value&&_wcsicmp(value,L"gpu")==0)return RenderDevice::gpu;
 if(value&&_wcsicmp(value,L"warp")==0)return RenderDevice::warp;
 return RenderDevice::automatic;
}
inline std::atomic<RenderDevice> chosenRenderDevice{RenderDevice::automatic};
// Surfaces created from now on follow the choice; existing ones keep theirs.
inline void chooseRenderDevice(bool gpu)noexcept{chosenRenderDevice=gpu?RenderDevice::gpu:RenderDevice::automatic;}
inline RenderDevice renderDevicePreference()noexcept{
 static const RenderDevice override_=[]{
  wchar_t value[8]{};const DWORD n=GetEnvironmentVariableW(L"DASTE_RENDER_DEVICE",value,8);
  return parseRenderDevice(n&&n<8?value:nullptr);
 }();
 return override_==RenderDevice::automatic?chosenRenderDevice.load():override_;
}
// Painting is event-driven and small, and DWM does the blur and the composition
// on the GPU either way. A hardware device loads the whole GPU driver into the
// process for that (measured on a hybrid laptop: private memory 205 MiB on the
// discrete GPU, 120 MiB on the integrated one), so SDR surfaces are drawn by
// WARP, Windows' software rasteriser. The HDR pass converts every pixel of every
// frame, so it stays on the minimum-power GPU.
inline bool softwareFirst(RenderDevice preference,bool hdr)noexcept{
 return preference==RenderDevice::warp||(preference==RenderDevice::automatic&&!hdr);
}
// Legacy D2D targets (solid panel, dialog controls) follow the same choice.
inline D2D1_RENDER_TARGET_TYPE legacyTargetType()noexcept{
 return renderDevicePreference()==RenderDevice::gpu?D2D1_RENDER_TARGET_TYPE_DEFAULT:D2D1_RENDER_TARGET_TYPE_SOFTWARE;
}
inline bool isSoftwareAdapter(IDXGIAdapter* adapter)noexcept{
 DXGI_ADAPTER_DESC desc{};
 return adapter&&SUCCEEDED(adapter->GetDesc(&desc))&&desc.VendorId==0x1414&&desc.DeviceId==0x8c;
}
inline Microsoft::WRL::ComPtr<IDXGIAdapter1> minimumPowerAdapter()noexcept{
 Microsoft::WRL::ComPtr<IDXGIFactory6> factory;
 if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return nullptr;
 for(UINT i=0;i<16;++i){
  Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
  if(FAILED(factory->EnumAdapterByGpuPreference(i,DXGI_GPU_PREFERENCE_MINIMUM_POWER,IID_PPV_ARGS(adapter.GetAddressOf()))))break;
  DXGI_ADAPTER_DESC1 desc{};
  if(SUCCEEDED(adapter->GetDesc1(&desc))&&!(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE))return adapter;
 }
 return nullptr;
}
// On a hybrid laptop the default adapter can be the discrete GPU: prefer the
// minimum-power hardware adapter, then the default one. DWM composes across
// adapters, so the output monitor need not match.
inline HRESULT createHardwareDevice(UINT flags,ID3D11Device** out)noexcept{
 HRESULT hr=E_FAIL;
 if(auto adapter=minimumPowerAdapter())
  hr=D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,flags,nullptr,0,D3D11_SDK_VERSION,out,nullptr,nullptr);
 if(FAILED(hr))hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,flags,nullptr,0,D3D11_SDK_VERSION,out,nullptr,nullptr);
 return hr;
}
inline HRESULT createSoftwareDevice(UINT flags,ID3D11Device** out)noexcept{
 return D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,flags,nullptr,0,D3D11_SDK_VERSION,out,nullptr,nullptr);
}
inline HRESULT createRenderDevice(UINT flags,bool hdr,ID3D11Device** out)noexcept{
 const bool software=softwareFirst(renderDevicePreference(),hdr);
 HRESULT hr=software?createSoftwareDevice(flags,out):createHardwareDevice(flags,out);
 if(FAILED(hr))hr=software?createHardwareDevice(flags,out):createSoftwareDevice(flags,out);
 return hr;
}
}
