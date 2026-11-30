#pragma once
#include <cstdint>
#include <span>
#include <optional>
#include <cstddef>
namespace dk::sync {
inline constexpr std::size_t headerSize=12, maxMetadata=64*1024, maxPayload=16*1024*1024;
enum class Type:std::uint16_t { Hello=1, PairRequest=2, PairConfirm=3, ClipCreate=4, ClipUpdate=5, ClipDelete=6, GroupUpdate=7, SyncRequest=8, SyncBatch=9, BlobRequest=10, BlobChunk=11, Ack=12, Ping=13, Pong=14 };
struct Header { std::uint32_t bodySize; Type type; std::uint32_t metadataSize; };
inline std::uint32_t read32(std::span<const std::uint8_t> b,std::size_t i) noexcept {
 return (std::uint32_t(b[i])<<24)|(std::uint32_t(b[i+1])<<16)|(std::uint32_t(b[i+2])<<8)|b[i+3];
}
inline std::uint16_t read16(std::span<const std::uint8_t> b,std::size_t i) noexcept {
 return static_cast<std::uint16_t>((std::uint16_t(b[i])<<8)|b[i+1]);
}
// Header: BE body bytes, version, message type, metadata bytes. No allocation.
inline std::optional<Header> parseHeader(std::span<const std::uint8_t> b) noexcept {
 if(b.size()!=headerSize) return {};
 const auto body=read32(b,0); const auto version=read16(b,4); const auto type=read16(b,6); const auto meta=read32(b,8);
 if(version!=1 || type<1 || type>14 || meta>maxMetadata || meta>body || body-meta>maxPayload) return {};
 if(type==static_cast<std::uint16_t>(Type::BlobChunk) && body-meta>256*1024) return {};
 return Header{body,static_cast<Type>(type),meta};
}
// Transport callers must first establish authenticated TLS. This is not TLS.
inline bool complete(const Header& h,std::size_t bytes) noexcept { return h.bodySize==bytes; }
}
