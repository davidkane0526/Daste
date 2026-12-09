#pragma once
#include <cstdint>
namespace dk {
// A target is bound by its native host; no HWND, MFC object, clipboard
// data, or window identity crosses this contract. Calls are owner-thread
// only. Sending means input was dispatched, not that an app consumed it.
class IPasteTargetPort {
public:
 virtual ~IPasteTargetPort()=default;
 virtual bool validTarget()=0;
 virtual bool focusedTarget()=0;
 virtual bool restoreFocus()=0;
 virtual bool activateBoundTarget()=0;
 virtual bool sendBoundPaste(std::uint64_t clipboardGeneration)=0;
};
}
