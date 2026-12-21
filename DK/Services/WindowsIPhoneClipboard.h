#pragma once
#include "NativeCapturePipeline.h"
#include "WindowsIPhoneProbe.h"
#include "IPhonePasteboardContent.h"
#include "IPhoneClipInbox.h"
#include "../Sync/AppleRemoteXpc.h"
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace dk::win32 {

struct PlistStringMap {
    std::vector<std::pair<std::string, std::string>> entries;
    std::string_view find(std::string_view key) const noexcept;
};

// Parse string fields from either an XML <plist> dict or a binary bplist00 dict.
std::optional<PlistStringMap> parseNotificationPlist(std::span<const std::uint8_t> raw);

enum class PullReplyStatus {
    ok,
    universalClipboardSkipped,
    emptyOrUnsupported,
    error
};

struct PullReplyInfo {
    PullReplyStatus status = PullReplyStatus::error;
    std::string changeId;
    std::string textUtf8;
    // A plain-text representation was too large for the threshold and came
    // back with only its size (Safari, Shortcuts): fetch it again.
    std::optional<std::uint64_t> textSizeHint;
};

// One item queued for the phone. Text and images follow the clipboard; a file
// is sent only when the user chooses "Send to iPhone".
struct IPhonePushItem {
    enum class Kind { text, png, file };
    Kind kind = Kind::text;
    std::string textUtf8;
    std::vector<std::uint8_t> bytes;
    // A copied bitmap without a PNG: converted to PNG on the sending thread,
    // so the capture worker never waits for image encoding.
    std::vector<std::uint8_t> dib;
    std::string uti;
    std::string name;
};

// A copied bitmap still waiting as a raw DIB; the pusher encodes it to PNG
// while it waits, so an offline phone does not keep the raw pixels alive.
inline bool pushNeedsPngEncoding(const IPhonePushItem& item) noexcept {
    return item.kind == IPhonePushItem::Kind::png && item.bytes.empty() && !item.dib.empty();
}

// Builds the history record for what arrived from the phone. Text becomes
// CF_UNICODETEXT, an image PNG, a received file a CF_HDROP of its saved path.
std::optional<ClipboardPayload> iphoneHistoryPayload(
    const std::string* textUtf8, const std::vector<std::uint8_t>* png, const std::wstring* filePath);
// The capture source recorded with clips from the phone: "iphone:" and the
// device name, percent-encoded so it is a valid source id.
std::string iphoneHistorySource(std::string_view deviceName);
// The history inbox entry for a received clip, without source, time and
// change id. A PNG over ClipboardPayload::maxBytes becomes one local-only
// "PNG" named format instead of being left out of history.
std::optional<IPhoneInboxItem> iphoneHistoryItem(
    const std::string* textUtf8, const std::vector<std::uint8_t>* png, const std::wstring* filePath);



PullReplyInfo parsePasteboardPullReply(const sync::apple::XpcValue& reply);
sync::apple::XpcValue buildPasteboardPullRequest(bool allPromised);
sync::apple::XpcValue buildPasteboardSetRequest(std::string_view textUtf8);

enum class IPhoneSyncPhase {
    stopped,
    notPaired,
    legacyPairingNeedsRepair,
    identityMismatch,
    ddiMissing,
    pasteboardUnavailable,
    discovering,
    connecting,
    connected,
    endpointUnreachable,
    phoneAway,
    backoff
};

struct IPhoneSyncSnapshot {
    IPhoneSyncPhase phase = IPhoneSyncPhase::stopped;
    std::string deviceName;
    std::string deviceModel;
    std::string lastEndpoint;
    std::string explicitEndpoint;
    std::string lastFailureStage;
    int lastErrorCode = 0;
    int consecutiveMissCount = 0;
    bool sendEnabled = true;
    bool receiveEnabled = true;
    std::uint64_t pushedCount = 0;
    std::uint64_t pulledCount = 0;
    IPhoneDiscoveryDiagnostics lastDiscovery;
    std::vector<std::string> recentDiagnostics;
};

enum class IPhoneSessionAttemptOutcome {
    connectedEnded,
    notPaired,
    legacyPairingNeedsRepair,
    deviceIdentityMismatch,
    ddiMissing,
    pasteboardUnavailable,
    noEndpoint,
    endpointUnreachable
};

struct IPhoneReconnectDecision {
    IPhoneSyncPhase phase = IPhoneSyncPhase::backoff;
    bool stopCoordinator = false;
    int nextWaitMs = 1000;
    int nextBackoffMs = 1000;
    int nextMissCount = 0;
};

IPhoneReconnectDecision computeIPhoneReconnectDecision(
    IPhoneSessionAttemptOutcome outcome,
    int consecutiveNoEndpointCount,
    int currentBackoffMs) noexcept;

bool shouldApplyPullResult(
    std::uint64_t generationAtPullStart,
    std::uint64_t currentGeneration,
    bool hasPendingPush) noexcept;

std::string sanitizeDiagnosticEvent(std::string_view tag, long long code = -1);

class WindowsIPhoneClipboard final : public dk::ILocalTextSyncSink {
public:
    static constexpr std::size_t maxTextBytes = 65536;
    static constexpr std::size_t maxDiagEntries = 32;
    static constexpr auto echoSuppressionWindow = std::chrono::seconds(120);

    WindowsIPhoneClipboard() = default;
    ~WindowsIPhoneClipboard() override { stop(); }

    WindowsIPhoneClipboard(const WindowsIPhoneClipboard&) = delete;
    WindowsIPhoneClipboard& operator=(const WindowsIPhoneClipboard&) = delete;

    bool start(sync::CapturePolicy policy, std::string explicitEndpoint = {});
    void stop() noexcept;

    void publish(const sync::CaptureSource& source, const ClipboardPayload& payload) noexcept override;
    // Explicit "Send to iPhone" for one file; false when it cannot be queued
    // (not running, not a regular file, or larger than kMaxPushedFileBytes).
    bool sendFile(const std::wstring& path) noexcept;
    // Received iPhone clips go to the local history through iphoneClipInbox.
    void setRecordHistory(bool enabled) noexcept { recordHistory_.store(enabled, std::memory_order_release); }

    void setSendEnabled(bool enabled) noexcept;
    void setReceiveEnabled(bool enabled) noexcept;
    void setAutoDdiInstallEnabled(bool enabled) noexcept;
    bool running() const noexcept { return running_.load(std::memory_order_acquire); }
    bool sendEnabled() const noexcept { return sendEnabled_.load(std::memory_order_acquire); }
    bool receiveEnabled() const noexcept { return receiveEnabled_.load(std::memory_order_acquire); }
    bool autoDdiInstallEnabled() const noexcept { return autoDdiInstallEnabled_.load(std::memory_order_acquire); }
    void setPolicy(sync::CapturePolicy policy);

    void notifyPowerResumed() noexcept;
    void notifyNetworkChanged() noexcept;
    void requestReconnectNow() noexcept;

    IPhoneSyncSnapshot snapshot() const;

private:
    struct ActiveSession;
    struct MetadataPollResult {
        bool transportOk = false;
        bool universalClipboard = false;
        std::string changeId;
    };

    void runCoordinator();
    void runPusher();
    IPhoneSessionAttemptOutcome runOneSession(const std::string& explicitEndpoint);
    MetadataPollResult pullMetadataChangeId(ActiveSession& session);
    bool pullAndApply(ActiveSession& session, bool applyToClipboard);
    std::optional<sync::apple::XpcValue> pasteboardRpc(
        ActiveSession& session, const sync::apple::XpcValue& request, int timeoutMs);
    bool pushPendingToPhone(ActiveSession& session, const IPhonePushItem& item);
    void queuePush(IPhonePushItem item) noexcept;
    void closeActiveSession(std::shared_ptr<ActiveSession> session) noexcept;
    void setPhase(IPhoneSyncPhase phase) noexcept;
    void setFailureDetail(std::string_view stage, int code = 0) noexcept;
    void appendDiag(std::string_view tag, long long code = -1) noexcept;
    void wakeCoordinator(std::string_view reasonTag) noexcept;

    mutable std::mutex policyMutex_;
    sync::CapturePolicy policy_{};
    std::string explicitEndpoint_;

    std::atomic_bool running_{false};
    std::atomic_bool stopRequested_{false};
    std::atomic_bool sendEnabled_{true};
    std::atomic_bool receiveEnabled_{true};
    std::atomic_bool autoDdiInstallEnabled_{false};
    std::atomic<std::uint64_t> pushGeneration_{0};

    std::mutex sessionMutex_;
    std::shared_ptr<ActiveSession> activeSession_;

    std::mutex pushMutex_;
    std::condition_variable pushCv_;
    std::optional<IPhonePushItem> pendingPush_;
    std::atomic_bool recordHistory_{true};

    std::mutex coordMutex_;
    std::condition_variable coordCv_;
    bool wakeRequested_ = false;

    std::mutex stateMutex_;
    std::string lastChangeId_;
    bool hasLastChange_ = false;
    std::array<std::uint8_t, 32> lastPushHash_{};
    std::chrono::steady_clock::time_point lastPushAt_{};
    // Coordinator thread only: rate limit for the full /24 port-49152 sweep.
    std::chrono::steady_clock::time_point lastSubnetSweepAt_{};
    // Coordinator thread only: rate limit for wakes by the phone's mDNS announcement.
    std::chrono::steady_clock::time_point lastAnnounceWakeAt_{};
    std::atomic_bool announceWoke_{false};
    bool hasLastPush_ = false;
    std::array<std::uint8_t, 32> lastPullHash_{};
    std::chrono::steady_clock::time_point lastPullAt_{};
    bool hasLastPull_ = false;

    mutable std::mutex diagMutex_;
    IPhoneSyncPhase phase_ = IPhoneSyncPhase::stopped;
    std::string diagDeviceName_;
    std::string diagDeviceModel_;
    std::string diagLastEndpoint_;
    std::string diagLastFailureStage_;
    int diagLastErrorCode_ = 0;
    int diagConsecutiveMissCount_ = 0;
    IPhoneDiscoveryDiagnostics diagLastDiscovery_{};
    std::uint64_t pushedCount_ = 0;
    std::uint64_t pulledCount_ = 0;
    std::deque<std::string> recentDiagnostics_;

    std::mutex pullRpcMutex_;
    std::mutex pushRpcMutex_;
    std::thread coordinatorThread_;
    std::thread pusherThread_;
};

} // namespace dk::win32
