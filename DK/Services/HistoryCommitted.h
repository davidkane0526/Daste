#pragma once
#include <windows.h>
#include "HistoryCommitSignal.h"
namespace dk {
inline constexpr UINT historyCommittedMessage=WM_APP+44;
inline HistoryCommitSignal<HWND> historySignal;
inline void bindHistoryPanel(HWND hwnd){historySignal.bind(hwnd);}
inline void unbindHistoryPanel(HWND hwnd){historySignal.unbind(hwnd);}
inline bool consumeHistoryCommit(HWND hwnd,WPARAM epoch){return historySignal.consume(hwnd,static_cast<std::uintptr_t>(epoch));}
// Ditto's persistence worker calls this only after a saved batch. No DB
// reads, clipboard payload, or cross-thread synchronous UI messages.
inline void historyCommitted() noexcept{
 try{
  historySignal.notify([](HWND hwnd,std::uintptr_t epoch)noexcept{
   return PostMessageW(hwnd,historyCommittedMessage,static_cast<WPARAM>(epoch),0)!=FALSE;
  });
 }catch(...){}
}
}
