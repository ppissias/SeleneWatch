#include "guiding/lock_tracker.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>
#include <vector>

namespace {

double seconds(std::chrono::nanoseconds duration)
{
    return std::chrono::duration<double>(duration).count();
}

double median(std::vector<double> values)
{
    std::sort(values.begin(), values.end());
    const size_t middle = values.size() / 2;
    return values.size() % 2 ? values[middle] : 0.5 * (values[middle - 1] + values[middle]);
}

} // namespace

const char* lockStateName(LockState state)
{
    switch (state)
    {
    case LockState::Off:
        return "off";
    case LockState::Locked:
        return "locked";
    case LockState::Searching:
        return "lock lost, searching";
    case LockState::Lost:
        return "lock lost";
    }
    return "unknown";
}

bool LockTracker::lock(const Frame& frame, LockRegion region)
{
    std::string refusal;
    auto taken = FeatureLock::take(frame, region, refusal);
    return adopt(frame, std::move(taken), refusal);
}

bool LockTracker::lockAutomatically(const Frame& frame)
{
    std::string refusal;
    auto taken = FeatureLock::isPlanet(frame) ? FeatureLock::take(frame, {0, 0, frame.width, frame.height}, refusal)
                                              : FeatureLock::takeWide(frame, refusal);
    const bool locked = adopt(frame, std::move(taken), refusal);
    status_.automatic = locked;
    return locked;
}

bool LockTracker::adopt(const Frame& frame, std::optional<FeatureLock> taken, const std::string& refusal)
{
    lock_ = std::move(taken);
    clearEstimate();
    candidate_.reset();
    restart_ = resume_ = false;
    newExposure_.reset();
    anchorDx_ = anchorDy_ = 0.0;
    decaySince_.reset();
    lastRefresh_.reset();
    status_ = {};
    status_.frameIndex = frame.frameIndex;
    status_.frameTime = frame.timestamp;
    status_.intervalTime = frame.intervalTime();
    status_.timestampKnown = frame.timestampKnown;
    if (!lock_)
    {
        status_.message = "Cannot lock: " + refusal;
        return false;
    }
    status_.state = LockState::Locked;
    status_.method = lock_->method();
    status_.region = lock_->region();
    status_.binning = lock_->binning();
    status_.quality = lock_->quality();
    lastStep_ = frame.intervalTime();
    lastValid_ = frame.intervalTime();
    return true;
}

void LockTracker::unlock(std::string reason)
{
    const uint64_t frameIndex = status_.frameIndex;
    const auto frameTime = status_.frameTime;
    const auto intervalTime = status_.intervalTime;
    const bool timestampKnown = status_.timestampKnown;
    lock_.reset();
    clearEstimate();
    candidate_.reset();
    lastStep_.reset();
    anchorDx_ = anchorDy_ = 0.0;
    decaySince_.reset();
    lastRefresh_.reset();
    status_ = {};
    status_.frameIndex = frameIndex;
    status_.frameTime = frameTime;
    status_.intervalTime = intervalTime;
    status_.timestampKnown = timestampKnown;
    status_.message = std::move(reason);
}

void LockTracker::discontinuity()
{
    restart_ = true;
}

void LockTracker::reacquire()
{
    if (!active()) return;
    status_.state = LockState::Searching;
    status_.message = "Waiting for fresh camera frames.";
    restart_ = true;
    candidate_.reset();
    clearEstimate();
}

void LockTracker::exposureChanged(double timesAtLock)
{
    if (!active()) return;
    resume_ = true;
    lock_->useAreaAtLock();
    if (std::abs(timesAtLock - 1.0) < 0.01) newExposure_.reset();
    else newExposure_ = timesAtLock;
    offsets_.clear();
    status_.estimateValid = false;
    status_.estimateSamples = 0;
}

void LockTracker::startHere()
{
    if (!active()) return;
    const double dx = status_.estimateValid ? status_.estimateDx : status_.foundDx;
    const double dy = status_.estimateValid ? status_.estimateDy : status_.foundDy;
    anchorDx_ -= dx;
    anchorDy_ -= dy;
    status_.foundDx -= dx;
    status_.foundDy -= dy;
    status_.region.x += static_cast<int>(std::lround(dx));
    status_.region.y += static_cast<int>(std::lround(dy));
    if (status_.estimateValid) status_.estimateDx = status_.estimateDy = 0;
    for (auto* offsets : {&offsets_, &driftOffsets_})
        for (Offset& offset : *offsets)
        {
            offset.dx -= dx;
            offset.dy -= dy;
        }
    for (auto* match : {&candidate_, &status_.lastMatch})
        if (*match)
        {
            (*match)->dx -= dx;
            (*match)->dy -= dy;
        }
}

LockMatch LockTracker::measure(const Frame& frame, int radius) const
{
    double fromX = status_.foundDx - anchorDx_, fromY = status_.foundDy - anchorDy_;
    LockMatch match = lock_->find(frame, fromX, fromY, radius);
    // Between the template's coarse pixels a match is up to a few pixels wrong. Another
    // look with the coarse pixels laid where the last one ended has them in place. How far
    // the first look is wrong depends on the ground, so it ends only when nothing moves.
    constexpr int looks = 3;
    constexpr double still = 0.1;
    for (int i = 0; i < looks && match.valid && lock_->binning() > 1 && std::max(std::abs(match.dx - fromX), std::abs(match.dy - fromY)) > still; ++i)
    {
        fromX = match.dx;
        fromY = match.dy;
        const LockMatch closer = lock_->find(frame, fromX, fromY, 1);
        if (!closer.valid) break;
        match = closer;
    }
    if (match.valid)
    {
        match.dx += anchorDx_;
        match.dy += anchorDy_;
    }
    return match;
}

bool LockTracker::renew(const Frame& frame, const LockMatch& match)
{
    std::string refusal;
    std::optional<FeatureLock> fresh;
    if (lock_->isWide()) fresh = FeatureLock::takeWide(frame, refusal);
    else
    {
        const bool mosaic = frame.bayer != BayerPattern::None && frame.format != PixelFormat::RGB888;
        const auto step = [mosaic](double by) { return mosaic ? 2 * static_cast<int>(std::lround(by / 2.0)) : static_cast<int>(std::lround(by)); };
        LockRegion next = lock_->region();
        next.x += step(match.dx - anchorDx_);
        next.y += step(match.dy - anchorDy_);
        if (next.x < 0 || next.y < 0 || next.x + next.width > frame.width || next.y + next.height > frame.height) return false;
        fresh = FeatureLock::take(frame, next, refusal, false);
    }
    if (!fresh) return false;
    lock_ = std::move(fresh);
    anchorDx_ = match.dx;
    anchorDy_ = match.dy;
    ++status_.templateRefreshes;
    return true;
}

bool LockTracker::step(const Frame& frame)
{
    if (!active()) return false;
    if (!lock_->sameLayout(frame))
    {
        unlock("The frame size, format, or colour pattern changed. Lock again.");
        return false;
    }

    const auto now = frame.intervalTime();
    // A restarted or looped stream, or a clock that went back, starts a fresh
    // estimate and fresh timers. The search stays centred where the feature
    // was last found.
    if (restart_ || (lastStep_ && now < *lastStep_))
    {
        restart_ = false;
        clearEstimate();
        candidate_.reset();
        lastStep_.reset();
        lastValid_ = now;
        searchingSince_ = now;
    }
    if (lastStep_ && seconds(now - *lastStep_) < kMeasureIntervalSeconds) return false;
    lastStep_ = now;
    if (std::exchange(resume_, false)) lastValid_ = now;
    status_.frameIndex = frame.frameIndex;
    status_.frameTime = frame.timestamp;
    status_.intervalTime = frame.intervalTime();
    status_.timestampKnown = frame.timestampKnown;

    const bool searching = status_.state == LockState::Searching;
    // Not while searching: another bright spot could give its area.
    if (newExposure_ && !searching && lock_->learnArea(frame, status_.foundDx - anchorDx_, status_.foundDy - anchorDy_, kTrackRadius, *newExposure_ > 1))
        newExposure_.reset();
    const LockMatch match = measure(frame, searching ? kSearchRadius : kTrackRadius);
    status_.lastMatch = match;

    if (!searching)
    {
        if (match.valid)
        {
            status_.foundDx = match.dx;
            status_.foundDy = match.dy;
            lastValid_ = now;
            offsets_.push_back({now, match.dx, match.dy});
            driftOffsets_.push_back({now, match.dx, match.dy});

            // Conservative score-triggered template refresh for multi-hour lunar
            // field rotation / shadow change: only when gently decaying in
            // [0.72, 0.85) for >= 5 s, at most once every 5 minutes, preserving
            // the exact current sub-pixel offset (zero jump).
            if (lock_->method() == LockMethod::FeatureLock
                && match.score >= kRefreshScoreFloor && match.score < kRefreshScoreCeiling)
            {
                if (!decaySince_) decaySince_ = now;
                const bool sustained = seconds(now - *decaySince_) >= kRefreshDecaySeconds;
                const bool cooled = !lastRefresh_ || seconds(now - *lastRefresh_) >= kRefreshCooldownSeconds;
                if (sustained && cooled && renew(frame, match))
                {
                    lastRefresh_ = now;
                    decaySince_.reset();
                }
            }
            else
            {
                decaySince_.reset();
            }
            // The whole picture stays in the middle, so the Moon moves out of it.
            if (lock_->isWide() && std::max(std::abs(match.dx - anchorDx_), std::abs(match.dy - anchorDy_)) >= FeatureLock::wideMargin(frame) / 2.0)
                renew(frame, match);
        }
        else if (seconds(now - lastValid_) > kLockLostSeconds)
        {
            status_.state = LockState::Searching;
            status_.message = std::format("No valid match for {:.0f} s ({}). Searching within {} pixels.",
                kLockLostSeconds, match.reason, kSearchRadius);
            searchingSince_ = now;
            decaySince_.reset();
            clearEstimate();
            candidate_.reset();
        }
    }
    else if (match.valid)
    {
        // One match while searching could be a look-alike. A second one at
        // the same place resumes the lock; until then the search moves there.
        if (candidate_ && std::hypot(match.dx - candidate_->dx, match.dy - candidate_->dy) <= kReacquirePixels)
        {
            status_.state = LockState::Locked;
            status_.message.clear();
            lastValid_ = now;
            offsets_.push_back({now, match.dx, match.dy});
            driftOffsets_.push_back({now, match.dx, match.dy});
            candidate_.reset();
        }
        else
        {
            candidate_ = match;
        }
        status_.foundDx = match.dx;
        status_.foundDy = match.dy;
    }
    else
    {
        candidate_.reset();
        if (seconds(now - searchingSince_) > searchSeconds_)
        {
            status_.state = LockState::Lost;
            status_.message = std::format("The feature was not found within {} pixels for {:.0f} s. Lock again.",
                kSearchRadius, searchSeconds_);
        }
    }
    updateEstimate(now);
    return true;
}

void LockTracker::setSearchSeconds(double seconds)
{
    searchSeconds_ = std::clamp(seconds, kMinSearchSeconds, kMaxSearchSeconds);
}

void LockTracker::updateEstimate(std::chrono::nanoseconds now)
{
    while (!offsets_.empty() && seconds(now - offsets_.front().time) > kEstimateSeconds) offsets_.pop_front();
    status_.estimateSamples = static_cast<int>(offsets_.size());
    status_.estimateValid = status_.state == LockState::Locked && status_.estimateSamples >= kMinEstimateSamples;
    if (status_.estimateValid)
    {
        std::vector<double> dx, dy;
        for (const Offset& offset : offsets_)
        {
            dx.push_back(offset.dx);
            dy.push_back(offset.dy);
        }
        status_.estimateDx = median(std::move(dx));
        status_.estimateDy = median(std::move(dy));
    }

    while (!driftOffsets_.empty() && seconds(now - driftOffsets_.front().time) > kDriftWindowSeconds)
        driftOffsets_.pop_front();
    status_.driftRateValid = false;
    status_.driftRateDx = 0;
    status_.driftRateDy = 0;
    status_.driftRateSpanSeconds = 0;
    if (status_.state != LockState::Locked || static_cast<int>(driftOffsets_.size()) < kMinDriftSamples) return;
    const auto t0 = driftOffsets_.front().time;
    const double span = seconds(driftOffsets_.back().time - t0);
    if (span < kMinDriftSpanSeconds) return;
    const double n = static_cast<double>(driftOffsets_.size());
    double meanT = 0, meanX = 0, meanY = 0;
    for (const Offset& o : driftOffsets_)
    {
        meanT += seconds(o.time - t0);
        meanX += o.dx;
        meanY += o.dy;
    }
    meanT /= n;
    meanX /= n;
    meanY /= n;
    double varT = 0, covTX = 0, covTY = 0;
    for (const Offset& o : driftOffsets_)
    {
        const double dt = seconds(o.time - t0) - meanT;
        varT += dt * dt;
        covTX += dt * (o.dx - meanX);
        covTY += dt * (o.dy - meanY);
    }
    if (varT <= 1e-9) return;
    status_.driftRateValid = true;
    status_.driftRateDx = covTX / varT;
    status_.driftRateDy = covTY / varT;
    status_.driftRateSpanSeconds = span;
}

void LockTracker::clearEstimate()
{
    offsets_.clear();
    driftOffsets_.clear();
    status_.estimateValid = false;
    status_.estimateSamples = 0;
    status_.driftRateValid = false;
    status_.driftRateDx = 0;
    status_.driftRateDy = 0;
    status_.driftRateSpanSeconds = 0;
}
