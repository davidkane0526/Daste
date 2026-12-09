#pragma once
#include "DasteStore.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <thread>
namespace dk::standalone {
// Single storage owner. Only the worker touches SQLite after startup.
// Search coalesces to the latest request. Payload results are polled, so
// native window teardown cannot leak posted heap pointers.
class HistoryWorker {
 struct Capture {ClipboardPayload payload;std::string source;};
 struct Query {std::uint64_t token;std::string text;};
 struct Load {std::uint64_t token;std::int64_t id;};
public:
 struct QueryResult {std::uint64_t token;std::vector<ClipSummary> rows;};
 struct LoadResult {std::uint64_t token;std::optional<ClipboardPayload> payload;};
private:
 DasteStore store_;
 std::thread thread_;
 std::mutex mutex_;std::condition_variable cv_;
 bool running_=false,stopping_=false;
 std::deque<Capture> captures_;
 std::size_t captureBytes_=0;
 std::optional<Query> query_;
 std::optional<Load> load_;
 std::optional<QueryResult> queryResult_;
 std::optional<LoadResult> loadResult_;
 std::atomic<std::uint64_t> revision_{0},dropped_{0};
 void run(){
  for(;;){
   std::optional<Capture> capture;std::optional<Query> query;std::optional<Load> load;
   {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock,[&]{return stopping_||query_||load_||!captures_.empty();});
    if(stopping_&&captures_.empty())break;
    if(!stopping_&&load_){load=std::move(load_);load_.reset();}
    else if(!stopping_&&query_){query=std::move(query_);query_.reset();}
    else if(!captures_.empty()){
     capture=std::move(captures_.front());captureBytes_-=capture->payload.totalBytes();captures_.pop_front();
    }
   }
   if(load){
    std::optional<ClipboardPayload> payload;
    try{payload=store_.load(load->id);}catch(...){}
    std::lock_guard<std::mutex> lock(mutex_);if(!stopping_)loadResult_=LoadResult{load->token,std::move(payload)};
   }
   if(query){
    std::vector<ClipSummary> rows;
    try{rows=store_.list(query->text,150);}catch(...){}
    std::lock_guard<std::mutex> lock(mutex_);
    if(!stopping_&&(!query_||query_->token<=query->token))queryResult_=QueryResult{query->token,std::move(rows)};
   }
   if(capture){
    try{if(store_.save(capture->payload,capture->source))revision_.fetch_add(1);else dropped_.fetch_add(1);}
    catch(...){dropped_.fetch_add(1);}
   }
  }
  store_.close();
 }
public:
 ~HistoryWorker(){stop();}
 bool start(std::string_view path){
  if(running_||!store_.open(path))return false;
  stopping_=false;running_=true;
  try{thread_=std::thread([this]{run();});}
  catch(...){running_=false;store_.close();return false;}
  return true;
 }
 bool submit(ClipboardPayload payload,std::string source){
  try{
   const auto bytes=payload.totalBytes();
   std::lock_guard<std::mutex> lock(mutex_);
   if(!running_||stopping_||captures_.size()>=32||bytes>32u*1024u*1024u-captureBytes_){dropped_.fetch_add(1);return false;}
   captures_.push_back({std::move(payload),std::move(source)});captureBytes_+=bytes;cv_.notify_one();return true;
  }catch(...){dropped_.fetch_add(1);return false;}
 }
 void search(std::uint64_t token,std::string text){
  std::lock_guard<std::mutex> lock(mutex_);if(!running_||stopping_)return;
  query_=Query{token,std::move(text)};queryResult_.reset();cv_.notify_one();
 }
 void load(std::uint64_t token,std::int64_t id){
  std::lock_guard<std::mutex> lock(mutex_);if(!running_||stopping_)return;
  load_=Load{token,id};loadResult_.reset();cv_.notify_one();
 }
 std::optional<QueryResult> takeQuery(){
  std::lock_guard<std::mutex> lock(mutex_);auto result=std::move(queryResult_);queryResult_.reset();return result;
 }
 std::optional<LoadResult> takeLoad(){
  std::lock_guard<std::mutex> lock(mutex_);auto result=std::move(loadResult_);loadResult_.reset();return result;
 }
 std::uint64_t revision()const noexcept{return revision_.load();}
 std::uint64_t dropped()const noexcept{return dropped_.load();}
 // Stop capture first; drain accepted captures before closing the DB.
 void stop(){
  {std::lock_guard<std::mutex> lock(mutex_);if(!running_)return;stopping_=true;query_.reset();load_.reset();queryResult_.reset();loadResult_.reset();}
  cv_.notify_one();if(thread_.joinable())thread_.join();
  std::lock_guard<std::mutex> lock(mutex_);running_=false;
 }
};
}
