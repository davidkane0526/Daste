#pragma once
#include "AdbTls.h"
#include <functional>
#include <map>
#include <thread>

namespace dk::sync::adb {
enum class AdbFailure { none, connectionLost, notWirelessDebugging, handshake, notPaired };

// One authenticated connection to a phone's wireless-debugging port. Only what
// Daste needs: fixed shell commands and one socket inside the phone. There is
// deliberately no way for other parts of Daste to run arbitrary commands.
class AdbConnection {
public:
    static std::unique_ptr<AdbConnection> connect(std::unique_ptr<apple::IByteStream> transport, const AdbKey& key,
                                                  int timeoutMs, AdbFailure* failure = nullptr);
    ~AdbConnection();
    AdbConnection(const AdbConnection&) = delete;
    AdbConnection& operator=(const AdbConnection&) = delete;

    const std::string& model() const noexcept { return model_; }
    bool alive() const noexcept;
    // For diagnostics: which step ended the connection, never any content.
    const char* endedBy() const noexcept;
    void close() noexcept;

    // Streams stay usable only while this connection lives.
    std::unique_ptr<apple::IByteStream> open(std::string_view service, int timeoutMs);

    struct Output {
        int exitCode = -1;
        std::string text;    // stdout
        std::string errors;  // stderr
    };
    std::optional<Output> shell(std::string_view command, std::span<const std::uint8_t> input = {}, int timeoutMs = 15000);

private:
    struct Core;
    explicit AdbConnection(std::shared_ptr<Core> core) : core_(std::move(core)) {}
    std::shared_ptr<Core> core_;
    std::thread reader_;
    std::string model_;
};
} // namespace dk::sync::adb
