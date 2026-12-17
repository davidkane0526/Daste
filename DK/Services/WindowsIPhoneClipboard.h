#pragma once
#include "NativeCapturePipeline.h"
#include "../Sync/AppleRemoteXpc.h"
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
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
};

PullReplyInfo parsePasteboardPullReply(const sync::apple::XpcValue& reply);
sync::apple::XpcValue buildPasteboardPullRequest(bool allPromised);
sync::apple::XpcValue buildPasteboardSetRequest(std::string_view textUtf8);

class WindowsIPhoneClipboard final : public dk::ILocalTextSyncSink {
public:
    static constexpr std::size_t maxTextBytes = 65536;
    static constexpr auto echoSuppressionWindow = std::chrono::seconds(120);

    WindowsIPhoneClipboard() = default;
    ~WindowsIPhoneClipboard() override { stop(); }

    WindowsIPhoneClipboard(const WindowsIPhoneClipboard&) = delete;
    WindowsIPhoneClipboard& operator=(const WindowsIPhoneClipboard&) = delete;

    bool start(sync::CapturePolicy policy, std::string explicitEndpoint = {});
    void stop() noexcept;

    void publish(const sync::CaptureSource& source, const ClipboardPayload& payload) noexcept override;

private:
    struct ActiveSession;

    void runCoordinator();
    void runPusher();
    void runOneSession(const std::string& explicitEndpoint, int& backoffMs);
    bool pullAndApply(ActiveSession& session, bool applyToClipboard);
    bool pushPendingToPhone(ActiveSession& session, const std::string& textUtf8);
    void closeActiveSession(std::shared_ptr<ActiveSession> session) noexcept;

    sync::CapturePolicy policy_{};
    std::string explicitEndpoint_;

    std::atomic_bool running_{false};
    std::atomic_bool stopRequested_{false};

    std::mutex sessionMutex_;
    std::shared_ptr<ActiveSession> activeSession_;

    std::mutex pushMutex_;
    std::condition_variable pushCv_;
    std::optional<std::string> pendingPushUtf8_;

    std::mutex stateMutex_;
    std::string lastChangeId_;
    bool hasLastChange_ = false;
    std::array<std::uint8_t, 32> lastPushHash_{};
    std::chrono::steady_clock::time_point lastPushAt_{};
    bool hasLastPush_ = false;
    std::array<std::uint8_t, 32> lastPullHash_{};
    std::chrono::steady_clock::time_point lastPullAt_{};
    bool hasLastPull_ = false;

    std::mutex pasteboardRpcMutex_;
    std::thread coordinatorThread_;
    std::thread pusherThread_;
};

} // namespace dk::win32
