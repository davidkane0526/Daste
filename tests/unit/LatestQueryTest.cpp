#include "LatestQuery.h"
#include <cassert>
#include <chrono>
#include <future>
#include <semaphore>
int main() {
    using namespace std::chrono_literals;
    std::binary_semaphore entered(0), release(0), ready(0);
    dk::LatestQuery<int,int> worker([&](const int& n){
        if(n==1){ entered.release(); release.acquire(); }
        if(n==4) throw std::runtime_error("fixture");
        return n*2;
    },[&]{ready.release();});
    worker.submit(1); assert(entered.try_acquire_for(2s));
    worker.submit(2); auto generation=worker.submit(3); release.release();
    assert(ready.try_acquire_for(2s)); auto result=worker.take();
    assert(result && result->generation==generation && result->value==6);
    assert(!worker.take());
    generation=worker.submit(4); assert(ready.try_acquire_for(2s)); result=worker.take();
    assert(result && result->generation==generation && !result->value);
    worker.stop(); bool rejected=false;
    try { worker.submit(5); } catch(const std::logic_error&) { rejected=true; }
    assert(rejected);
}
