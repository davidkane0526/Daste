#pragma once
#include <windows.h>
#include <wincrypt.h>
#include <bcrypt.h>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#pragma comment(lib,"crypt32.lib")
namespace dk::sync::win {
// Exact DER certificate pin, not an SPKI pin. Pairing must display and compare this same value.
inline std::optional<std::string> certificatePin(PCCERT_CONTEXT cert){
 if(!cert||!cert->pbCertEncoded||!cert->cbCertEncoded)return {};
 std::array<std::uint8_t,32> digest{};DWORD n=static_cast<DWORD>(digest.size());
 if(!CryptHashCertificate2(BCRYPT_SHA256_ALGORITHM,0,nullptr,cert->pbCertEncoded,cert->cbCertEncoded,digest.data(),&n)||n!=digest.size())return {};
 static constexpr char h[]="0123456789abcdef";std::string result;result.reserve(64);for(auto b:digest){result.push_back(h[b>>4]);result.push_back(h[b&15]);}return result;
}
}
