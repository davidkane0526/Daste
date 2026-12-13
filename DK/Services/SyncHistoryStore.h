#pragma once
#include "SyncWorkerPorts.h"
namespace dk::sync {
enum class HistoryApplyResult { rejected, applied, duplicate };
enum class HistorySelection { text, rich, automatic, automaticRich };
// Scoped worker-owned history provider. Never pass SQL handles to protocol
// or capture orchestration. Receipt and history insertion are one durable
// transaction; callers retain trust/revocation serialization.
class ISyncHistoryStore{
public:
 virtual ~ISyncHistoryStore()=default;
 virtual std::optional<ClipboardPayload> select(std::int64_t id,std::int64_t revision,HistorySelection mode,bool images=false)=0;
 virtual SourceSnapshotState inspect(std::int64_t id,const ClipboardPayload&,bool images)=0;
 virtual bool admit(const ClipboardPayload&)=0;
 virtual HistoryApplyResult apply(const wire::Message&,const core::DeviceIdentity&,std::int64_t now,bool approved,wire::Protocol)=0;
};
}
