#pragma once
#include "../Models/Clip.h"
#include <cstddef>
namespace dk {
// Local repository IDs, in the caller's selection order. They are not sync
// UUIDs. A platform adapter is bound to the active local repository.
inline constexpr std::size_t clipboardLoadLimit=48;
struct ClipboardLoadRequest {
 std::vector<ClipId> ids;
 PasteMode mode=PasteMode::Original;
};
enum class ClipboardLoadStatus {
 loaded, invalidRequest, unsupported, permissionDenied, unavailable, failed
};
struct ClipboardLoadResult {
 ClipboardLoadStatus status=ClipboardLoadStatus::failed;
 // 'loaded' means the native adapter reported clipboard staging success.
 // It is NOT evidence that a target received a paste or read the clipboard.
 bool loaded()const noexcept{return status==ClipboardLoadStatus::loaded;}
};
inline bool validClipboardLoad(const ClipboardLoadRequest& r)noexcept{
 if(r.ids.empty()||r.ids.size()>clipboardLoadLimit||
    (r.mode!=PasteMode::Original&&r.mode!=PasteMode::PlainText))return false;
 for(std::size_t i=0;i<r.ids.size();++i){
  if(r.ids[i]<=0)return false;
  for(std::size_t j=0;j<i;++j)if(r.ids[j]==r.ids[i])return false;
 }
 return true;
}
// Native clipboard calls run on the platform's designated owner thread.
// This contract neither owns an OS handle nor promises arbitrary-thread use.
// Implementations must not activate a target or synthesize a paste event.
// Original means use native stored formats; do not silently convert to text
// when unsupported. Permission errors must not be reported as success.
class IClipboardLoadPort {
public:
 virtual ~IClipboardLoadPort()=default;
 ClipboardLoadResult load(const ClipboardLoadRequest& request)noexcept{
  if(!validClipboardLoad(request))return {ClipboardLoadStatus::invalidRequest};
  return loadValidated(request);
 }
private:
 virtual ClipboardLoadResult loadValidated(const ClipboardLoadRequest& request)noexcept=0;
};
}
