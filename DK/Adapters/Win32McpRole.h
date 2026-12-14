#pragma once
#include <windows.h>
#include <cwchar>

namespace dk::win32 {
// A process-local role hint for competing-host scans only. Never use it to
// authorize the bridge or waive the clipboard-host lease. A client may start
// a broker before the user starts Daste, or leave it running after app exit.
inline void brokerRoleName(wchar_t (&name)[72],DWORD pid) noexcept {
 swprintf_s(name,L"Local\\Daste.Mcp.Stdio.1.%lu",static_cast<unsigned long>(pid));
}
inline bool isBrokerRole(DWORD pid) noexcept {
 wchar_t name[72]{};brokerRoleName(name,pid);
 HANDLE role=OpenEventW(SYNCHRONIZE,FALSE,name);
 if(!role)return false;
 const bool active=WaitForSingleObject(role,0)==WAIT_OBJECT_0;
 CloseHandle(role);return active;
}
class BrokerRole {
 HANDLE role_=nullptr;
public:
 BrokerRole() noexcept {
  wchar_t name[72]{};brokerRoleName(name,GetCurrentProcessId());
  role_=CreateEventW(nullptr,TRUE,TRUE,name);
  if(role_&&GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(role_);role_=nullptr;}
 }
 BrokerRole(const BrokerRole&)=delete;
 BrokerRole& operator=(const BrokerRole&)=delete;
 ~BrokerRole(){if(role_)CloseHandle(role_);}
 explicit operator bool() const noexcept {return role_!=nullptr;}
};
}
