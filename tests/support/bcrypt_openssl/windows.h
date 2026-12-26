// Just enough of <windows.h> to build Daste's portable-by-design protocol files
// (AppleCrypto, Adb*) on Linux, so they can talk to a real Android system in an
// emulator there. Never part of the product.
#pragma once
#include <openssl/crypto.h>
#include <cstdint>
using ULONG = std::uint32_t;
using DWORD = std::uint32_t;
using NTSTATUS = std::int32_t;
using UCHAR = unsigned char;
using PUCHAR = unsigned char*;
using LPCWSTR = const wchar_t*;
inline void SecureZeroMemory(void* p, std::size_t n) { OPENSSL_cleanse(p, n); }
