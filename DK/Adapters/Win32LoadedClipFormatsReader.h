#pragma once
#include "Win32ClipboardFormatMap.h"
#include "../Services/ClipboardCaptureCoordinator.h"
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <utility>
namespace dk::win32 {
// Snapshot only formats already materialized by Ditto's CClip. Never make a second OLE read.
template<class Formats>
class Win32LoadedClipFormatsReader final:public IClipboardPayloadReader{
public:
 explicit Win32LoadedClipFormatsReader(Formats& formats)noexcept:formats_(formats){}
 ClipboardPayloadReadResult read(IClipboardCapturePort& port,const ClipboardCaptureToken& token,const std::atomic_bool* cancellation)noexcept override{
  using S=ClipboardPayloadReadStatus;
  auto status=checkpoint(port,token,cancellation);if(status!=S::ok)return {status,{}};
  const auto count=formats_.GetSize();if(count<0||count>4096)return {S::failed,{}};
  const auto codePage=findSourceCodePage();status=checkpoint(port,token,cancellation);if(status!=S::ok)return {status,{}};
  ClipboardPayload payload;
  for(INT_PTR i=0;i<count;++i){
   status=checkpoint(port,token,cancellation);if(status!=S::ok)return {status,{}};
   const auto& source=formats_.ElementAt(i);const auto mapping=mapClipboardFormat(source.m_cfType);
   // This legacy reader is the seven-format projection of the already
   // committed CClip, not the new native local-history capture. File drops
   // remain in Ditto's own history; do not expand the sync snapshot contract.
   if(!mapping||mapping->format==ClipboardFormatId::fileDrop||payload.contains(mapping->format))continue;
   if(!source.m_hgData)return {S::failed,{}};
   const SIZE_T size=::GlobalSize(source.m_hgData);if(size==0)return {S::failed,{}};
   if(size>ClipboardPayload::maxBytes-payload.totalBytes())return {S::tooLarge,{}};
   const void* data=::GlobalLock(source.m_hgData);if(!data)return {S::failed,{}};
   const auto cp=mapping->format==ClipboardFormatId::ansiText?codePage:mapping->codePage;
   const auto added=payload.addCopy(mapping->format,static_cast<const std::uint8_t*>(data),static_cast<std::size_t>(size),mapping->encoding,cp);
   ::GlobalUnlock(source.m_hgData);
   switch(added){case ClipboardPayloadStatus::ok:break;case ClipboardPayloadStatus::tooLarge:return {S::tooLarge,{}};default:return {S::failed,{}};}
  }
  status=checkpoint(port,token,cancellation);if(status!=S::ok)return {status,{}};
  if(payload.empty())return {S::noFormats,{}};
  if(!payload.valid())return {S::failed,{}};
  return {S::ok,std::move(payload)};
 }
private:
 Formats& formats_;
 static ClipboardPayloadReadStatus checkpoint(IClipboardCapturePort& port,const ClipboardCaptureToken& token,const std::atomic_bool* cancellation)noexcept{
  using S=ClipboardPayloadReadStatus;
  if(cancellation&&cancellation->load(std::memory_order_relaxed))return S::cancelled;
  if(!token.valid())return S::failed;
  switch(port.validate(token)){
  case ClipboardCaptureStatus::observed:return S::ok;
  case ClipboardCaptureStatus::unavailable:return S::unavailable;
  case ClipboardCaptureStatus::permissionDenied:return S::permissionDenied;
  case ClipboardCaptureStatus::unsupported:return S::unsupported;
  case ClipboardCaptureStatus::cancelled:return S::cancelled;
  case ClipboardCaptureStatus::stale:return S::stale;
  default:return S::failed;
  }
 }
 std::uint32_t findSourceCodePage()noexcept{
  for(INT_PTR i=0;i<formats_.GetSize();++i){
   const auto& source=formats_.ElementAt(i);
   if(source.m_cfType!=CF_LOCALE||!source.m_hgData||::GlobalSize(source.m_hgData)<sizeof(LCID))continue;
   const auto* p=static_cast<const LCID*>(::GlobalLock(source.m_hgData));if(!p)return 0;
   const LCID locale=*p;::GlobalUnlock(source.m_hgData);DWORD cp=0;
   if(!::GetLocaleInfoW(locale,LOCALE_IDEFAULTANSICODEPAGE|LOCALE_RETURN_NUMBER,reinterpret_cast<LPWSTR>(&cp),sizeof(cp)/sizeof(wchar_t)))return 0;
   return cp;
  }
  return 0;
 }
};
} // namespace dk::win32
