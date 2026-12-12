#pragma once
#include "LocalClipboardStore.h"
#include <condition_variable>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <stdexcept>

namespace dk {
// One outstanding write, no polling. The factory opens the connection on
// the writer thread. Only owned bytes cross the clipboard apartment boundary.
class CaptureWriter {
 std::mutex mutex_;
 std::condition_variable wake_;
 bool stopping_=false;
 using Job=std::packaged_task<LocalSaveResult(ILocalClipboardStore&)>;
 Job job_;
 std::thread thread_;
public:
 using Factory=std::function<std::unique_ptr<ILocalClipboardStore>()>;
 explicit CaptureWriter(Factory factory){
  std::promise<bool> started;
  auto ready=started.get_future();
  thread_=std::thread([this,open=std::move(factory),started=std::move(started)]()mutable{
   std::unique_ptr<ILocalClipboardStore> store;
   try{store=open();}catch(...){}
   started.set_value(bool(store));
   if(!store)return;
   for(;;){
    Job work;
    {
     std::unique_lock lock(mutex_);
     wake_.wait(lock,[this]{return stopping_||job_.valid();});
     if(!job_.valid())return;
     work=std::move(job_);
    }
    work(*store);
   }
  });
  if(!ready.get()){thread_.join();throw std::runtime_error("Cannot initialize capture writer");}
 }
 ~CaptureWriter(){
  {std::lock_guard lock(mutex_);stopping_=true;}
  wake_.notify_one();
  thread_.join();
 }
 std::future<LocalSaveResult> submit(std::shared_ptr<const LocalClipboardRecord> record){
  Job work([record=std::move(record)](ILocalClipboardStore& store){return store.saveLocal(*record);});
  auto result=work.get_future();
  {
   std::lock_guard lock(mutex_);
   if(job_.valid()||stopping_)throw std::logic_error("Capture writer busy");
   job_=std::move(work);
  }
  wake_.notify_one();
  return result;
 }
};
}
