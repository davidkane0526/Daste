#pragma once
#include "WindowsIPhoneProbe.h"
#include <memory>
#include <string>
#include <vector>

namespace dk::win32 {
// Names Android gives its wireless-debugging ports on the local network. The
// ports are random and change, so the announcement is the only way to them.
inline constexpr std::string_view kAndroidPairingService = "_adb-tls-pairing._tcp.local";
inline constexpr std::string_view kAndroidConnectService = "_adb-tls-connect._tcp.local";

struct AndroidAnnouncement {
    std::string instance;                  // lower case, without the service name
    std::vector<IPhoneEndpoint> endpoints; // IPv4 first, then the most recently heard
};

// Asks for one service on every active network card and keeps listening until
// it is destroyed. It sends a question at the start, on refresh() and otherwise
// once a minute, and sleeps in between. Announcements prove nothing about who
// sent them; pairing and the shared secret do that.
class AndroidBrowser {
public:
    // `onChange` runs on the browser's threads after a new announcement.
    // `host` is where the phone was last (IPv4): it is also asked directly,
    // which can work on networks that drop multicast.
    explicit AndroidBrowser(std::string_view service, std::function<void()> onChange = {}, std::string host = {});
    ~AndroidBrowser();
    AndroidBrowser(const AndroidBrowser&) = delete;
    AndroidBrowser& operator=(const AndroidBrowser&) = delete;

    // False without a usable network. The caller then makes a new one later.
    bool running() const noexcept;
    void refresh() noexcept;
    std::vector<AndroidAnnouncement> found() const;
    // Waits for an announcement newer than `seen`, and updates it. Returns
    // false at the timeout or once `cancel` is set.
    bool wait(std::uint64_t& seen, int timeoutMs, const std::atomic_bool* cancel = nullptr) const;

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
} // namespace dk::win32
