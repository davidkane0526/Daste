#pragma once
#include <windows.h>
#include <string>
#include <vector>
namespace dk {
inline std::wstring currentExePath(){
 wchar_t path[32768]{};
 DWORD n=GetModuleFileNameW(nullptr,path,32768);
 return n&&n<32768?std::wstring(path,n):std::wstring{};
}
inline bool filePresent(const std::wstring& path){
 DWORD a=GetFileAttributesW(path.c_str());
 return a!=INVALID_FILE_ATTRIBUTES&&!(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}
// Copy only the previous packaged portable Daste profile. Never modify
// the original Ditto file or import the original Ditto registry hive.
inline void migratePortableDasteProfile(){
 auto exe=currentExePath();auto slash=exe.find_last_of(L"\\/");
 if(slash==std::wstring::npos)return;
 auto dir=exe.substr(0,slash+1),old=dir+L"Ditto.Settings",dest=dir+L"Daste.Settings";
 if(!filePresent(dir+L"portable")||!filePresent(old)||GetFileAttributesW(dest.c_str())!=INVALID_FILE_ATTRIBUTES)return;
 if(!filePresent(dir+L"Daste-native-version.txt"))return;
 std::vector<wchar_t> values(1048576);
 DWORD n=GetPrivateProfileSectionW(L"Ditto",values.data(),static_cast<DWORD>(values.size()),old.c_str());
 if(!n||n>=values.size()-2)return;
 wchar_t temp[MAX_PATH]{};
 if(dir.size()>=MAX_PATH-20||!GetTempFileNameW(dir.c_str(),L"dsk",0,temp))return;
 bool ok=CopyFileW(old.c_str(),temp,FALSE)!=FALSE;
 if(ok)ok=WritePrivateProfileSectionW(L"Daste",values.data(),temp)!=FALSE;
 if(ok)ok=WritePrivateProfileStringW(L"Ditto",nullptr,nullptr,temp)!=FALSE;
 if(ok)ok=WritePrivateProfileStringW(L"Daste",L"MainhWnd",nullptr,temp)!=FALSE;
 if(ok)WritePrivateProfileStringW(nullptr,nullptr,nullptr,temp); // cache flush returns zero even on success
 if(ok)ok=MoveFileExW(temp,dest.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE;
 if(!ok)DeleteFileW(temp);
}
// Reject stale or foreign HWNDs before command-line forwarding.
inline long validatedMainWindow(long saved){
 HWND hwnd=reinterpret_cast<HWND>(static_cast<LONG_PTR>(saved));
 if(!hwnd||!IsWindow(hwnd))return 0;
 DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);
 if(!pid)return 0;
 HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
 if(!proc)return 0;
 wchar_t path[32768]{};DWORD len=32768;
 bool ok=QueryFullProcessImageNameW(proc,0,path,&len)!=FALSE;
 CloseHandle(proc);
 auto self=currentExePath();
 return ok&&!self.empty()&&CompareStringOrdinal(self.c_str(),-1,path,-1,TRUE)==CSTR_EQUAL?saved:0;
}
}
