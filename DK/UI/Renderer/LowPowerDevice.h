#pragma once
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
namespace dk::display {
// Daste draws a clipboard panel; it never needs a performance GPU. On a hybrid
// laptop the default adapter can be the discrete GPU, whose driver then stays
// in the process (measured: about 85 MB more private memory) and keeps that GPU
// awake. Prefer the minimum-power hardware adapter, then the default adapter,
// then WARP. DWM composes across adapters, so the output monitor need not match.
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
inline HRESULT createLowPowerDevice(UINT flags,ID3D11Device** out)noexcept{
 HRESULT hr=E_FAIL;
 if(auto adapter=minimumPowerAdapter())
  hr=D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,flags,nullptr,0,D3D11_SDK_VERSION,out,nullptr,nullptr);
 if(FAILED(hr))hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,flags,nullptr,0,D3D11_SDK_VERSION,out,nullptr,nullptr);
 if(FAILED(hr))hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,flags,nullptr,0,D3D11_SDK_VERSION,out,nullptr,nullptr);
 return hr;
}
}
