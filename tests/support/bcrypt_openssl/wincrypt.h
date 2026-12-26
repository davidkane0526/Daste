// See windows.h in this folder.
#pragma once
#include "windows.h"
#include <openssl/evp.h>
#include <cstring>
constexpr DWORD CRYPT_STRING_BASE64 = 1, CRYPT_STRING_NOCRLF = 0x40000000, CRYPT_STRING_STRICT = 0x20000000;
inline int CryptBinaryToStringA(const std::uint8_t* in, DWORD size, DWORD, char* out, DWORD* outSize) {
    if (!out) { *outSize = 4 * ((size + 2) / 3) + 1; return 1; }
    *outSize = static_cast<DWORD>(EVP_EncodeBlock(reinterpret_cast<unsigned char*>(out), in, static_cast<int>(size)));
    return 1;
}
inline int CryptStringToBinaryA(const char* in, DWORD size, DWORD, std::uint8_t* out, DWORD* outSize, DWORD*, DWORD*) {
    if (size % 4) return 0;
    std::string whole(size / 4 * 3, '\0');
    const int n = EVP_DecodeBlock(reinterpret_cast<unsigned char*>(whole.data()), reinterpret_cast<const unsigned char*>(in), static_cast<int>(size));
    if (n < 0) return 0;
    const DWORD real = static_cast<DWORD>(n) - (size && in[size - 1] == '=') - (size > 1 && in[size - 2] == '=');
    if (out) std::memcpy(out, whole.data(), real);
    *outSize = real;
    return 1;
}
