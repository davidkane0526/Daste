#pragma once
#include "../Core/ClipboardPayload.h"
#include <string>
namespace dk {
// Local original-format bytes only. Never serialize this into the sync wire.
struct LocalNamedFormat{std::string name;std::vector<std::uint8_t> bytes;};
using LocalNamedFormats=std::vector<LocalNamedFormat>;
inline constexpr std::size_t localNamedFormatLimit=256,localNamedByteLimit=64u*1024u*1024u;
inline bool validLocalNamedFormats(const LocalNamedFormats& formats)noexcept{
 if(formats.empty()||formats.size()>localNamedFormatLimit)return false;
 std::size_t total=0;
 for(const auto& f:formats){if(f.name.empty()||f.name.size()>1024||f.name.find('\0')!=f.name.npos||f.bytes.empty()||f.bytes.size()>localNamedByteLimit-total)return false;total+=f.bytes.size();}
 return true;
}
}
namespace dk {
enum class ClipboardWriteStatus { written, invalidPayload, unsupported, permissionDenied, unavailable, failed };
struct ClipboardWriteResult{
 ClipboardWriteStatus status=ClipboardWriteStatus::failed;
 bool written()const noexcept{return status==ClipboardWriteStatus::written;}
};
// Separate from repository-ID load and target dispatch. Owned format bytes
// only. The backend must reject unsupported formats without altering clipboard.
class IClipboardPayloadWriter{
public:
 virtual ~IClipboardPayloadWriter()=default;
 virtual ClipboardWriteResult writeLocalNamed(const LocalNamedFormats&)noexcept{return {ClipboardWriteStatus::unsupported};}
 ClipboardWriteResult write(const ClipboardPayload& p)noexcept{
  if(p.empty()||!p.valid())return {ClipboardWriteStatus::invalidPayload};
  return writeValid(p);
 }
private:
 virtual ClipboardWriteResult writeValid(const ClipboardPayload&)noexcept=0;
};
}
