#include "capture/frame_ring_buffer.h"

#include <algorithm>
#include <utility>

FrameRingBuffer::FrameRingBuffer(size_t maxBytes, double seconds)
    : maxBytes_(std::max(size_t{1}, maxBytes)), seconds_(seconds) {}

void FrameRingBuffer::configure(size_t maxBytes, double seconds)
{
    clear();
    std::lock_guard lock(mutex_);
    maxBytes_ = std::max(size_t{1}, maxBytes);
    seconds_ = seconds;
}

void FrameRingBuffer::setLookBack(size_t frames)
{
    std::lock_guard lock(mutex_);
    lookBack_ = frames;
    lookBackClamped_ = false;
}

void FrameRingBuffer::push(FramePtr frame)
{
    // Drop the evicted references after releasing the ring lock.
    std::vector<FramePtr> leaving;
    std::lock_guard lock(mutex_);
    bytes_ += frame->data.capacity();
    frames_.push_back(std::move(frame));
    while (frames_.size() > 1)
    {
        const auto oldFor = [this](const FramePtr& later) {
            return std::chrono::duration<double>(later->intervalTime() - frames_.front()->intervalTime()).count() > seconds_;
        };
        const bool old = frames_.size() > lookBack_ + 1 && oldFor(frames_[frames_.size() - 1 - lookBack_]);
        const bool full = bytes_ > maxBytes_;
        if (!old && !full) break;
        if (full && !old)
        {
            lookBackClamped_ = lookBack_ > 0;
            clamped_ = clamped_ || !oldFor(frames_.back());
        }
        bytes_ -= frames_.front()->data.capacity();
        leaving.push_back(std::move(frames_.front()));
        frames_.pop_front();
    }
}

void FrameRingBuffer::clear()
{
    // Swapping under the lock leaves any buffer destruction to the caller outside it.
    std::deque<FramePtr> leaving;
    std::lock_guard lock(mutex_);
    leaving.swap(frames_);
    bytes_ = 0; clamped_ = lookBackClamped_ = false;
}

size_t FrameRingBuffer::size() const
{
    std::lock_guard lock(mutex_);
    return frames_.size();
}

RingUsage FrameRingBuffer::usage() const
{
    std::lock_guard lock(mutex_);
    return {frames_.size(), bytes_, frames_.empty() ? 0 : std::clamp(
        std::chrono::duration<double>(frames_.back()->intervalTime() - frames_.front()->intervalTime()).count(), 0.0, seconds_),
        clamped_, lookBackClamped_};
}

std::vector<FramePtr> FrameRingBuffer::stored() const
{
    std::lock_guard lock(mutex_);
    return {frames_.begin(), frames_.end()};
}

std::optional<uint64_t> FrameRingBuffer::oldestFrameIndex() const
{
    std::lock_guard lock(mutex_);
    if (frames_.empty()) return std::nullopt;
    return frames_.front()->frameIndex;
}
