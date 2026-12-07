#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>
namespace dk {
// One worker, one pending request, one result; no HWND or DB ownership on UI thread.
// Notify must be nonblocking and noexcept; the owner stops the worker before HWND teardown.
// A newer generation cancels in-flight work cooperatively. Work must poll the
// cancellation flag or install it in a cancellable I/O/SQLite operation.
template<class Request,class Response> class LatestQuery {
public:
    struct Completion { std::uint64_t generation; std::optional<Response> value; };
    using Work=std::function<Response(const Request&,const std::atomic<bool>&)>;
    using Notify=std::function<void()>;
private:
    struct Pending { std::uint64_t generation; Request request; std::shared_ptr<std::atomic<bool>> cancellation; };
    std::mutex mutex_;
    std::condition_variable cv_;
    std::optional<Pending> pending_;
    std::optional<Completion> result_;
    std::shared_ptr<std::atomic<bool>> activeCancellation_;
    std::uint64_t generation_=0;
    bool stopped_=false;
    Work work_; Notify notify_;
    std::thread thread_;
    void run() {
        for (;;) {
            std::unique_lock lock(mutex_);
            cv_.wait(lock,[&]{return stopped_ || pending_.has_value();});
            if(stopped_) return;
            auto task=std::move(*pending_); pending_.reset();
            auto cancellation=task.cancellation;
            activeCancellation_=cancellation;
            lock.unlock();
            Completion done{task.generation,std::nullopt};
            try { done.value.emplace(work_(task.request,*task.cancellation)); } catch(...) {}
            lock.lock();
            if(activeCancellation_==cancellation) activeCancellation_.reset();
            if(stopped_) return;
            if(task.generation!=generation_) continue;
            result_=std::move(done); lock.unlock();
            notify_();
        }
    }
public:
    LatestQuery(Work work,Notify notify):work_(std::move(work)),notify_(std::move(notify)),thread_([this]{run();}) {}
    LatestQuery(const LatestQuery&)=delete;
    LatestQuery& operator=(const LatestQuery&)=delete;
    ~LatestQuery(){ stop(); }
    std::uint64_t submit(Request request) {
        std::lock_guard lock(mutex_);
        if(stopped_) throw std::logic_error("Worker stopped");
        auto cancellation=std::make_shared<std::atomic<bool>>(false);
        if(activeCancellation_) activeCancellation_->store(true,std::memory_order_release);
        ++generation_; result_.reset(); pending_=Pending{generation_,std::move(request),std::move(cancellation)};
        cv_.notify_one(); return generation_;
    }
    std::optional<Completion> take() {
        std::lock_guard lock(mutex_); auto value=std::move(result_); result_.reset(); return value;
    }
    // Owner thread only. Cancels active work, drops pending work and joins.
    void stop() {
        { std::lock_guard lock(mutex_); stopped_=true; if(activeCancellation_)activeCancellation_->store(true,std::memory_order_release);pending_.reset(); result_.reset(); }
        cv_.notify_one(); if(thread_.joinable()) thread_.join();
    }
};
}
