#pragma once
#include "DisplayCapability.h"
#include <windows.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <vector>
#include <cwchar>
#pragma comment(lib,"dxgi.lib")
namespace dk::display {
struct Snapshot {
 HMONITOR monitor=nullptr;
 Capability capability;
 wchar_t name[CCHDEVICENAME]{};
};
inline Snapshot query(HMONITOR monitor) noexcept {
 Snapshot result{};result.monitor=monitor;
 try{
  MONITORINFOEXW info{};info.cbSize=sizeof(info);
  if(!monitor||!GetMonitorInfoW(monitor,reinterpret_cast<MONITORINFO*>(&info)))return result;
  wcsncpy_s(result.name,CCHDEVICENAME,info.szDevice,_TRUNCATE);
  // Match the actual GDI source to one active display target. Mirrored paths
  // are ambiguous; never choose one arbitrarily for color/white calibration.
  std::vector<DISPLAYCONFIG_PATH_INFO> paths;
  std::vector<DISPLAYCONFIG_MODE_INFO> modes;
  bool found=false;
  for(int attempt=0;attempt<3;++attempt){
   UINT32 pc=0,mc=0;
   if(GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&pc,&mc)!=ERROR_SUCCESS||!pc||pc>256||mc>1024)break;
   paths.resize(pc);modes.resize(mc);
   const LONG rc=QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&pc,paths.data(),&mc,modes.data(),nullptr);
   if(rc==ERROR_INSUFFICIENT_BUFFER)continue;
   if(rc!=ERROR_SUCCESS)break;
   paths.resize(pc);found=true;break;
  }
  if(found){
   const DISPLAYCONFIG_PATH_TARGET_INFO* target=nullptr;unsigned matches=0;
   for(const auto& p:paths){
    DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
    source.header.type=DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;source.header.size=sizeof(source);
    source.header.adapterId=p.sourceInfo.adapterId;source.header.id=p.sourceInfo.id;
    if(DisplayConfigGetDeviceInfo(&source.header)==ERROR_SUCCESS&&_wcsicmp(source.viewGdiDeviceName,info.szDevice)==0){++matches;target=&p.targetInfo;}
   }
   if(matches==1&&target){
    result.capability.topologyKnown=true;
    // Read-only WinGDI DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 (type 15).
    // Keep the ABI local: older SDKs and Win10 targets omit this declaration.
    struct ColorInfo2 { DISPLAYCONFIG_DEVICE_INFO_HEADER header;UINT32 flags,encoding,bits,mode; };
    static_assert(sizeof(ColorInfo2)==36);
    ColorInfo2 ac2{};
    ac2.header.type=static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(15);ac2.header.size=sizeof(ac2);
    ac2.header.adapterId=target->adapterId;ac2.header.id=target->id;
    if(DisplayConfigGetDeviceInfo(&ac2.header)==ERROR_SUCCESS){
     result.capability.advancedColor2(ac2.flags,ac2.mode);
    }else{
     DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO ac{};
     ac.header.type=DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO;ac.header.size=sizeof(ac);
     ac.header.adapterId=target->adapterId;ac.header.id=target->id;
     if(DisplayConfigGetDeviceInfo(&ac.header)==ERROR_SUCCESS){
      result.capability.advancedKnown=true;result.capability.advancedSupported=ac.advancedColorSupported!=0;result.capability.advancedEnabled=ac.advancedColorEnabled!=0;
     }
    }
    DISPLAYCONFIG_SDR_WHITE_LEVEL white{};
    white.header.type=DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL;white.header.size=sizeof(white);
    white.header.adapterId=target->adapterId;white.header.id=target->id;
    if(DisplayConfigGetDeviceInfo(&white.header)==ERROR_SUCCESS&&white.SDRWhiteLevel>0){
     result.capability.whiteKnown=true;result.capability.whiteLevel=white.SDRWhiteLevel;
    }
   }
  }
  // Advanced Color can mean WCG rather than HDR. DXGI PQ output is reported
  // separately. Do not infer HDR capability from bit depth alone.
  Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
  if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return result;
  for(UINT i=0;i<32;++i){
   Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
   if(FAILED(factory->EnumAdapters1(i,adapter.GetAddressOf())))break;
   for(UINT j=0;j<32;++j){
    Microsoft::WRL::ComPtr<IDXGIOutput> output;
    if(FAILED(adapter->EnumOutputs(j,output.GetAddressOf())))break;
    DXGI_OUTPUT_DESC desc{};
    if(FAILED(output->GetDesc(&desc))||desc.Monitor!=monitor||!desc.AttachedToDesktop)continue;
    Microsoft::WRL::ComPtr<IDXGIOutput6> output6;
    DXGI_OUTPUT_DESC1 d{};
    if(FAILED(output.As(&output6))||FAILED(output6->GetDesc1(&d)))return result;
    result.capability.bitsPerColor=d.BitsPerColor;
    result.capability.color=d.ColorSpace==DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020?OutputColor::HDR10:
      d.ColorSpace==DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709?OutputColor::SDR:OutputColor::Other;
    return result;
   }
  }
 }catch(...){return Snapshot{};}
 return result;
}
}
