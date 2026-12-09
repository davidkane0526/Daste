#pragma once
#include <string>
#include <cstdint>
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
}
