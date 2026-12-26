// The Windows side of Android sync that needs no phone: the protected pairing
// record, network announcements and discovery that starts and stops cleanly.
#undef NDEBUG
#include "WindowsAndroidClipboard.h"
#include "PhoneClipText.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace dk::win32;
using dk::sync::adb::Bytes;

namespace {
void testRecord() {
    const auto folder = std::filesystem::temp_directory_path() / (L"daste-android-test-" + std::to_wstring(GetCurrentProcessId()));
    const auto path = folder / L"AndroidPairing.dpapi";
    assert(!loadAndroidPairing(path));
    AndroidPairingRecord record;
    record.key = Bytes(1200, 7);
    record.identity = *dk::sync::adb::PhoneIdentity::create();
    record.deviceId = "adb-TEST-abc123";
    record.deviceName = "Test phone";
    assert(saveAndroidPairing(record, path));
    record.lastHost = "192.0.2.7";
    assert(saveAndroidPairing(record, path)); // replaces the first
    const auto back = loadAndroidPairing(path);
    assert(back && back->key == record.key && back->identity.folder == record.identity.folder && back->identity.secret == record.identity.secret);
    assert(back->deviceId == record.deviceId && back->deviceName == record.deviceName && back->lastHost == record.lastHost);
    std::vector<char> raw;
    {
        std::ifstream in(path, std::ios::binary);
        raw.assign(std::istreambuf_iterator<char>(in), {});
    }
    assert(std::string(raw.begin(), raw.end()).find("Test phone") == std::string::npos);
    raw[raw.size() / 2] ^= 1;
    {
        std::ofstream out(path, std::ios::binary);
        out.write(raw.data(), static_cast<std::streamsize>(raw.size()));
    }
    assert(!loadAndroidPairing(path));
    assert(deleteAndroidPairing(path) && deleteAndroidPairing(path) && !loadAndroidPairing(path));
    record.deviceId.clear();
    assert(!saveAndroidPairing(record, path));
    std::error_code ignored;
    std::filesystem::remove(folder, ignored); // empty now
}

void put16(Bytes& out, unsigned v) { out.push_back(static_cast<std::uint8_t>(v >> 8)); out.push_back(static_cast<std::uint8_t>(v)); }
void putName(Bytes& out, std::string_view name) {
    while (!name.empty()) {
        const auto dot = name.find('.');
        const auto label = name.substr(0, dot);
        out.push_back(static_cast<std::uint8_t>(label.size()));
        out.insert(out.end(), label.begin(), label.end());
        name = dot == name.npos ? std::string_view{} : name.substr(dot + 1);
    }
    out.push_back(0);
}
void putRecord(Bytes& out, std::string_view name, unsigned type, const Bytes& data) {
    putName(out, name);
    put16(out, type);
    put16(out, 1);
    put16(out, 0);
    put16(out, 120);
    put16(out, static_cast<unsigned>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
}

void testAnnouncement() {
    const std::string instance = "adb-TEST-abc123." + std::string(kAndroidConnectService);
    Bytes packet;
    for (unsigned v : {0u, 0x8400u, 0u, 3u, 0u, 0u}) put16(packet, v);
    Bytes target, service;
    putName(target, instance);
    for (unsigned v : {0u, 0u, 37123u}) put16(service, v);
    putName(service, "Android.local");
    putRecord(packet, kAndroidConnectService, 12, target);
    putRecord(packet, instance, 33, service);
    putRecord(packet, "Android.local", 1, Bytes{192, 0, 2, 7});
    const auto found = parseMdnsResponsePacket(packet, kAndroidConnectService);
    assert(found.size() == 1 && found[0].instanceName == instance && found[0].port == 37123 && found[0].ipv4s.size() == 1);
    assert(parseMdnsResponsePacket(packet, kAndroidPairingService).empty() && parseMdnsResponsePacket(packet).empty());
}

void testDiscoveryEnds() {
    for (int i = 0; i < 3; ++i) {
        const auto begin = std::chrono::steady_clock::now();
        {
            AndroidBrowser browser(kAndroidPairingService, [] {}, "192.0.2.7");
            std::uint64_t seen = 0;
            browser.refresh();
            browser.wait(seen, 300);
            for (const auto& one : browser.found()) assert(!one.instance.empty() && one.instance.find("_adb") == std::string::npos);
        }
        assert(std::chrono::steady_clock::now() - begin < std::chrono::seconds(10));
    }
    // A cancelled pairing changes nothing and returns at once.
    const std::atomic_bool cancel{true};
    AndroidPairRequest request;
    request.password = "000000";
    const auto result = pairAndroidPhone(request, cancel, [](AndroidPairStep) {});
    assert(result == AndroidPairResult::cancelled || result == AndroidPairResult::noNetwork);
}

void testNames() {
    const auto invitation = AndroidQrInvitation::create(), other = AndroidQrInvitation::create();
    assert(invitation && other && invitation->password.size() == 20 && invitation->instance.size() == 14);
    assert(invitation->password != other->password && invitation->instance != other->instance);
    assert(invitation->text() == "WIFI:T:ADB;S:" + invitation->instance + ";P:" + invitation->password + ";;");
    assert(phoneHistorySource("android", "A 1", "Android") == "android:%41%20%31");
    WindowsAndroidClipboard idle;
    idle.reconnectNow();
    idle.stop();
    assert(!idle.running() && idle.snapshot().phase == AndroidSyncPhase::stopped);
}
} // namespace

int main() {
    testRecord();
    testAnnouncement();
    testDiscoveryEnds();
    testNames();
    std::cout << "Windows Android services passed\n";
}
