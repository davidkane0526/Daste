#include "LatestQuery.h"
#include <cassert>
#include <atomic>
#include <chrono>
#include <semaphore>
#include <thread>
int main() {
    using namespace std::chrono_literals;
    std::binary_semaphore entered(0), ready(0), stopEntered(0);
    std::atomic<bool> supersededCancelled{false},stoppedCancelled{false};
    dk::LatestQuery<int,int> worker([&](const int& n,const std::atomic<bool>& cancelled){
        if(n==1){
            entered.release();
            while(!cancelled.load(std::memory_order_acquire))std::this_thread::sleep_for(1ms);
            supersededCancelled.store(true,std::memory_order_release);
        }
        if(n==4) throw std::runtime_error("fixture");
        if(n==6){
            stopEntered.release();
            while(!cancelled.load(std::memory_order_acquire))std::this_thread::sleep_for(1ms);
            stoppedCancelled.store(true,std::memory_order_release);
        }
        return n*2;
    },[&]{ready.release();});
    worker.submit(1); assert(entered.try_acquire_for(2s));
    worker.submit(2); auto generation=worker.submit(3);
    assert(ready.try_acquire_for(2s)); auto result=worker.take();
    assert(result && result->generation==generation && result->value==6);
    assert(supersededCancelled.load(std::memory_order_acquire));
    assert(!worker.take());
    generation=worker.submit(4); assert(ready.try_acquire_for(2s)); result=worker.take();
    assert(result && result->generation==generation && !result->value);
    worker.submit(6);assert(stopEntered.try_acquire_for(2s));worker.stop();
    assert(stoppedCancelled.load(std::memory_order_acquire));
    bool rejected=false;
    try { worker.submit(5); } catch(const std::logic_error&) { rejected=true; }
    assert(rejected);
}
