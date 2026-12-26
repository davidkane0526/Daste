#pragma once
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

namespace dk {
// Decides which copies cross between this PC and a phone, so one copy never
// travels in a circle. Works on hashes and holds no text. Not thread-safe.
class PhoneEchoGuard {
public:
    using Hash = std::array<std::uint8_t, 32>;
    using Time = std::chrono::steady_clock::time_point;
    static constexpr std::chrono::seconds window{120};

    // A copy made on the PC. False when it is only the phone's text again.
    bool shouldSend(const Hash& hash, Time now) const noexcept { return !fresh(fromPhone_, hash, now); }
    void sending(const Hash& hash, Time now) noexcept {
        toPhone_ = Entry{hash, now};
        // From here on, copying the phone's earlier text again is a new copy.
        fromPhone_.reset();
    }
    void stored(const Hash& hash) noexcept { phoneHolds_ = hash; }

    // A copy reported by the phone. False when it is what the PC just sent, or
    // when a phone that was away still holds what it held before.
    bool shouldReceive(const Hash& hash, bool catchUp, Time now) noexcept {
        if (fresh(toPhone_, hash, now)) return false;
        if (catchUp && phoneHolds_ && *phoneHolds_ == hash) return false;
        phoneHolds_ = hash;
        fromPhone_ = Entry{hash, now};
        toPhone_.reset();
        return true;
    }

private:
    struct Entry { Hash hash{}; Time at{}; };
    static bool fresh(const std::optional<Entry>& entry, const Hash& hash, Time now) noexcept {
        return entry && entry->hash == hash && now - entry->at < window;
    }
    std::optional<Entry> fromPhone_, toPhone_;
    std::optional<Hash> phoneHolds_;
};
} // namespace dk
