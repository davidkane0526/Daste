#pragma once
#include <windows.h>
#include <mmsystem.h>
#include <shlobj.h>
#include <filesystem>
#include <mutex>
#include <cstdio>
#include "../Core/DibPixels.h"
#include "../Storage/NativeHistoryStore.h"
#include "Win32NativeHostGuard.h"
#pragma comment(lib,"winmm.lib")

namespace dk::win32::tools {
inline constexpr const wchar_t* keys[]={L"DasteNativeTextEditor",L"DasteNativeImageEditor",L"DasteNativeRtfEditor",L"DasteNativeCompareApp",L"DasteNativeCopyWave",L"DasteNativeUtf8Compare",L"DasteNativeFileLog"};
inline bool localFile(const std::wstring& path,bool sound){
 if(path.size()<7||path[1]!=L':'||path[2]!=L'\\'||path.find_first_of(L"\"\r\n")!=path.npos||
    path.find(L':',2)!=path.npos||path.find(L'\0')!=path.npos||_wcsicmp(path.c_str()+path.size()-4,sound?L".wav":L".exe"))return false;
 if(GetDriveTypeW(path.substr(0,3).c_str())!=DRIVE_FIXED)return false;
 const auto attr=GetFileAttributesW(path.c_str());
 return attr!=INVALID_FILE_ATTRIBUTES&&!(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}
inline std::filesystem::path folder(){
 if(!customProfileDirectory().empty())return std::filesystem::path(customProfileDirectory());
 PWSTR path=nullptr;
 if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&path)))throw std::runtime_error("local profile");
 std::filesystem::path root(path);CoTaskMemFree(path);
 return root/L"Daste";
}
inline void playBufferSound(const std::wstring& configuredWave)noexcept{
 try{
  if(!configuredWave.empty()&&localFile(configuredWave,true))
   PlaySoundW(configuredWave.c_str(),nullptr,SND_FILENAME|SND_ASYNC|SND_NODEFAULT);
  else
   PlaySoundW(reinterpret_cast<LPCWSTR>(SND_ALIAS_SYSTEMASTERISK),nullptr,SND_ALIAS_ID|SND_ASYNC|SND_NODEFAULT);
 }catch(...){}
}
inline void logSyncEvent(bool enabled,const char* code)noexcept{
 if(!enabled||!code||!*code)return;
 try{
  std::string token;
  for(const char* p=code;*p&&token.size()<40;++p){
   const char c=*p;
   if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c==':')token.push_back(c);
  }
  if(token.empty())return;
  auto path=folder()/L"sync.log";
  HANDLE file=CreateFileW(path.c_str(),FILE_APPEND_DATA|FILE_READ_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
  if(file==INVALID_HANDLE_VALUE)return;
  BY_HANDLE_FILE_INFORMATION info{};
  if(GetFileInformationByHandle(file,&info)&&info.nNumberOfLinks==1&&!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&!info.nFileSizeHigh&&info.nFileSizeLow<1048500){
   SYSTEMTIME t;GetSystemTime(&t);char line[112]{};
   int n=snprintf(line,sizeof(line),"%04u-%02u-%02uT%02u:%02u:%02uZ sync:%s\r\n",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,token.c_str());
   DWORD done=0;if(n>0&&n<int(sizeof(line)))WriteFile(file,line,n,&done,nullptr);
  }
  CloseHandle(file);
 }catch(...){}
}

class CaptureFeedback {
 std::mutex mutex_;
 std::wstring wave_;
 bool log_=false;
public:
 void configure(std::wstring wave,bool logging){
  std::lock_guard guard(mutex_);wave_=std::move(wave);log_=logging;
 }
 // Capture worker only. No clip IDs, text, source names, paths or key data.
 void committed()noexcept{
  try{
   std::wstring wave;bool log;
   {std::lock_guard guard(mutex_);wave=wave_;log=log_;}
   if(!wave.empty()&&localFile(wave,true))PlaySoundW(wave.c_str(),nullptr,SND_FILENAME|SND_ASYNC|SND_NODEFAULT);
   if(!log)return;
   auto path=folder()/L"capture.log";
   HANDLE file=CreateFileW(path.c_str(),FILE_APPEND_DATA|FILE_READ_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
   if(file==INVALID_HANDLE_VALUE)return;
   BY_HANDLE_FILE_INFORMATION info{};
   if(GetFileInformationByHandle(file,&info)&&info.nNumberOfLinks==1&&!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&!info.nFileSizeHigh&&info.nFileSizeLow<1048500){
    SYSTEMTIME t;GetSystemTime(&t);char line[72]{};
    int n=snprintf(line,sizeof(line),"%04u-%02u-%02uT%02u:%02u:%02uZ capture committed\r\n",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
    DWORD done=0;if(n>0&&n<int(sizeof(line)))WriteFile(file,line,n,&done,nullptr);
   }
   CloseHandle(file);
  }catch(...){}
 }
};
inline CaptureFeedback feedback;

enum class Action { text, image, rtf, compare };
struct Export {std::wstring extension;std::vector<std::uint8_t> bytes;};
inline std::vector<std::uint8_t> utf16File(const std::wstring& text){
 std::vector<std::uint8_t> bytes(2+text.size()*2);
 bytes[0]=255;bytes[1]=254;std::memcpy(bytes.data()+2,text.data(),text.size()*2);return bytes;
}
inline Export exportCopy(NativeHistoryStore& store,ClipId id,Action action,bool utf8){
 if(action==Action::text||action==Action::compare){
  auto plain=store.readPlainPayload(id);
  auto* f=plain.payload.find(ClipboardFormatId::unicodeText);
  if(!f||f->bytes.size()<4||f->bytes.size()%2)return {};
  auto n=f->bytes.size()/2;
  std::wstring text(n,0);std::memcpy(text.data(),f->bytes.data(),f->bytes.size());
  while(!text.empty()&&!text.back())text.pop_back();
  if(text.empty()||text.find(L'\0')!=text.npos)return {};
  if(!utf8)return {L".txt",utf16File(text)};
  int len=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
  if(len<=0)return {};
  Export out{L".txt",std::vector<std::uint8_t>(len)};
  if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),reinterpret_cast<char*>(out.bytes.data()),len,nullptr,nullptr)!=len)return {};
  return out;
 }
 auto payload=store.readLocalPreview(id);
 if(action==Action::rtf){
  auto* f=payload.payload.find(ClipboardFormatId::richText);
  if(!f||f->bytes.size()<5||std::memcmp(f->bytes.data(),"{\\rtf",5))return {};
  return {L".rtf",f->bytes};
 }
 if(auto* png=payload.payload.find(ClipboardFormatId::png))return {L".png",png->bytes};
 for(auto format:{ClipboardFormatId::dib,ClipboardFormatId::dibV5}){
  auto* f=payload.payload.find(format);
  if(!f||!dibThumbnail(f->bytes.data(),f->bytes.size(),1).width)continue;
  DWORD offset=0;std::memcpy(&offset,f->bytes.data(),4);
  BITMAPFILEHEADER header{0x4d42,DWORD(sizeof(BITMAPFILEHEADER)+f->bytes.size()),0,0,DWORD(sizeof(BITMAPFILEHEADER)+offset)};
  Export out{L".bmp",std::vector<std::uint8_t>(header.bfSize)};
  std::memcpy(out.bytes.data(),&header,sizeof(header));
  std::memcpy(out.bytes.data()+sizeof(header),f->bytes.data(),f->bytes.size());return out;
 }
 return {};
}
inline std::filesystem::path writeExport(const Export& item){
 if(item.bytes.empty())return {};
  auto dir=folder()/L"Exports";std::filesystem::create_directories(dir);
  if(GetFileAttributesW(dir.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)return {};
   GUID guid{};wchar_t name[40]{};
   if(FAILED(CoCreateGuid(&guid))||!StringFromGUID2(guid,name,40))return {};
   auto path=dir/(std::wstring(name)+item.extension);
   auto file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
   if(file==INVALID_HANDLE_VALUE)return {};
   DWORD n=0;bool ok=WriteFile(file,item.bytes.data(),DWORD(item.bytes.size()),&n,nullptr)&&n==item.bytes.size();
   CloseHandle(file);if(!ok){DeleteFileW(path.c_str());return {};}
   return path;
}
// Explicit context-menu action. Exported copies belong to the user.
// The selected executable receives only generated, quoted local paths.
inline bool launch(std::string db,std::vector<ClipId> ids,Action action,std::wstring exe,bool utf8)noexcept{
 try{
  if(ids.size()!=(action==Action::compare?2u:1u)||!localFile(exe,false))return false;
  NativeHistoryStore store(db,false,true);
  std::vector<Export> exports;
  for(auto id:ids){
   auto item=exportCopy(store,id,action,utf8);
   if(item.bytes.empty())return false;
   exports.push_back(std::move(item));
  }
  std::wstring cmd=L"\""+exe+L"\"";
  for(const auto& item:exports){
   auto path=writeExport(item);
   if(path.empty())return false;
   cmd+=L" \""+path.wstring()+L"\"";
  }
  STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION pi{};
  if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,0,nullptr,std::filesystem::path(exe).parent_path().c_str(),&si,&pi))return false;
  CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return true;
 }catch(...){return false;}
}
}
