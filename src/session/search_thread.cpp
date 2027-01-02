#include "session/search_thread.h"

#include <new>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

SearchThread::SearchThread(std::function<void()> outOfMemory)
    : outOfMemory_(std::move(outOfMemory)), thread_([this](std::stop_token stop) { run(stop); }) {}

SearchThread::~SearchThread()
{
    thread_.request_stop();
    wake_.notify_all();
    thread_.join();
}

void SearchThread::add(std::function<void()> job)
{
    std::lock_guard lock(mutex_);
    enqueue({0, {}, [job = std::move(job)](const FramePtr&) { job(); }});
}

void SearchThread::addInterruption(std::function<void()> job)
{
    std::lock_guard lock(mutex_);
    if (queue_.empty() || !queue_.back().interruption) enqueue({0, {}, [job = std::move(job)](const FramePtr&) { job(); }, true});
}

bool SearchThread::offer(const FramePtr& frame, size_t mostWaiting, std::function<void(const FramePtr&)> search)
{
    std::unique_lock lock(mutex_);
    if (frame->replayed) idle_.wait(lock, [&] { return framesWaiting_ < mostWaiting; });
    if (framesWaiting_ >= mostWaiting) return false;
    ++framesWaiting_;
    enqueue({0, frame, std::move(search)});
    return true;
}

void SearchThread::dropFrames()
{
    {
        std::lock_guard lock(mutex_);
        framesWaiting_ = 0;
        std::erase_if(queue_, [](const Job& job) { return job.frame != nullptr; });
    }
    idle_.notify_all();
}

bool SearchThread::waitIdle(std::optional<std::chrono::milliseconds> limit)
{
    std::unique_lock lock(mutex_);
    // The next watch may queue its frames meanwhile, without a pause.
    const auto idle = [this, last = queued_] { return done_ >= last || (queue_.empty() && !busy_); };
    if (limit) return idle_.wait_for(lock, *limit, idle);
    idle_.wait(lock, idle);
    return true;
}

void SearchThread::enqueue(Job job)
{
    job.number = ++queued_;
    queue_.push_back(std::move(job));
    wake_.notify_all();
}

void SearchThread::run(std::stop_token stop)
{
#ifdef _WIN32
    // The camera, the live detection and the disk come first.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#endif
    for (;;)
    {
        Job job;
        {
            std::unique_lock lock(mutex_);
            if (!wake_.wait(lock, stop, [this] { return !queue_.empty(); })) return;
            job = std::move(queue_.front());
            queue_.pop_front();
            if (job.frame) --framesWaiting_;
            busy_ = true;
        }
        try { job.work(job.frame); }
        catch (const std::bad_alloc&) { outOfMemory_(); }
        job.frame.reset(); // Return the source's buffer before signalling idle.
        {
            std::lock_guard lock(mutex_);
            busy_ = false;
            done_ = job.number;
        }
        idle_.notify_all();
    }
}
