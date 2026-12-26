#include "AndroidPairingStore.h"
#include "../Sync/WindowsIdentity.h"
#include <windows.h>
#include <shlobj.h>
#include <algorithm>

namespace dk::win32 {
namespace {
using sync::adb::Bytes;
namespace crypto = sync::apple::crypto;
constexpr std::string_view kMagic = "DSTAND01";
constexpr std::size_t kMaxFile = 16 * 1024;

void put(Bytes& out, std::span<const std::uint8_t> field) {
    out.push_back(static_cast<std::uint8_t>(field.size() >> 8));
    out.push_back(static_cast<std::uint8_t>(field.size()));
    out.insert(out.end(), field.begin(), field.end());
}
void put(Bytes& out, std::string_view field) {
    put(out, std::span(reinterpret_cast<const std::uint8_t*>(field.data()), field.size()));
}

struct Wiped {
    Bytes bytes;
    ~Wiped() { crypto::secureZero(bytes); }
};
} // namespace

AndroidPairingRecord::~AndroidPairingRecord() {
    crypto::secureZero(key);
    crypto::secureZero(identity.secret);
}

std::filesystem::path androidPairingPath() {
    PWSTR folder = nullptr;
    std::filesystem::path out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder))) out = std::filesystem::path(folder) / L"Daste" / L"AndroidPairing.dpapi";
    CoTaskMemFree(folder);
    return out;
}

std::optional<AndroidPairingRecord> loadAndroidPairing(const std::filesystem::path& path) noexcept {
    try {
        if (path.empty()) return {};
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return {};
        Bytes raw(kMaxFile);
        DWORD size = 0;
        const bool read = ReadFile(file, raw.data(), static_cast<DWORD>(raw.size()), &size, nullptr) != FALSE;
        CloseHandle(file);
        if (!read || !size || size == raw.size()) return {};
        auto opened = sync::win::protect(std::span(raw).first(size), false);
        if (!opened) return {};
        const Wiped clear{std::move(*opened)};
        std::span<const std::uint8_t> rest(clear.bytes);
        if (rest.size() < kMagic.size() || !std::equal(kMagic.begin(), kMagic.end(), rest.begin())) return {};
        rest = rest.subspan(kMagic.size());
        bool valid = true;
        const auto next = [&]() -> std::span<const std::uint8_t> {
            if (rest.size() < 2) { valid = false; return {}; }
            const std::size_t length = std::size_t{rest[0]} << 8 | rest[1];
            if (rest.size() < 2 + length) { valid = false; return {}; }
            const auto field = rest.subspan(2, length);
            rest = rest.subspan(2 + length);
            return field;
        };
        const auto text = [&] { const auto f = next(); return std::string(f.begin(), f.end()); };
        AndroidPairingRecord out;
        const auto key = next();
        out.key.assign(key.begin(), key.end());
        out.identity.folder = text();
        const auto secret = next();
        if (secret.size() != out.identity.secret.size()) return {};
        std::copy(secret.begin(), secret.end(), out.identity.secret.begin());
        out.deviceId = text();
        out.deviceName = text();
        out.lastHost = text();
        if (!valid || !rest.empty() || out.key.empty() || out.identity.folder.size() != 8 || out.deviceId.empty()) return {};
        return out;
    } catch (...) {
        return {};
    }
}

bool saveAndroidPairing(const AndroidPairingRecord& record, const std::filesystem::path& path) noexcept {
    try {
        if (path.empty() || record.key.empty() || record.key.size() > 8192 || record.deviceId.empty() || record.deviceId.size() > 256 ||
            record.deviceName.size() > 256 || record.lastHost.size() > 64) return false;
        std::error_code ignored;
        std::filesystem::create_directories(path.parent_path(), ignored);
        Wiped clear{Bytes(kMagic.begin(), kMagic.end())};
        clear.bytes.reserve(kMaxFile);
        put(clear.bytes, record.key);
        put(clear.bytes, record.identity.folder);
        put(clear.bytes, record.identity.secret);
        put(clear.bytes, record.deviceId);
        put(clear.bytes, record.deviceName);
        put(clear.bytes, record.lastHost);
        const auto sealed = sync::win::protect(clear.bytes, true);
        const auto id = sync::win::randomId();
        if (!sealed || !id) return false;
        auto temporary = path;
        temporary += L"." + std::wstring(id->begin(), id->end()) + L".tmp";
        const HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        const bool stored = WriteFile(file, sealed->data(), static_cast<DWORD>(sealed->size()), &written, nullptr) &&
                            written == sealed->size() && FlushFileBuffers(file);
        CloseHandle(file);
        if (stored && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        DeleteFileW(temporary.c_str());
        return false;
    } catch (...) {
        return false;
    }
}

bool deleteAndroidPairing(const std::filesystem::path& path) noexcept {
    return !path.empty() && (DeleteFileW(path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND);
}
} // namespace dk::win32
