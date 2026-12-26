#pragma once
#include "NativeCapturePipeline.h"
#include <atomic>

namespace dk {
// Hands each PC copy to the iPhone and the Android service. Each phone has its
// own choice about password managers' copies; the pipeline asks for those
// only while at least one phone takes them.
class PhoneTextSinks final : public ILocalTextSyncSink {
public:
    PhoneTextSinks(ILocalTextSyncSink& iphone, ILocalTextSyncSink& android) noexcept : iphone_(iphone), android_(android) {}

    void publish(const sync::CaptureSource& source, const ClipboardPayload& payload) noexcept override {
        if (!source.privacyExcluded || iphonePrivacy_.load(std::memory_order_acquire)) iphone_.publish(source, payload);
        if (!source.privacyExcluded || androidPrivacy_.load(std::memory_order_acquire)) android_.publish(source, payload);
    }

    bool iphoneIncludesPrivacy() const noexcept { return iphonePrivacy_.load(std::memory_order_acquire); }
    bool androidIncludesPrivacy() const noexcept { return androidPrivacy_.load(std::memory_order_acquire); }
    void setIPhoneIncludesPrivacy(bool on) noexcept { iphonePrivacy_ = on; update(); }
    void setAndroidIncludesPrivacy(bool on) noexcept { androidPrivacy_ = on; update(); }
    const std::atomic_bool& includePrivacy() const noexcept { return any_; }

private:
    void update() noexcept { any_ = iphonePrivacy_.load() || androidPrivacy_.load(); }
    ILocalTextSyncSink& iphone_;
    ILocalTextSyncSink& android_;
    std::atomic_bool iphonePrivacy_{true}, androidPrivacy_{true}, any_{true};
};
} // namespace dk
