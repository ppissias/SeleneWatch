#pragma once

#include "core/frame.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

// The thread of a search that works beside the live detection: of low
// priority, with the frames that wait for it in a short row.
//
// A camera's thread offers frames and never waits: a frame that finds too many
// others is skipped. The playback of a recording does wait, so that every frame
// is searched. Frames and other jobs are done one by one, in the order they came.
class SearchThread
{
public:
    // outOfMemory is called on the thread when a job found no memory.
    explicit SearchThread(std::function<void()> outOfMemory);
    // Does what was queued first.
    ~SearchThread();
    SearchThread(const SearchThread&) = delete;
    SearchThread& operator=(const SearchThread&) = delete;

    // Any thread.
    void add(std::function<void()> job);
    // The next frame does not follow the last one. Several times in a row count once.
    void addInterruption(std::function<void()> job);
    // The source's thread, holding no lock that a job takes. False when the frame
    // was skipped, because so many others wait.
    bool offer(const FramePtr& frame, size_t mostWaiting, std::function<void(const FramePtr&)> search);
    // The search has ended by itself. The frames that wait are let go.
    void dropFrames();
    // Waits until everything queued so far is done. Only while no camera frame
    // can wait for it, or with a limit. False when that has passed.
    bool waitIdle(std::optional<std::chrono::milliseconds> limit = std::nullopt);

private:
    struct Job
    {
        uint64_t number{0};
        FramePtr frame; // Of a frame's job only.
        std::function<void(const FramePtr&)> work;
        bool interruption{false};
    };
    void enqueue(Job job); // With mutex_ held.
    void run(std::stop_token stop);

    std::function<void()> outOfMemory_;
    std::mutex mutex_;
    std::condition_variable_any wake_;
    std::condition_variable idle_;
    std::deque<Job> queue_;
    uint64_t queued_{0}, done_{0}; // The numbers of the last job queued and of the last one done.
    size_t framesWaiting_{0};
    bool busy_{false};
    std::jthread thread_;
};
