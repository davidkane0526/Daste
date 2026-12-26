#pragma once
#include "AndroidPairingStore.h"
#include "CaptureSourcePolicy.h"
#include "NativeCapturePipeline.h"
#include "PhoneEchoGuard.h"
#include "WindowsAndroidDiscovery.h"
#include <atomic>
#include <condition_variable>
#include <deque>

namespace dk::win32 {
enum class AndroidSyncPhase {
    stopped,
    notPaired,
    searching,      // asking the network where the phone is
    connecting,
    connected,
    phoneAway,      // not announced: Wi-Fi or wireless debugging is off
    unreachable,    // announced, but no connection: isolation or a firewall
    pairAgain,      // the phone no longer accepts this PC
    wrongPhone,     // something answered without the shared secret
    helperFailed,   // connected, but the helper does not run on this phone
    refused         // the phone is there, but wireless debugging is off or moved to another port
};

struct AndroidSyncSnapshot {
    AndroidSyncPhase phase = AndroidSyncPhase::stopped;
    std::string deviceName;     // UTF-8
    std::string androidRelease;
    std::uint64_t sent = 0, received = 0;
    std::vector<std::string> events; // newest last; stage names, never content
    std::vector<std::string> helper; // why the helper last failed to start, as the phone said it
};

// Text sync with one Android phone and no app on it: the phone's own wireless
// debugging, Daste's ADB client and a small helper that runs as the shell user.
// The helper is not installed and a phone restart ends it.
class WindowsAndroidClipboard final : public ILocalTextSyncSink {
public:
    WindowsAndroidClipboard() = default;
    ~WindowsAndroidClipboard() override { stop(); }

    bool start(sync::CapturePolicy policy);
    void stop() noexcept;
    bool running() const noexcept { return running_.load(); }
    // Stops, and first removes the helper from the phone when it is connected.
    // Returns whether the phone was cleaned.
    bool stopAndForget() noexcept;

    void setPolicy(sync::CapturePolicy policy);
    void setSendEnabled(bool on) noexcept { send_ = on; }
    void setReceiveEnabled(bool on) noexcept { receive_ = on; }
    // "address:port" from the phone's wireless-debugging screen, for networks
    // where it cannot be found. Empty finds it automatically.
    void setManualEndpoint(std::string endpoint);

    void reconnectNow() noexcept;
    void networkChanged() noexcept;

    void publish(const sync::CaptureSource& source, const ClipboardPayload& payload) noexcept override;
    AndroidSyncSnapshot snapshot() const;

private:
    struct Outgoing {
        std::string text;
        PhoneEchoGuard::Hash hash{};
        bool sensitive = false;
        std::chrono::steady_clock::time_point at{};
    };
    enum class Outcome { stopped, lost, retry, giveUp };

    void run();
    Outcome attempt(const std::vector<IPhoneEndpoint>& endpoints);
    Outcome synchronize(sync::adb::AdbConnection& adb, sync::adb::AndroidClipSession& session);
    void pump(sync::adb::AndroidClipSession& session);
    void receive(const sync::adb::ClipEvent& event);
    void phase(AndroidSyncPhase value);
    void note(std::string event);
    std::vector<IPhoneEndpoint> candidates(const AndroidBrowser& browser) const;

    std::atomic_bool running_{false}, stopping_{false}, abort_{false}, forget_{false}, send_{true}, receive_{true};
    bool cleaned_ = false;
    std::thread thread_;

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::uint64_t signals_ = 0;     // announcements, network changes and requests
    bool network_ = false, now_ = false;
    std::optional<Outgoing> outgoing_;
    PhoneEchoGuard echo_;
    std::map<std::uint32_t, PhoneEchoGuard::Hash> waiting_;
    sync::adb::AndroidClipSession* session_ = nullptr;
    sync::CapturePolicy policy_;
    std::string manual_;
    AndroidPairingRecord record_;
    AndroidSyncSnapshot state_;
};

// ---- Pairing, for the setup window. Blocking: never call it on the UI thread. ----
struct AndroidPairRequest {
    std::string password;       // the six digits, or the password inside our QR code
    std::string instance;       // our QR code's name; empty for a typed code
    std::string pairEndpoint;   // typed "address:port", else found on the network
    std::string connectEndpoint;
};
enum class AndroidPairStep { waitingForPhone, pairing, connecting, startingHelper };
enum class AndroidPairResult {
    paired,
    cancelled,
    noNetwork,
    phoneNotFound,
    severalPhones,
    wrongCode,
    connectionLost,
    connectionNotFound,     // paired, but the connection port was not announced
    helperFailed,           // paired and saved, but the helper did not start
    saveFailed
};
AndroidPairResult pairAndroidPhone(const AndroidPairRequest& request, const std::atomic_bool& cancel,
                                   const std::function<void(AndroidPairStep)>& progress) noexcept;

// The name and password shown in one QR code, and the text it encodes.
struct AndroidQrInvitation {
    std::string instance, password;
    std::string text() const { return "WIFI:T:ADB;S:" + instance + ";P:" + password + ";;"; }
    static std::optional<AndroidQrInvitation> create();
};

// The helper program from this executable's resources; empty when missing.
std::span<const std::uint8_t> androidHelperProgram() noexcept;
inline constexpr int kAndroidHelperResource = 235;
} // namespace dk::win32
