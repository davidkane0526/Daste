#pragma once
#include "../Core/ClipboardPayload.h"
#include "../Core/LocalNamedClipboard.h"
#include "LocalClipboardStore.h"
#include <atomic>
#include <cstdint>
#include <algorithm>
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
    // The phone's pasteboard change (nonce and change count). A retried
    // delivery of the same change is saved once.
    std::string remoteEvent;
    // A picture too large for a portable payload (over 16 MiB as PNG, as a
    // camera photo often is) travels as one local-only "PNG" format, the way
    // a large local copy is kept. Empty for everything else.
    LocalNamedFormats named;
    // Saves already tried for this clip; a failed save is tried again.
    unsigned attempts = 0;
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
    // Put a clip whose save failed back in front, without counting it as a
    // new delivery. Never blocks and never grows past maxItems.
    void retry(IPhoneInboxItem item) noexcept {
        try {
            std::lock_guard lock(mutex_);
            if (items_.size() >= maxItems) return;
            items_.push_front(std::move(item));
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

    // Consumer side (capture worker): true the first time an event is seen.
    bool firstDelivery(const std::string& event) noexcept {
        if (event.empty()) return true;
        try {
            std::lock_guard lock(mutex_);
            for (const auto& e : seen_) {
                if (e == event) return false;
            }
            if (seen_.size() >= 64) seen_.pop_front();
            seen_.push_back(event);
            return true;
        } catch (...) {
            return true;
        }
    }

private:
    mutable std::mutex mutex_;
    std::deque<IPhoneInboxItem> items_;
    std::deque<std::string> seen_;
};

inline IPhoneClipInbox iphoneClipInbox;

// What happened to one received clip. The capture worker logs each outcome.
enum class IPhoneHistoryOutcome { inserted, duplicate, repeat, paused, textOnly, rules, retrying, failed };

inline const char* iphoneHistoryEvent(IPhoneHistoryOutcome outcome) noexcept {
    switch (outcome) {
    case IPhoneHistoryOutcome::inserted: return "iphone_history_inserted";
    case IPhoneHistoryOutcome::duplicate: return "iphone_history_duplicate";
    case IPhoneHistoryOutcome::repeat: return "iphone_history_skipped_repeat";
    case IPhoneHistoryOutcome::paused: return "iphone_history_skipped_paused";
    case IPhoneHistoryOutcome::textOnly: return "iphone_history_skipped_text_only";
    case IPhoneHistoryOutcome::rules: return "iphone_history_skipped_rules";
    case IPhoneHistoryOutcome::retrying: return "iphone_history_retrying";
    case IPhoneHistoryOutcome::failed: return "iphone_history_failed";
    }
    return "iphone_history_failed";
}

struct IPhoneHistoryResult {
    IPhoneHistoryOutcome outcome = IPhoneHistoryOutcome::failed;
    std::int64_t id = 0;
    int status = 0; // LocalSaveStatus of a failed save, 0xFFFF for an exception
};

// Saves one received clip on the connection that owns local history, with
// the same rules as a local copy: prepareLocal applies the size limit,
// content exclusion rules and the selected formats; saveLocal deduplicates.
// A save that fails (for example a database busy with another write) goes
// back to the inbox and is tried again on the next worker turn, up to
// maxAttempts in all. A repeated delivery of one phone change is dropped.
inline IPhoneHistoryResult saveIPhoneInboxItem(ILocalClipboardStore& store, IPhoneClipInbox& inbox, IPhoneInboxItem item,
                                               bool captureEnabled, bool imagesAllowed) noexcept {
    using O = IPhoneHistoryOutcome;
    constexpr unsigned maxAttempts = 3;
    if (!item.attempts && !inbox.firstDelivery(item.remoteEvent)) return {O::repeat};
    if (!captureEnabled) return {O::paused};
    const bool namedImage = std::any_of(item.named.begin(), item.named.end(), [](const auto& f) { return f.name == "PNG"; });
    const bool image = namedImage || item.payload.contains(ClipboardFormatId::png) || item.payload.contains(ClipboardFormatId::dib);
    const bool file = item.payload.contains(ClipboardFormatId::fileDrop);
    if ((image || file) && !imagesAllowed) return {O::textOnly};
    IPhoneHistoryResult result{O::failed};
    // Moved, not copied: a picture can be tens of MiB. A failed save moves
    // the bytes back into the item it retries.
    LocalClipboardRecord record;
    try {
        record.payload = std::move(item.payload);
        record.source = item.source;
        record.capturedAt = item.capturedAtMs;
        if (!item.named.empty()) {
            record.named = std::move(item.named);
            record.localOnly = true;
            record.namedSyncEligible = false;
        }
        if (!store.prepareLocal(record)) return {O::rules};
        const auto saved = store.saveLocal(record);
        if (saved.status == LocalSaveStatus::inserted) return {O::inserted, saved.id};
        if (saved.status == LocalSaveStatus::duplicate) return {O::duplicate, saved.id};
        result.status = static_cast<int>(saved.status);
        // A rejected record stays rejected; only a failed write is retried.
        if (saved.status != LocalSaveStatus::failed) return result;
    } catch (...) {
        result.status = 0xFFFF;
    }
    if (++item.attempts < maxAttempts) {
        item.payload = std::move(record.payload);
        item.named = std::move(record.named);
        inbox.retry(std::move(item));
        result.outcome = O::retrying;
    }
    return result;
}
} // namespace dk
