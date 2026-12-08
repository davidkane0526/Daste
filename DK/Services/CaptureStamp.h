#pragma once
#include <cstdint>
namespace dk {
// Opaque platform identities; do not serialize them or expose them to sync.
// A zero sequence is not an authoritative clipboard snapshot.
struct CaptureStamp {
 std::uint64_t sequence=0;
 std::uintptr_t owner=0;
 bool matches(CaptureStamp current)const noexcept{
  return sequence!=0&&sequence==current.sequence&&owner==current.owner;
 }
};
}
