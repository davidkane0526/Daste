#include "CaptureStamp.h"
#include "HistoryCommitSignal.h"
#include <cassert>
#include <atomic>
#include <thread>
#include <vector>
int main(){
 using namespace dk;
 CaptureStamp stamp{7,123};
 assert(stamp.matches({7,123}));assert(!stamp.matches({8,123}));
 assert(!stamp.matches({7,124}));assert(!CaptureStamp{}.matches({0,0}));
 const CaptureStamp noOwner{8,0};assert(noOwner.matches({8,0}));
 HistoryCommitSignal<int> signal;
 std::uintptr_t first=0,second=0;
 int calls=0;
 auto post=[&](int receiver,std::uintptr_t epoch){assert(receiver==42);first=epoch;++calls;return true;};
 assert(!signal.notify(post));signal.bind(42);
 assert(signal.notify(post));assert(!signal.notify(post));assert(calls==1);
 assert(!signal.consume(99,first));assert(signal.consume(42,first));assert(!signal.consume(42,first));
 assert(!signal.notify([](int,std::uintptr_t){return false;}));
 assert(signal.notify(post));
 const auto stale=first;signal.unbind(42);signal.bind(42);
 assert(signal.notify([&](int,std::uintptr_t epoch){second=epoch;return true;}));
 assert(second!=stale&&!signal.consume(42,stale));assert(signal.consume(42,second));
 std::atomic<int> posts{0};std::uintptr_t latest=0;
 std::vector<std::thread> writers;
 for(int i=0;i<8;++i)writers.emplace_back([&]{
  for(int n=0;n<1000;++n)signal.notify([&](int receiver,std::uintptr_t epoch){
   assert(receiver==42);latest=epoch;++posts;return true;
  });
 });
 for(auto& writer:writers)writer.join();
 assert(posts==1&&signal.consume(42,latest));
 assert(signal.notify(post));signal.unbind(99);assert(signal.consume(42,first));
 signal.unbind(42);assert(!signal.notify(post));
}
