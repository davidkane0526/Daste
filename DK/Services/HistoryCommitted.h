#pragma once
#include <windows.h>
#include <atomic>
namespace dk {
inline constexpr UINT historyCommittedMessage=WM_APP+44;
inline std::atomic<HWND> historyPanel{nullptr};
// Called only after Ditto has persisted a batch, including reordered duplicates.
// No cross-thread UI access, DB reads, clipboard payload or unbounded queues.
inline std::atomic<bool> historyPosted{false};
inline void historyCommitted() noexcept{
 HWND hwnd=historyPanel.load(std::memory_order_acquire);
 if(hwnd&&!historyPosted.exchange(true,std::memory_order_acq_rel)){
   if(!PostMessageW(hwnd,historyCommittedMessage,0,0))historyPosted.store(false,std::memory_order_release);
 }
}
}
