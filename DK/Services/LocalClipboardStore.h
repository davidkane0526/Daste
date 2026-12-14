#pragma once
#include "ClipboardCaptureCoordinator.h"
#include <string>
namespace dk {
enum class LocalSaveStatus{inserted,duplicate,rejected,failed,queued};
struct LocalSaveResult{LocalSaveStatus status=LocalSaveStatus::failed;std::int64_t id=0,revision=0;};
struct LocalClipboardRecord{
 ClipboardPayload payload;
 std::string source;
 std::uint64_t capturedAt=0;
 LocalNamedFormats named;
 bool namedSyncEligible=false;bool localOnly=false;
 std::vector<std::uint8_t> sourceIcon;
 std::string sourceName; // Display-only friendly name of the source application (UTF-8).
 std::int64_t destinationGroup=0; // Explicit copy-to-group; never deduplicate against existing clips.
 bool partial=false,uncertainSource=false;
};
class ILocalClipboardStore{
public:
 virtual ~ILocalClipboardStore()=default;
 // Atomic exact-byte deduplication and insert; no OS data or handles.
 virtual bool prepareLocal(LocalClipboardRecord&){return true;}
 virtual LocalSaveResult saveLocal(const LocalClipboardRecord&)=0;
};
}
