#pragma once
#include "McpTools.h"
#include "SyncServiceContract.h"
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace dk {
class IApplicationBackend;
}
namespace dk::win32 {
class WindowsIPhoneClipboard;

struct McpSyncPeerSnapshot {
    std::string peerId;
    std::string peerName;
    std::string peerPin;
    std::string role;
    std::string address;
    std::uint16_t port = 0;
    std::uint16_t boundPort = 0;
    std::string phase;
    std::string fault;
    std::string issue;
    std::string channel;
    std::string directState;
    std::string relayState;
    std::uint64_t sent = 0;
    std::uint64_t received = 0;
    std::uint64_t skipped = 0;
    std::uint64_t pending = 0;
    std::uint64_t heartbeats = 0;
    bool automaticTextTransfer = false;
};

class McpSyncSnapshotCache {
public:
    void update(std::vector<McpSyncPeerSnapshot> peers, std::string lastFailure) noexcept {
        try {
            std::lock_guard lock(mu_);
            peers_ = std::move(peers);
            lastFailure_ = std::move(lastFailure);
        } catch (...) {
        }
    }

    std::pair<std::vector<McpSyncPeerSnapshot>, std::string> read() const {
        std::lock_guard lock(mu_);
        return {peers_, lastFailure_};
    }

private:
    mutable std::mutex mu_;
    std::vector<McpSyncPeerSnapshot> peers_;
    std::string lastFailure_;
};

struct McpKernelContext {
    dk::IApplicationBackend* backend = nullptr;
    WindowsIPhoneClipboard* iphone = nullptr;
    const McpSyncSnapshotCache* syncCache = nullptr;
    std::function<dk::app::NativeDiagnosticResult()> sampleDiagnostic;
    std::uint64_t startedTick = 0;
    std::string mcpEndpoint;
    std::function<std::string()> readMcpEndpoint;
};

mcp::KernelInvoke makeWindowsMcpKernel(McpKernelContext ctx);

} // namespace dk::win32
