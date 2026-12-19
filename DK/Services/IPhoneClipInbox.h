#pragma once
#include "../Core/ClipboardPayload.h"
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace dk {
// Clips received from the paired iPhone, waiting for the capture worker to
// save them in the local history (it owns the history connection). Bounded:
// when the worker is not running the oldest clip is dropped, never blocked on.
struct IPhoneInboxItem {
    ClipboardPayload payload;
    std::string source;
    std::uint64_t capturedAtMs = 0;
};

class IPhoneClipInbox {
public:
    static constexpr std::size_t maxItems = 16;
    void push(IPhoneInboxItem item) noexcept {
        try {
            std::lock_guard lock(mutex_);
            if (items_.size() >= maxItems) items_.pop_front();
            items_.push_back(std::move(item));
        } catch (...) {
        }
    }
    std::vector<IPhoneInboxItem> drain() noexcept {
        std::vector<IPhoneInboxItem> out;
        try {
            std::lock_guard lock(mutex_);
            out.reserve(items_.size());
            for (auto& item : items_) out.push_back(std::move(item));
            items_.clear();
        } catch (...) {
        }
        return out;
    }
    bool empty() const noexcept {
        std::lock_guard lock(mutex_);
        return items_.empty();
    }

private:
    mutable std::mutex mutex_;
    std::deque<IPhoneInboxItem> items_;
};

inline IPhoneClipInbox iphoneClipInbox;
} // namespace dk
