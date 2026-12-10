#pragma once
#include <string>
#include <cstdint>
#include <memory>
#include "ApplicationBackend.h"
namespace dk::app {
enum class NativeArchiveStatus{failed,exists,prepared,rolledBack};
struct NativeArchiveResult{
 NativeArchiveStatus status=NativeArchiveStatus::failed;
 std::wstring destination;
 std::uint64_t records=0,formats=0,unsupported=0;
};
// Explicit user action only. Never selects the native backend, changes
// the production settings, or deletes an existing database.
NativeArchiveResult prepareNativeTrialArchive(const std::wstring& source)noexcept;
NativeArchiveResult rollbackNativeTrialArchive(const std::wstring& source)noexcept;
// Only a prepared archive bound to the current physical source may be read.
std::shared_ptr<IHistoryReadSession> openNativeArchiveReader(const std::wstring& source)noexcept;
// A process-local explicitly authorized trial, not a permanent startup switch.
// Owner is the UI thread; shared repository/session handles may be used by
// drained workers. No legacy profile writes, no implicit fallback.
class INativeTrialSession{
public:
 virtual ~INativeTrialSession()=default;
 virtual bool valid()noexcept=0;
 virtual std::wstring historyPath()const=0;
 virtual std::wstring sidecarPath()const=0;
 virtual std::shared_ptr<IHistoryReadSession> reader()=0;
 virtual std::unique_ptr<IHistoryViewRepository> repository()=0;
 virtual std::unique_ptr<IClipboardLoadPort> loader()=0;
 virtual std::optional<HistoryEditRequest> prepareEdit(std::int64_t,std::u16string_view,const std::string&,const PreviewSnapshot&)=0;
 virtual bool startCapture(bool legacyDisconnected)noexcept=0;
 virtual bool capturing()const noexcept=0;
 virtual void stopCapture()noexcept=0;
};
// Explicit local application allowlist, separate from each peer's consent.
std::shared_ptr<INativeTrialSession> openNativeTrialSession(const std::wstring& source,const std::wstring& allowedApps,bool images,bool explicitlyConfirmed)noexcept;
// A separate, physically bound sync ledger; never automatically rebind.
bool prepareNativeTrialSync(const std::wstring& history,const std::wstring& sidecar)noexcept;
}
