#include "session/processing_monitor.h"

#include <algorithm>
#include <cmath>

using namespace std::chrono;
using Level = ProcessingReading::Level;
using Kind = FrameCadence::Kind;

void ProcessingMonitor::reset()
{
    clearWindow();
    totals_ = {};
}

void ProcessingMonitor::clearWindow()
{
    previous_.reset();
    previousDrops_.reset();
    samples_.clear();
    current_ = {};
    publish();
}

void ProcessingMonitor::publish()
{
    std::lock_guard lock(mutex_);
    published_ = current_;
}

ProcessingReading ProcessingMonitor::reading(Clock::time_point now) const
{
    std::lock_guard lock(mutex_);
    // Do not keep showing an old load or overload while a source is idle.
    const double interval = published_.fps > 0 ? 1.0 / published_.fps : 0;
    if (now - published_.updated > duration<double>(std::max(3.0, 3 * interval))) return {};
    return published_;
}

void ProcessingMonitor::record(Clock::time_point end, FrameCadence cadence, FrameWork work, std::optional<uint64_t> drops)
{
    if (previous_ && (cadence.kind != cadence_.kind
        || (cadence.kind == Kind::Synthetic && cadence.intervalMs != cadence_.intervalMs)))
        clearWindow();
    cadence_ = cadence;
    ++totals_.frames;
    totals_.workMs += work.total;
    const auto previous = previous_;
    const uint64_t lost = drops && previousDrops_ && *drops >= *previousDrops_ ? *drops - *previousDrops_ : 0;
    previous_ = end;
    previousDrops_ = drops;
    if (!previous || end <= *previous) return;

    const double elapsed = duration<double, std::milli>(end - *previous).count();
    const double budget = cadence.intervalMs > 0 ? cadence.intervalMs : elapsed;
    const bool fast = cadence.kind == Kind::FastPlayback;
    if (!fast)
    {
        totals_.pacedWorkMs += work.total;
        totals_.budgetMs += budget;
    }
    if (nearCapacity() && elapsed - work.total < 3000) totals_.nearSeconds += elapsed / 1000;

    // Five seconds or at least three intervals for slow exposures. Bound fast scans too.
    while (samples_.size() >= 3 && (end - samples_.front().end >= seconds(5) || samples_.size() >= 8192))
        samples_.pop_front();
    samples_.push_back({end, elapsed, budget, work, lost});
    if (current_.updated != Clock::time_point{} && end - current_.updated < milliseconds(250)) return;

    ProcessingReading next;
    next.updated = end;
    next.kind = cadence.kind;
    double span = 0, allowance = 0;
    durations_.clear();
    for (const Sample& s : samples_)
    {
        span += s.elapsedMs;
        allowance += s.budgetMs;
        next.mean.total += s.work.total;
        next.mean.alignment += s.work.alignment;
        next.mean.detector += s.work.detector;
        next.mean.fits += s.work.fits;
        next.mean.timelapse += s.work.timelapse;
        next.recentDrops += s.drops;
        durations_.push_back(s.work.total);
    }
    const double count = static_cast<double>(samples_.size());
    next.loadPercent = 100 * next.mean.total / allowance;
    next.fps = 1000 * count / span;
    next.intervalMs = allowance / count;
    next.mean.total /= count;
    next.mean.alignment /= count;
    next.mean.detector /= count;
    next.mean.fits /= count;
    next.mean.timelapse /= count;
    const auto rank = static_cast<size_t>(std::ceil(0.95 * count)) - 1;
    std::nth_element(durations_.begin(), durations_.begin() + rank, durations_.end());
    next.p95Ms = durations_[rank];

    // Require sustained measurements. Five percentage points of hysteresis
    // prevent repeated alarms when a stream hovers around a threshold.
    if (fast) next.level = Level::Unpaced;
    else if (samples_.size() >= 3 && span >= 1000)
    {
        const double load = next.loadPercent;
        const bool elevated = nearCapacity() || current_.level == Level::High;
        if (load >= (nearCapacity() ? 85 : 90)) next.level = Level::Near;
        else if (load >= (elevated ? 70 : 75)) next.level = Level::High;
        else next.level = Level::Normal;
        next.behind = cadence.intervalMs > 0 && load > 100 && span > allowance * 1.03;
        totals_.peakPercent = std::max(totals_.peakPercent, load);
    }
    current_ = next;
    publish();
}
