#pragma once
#include "NativeCapturePipeline.h"
#include <atomic>
#include <memory>

namespace dk::sync::win {
// One opted-in phone and one in-memory text slot. HTTP.sys owns HTTPS and
// the request queue. The listener never reads the Windows system clipboard.
class WindowsMobileClipboard final : public ILocalTextSyncSink {
 struct State;
 std::unique_ptr<State> state_;
 std::atomic<State*> active_{nullptr};
public:
 WindowsMobileClipboard();
 ~WindowsMobileClipboard() override;
 bool start(const std::wstring& authority, CapturePolicy policy, const std::wstring& keyFile);
 void publish(const CaptureSource&, const ClipboardPayload&) noexcept override;
 static std::wstring keyPath();
 static std::wstring pair();
};
}
