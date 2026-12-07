#include "BackgroundTask.h"
#include <cassert>
#include <chrono>
#include <future>
#include <stdexcept>
#include <thread>
int main() {
    using namespace std::chrono_literals;
    std::future<int> slot;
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
    resume.set_value();
    assert(slot.wait_for(5s)==std::future_status::ready);
    assert(slot.get()==42);
    assert(dk::launchBackgroundTask(slot,[]()->int{throw std::runtime_error("fixture");}));
    assert(slot.wait_for(5s)==std::future_status::ready);
    bool failed=false;
    try { slot.get(); } catch(const std::runtime_error&) { failed=true; }
    assert(failed&&!slot.valid());
    assert(dk::launchBackgroundTask(slot,[]{return 7;}));
    assert(slot.wait_for(5s)==std::future_status::ready);
    assert(slot.get()==7);
}
