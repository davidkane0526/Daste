#pragma once
#include "SyncRuntimeTypes.h"
#include "AutoPayloadPolicy.h"
#include "../Sync/TextWire.h"

namespace dk::sync {
// Worker-thread ports. Implementations own their native storage/credential
// handles and must not invoke UI code. No Windows, SQLite or filesystem types.
class SyncAuthorityPort {
public:
 virtual ~SyncAuthorityPort()=default;
 virtual const core::DeviceIdentity& local()const noexcept=0;
 virtual const core::DeviceIdentity& peer()const noexcept=0;
 // Exact current local identity, certificate pin, peer trust and cancellation.
 virtual bool authorized()=0;
};
struct AutomaticQueueItem {
 std::string event,origin,object;
 std::int64_t sequence=0,localClipId=0;
 wire::Bytes envelope;
};
enum class SourceSnapshotState { exact, missing, changedOrUnavailable };
enum class ReceiveCommit { rejected, quarantined, applied, replay };
class AutomaticQueuePort {
public:
 virtual ~AutomaticQueuePort()=default;
 // Claim reserves a retry slot durably, never removes an item.
 virtual bool recover(std::int64_t now)=0;
 virtual std::optional<AutomaticQueueItem> claim(std::int64_t now)=0;
 // Only a validated, exact final Applied ACK may reach this function.
 virtual bool finish(const AutomaticQueueItem& item)=0;
 // Distinct from finish: no ACK, only a definitively missing local source.
 virtual bool discardMissing(const AutomaticQueueItem& item)=0;
 virtual std::uint64_t pending()=0;
 virtual bool purge()=0;
};
class AutomaticHistoryPort {
public:
 virtual ~AutomaticHistoryPort()=default;
 virtual SourceSnapshotState inspect(const AutomaticQueueItem&,const ClipboardPayload&,bool images)=0;
 // Includes platform-specific full PNG decode. Structural validation alone
 // must never be substituted for the image admission gate.
 virtual bool admitImage(const ClipboardPayload&)=0;
 // Exact peer, durable quarantine, atomic history+receipt, replay check.
 // applied/replay mean the durable receipt is committed and quarantine
 // cleanup succeeded. The adapter must serialize with trust revocation;
 // cancellation may stop an uncommitted operation, never undo a commit.
 virtual ReceiveCommit receive(const wire::Message&,wire::Protocol)=0;
};
}
