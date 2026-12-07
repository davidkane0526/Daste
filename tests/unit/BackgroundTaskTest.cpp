#include "BackgroundTask.h"
#include <cassert>
#include <atomic>
#include <chrono>
#include <future>
#include <stdexcept>
#include <thread>
int main() {
    using namespace std::chrono_literals;
    dk::BackgroundTaskGate databaseGate;
    dk::BackgroundTaskSlot<int> slot(databaseGate),other(databaseGate);
    std::promise<void> entered, resume;
    auto started=entered.get_future();
    auto gate=resume.get_future().share();
    auto owner=std::this_thread::get_id();
    assert(dk::launchBackgroundTask(slot,[&entered,gate,owner]{
        assert(std::this_thread::get_id()!=owner);
        entered.set_value();
        gate.wait();
        return 42;
    }));
    assert(started.wait_for(5s)==std::future_status::ready);
    assert(slot.wait_for(0s)==std::future_status::timeout);
    assert(!dk::launchBackgroundTask(slot,[]{return 1;}));
    assert(databaseGate.occupied()&&!dk::launchBackgroundTask(other,[]{return 9;}));
    resume.set_value();
    assert(slot.wait_for(5s)==std::future_status::ready);
    assert(databaseGate.occupied()&&!dk::launchBackgroundTask(other,[]{return 9;}));
    assert(slot.get()==42&&!databaseGate.occupied());
    assert(dk::launchBackgroundTask(slot,[]()->int{throw std::runtime_error("fixture");}));
    assert(slot.wait_for(5s)==std::future_status::ready);
    bool failed=false;
    try { slot.get(); } catch(const std::runtime_error&) { failed=true; }
    assert(failed&&!slot.valid()&&!databaseGate.occupied());
    assert(dk::launchBackgroundTask(slot,[]{return 7;}));
    assert(slot.wait_for(5s)==std::future_status::ready);
    assert(slot.get()==7);
    // A teardown cannot return until the worker has completed its work.
    std::atomic<bool> finished{false};
    std::promise<void> releaseWorker;auto releaseFuture=releaseWorker.get_future().share();
    assert(dk::launchBackgroundTask(other,[&]{releaseFuture.wait();finished.store(true);return 11;}));
    std::thread releaser([&]{releaseWorker.set_value();});
    other.drain();releaser.join();
    assert(finished.load()&&!other.valid()&&!databaseGate.occupied());
    assert(dk::launchBackgroundTask(slot,[]{return 13;}));
    assert(slot.get()==13);
    {dk::BackgroundTaskSlot<int> scoped(databaseGate);assert(scoped.start([]{return 17;}));}
    assert(!databaseGate.occupied());
}
