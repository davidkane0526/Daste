#pragma once
#include "../Core/ClipboardPayload.h"
#include "../Core/LocalNamedClipboard.h"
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
 // Same result as writeLocalNamed; a backend may take the bytes instead of
 // copying them. The caller must not use the formats' bytes afterwards.
 virtual ClipboardWriteResult consumeLocalNamed(LocalNamedFormats&& formats)noexcept{return writeLocalNamed(formats);}
 ClipboardWriteResult write(const ClipboardPayload& p)noexcept{
  if(p.empty()||!p.valid())return {ClipboardWriteStatus::invalidPayload};
  return writeValid(p);
 }
private:
 virtual ClipboardWriteResult writeValid(const ClipboardPayload&)noexcept=0;
};
}
