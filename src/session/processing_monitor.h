#pragma once

#include "sources/frame_source.h"

#include <chrono>
#include <deque>
#include <mutex>
#include <optional>
#include <vector>

// Synchronous source-thread work in milliseconds. Detector includes flash fits.
// Total includes all stages, including handoffs but not background workers.
struct FrameWork
{
    double total{}, alignment{}, detector{}, fits{}, timelapse{};
};

// A rolling readout. A camera with no independent rate uses the observed
// fraction of time occupied, so it cannot establish a missed target rate.
struct ProcessingReading
{
    enum class Level { Measuring, Normal, High, Near, Unpaced };
    Level level{Level::Measuring};
    FrameCadence::Kind kind{FrameCadence::Kind::Camera};
    double loadPercent{}, fps{}, intervalMs{}, p95Ms{};
    FrameWork mean;
    uint64_t recentDrops{};
    bool behind{};
    std::chrono::steady_clock::time_point updated{};
};

// Per-watch integrals. Sum numerators and denominators across resumed watches.
// Unpaced replay contributes to frame time only.
struct ProcessingTotals
{
    uint64_t frames{};
    double workMs{}, pacedWorkMs{}, budgetMs{}, peakPercent{}, nearSeconds{};
};

// Feature-77. Only the source thread mutates the rolling window and totals.
// The UI reads a small published copy. No image buffers or evidence timestamps.
class ProcessingMonitor
{
public:
    using Clock = std::chrono::steady_clock;
    void reset();
    void clearWindow();
    void record(Clock::time_point end, FrameCadence cadence, FrameWork work, std::optional<uint64_t> drops);
    [[nodiscard]] ProcessingReading reading(Clock::time_point now = Clock::now()) const;
    [[nodiscard]] const ProcessingTotals& totals() const { return totals_; }
    [[nodiscard]] bool nearCapacity() const { return current_.level == ProcessingReading::Level::Near; }

private:
    // One completed frame and the interval since the preceding completion.
    struct Sample
    {
        Clock::time_point end;
        double elapsedMs, budgetMs;
        FrameWork work;
        uint64_t drops;
    };
    void publish();
    ProcessingTotals totals_;
    std::deque<Sample> samples_;
    std::vector<double> durations_;
    std::optional<Clock::time_point> previous_;
    std::optional<uint64_t> previousDrops_;
    FrameCadence cadence_;
    ProcessingReading current_;
    mutable std::mutex mutex_;
    ProcessingReading published_;
};
