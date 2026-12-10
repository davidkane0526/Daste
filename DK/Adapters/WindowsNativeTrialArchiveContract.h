#pragma once
#include "../Services/NativeTrialArchiveContract.h"
#include <cstdint>
#include <memory>
#include <string>
namespace dk::app {
enum class NativeArchiveStatus{failed,exists,prepared,rolledBack};
struct NativeArchiveResult{
 NativeArchiveStatus status=NativeArchiveStatus::failed;
 std::wstring destination;
 std::uint64_t records=0,formats=0,unsupported=0;
};
// Windows-only adapter API. Wide paths stay at the Win32/MFC boundary.
NativeArchiveResult prepareNativeTrialArchive(const std::wstring& source)noexcept;
NativeArchiveResult rollbackNativeTrialArchive(const std::wstring& source)noexcept;
std::shared_ptr<IHistoryReadSession> openNativeArchiveReader(const std::wstring& source)noexcept;
std::shared_ptr<INativeTrialSession> openNativeTrialSession(const std::wstring& source,const std::wstring& allowedApps,bool images,bool explicitlyConfirmed)noexcept;
bool prepareNativeTrialSync(const std::wstring& history,const std::wstring& sidecar)noexcept;
}
