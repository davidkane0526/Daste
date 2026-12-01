#pragma once
#include "OwnerIcon.h"
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib,"shell32.lib")
#include <cstring>
#include <string>
#include <unordered_map>
namespace dk {
inline HICON executableIcon(DWORD pid){
 HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!proc)return nullptr;
 wchar_t image[32768]{};DWORD length=static_cast<DWORD>(sizeof(image)/sizeof(*image));
 BOOL ok=QueryFullProcessImageNameW(proc,0,image,&length);CloseHandle(proc);
 if(!ok||!length||length>=sizeof(image)/sizeof(*image))return nullptr;
 HICON large=nullptr;UINT id=0;
 if(PrivateExtractIconsW(image,0,ownerIconEdge,ownerIconEdge,&large,&id,1,0)==1&&large)return large;
 if(large){DestroyIcon(large);large=nullptr;}
 if(ExtractIconExW(image,0,&large,nullptr,1)==1)return large;
 if(large)DestroyIcon(large);return nullptr;
}
inline std::vector<std::uint8_t> captureOwnerIcon(HWND owner,DWORD pid){
 try {
  if(!owner||!pid||pid==GetCurrentProcessId())return {};
  HWND root=GetAncestor(owner,GA_ROOT);DWORD actual=0;
  if(!root||!GetWindowThreadProcessId(root,&actual)||actual!=pid)return {};
  DWORD_PTR result=0;
  auto responsive=SendMessageTimeoutW(root,WM_GETICON,ICON_BIG,192,SMTO_ABORTIFHUNG|SMTO_BLOCK,25,&result);
  if(!result)result=GetClassLongPtrW(root,GCLP_HICON);
  if(!result&&responsive)SendMessageTimeoutW(root,WM_GETICON,ICON_SMALL2,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,25,&result);
  if(!result)result=GetClassLongPtrW(root,GCLP_HICONSM);
  if(!result&&owner!=root){result=GetClassLongPtrW(owner,GCLP_HICONSM);if(!result)result=GetClassLongPtrW(owner,GCLP_HICON);}
  DWORD verified=0;GetWindowThreadProcessId(root,&verified);
  if(verified!=pid)return {};
  HICON icon=result?CopyIcon(reinterpret_cast<HICON>(result)):nullptr;
  if(icon){ICONINFO info{};if(GetIconInfo(icon,&info)){BITMAP bm{};auto bitmap=info.hbmColor?info.hbmColor:info.hbmMask;int edge=GetObjectW(bitmap,sizeof(bm),&bm)?bm.bmWidth:0;if(info.hbmColor)DeleteObject(info.hbmColor);if(info.hbmMask)DeleteObject(info.hbmMask);if(edge<32){auto larger=executableIcon(pid);if(larger){DestroyIcon(icon);icon=larger;}}}}
  if(!icon)icon=executableIcon(pid);if(!icon)return {};
  struct IconGuard{HICON h;~IconGuard(){DestroyIcon(h);}} guard{icon};
  HDC dc=CreateCompatibleDC(nullptr);if(!dc)return {};
  struct DcGuard{HDC h;~DcGuard(){DeleteDC(h);}} dcGuard{dc};
  BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=ownerIconEdge;
  bi.bmiHeader.biHeight=-static_cast<LONG>(ownerIconEdge);bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
  void* pixels=nullptr;HBITMAP bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);
  if(!bitmap||!pixels){if(bitmap)DeleteObject(bitmap);return {};}
  struct BitmapGuard{HBITMAP h;~BitmapGuard(){DeleteObject(h);}} bg{bitmap};
  HGDIOBJ old=SelectObject(dc,bitmap);if(!old||old==HGDI_ERROR)return {};
  struct SelectGuard{HDC d;HGDIOBJ o;~SelectGuard(){SelectObject(d,o);}} sg{dc,old};
  std::memset(pixels,0,ownerIconBytes);
  if(!DrawIconEx(dc,0,0,icon,ownerIconEdge,ownerIconEdge,0,nullptr,DI_NORMAL))return {};
  GdiFlush();auto b=static_cast<const std::uint8_t*>(pixels);
  std::vector<std::uint8_t> black(b,b+ownerIconBytes);
  std::memset(pixels,255,ownerIconBytes);
  if(!DrawIconEx(dc,0,0,icon,ownerIconEdge,ownerIconEdge,0,nullptr,DI_NORMAL))return {};
  GdiFlush();return iconAlpha(black.data(),b,ownerIconBytes);
 }catch(...){return {};}
}
// Capture thread only, bounded to 128 successful application names. A restart
// can recapture newly installed/upgraded applications; failed captures are not cached.
inline std::vector<std::uint8_t> cachedOwnerIcon(HWND owner,DWORD pid,const wchar_t* exe){
 try {
   if(!exe||!*exe||!owner||!pid)return {};
   std::wstring key(exe);if(key.size()>128)return {};
   for(auto& c:key)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c+(L'a'-L'A'));
   static thread_local std::unordered_map<std::wstring,std::vector<std::uint8_t>> cache;
   auto found=cache.find(key);if(found!=cache.end())return found->second;
   auto pixels=captureOwnerIcon(owner,pid);
   if(!pixels.empty()){if(cache.size()>=128)cache.clear();cache.emplace(std::move(key),pixels);}
   return pixels;
 }catch(...){return {};}
}
}
