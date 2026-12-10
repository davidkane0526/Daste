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
// Local history follows Ditto's value-based history marker interpretation.
// A cloud-upload veto is not a local history veto. Keep the existing
// stricter auto-sync gate separate; unreadable/malformed markers fail closed.
inline bool localClipboardPrivacyExcluded()noexcept{
 const UINT excluded=RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
 const UINT history=RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
 if(!excluded||!history||IsClipboardFormatAvailable(excluded))return true;
 if(!IsClipboardFormatAvailable(history))return false;
 if(!OpenClipboard(nullptr))return true;
 struct Close{~Close(){CloseClipboard();}} close;
 auto h=GetClipboardData(history);
 if(!h||GlobalSize(h)<sizeof(DWORD))return true;
 auto p=static_cast<const DWORD*>(GlobalLock(h));if(!p)return true;
 const DWORD value=*p;GlobalUnlock(h);return value!=1;
}
inline bool clipboardPrivacyMetadata(UINT f)noexcept{
 return f==RegisterClipboardFormatW(L"CanIncludeInClipboardHistory")||
 f==RegisterClipboardFormatW(L"CanUploadToCloudClipboard")||
 f==RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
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
