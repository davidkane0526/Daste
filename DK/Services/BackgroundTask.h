#pragma once
#include <future>
#include <thread>
#include <utility>
namespace dk {
// Owner-thread single-flight slot. Work owns its arguments; never capture
// HWNDs, UI state, or a connection owned by another thread. A packaged-task
// future does not join on destruction. Mutating jobs are not cancellable;
// abandoning a result must not publish it as the active database.
template<class Result, class Task>
bool launchBackgroundTask(std::future<Result>& slot, Task&& task) {
    if (slot.valid()) return false;
    try {
        std::packaged_task<Result()> work(std::forward<Task>(task));
        auto result = work.get_future();
        std::thread(std::move(work)).detach();
        slot = std::move(result);
        return true;
    } catch (...) {
        return false;
    }
}
}
