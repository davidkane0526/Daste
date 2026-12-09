#pragma once
#include "../Services/AutoCaptureMailbox.h"
#include <windows.h>
namespace dk::win32 {
// Metadata only; original Ditto CClipFormats remains the source of truth.
inline bool autoClipboardPrivacyExcluded()noexcept{
 for(const auto* name:{L"CanIncludeInClipboardHistory",L"CanUploadToCloudClipboard",L"ExcludeClipboardContentFromMonitorProcessing"}){
  const UINT f=::RegisterClipboardFormatW(name);
  if(!f||::IsClipboardFormatAvailable(f)!=FALSE)return true;
 }
 return false;
}
template<class NativeFormats> bool autoClipboardFormatsKnown(NativeFormats& formats)noexcept{
 const UINT png=::RegisterClipboardFormatW(L"PNG");
 for(INT_PTR i=0;i<formats.GetSize();++i){
  const auto f=formats.ElementAt(i).m_cfType;
  if(f!=CF_UNICODETEXT&&f!=CF_TEXT&&f!=CF_LOCALE&&f!=CF_DIB&&f!=17&&(!png||f!=png))return false;
 }
 return true;
}
}
