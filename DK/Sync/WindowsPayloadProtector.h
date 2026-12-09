#pragma once
#ifndef _WIN32
#error Windows DPAPI payload protection is Windows-only
#endif
#include "PayloadProtector.h"
#include "ClipPayload.h"
#include <windows.h>
#include <wincrypt.h>
#include <optional>
#include <vector>
#pragma comment(lib,"crypt32.lib")
namespace dk::sync::win {
class WindowsPayloadProtector final : public PayloadProtector {
 static std::optional<std::vector<std::uint8_t>> transform(const std::vector<std::uint8_t>& input,bool encrypt) {
  if(input.empty()||input.size()>(encrypt?payloadLimit:payloadLimit+4096))return {};
  DATA_BLOB source{static_cast<DWORD>(input.size()),const_cast<BYTE*>(input.data())},output{};
  const BOOL ok=encrypt
   ? CryptProtectData(&source,L"Daste clipboard payload",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&output)
   : CryptUnprotectData(&source,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&output);
  struct Release{DATA_BLOB& b;~Release(){if(b.pbData){SecureZeroMemory(b.pbData,b.cbData);LocalFree(b.pbData);}}} release{output};
  if(!ok||!output.pbData||!output.cbData||output.cbData>payloadLimit+4096)return {};
  try{return std::vector<std::uint8_t>(output.pbData,output.pbData+output.cbData);}catch(...){return {};}
 }
public:
 std::optional<std::vector<std::uint8_t>> protect(const std::vector<std::uint8_t>& v)const override{return transform(v,true);}
 std::optional<std::vector<std::uint8_t>> unprotect(const std::vector<std::uint8_t>& v)const override{return transform(v,false);}
};
}
