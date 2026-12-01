#pragma once
#include <windows.h>
#include <atomic>
#include <iterator>
#include <string>
#include <thread>
#include "UiStyle.h"
namespace dk {
// Dedicated executable-adjacent ui directory. Watches only while the actual
// panel exists; no periodic file checks and no background GPU activity.
class UiConfigWatch {
 HANDLE stop_=nullptr,change_=INVALID_HANDLE_VALUE;
 std::thread thread_;std::atomic<bool> posted_{false};
 std::wstring directory_,file_;
public:
 UiConfigWatch()=default;UiConfigWatch(const UiConfigWatch&)=delete;UiConfigWatch& operator=(const UiConfigWatch&)=delete;
 ~UiConfigWatch(){stop();}
 void stop() noexcept{
  if(stop_)SetEvent(stop_);
  if(thread_.joinable())thread_.join();
  if(change_!=INVALID_HANDLE_VALUE){FindCloseChangeNotification(change_);change_=INVALID_HANDLE_VALUE;}
  if(stop_){CloseHandle(stop_);stop_=nullptr;}
  posted_=false;
 }
 bool start(HWND hwnd,UINT message){
  stop();directory_.clear();file_.clear();
  wchar_t path[32768]{};DWORD n=GetModuleFileNameW(nullptr,path,static_cast<DWORD>(std::size(path)));
  if(!n||n>=std::size(path))return false;
  directory_.assign(path,n);auto pos=directory_.find_last_of(L"\\/");
  if(pos==std::wstring::npos)return false;directory_.resize(pos);directory_+=L"\\ui";file_=directory_+L"\\Daste.ui.json";
  change_=FindFirstChangeNotificationW(directory_.c_str(),FALSE,FILE_NOTIFY_CHANGE_FILE_NAME|FILE_NOTIFY_CHANGE_LAST_WRITE|FILE_NOTIFY_CHANGE_SIZE);
  if(change_==INVALID_HANDLE_VALUE)return false;
  stop_=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!stop_){stop();return false;}
  try{thread_=std::thread([this,hwnd,message]{
    HANDLE handles[]={stop_,change_};
    for(;;){auto rc=WaitForMultipleObjects(2,handles,FALSE,INFINITE);if(rc!=WAIT_OBJECT_0+1)break;
      if(!posted_.exchange(true)&&!PostMessageW(hwnd,message,0,0))posted_=false;
      if(!FindNextChangeNotification(change_))break;
    }
  });}catch(...){stop();return false;}
  return true;
 }
 void acknowledge() noexcept{posted_=false;}
 // Read a bounded local file snapshot. Atomic replacement is recommended.
 // 0: absent, 1: read, 2: invalid/unavailable; never follows a config-supplied path.
 int read(std::string& out)const{
  if(file_.empty())return 0;
  HANDLE h=CreateFileW(file_.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(h==INVALID_HANDLE_VALUE){auto e=GetLastError();return e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND?0:2;}
  struct Guard{HANDLE h;~Guard(){CloseHandle(h);}} guard{h};
  LARGE_INTEGER size{};if(GetFileType(h)!=FILE_TYPE_DISK||!GetFileSizeEx(h,&size)||size.QuadPart<0||size.QuadPart>static_cast<LONGLONG>(uiConfigMaxBytes))return 2;
  out.resize(static_cast<std::size_t>(size.QuadPart));DWORD got=0;
  if(!ReadFile(h,out.data(),static_cast<DWORD>(out.size()),&got,nullptr)||got!=out.size())return 2;
  char extra=0;DWORD more=0;if(!ReadFile(h,&extra,1,&more,nullptr)||more)return 2;
  return 1;
 }
};
}
