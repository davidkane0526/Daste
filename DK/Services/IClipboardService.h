#pragma once
#include "../Models/Clip.h"
namespace dk {
// Synchronous contract for adapter implementation. Caller must schedule
// queries away from the UI thread and marshal OLE operations to its owner.
class IClipboardService {
public:
    virtual ~IClipboardService()=default;
    virtual ClipPage query(const QueryOptions& options)=0;
    virtual Result paste(ClipId id,PasteMode mode)=0;
    virtual Result copyToClipboard(ClipId id)=0;
    virtual Result remove(ClipId id)=0;
};
}
