#pragma once
// One display-paced frame source for every animated Daste surface.
//
// A single background thread waits for the next DWM composition (DwmFlush)
// and posts one coalesced frame message to each window that has armed its
// clock. Nothing runs while no window is animating: the thread sleeps on a
// condition variable, no timer is armed and nothing is repainted. Frames
// follow the real refresh rate (60, 120, 144 Hz ...) instead of the coarse
// 16 ms Win32 timer, and the frame message is ordinary posted input, so it
// never blocks clipboard capture, focus restore, IME or keyboard handling.
#include <windows.h>
#include <dwmapi.h>
#include <intrin.h>
#pragma comment(lib,"dwmapi.lib")
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "MotionCurves.h"
#include "FramePacer.h"
namespace dk::motion {
// Millisecond wall clock from the performance counter. GetTickCount64
// advances in about 15.6 ms steps, which made every animation step unevenly.
inline std::uint64_t rawMs() noexcept{
 static const std::int64_t frequency=[]{LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return f.QuadPart>0?f.QuadPart:1;}();
 LARGE_INTEGER c{};QueryPerformanceCounter(&c);
 const std::int64_t whole=c.QuadPart/frequency,part=c.QuadPart%frequency;
 return static_cast<std::uint64_t>(whole*1000+part*1000/frequency);
}
// The clock every animation reads. It follows the user's animation speed
// setting (Appearance > Animations); 100 percent is wall time. Only the UI
// thread reads or changes it; the frame pump never does.
inline ScaledClock& animationClock() noexcept{static ScaledClock clock;return clock;}
inline std::uint64_t nowMs() noexcept{return animationClock().at(rawMs());}
inline void setAnimationSpeed(int percent) noexcept{animationClock().setPercent(rawMs(),percent);}
inline int animationSpeed() noexcept{return animationClock().percent();}
// Windows "Show animations in Windows" (client-area animation) switch.
inline bool systemAnimationsEnabled() noexcept{
 BOOL enabled=TRUE;return !SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0)||enabled;
}
class FramePump {
public:
 struct Client {HWND hwnd=nullptr;UINT message=0;std::atomic<bool> armed{false},pending{false};};
 // Intentionally never destroyed: the thread may outlive static
 // destruction at process exit and must not join during shutdown.
 static FramePump& instance(){static FramePump* pump=new FramePump;return *pump;}
 bool arm(const std::shared_ptr<Client>& client){
  if(!client||!client->hwnd)return false;
  {
   std::lock_guard<std::mutex> lock(mutex_);
   if(!started_){
    try{std::thread([this]{run();}).detach();started_=true;}catch(...){return false;}
   }
   client->armed=true;
   bool listed=false;for(auto& c:clients_)if(c==client){listed=true;break;}
   if(!listed)clients_.push_back(client);
  }
  wake_.notify_one();return true;
 }
 static void disarm(Client& client) noexcept{client.armed=false;}
 // Frames delivered since start; diagnostics only.
 std::uint64_t frames() const noexcept{return frames_.load();}
 // Milliseconds between display refreshes, as last seen by the pump.
 double periodMs() const noexcept{return periodUs_.load()/1000.;}
private:
 std::mutex mutex_;std::condition_variable wake_;
 std::vector<std::shared_ptr<Client>> clients_;
 bool started_=false;std::atomic<std::uint64_t> frames_{0};std::atomic<std::uint32_t> periodUs_{16667};
 std::int64_t lastFrame_=0,period_=0,frequency_=0,periodChecked_=0;
 HANDLE timer_=nullptr;
 static std::int64_t counter() noexcept{LARGE_INTEGER c{};QueryPerformanceCounter(&c);return c.QuadPart;}
 void refreshPeriod(std::int64_t now) noexcept{
  if(periodChecked_&&now-periodChecked_<frequency_)return;
  periodChecked_=now;
  DWM_TIMING_INFO info{};info.cbSize=sizeof(info);
  std::int64_t period=frequency_/60;
  if(SUCCEEDED(DwmGetCompositionTimingInfo(nullptr,&info))&&info.qpcRefreshPeriod>0)period=static_cast<std::int64_t>(info.qpcRefreshPeriod);
  // Accept 30..250 Hz; anything else is treated as 60 Hz.
  if(period<frequency_/250||period>frequency_/30)period=frequency_/60;
  period_=period;periodUs_=static_cast<std::uint32_t>(period*1000000/frequency_);
 }
 void sleepUntil(std::int64_t due) noexcept{
  const auto now=counter();if(due<=now)return;
  const auto hundredNs=(due-now)*10000000/frequency_;
  if(timer_){LARGE_INTEGER relative{};relative.QuadPart=-hundredNs;if(SetWaitableTimer(timer_,&relative,0,nullptr,nullptr,FALSE)){WaitForSingleObject(timer_,50);return;}}
  Sleep(static_cast<DWORD>((std::max)(std::int64_t(1),hundredNs/10000)));
 }
 // DwmFlush returns at the next composition. On an idle desktop it can
 // return early, so frames are never delivered faster than the display
 // refresh period, and a failed flush (no composition) still paces frames.
 void waitFrame() noexcept{
  const HRESULT flushed=DwmFlush();
  const auto now=counter();refreshPeriod(now);
  if(FAILED(flushed)||(lastFrame_&&now-lastFrame_<period_*3/5))sleepUntil((lastFrame_?lastFrame_:now)+period_);
  lastFrame_=counter();
 }
 void run(){
  LARGE_INTEGER f{};QueryPerformanceFrequency(&f);frequency_=f.QuadPart>0?f.QuadPart:1;
  timer_=CreateWaitableTimerExW(nullptr,nullptr,0x00000002/*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/,TIMER_ALL_ACCESS);
  if(!timer_)timer_=CreateWaitableTimerW(nullptr,TRUE,nullptr);
  std::vector<std::shared_ptr<Client>> due;
  for(;;){
   {
    std::unique_lock<std::mutex> lock(mutex_);
    wake_.wait(lock,[this]{
     for(auto it=clients_.begin();it!=clients_.end();){if((*it)->armed)++it;else it=clients_.erase(it);}
     return !clients_.empty();
    });
    due=clients_;
   }
   waitFrame();
   for(auto& c:due){
    if(!c->armed||c->pending.exchange(true))continue;
    if(!PostMessageW(c->hwnd,c->message,0,0)){c->pending=false;c->armed=false;}
   }
   ++frames_;due.clear();
  }
 }
};
// Processor time of this process between two calls, all threads together.
class ProcessCost {
 ULONG64 cycles_=0,stamp_=0;std::int64_t at_=0;
public:
 // Milliseconds of work since the last call; negative when unknown or when
 // the last call is too long ago to describe one frame.
 double sample() noexcept{
  ULONG64 cycles=0;LARGE_INTEGER now{},frequency{};
  if(!QueryProcessCycleTime(GetCurrentProcess(),&cycles)||!QueryPerformanceCounter(&now)||!QueryPerformanceFrequency(&frequency))return -1;
  const ULONG64 stamp=__rdtsc();
  const double wall=at_?double(now.QuadPart-at_)*1000./double(frequency.QuadPart):-1;
  const double work=wall>0&&wall<100&&stamp>stamp_?double(cycles-cycles_)/double(stamp-stamp_)*wall:-1;
  cycles_=cycles;stamp_=stamp;at_=now.QuadPart;return work;
 }
};
// A window's handle on the shared frame source. Owned and used only on the
// window's own UI thread. When the pump cannot run, a short Win32 timer is
// used instead, so animations still finish.
class FrameClock {
 std::shared_ptr<FramePump::Client> client_;
 UINT_PTR fallbackTimer_=0;bool fallback_=false;
public:
 void bind(HWND hwnd,UINT message,UINT_PTR fallbackTimer){
  if(client_)FramePump::disarm(*client_);
  client_=std::make_shared<FramePump::Client>();client_->hwnd=hwnd;client_->message=message;fallbackTimer_=fallbackTimer;fallback_=false;
 }
 bool armed() const noexcept{return client_&&(client_->armed||fallback_);}
 bool arm(){
  if(!client_||!IsWindow(client_->hwnd))return false;
  if(client_->armed||fallback_)return true;
  client_->pending=false;
  if(FramePump::instance().arm(client_))return true;
  fallback_=SetTimer(client_->hwnd,fallbackTimer_,USER_TIMER_MINIMUM,nullptr)!=0;
  return fallback_;
 }
 void disarm() noexcept{
  if(!client_)return;
  FramePump::disarm(*client_);
  if(fallback_){KillTimer(client_->hwnd,fallbackTimer_);fallback_=false;}
 }
 // Call first when the frame message (or fallback timer) arrives; the pump
 // posts at most one frame message until this is acknowledged.
 void acknowledge() noexcept{if(client_)client_->pending=false;}
 bool isFallback(UINT_PTR id) const noexcept{return fallback_&&id==fallbackTimer_;}
 void release() noexcept{disarm();client_.reset();}
};
}
