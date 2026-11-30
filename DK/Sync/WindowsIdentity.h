#pragma once
#ifndef _WIN32
#error Windows-only security primitives
#endif
#include <windows.h>
#include <wincrypt.h>
#include <bcrypt.h>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>
#pragma comment(lib,"bcrypt.lib")
#pragma comment(lib,"crypt32.lib")
namespace dk::sync::win {
inline std::string hex(std::span<const std::uint8_t> b){
 static constexpr char chars[]="0123456789abcdef";std::string s;s.reserve(b.size()*2);
 for(auto v:b){s.push_back(chars[v>>4]);s.push_back(chars[v&15]);}return s;
}
inline std::optional<std::string> randomId(){
 std::array<std::uint8_t,16> b{};
 if(BCryptGenRandom(nullptr,b.data(),static_cast<ULONG>(b.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)return {};
 b[6]=(b[6]&15)|0x40;b[8]=(b[8]&63)|0x80;return hex(b);
}
// Exact DER certificate pin, not an SPKI pin. Pairing must display and compare this same value.
inline std::optional<std::string> certificatePin(PCCERT_CONTEXT cert){
 if(!cert||!cert->pbCertEncoded||!cert->cbCertEncoded)return {};
 std::array<std::uint8_t,32> digest{};DWORD n=static_cast<DWORD>(digest.size());
 if(!CryptHashCertificate2(BCRYPT_SHA256_ALGORITHM,0,nullptr,cert->pbCertEncoded,cert->cbCertEncoded,digest.data(),&n)||n!=digest.size())return {};
 return hex(digest);
}
// Per-user DPAPI blob helper, not an encrypted database or a key provisioning system.
inline std::optional<std::vector<std::uint8_t>> protect(std::span<const std::uint8_t> bytes,bool encrypt){
 if(bytes.empty()||bytes.size()>1024*1024)return {};
 DATA_BLOB in{static_cast<DWORD>(bytes.size()),const_cast<BYTE*>(bytes.data())},out{};
 BOOL ok=encrypt?CryptProtectData(&in,L"Daste",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out):CryptUnprotectData(&in,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out);
 struct Release{DATA_BLOB& b;~Release(){if(b.pbData){SecureZeroMemory(b.pbData,b.cbData);LocalFree(b.pbData);}}} release{out};
 if(!ok||!out.pbData||!out.cbData||out.cbData>1024*1024)return {};
 return std::vector<std::uint8_t>(out.pbData,out.pbData+out.cbData);
}
}
