#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>
#include "../Core/ClipboardPayload.h"
namespace dk::standalone {
class Win32Clipboard {
 static UINT rtf(){static const UINT v=RegisterClipboardFormatW(L"Rich Text Format");return v;}
 static UINT html(){static const UINT v=RegisterClipboardFormatW(L"HTML Format");return v;}
 static UINT png(){static const UINT v=RegisterClipboardFormatW(L"PNG");return v;}
 static ClipboardFormatId toModel(UINT f,bool& ok){
  ok=true;
  if(f==CF_UNICODETEXT)return ClipboardFormatId::unicodeText;
  if(f==CF_TEXT)return ClipboardFormatId::ansiText;
  if(f==CF_LOCALE)return ClipboardFormatId::windowsLocale;
  if(f==CF_DIB)return ClipboardFormatId::dib;
  if(f==17)return ClipboardFormatId::dibV5;
  if(f==CF_HDROP)return ClipboardFormatId::fileDrop;
  if(f==rtf())return ClipboardFormatId::richText;
  if(f==html())return ClipboardFormatId::html;
  if(f==png())return ClipboardFormatId::png;
  ok=false;return ClipboardFormatId::unicodeText;
 }
 static UINT toNative(ClipboardFormatId f){
  switch(f){
  case ClipboardFormatId::unicodeText:return CF_UNICODETEXT;
  case ClipboardFormatId::ansiText:return CF_TEXT;
  case ClipboardFormatId::windowsLocale:return CF_LOCALE;
  case ClipboardFormatId::richText:return rtf();
  case ClipboardFormatId::html:return html();
  case ClipboardFormatId::png:return png();
  case ClipboardFormatId::dib:return CF_DIB;
  case ClipboardFormatId::dibV5:return 17;
  case ClipboardFormatId::fileDrop:return CF_HDROP;
  }
  return 0;
 }
 static bool markerDenied(UINT format,bool denyWhenZero)noexcept{
  if(!format||!IsClipboardFormatAvailable(format))return false;
  HANDLE h=GetClipboardData(format);if(!h)return true;
  if(GlobalSize(h)<sizeof(DWORD))return true;
  const auto* value=static_cast<const DWORD*>(GlobalLock(h));if(!value)return true;
  const DWORD flag=*value;GlobalUnlock(h);return denyWhenZero?flag==0:flag!=0;
 }
 static std::uint32_t sourceCodePage()noexcept{
  if(IsClipboardFormatAvailable(CF_LOCALE)){
   HANDLE h=GetClipboardData(CF_LOCALE);
   if(h&&GlobalSize(h)>=sizeof(LCID)){
    const auto* locale=static_cast<const LCID*>(GlobalLock(h));
    if(locale){DWORD cp=0;const BOOL ok=GetLocaleInfoW(*locale,LOCALE_IDEFAULTANSICODEPAGE|LOCALE_RETURN_NUMBER,reinterpret_cast<LPWSTR>(&cp),sizeof(cp)/sizeof(wchar_t));GlobalUnlock(h);if(ok&&cp)return cp;}
   }
  }
  return GetACP();
 }
 static std::string sourceName(HWND owner){
  if(!owner)return {};DWORD pid=0;GetWindowThreadProcessId(owner,&pid);if(!pid)return {};
  HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!process)return {};
  wchar_t path[32768]{};DWORD size=static_cast<DWORD>(std::size(path));
  const BOOL ok=QueryFullProcessImageNameW(process,0,path,&size);CloseHandle(process);if(!ok)return {};
  std::wstring_view view(path,size);const auto pos=view.find_last_of(L"\\/");view=pos==view.npos?view:view.substr(pos+1);
  const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,view.data(),static_cast<int>(view.size()),nullptr,0,nullptr,nullptr);if(n<=0)return {};
  std::string out(static_cast<std::size_t>(n),'\0');if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,view.data(),static_cast<int>(view.size()),out.data(),n,nullptr,nullptr))return {};
  return out;
 }
public:
 static bool capture(HWND listener,ClipboardPayload& out,std::string& source,bool* busy=nullptr,bool* nativeFormatsKnown=nullptr){
  out.clear();source.clear();if(busy)*busy=false;
  if(nativeFormatsKnown)*nativeFormatsKnown=true;
  if(!OpenClipboard(listener)){if(busy)*busy=true;return false;}
  struct Close{~Close(){CloseClipboard();}} close;
  HWND owner=GetClipboardOwner();DWORD ownerPid=0;if(owner)GetWindowThreadProcessId(owner,&ownerPid);
  if(ownerPid==GetCurrentProcessId())return false;
  const UINT include=RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
  const UINT exclude=RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
  if(!include||!exclude||markerDenied(include,true)||IsClipboardFormatAvailable(exclude))return false;
  source=sourceName(owner);const std::uint32_t cp=sourceCodePage();
  bool sawOemText=false,sawBitmap=false;
  for(UINT f=EnumClipboardFormats(0);f;f=EnumClipboardFormats(f)){
   bool known=false;const auto id=toModel(f,known);
   if(!known){
    if(f==CF_OEMTEXT)sawOemText=true;
    else if(f==CF_BITMAP)sawBitmap=true;
    else if(nativeFormatsKnown)*nativeFormatsKnown=false;
    continue;
   }
   HANDLE h=GetClipboardData(f);if(!h){out.clear();return false;}const SIZE_T n=GlobalSize(h);if(!n||n>ClipboardPayload::maxBytes){out.clear();return false;}
   const auto* bytes=static_cast<const std::uint8_t*>(GlobalLock(h));if(!bytes){out.clear();return false;}
   auto encoding=defaultClipboardEncoding(id);std::uint32_t codePage=0;
   if(id==ClipboardFormatId::ansiText){encoding=ClipboardDataEncoding::legacyCodePage;codePage=cp;}
   if(id==ClipboardFormatId::windowsLocale&&n<sizeof(LCID)){GlobalUnlock(h);out.clear();return false;}
   const auto size=id==ClipboardFormatId::windowsLocale?sizeof(LCID):static_cast<std::size_t>(n);
   const auto status=out.addCopy(id,bytes,size,encoding,codePage);GlobalUnlock(h);
   if(status!=ClipboardPayloadStatus::ok&&status!=ClipboardPayloadStatus::duplicateFormat){out.clear();return false;}
  }
  if(nativeFormatsKnown&&((sawOemText&&!out.contains(ClipboardFormatId::unicodeText))||
     (sawBitmap&&!out.contains(ClipboardFormatId::dib)&&!out.contains(ClipboardFormatId::png))))
   *nativeFormatsKnown=false;
  return !out.empty()&&out.valid()&&!(out.formatCount()==1&&out.contains(ClipboardFormatId::windowsLocale));
 }
 static bool restore(HWND owner,const ClipboardPayload& payload,const DWORD* expectedSequence=nullptr,DWORD* restoredSequence=nullptr){
  if(restoredSequence)*restoredSequence=0;
  if(!payload.valid()||payload.empty())return false;
  struct Block{UINT format=0;HGLOBAL memory=nullptr;};std::vector<Block> blocks;blocks.reserve(payload.formatCount());
  for(const auto& item:payload.formats()){
   const UINT f=toNative(item.format);
   if(f==CF_LOCALE&&item.bytes.size()==sizeof(LCID)){
    LCID locale=0;std::memcpy(&locale,item.bytes.data(),sizeof(locale));
    if(!IsValidLocale(locale,LCID_SUPPORTED)){
     for(auto& b:blocks)if(b.memory)GlobalFree(b.memory);
     return false;
    }
   }else if(!f||f==CF_LOCALE){for(auto& b:blocks)if(b.memory)GlobalFree(b.memory);return false;}
   HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,item.bytes.size());
   if(!memory){for(auto& b:blocks)if(b.memory)GlobalFree(b.memory);return false;}
   void* target=GlobalLock(memory);if(!target){GlobalFree(memory);for(auto& b:blocks)if(b.memory)GlobalFree(b.memory);return false;}
   std::memcpy(target,item.bytes.data(),item.bytes.size());GlobalUnlock(memory);blocks.push_back({f,memory});
  }
  if(!OpenClipboard(owner)){for(auto& b:blocks)if(b.memory)GlobalFree(b.memory);return false;}
  struct Close{bool active=true;~Close(){if(active)CloseClipboard();}bool commit(){if(!CloseClipboard())return false;active=false;return true;}} close;
  if((expectedSequence&&GetClipboardSequenceNumber()!=*expectedSequence)||!EmptyClipboard()){for(auto& b:blocks)if(b.memory)GlobalFree(b.memory);return false;}
  bool ok=true;for(auto& b:blocks){if(!SetClipboardData(b.format,b.memory)){ok=false;break;}b.memory=nullptr;}
  for(auto& b:blocks)if(b.memory)GlobalFree(b.memory);
  // CloseClipboard can synthesize additional standard formats (e.g.
  // CF_LOCALE/CF_TEXT for Unicode text), advancing the sequence. Only
  // publish a token for the committed, still-owned clipboard.
  if(!close.commit()||!ok||GetClipboardOwner()!=owner)return false;
  const DWORD committed=GetClipboardSequenceNumber();
  if(!committed||GetClipboardOwner()!=owner||GetClipboardSequenceNumber()!=committed)return false;
  if(restoredSequence)*restoredSequence=committed;
  return true;
 }
};
}
