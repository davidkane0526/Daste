#pragma once
#include "OwnerIcon.h"
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"advapi32.lib")
#pragma comment(lib,"gdi32.lib")
#pragma comment(lib,"user32.lib")
#include <cstring>
#include <string>
#include <unordered_map>
namespace dk {
inline HICON iconFromExecutable(const wchar_t* image){
 if(!image||!image[0])return nullptr;
 HICON large=nullptr;UINT id=0;
 if(PrivateExtractIconsW(image,0,ownerIconEdge,ownerIconEdge,&large,&id,1,0)==1&&large)return large;
 if(large){DestroyIcon(large);large=nullptr;}
 if(ExtractIconExW(image,0,&large,nullptr,1)==1)return large;
 if(large)DestroyIcon(large);return nullptr;
}
inline HICON executableIcon(DWORD pid){
 HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!proc)return nullptr;
 wchar_t image[32768]{};DWORD length=static_cast<DWORD>(sizeof(image)/sizeof(*image));
 BOOL ok=QueryFullProcessImageNameW(proc,0,image,&length);CloseHandle(proc);
 return ok&&length&&length<sizeof(image)/sizeof(*image)?iconFromExecutable(image):nullptr;
}
inline std::vector<std::uint8_t> renderOwnedIcon(HICON icon){
 if(!icon)return {};
 try{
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
// Resolve an old source name using only the local Windows App Paths registry.
inline Thumbnail registeredOwnerIcon(const std::string& name){
 try{
  if(name.empty()||name.size()>128||name.find_first_of("\\/:")!=std::string::npos)return {};
  int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),static_cast<int>(name.size()),nullptr,0);if(n<=0)return {};
  std::wstring exe(n,L'\0');if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),static_cast<int>(name.size()),exe.data(),n))return {};
  if(exe.size()<5||_wcsicmp(exe.c_str()+exe.size()-4,L".exe")!=0)return {};
  std::wstring key=L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\"+exe;
  for(auto hive:{HKEY_CURRENT_USER,HKEY_LOCAL_MACHINE}){
   wchar_t path[32768]{};DWORD bytes=sizeof(path);
   if(RegGetValueW(hive,key.c_str(),nullptr,RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ,nullptr,path,&bytes)!=ERROR_SUCCESS)continue;
   std::wstring image(path);if(image.size()>2&&image.front()==L'"'&&image.back()==L'"')image=image.substr(1,image.size()-2);
   if(image.size()<4||image[1]!=L':'||image[2]!=L'\\')continue;
   wchar_t root[]={image[0],L':',L'\\',0};if(GetDriveTypeW(root)!=DRIVE_FIXED)continue;
   auto tail=image.find_last_of(L'\\');if(tail==std::wstring::npos||_wcsicmp(image.c_str()+tail+1,exe.c_str())!=0)continue;
   auto pixels=renderOwnedIcon(iconFromExecutable(image.c_str()));
   if(!pixels.empty())return sharedOwnerIcon(pixels.data(),pixels.size());
  }
 }catch(...){}
 return {};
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
  if(icon){auto pixels=renderOwnedIcon(icon);if(!pixels.empty())return pixels;}
  // An icon handle returned by another process may be unusable. Try the
  // process image independently rather than treating the first failure as final.
  return renderOwnedIcon(executableIcon(pid));
 }catch(...){return {};}
}
// Keep the historical integrated Daste helper for the rollback/comparison
// build (scripts/stage_daste.py). Native capture does not call this cache.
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
