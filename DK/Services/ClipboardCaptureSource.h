#pragma once
#include "ClipboardCaptureCoordinator.h"
namespace dk {
// Platform event host decides when to call; source owns neither history
// storage nor notification loop. Cancellation and stale data stay explicit.
class IClipboardCaptureSource{
public:
 virtual ~IClipboardCaptureSource()=default;
 virtual ClipboardCaptureResult snapshot(const std::atomic_bool* cancellation=nullptr)noexcept=0;
};
class ObservedClipboardCaptureSource final:public IClipboardCaptureSource{
 IClipboardCapturePort& port_;IClipboardPayloadReader& reader_;
public:
 ObservedClipboardCaptureSource(IClipboardCapturePort& p,IClipboardPayloadReader& r):port_(p),reader_(r){}
 ClipboardCaptureResult snapshot(const std::atomic_bool* cancellation=nullptr)noexcept override{
  return ClipboardCaptureCoordinator::capture(port_,reader_,cancellation);
 }
};
}
