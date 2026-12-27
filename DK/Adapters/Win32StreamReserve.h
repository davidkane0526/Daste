#pragma once
#include <windows.h>
#include <objidl.h>
#include <cstddef>
#include <cstdint>
#include <vector>
namespace dk::win32 {
// Clipboard streams are read in 64 KiB chunks. Without a reservation the
// vector doubles as it grows, so a large format can briefly need up to twice
// its size. When the stream reports its remaining length and it fits the
// budget, reserve it once. Best effort: the chunked read and its limits stay
// authoritative, and a stream that cannot report its size is read as before.
inline void reserveStreamRemainder(IStream* stream,std::vector<std::uint8_t>& bytes,std::size_t budget)noexcept{
 if(!stream)return;
 STATSTG stat{};
 if(FAILED(stream->Stat(&stat,STATFLAG_NONAME)))return;
 LARGE_INTEGER zero{};ULARGE_INTEGER position{};
 if(FAILED(stream->Seek(zero,STREAM_SEEK_CUR,&position))||stat.cbSize.QuadPart<=position.QuadPart)return;
 const auto left=stat.cbSize.QuadPart-position.QuadPart;
 if(left>budget)return;
 try{bytes.reserve(bytes.size()+static_cast<std::size_t>(left));}catch(...){}
}
}
