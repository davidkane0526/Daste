#pragma once
#include <future>
#include <thread>
#include <utility>
namespace dk {
// Owner-thread only. The gate remains held until the result is consumed or
// drained, including the interval after a worker finishes but before UI
// publication. It is shared by database jobs, not by independent readers.
class BackgroundTaskGate {
 bool occupied_=false;
public:
 BackgroundTaskGate()=default;
 BackgroundTaskGate(const BackgroundTaskGate&)=delete;
 BackgroundTaskGate& operator=(const BackgroundTaskGate&)=delete;
 bool occupied()const noexcept{return occupied_;}
 bool tryAcquire()noexcept{if(occupied_)return false;occupied_=true;return true;}
 void release()noexcept{occupied_=false;}
};
// No detached mutating threads. Work must own arguments and never access
// HWNDs, UI state, or another thread's SQLite connection. Normal polling is
// nonblocking; explicit teardown joins, without pumping UI messages or
// publishing stale results. The gate must outlive every attached slot.
template<class Result> class BackgroundTaskSlot {
 BackgroundTaskGate* gate_;
 std::future<Result> result_;
 std::thread thread_;
 bool held_=false;
 void release()noexcept{if(held_){gate_->release();held_=false;}}
 void join(){if(thread_.joinable())thread_.join();}
public:
 explicit BackgroundTaskSlot(BackgroundTaskGate& gate):gate_(&gate){}
 BackgroundTaskSlot(const BackgroundTaskSlot&)=delete;
 BackgroundTaskSlot& operator=(const BackgroundTaskSlot&)=delete;
 ~BackgroundTaskSlot(){drain();}
 bool valid()const noexcept{return result_.valid();}
 template<class Rep,class Period> std::future_status wait_for(const std::chrono::duration<Rep,Period>& timeout)const{
  return result_.wait_for(timeout);
 }
 template<class Task> bool start(Task&& task){
  if(valid()||thread_.joinable()||!gate_->tryAcquire())return false;
  held_=true;
  try{
   std::packaged_task<Result()> work(std::forward<Task>(task));
   auto next=work.get_future();
   thread_=std::thread(std::move(work));
   result_=std::move(next);
   return true;
  }catch(...){release();return false;}
 }
 Result get(){
  // Join before releasing the gate, even if the packaged task threw.
  join();
  struct Release{BackgroundTaskSlot* self;~Release(){self->release();}} scope{this};
  return result_.get();
 }
 void drain()noexcept{
  // Owner thread only: an in-flight write is allowed to finish/rollback.
  // Discard its result instead of touching a destroyed window or old DB path.
  join();result_={};release();
 }
};
template<class Result,class Task>
bool launchBackgroundTask(BackgroundTaskSlot<Result>& slot,Task&& task){
 return slot.start(std::forward<Task>(task));
}
}
