#pragma once

#include <objbase.h>
#include "DittoHistoryImport.h"
#include "../Adapters/ExistingDittoDb.h"

namespace dk::standalone {

inline std::optional<DittoArchive> archiveLegacyHistory(const std::wstring& source,
                                                        const std::wstring& destination) {
    if(source.empty()||destination.empty()||sameDatabasePath(source,destination))return {};
    // Hold the selected file open without delete sharing until its snapshot is published.
    struct SourceHandle {
        HANDLE handle;
        ~SourceHandle(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
    } file{CreateFileW(source.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,
                      nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)};
    BY_HANDLE_FILE_INFORMATION identity{};
    if(file.handle==INVALID_HANDLE_VALUE||!GetFileInformationByHandle(file.handle,&identity))return {};
    GUID uuid{};
    wchar_t suffix[40]{};
    if(FAILED(CoCreateGuid(&uuid))||!StringFromGUID2(uuid,suffix,static_cast<int>(std::size(suffix))))return {};
    const auto slash=destination.find_last_of(L"\\/");
    if(slash==destination.npos)return {};
    const auto snapshot=destination.substr(0,slash+1)+L"Ditto-import-"+suffix+L".db";
    if(!backupDittoDb(source.c_str(),snapshot.c_str()))return {};
    const auto key=std::to_string(identity.dwVolumeSerialNumber)+"/"
        +std::to_string(identity.nFileIndexHigh)+"/"+std::to_string(identity.nFileIndexLow)+"/"
        +std::to_string(identity.ftCreationTime.dwHighDateTime)+"/"+std::to_string(identity.ftCreationTime.dwLowDateTime);
    return DittoArchive{sqliteUtf8Path(snapshot.c_str()),key};
}

}
