#pragma once
#include "../Sync/AndroidClipSession.h"
#include <filesystem>

namespace dk::win32 {
// What this PC needs to reach its one paired Android phone. Kept in
// %LOCALAPPDATA%\Daste, protected with DPAPI for the Windows user.
struct AndroidPairingRecord {
    sync::adb::Bytes key;                // AdbKey::exportPrivate
    sync::adb::PhoneIdentity identity;
    std::string deviceId;                // the phone's name in network announcements
    std::string deviceName;              // its model, for display only
    std::string lastHost;                // last IPv4 address, only a hint

    AndroidPairingRecord() = default;
    AndroidPairingRecord(const AndroidPairingRecord&) = default;
    AndroidPairingRecord& operator=(const AndroidPairingRecord&) = default;
    ~AndroidPairingRecord();
};

std::filesystem::path androidPairingPath();
std::optional<AndroidPairingRecord> loadAndroidPairing(const std::filesystem::path& path = androidPairingPath()) noexcept;
bool saveAndroidPairing(const AndroidPairingRecord& record, const std::filesystem::path& path = androidPairingPath()) noexcept;
bool deleteAndroidPairing(const std::filesystem::path& path = androidPairingPath()) noexcept;
} // namespace dk::win32
