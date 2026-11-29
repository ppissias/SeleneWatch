#include "session/star_drift_tracker.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace {

constexpr int kBox = 10;
constexpr int kSearch = 6;
constexpr size_t kMinStars = 3;
constexpr double kAgreementPixels = 0.8;

int brightness(const Frame& frame, int x, int y)
{
    const size_t i = static_cast<size_t>(y) * frame.width + x;
    switch (frame.format)
    {
    case PixelFormat::Mono8: return frame.data[i];
    case PixelFormat::Mono16: return frame.data[2 * i] | (frame.data[2 * i + 1] << 8);
    case PixelFormat::RGB888: return frame.data[3 * i] + frame.data[3 * i + 1] + frame.data[3 * i + 2];
    }
    return 0;
}

} // namespace

StarDriftTracker::StarDriftTracker(MemoryBudget budget)
    : excluded_(BudgetAllocator<uint8_t>(std::move(budget)))
{
}

void StarDriftTracker::reset()
{
    anchors_.clear();
    excluded_ = BudgetVector<uint8_t>(excluded_.get_allocator());
    width_ = height_ = 0;
    anchorX_ = anchorY_ = shiftX_ = shiftY_ = speedX_ = speedY_ = 0;
    sinceAnchors_ = lostSeconds_ = 0;
    consecutiveMatches_ = 0;
    lastTime_.reset();
    state_ = StabilizationState::Off;
}

bool StarDriftTracker::clearRegion(int x, int y, int size) const
{
    if (x < 0 || y < 0 || x + size > width_ || y + size > height_) return false;
    if (excluded_.empty()) return true;
    for (int row = y; row < y + size; ++row)
    {
        const auto first = excluded_.begin() + static_cast<size_t>(row) * width_ + x;
        if (std::find(first, first + size, 1) != first + size) return false;
    }
    return true;
}

void StarDriftTracker::findAnchors(const Frame& frame)
{
    // The brightest local detail in each of nine tiles gives the matches
    // spatial separation. FeatureLock rejects flat regions and straight edges.
    constexpr int kTiles = 3;
    constexpr int margin = kBox / 2 + kSearch + 2;
    std::vector<FeatureLock> found;
    for (int row = 0; row < kTiles; ++row)
    {
        for (int column = 0; column < kTiles; ++column)
        {
            int best = 0, bestX = 0, bestY = 0;
            for (int y = std::max(margin, row * frame.height / kTiles);
                 y < std::min(frame.height - margin, (row + 1) * frame.height / kTiles); y += 2)
            {
                for (int x = std::max(margin, column * frame.width / kTiles);
                     x < std::min(frame.width - margin, (column + 1) * frame.width / kTiles); x += 2)
                {
                    const size_t i = static_cast<size_t>(y) * frame.width + x;
                    if (!excluded_.empty() && excluded_[i]) continue;
                    const int background = brightness(frame, x - 6, y) + brightness(frame, x + 6, y)
                        + brightness(frame, x, y - 6) + brightness(frame, x, y + 6);
                    const int local = 4 * brightness(frame, x, y) - background;
                    if (local <= best) continue;
                    const int neighbours = brightness(frame, x - 1, y) + brightness(frame, x + 1, y)
                        + brightness(frame, x, y - 1) + brightness(frame, x, y + 1);
                    // An isolated hot pixel can be brighter than every star.
                    if (neighbours - background < local / 4) continue;
                    if (!clearRegion(x - margin, y - margin, 2 * margin)) continue;
                    best = local; bestX = x; bestY = y;
                }
            }
            if (best == 0) continue;
            std::string refusal;
            if (auto lock = FeatureLock::take(frame, {bestX - kBox / 2, bestY - kBox / 2, kBox, kBox}, refusal, false))
                found.push_back(std::move(*lock));
        }
    }
    if (found.size() < kMinStars) return;
    anchors_ = std::move(found);
    anchorX_ = shiftX_;
    anchorY_ = shiftY_;
}

FrameStabilizer::StepResult StarDriftTracker::step(const Frame& frame, const DetectionMask& mask)
{
    using Clock = std::chrono::steady_clock;
    const auto started = Clock::now();
    FrameStabilizer::StepResult result;
    if (frame.width != width_ || frame.height != height_ || mask != mask_
        || (!anchors_.empty() && !anchors_.front().sameLayout(frame)))
    {
        result.resetDetector = state_ == StabilizationState::Locked || state_ == StabilizationState::GraceHold;
        reset();
        width_ = frame.width; height_ = frame.height;
        mask_ = mask;
        if (!mask.empty())
        {
            excluded_.assign(static_cast<size_t>(width_) * height_, 0);
            mask.fill(width_, height_, excluded_.data());
        }
        findAnchors(frame);
    }
    const double dt = lastTime_ ? std::clamp(std::chrono::duration<double>(frame.timestamp - *lastTime_).count(), 0.0, 5.0) : 0;
    lastTime_ = frame.timestamp;
    sinceAnchors_ += dt;

    std::array<double, 9> x{}, y{};
    size_t matches = 0;
    const double expectedX = shiftX_ - anchorX_ + speedX_ * dt;
    const double expectedY = shiftY_ - anchorY_ + speedY_ * dt;
    // A site with long exposures can have tens of pixels of drift between
    // frames before the speed has settled. Keep the search bounded.
    const int radius = kSearch + std::min(32, static_cast<int>(16 * dt));
    for (const FeatureLock& lock : anchors_)
    {
        const LockRegion box = lock.region();
        const auto match = lock.find(frame, expectedX, expectedY, radius);
        if (!match.valid || match.score < 0.72) continue;
        if (!clearRegion(box.x + static_cast<int>(std::lround(match.dx)),
                         box.y + static_cast<int>(std::lround(match.dy)), kBox)) continue;
        x[matches] = match.dx + anchorX_;
        y[matches] = match.dy + anchorY_;
        ++matches;
    }
    size_t agreed = 0;
    double dx = 0, dy = 0;
    if (matches >= kMinStars)
    {
        auto sortedX = x, sortedY = y;
        auto midX = sortedX.begin() + matches / 2, midY = sortedY.begin() + matches / 2;
        std::nth_element(sortedX.begin(), midX, sortedX.begin() + matches);
        std::nth_element(sortedY.begin(), midY, sortedY.begin() + matches);
        for (size_t i = 0; i < matches; ++i)
        {
            if (std::hypot(x[i] - *midX, y[i] - *midY) > kAgreementPixels) continue;
            dx += x[i]; dy += y[i];
            ++agreed;
        }
    }
    const bool reliable = agreed >= kMinStars && agreed > matches / 2;
    const bool wasAligned = state_ == StabilizationState::Locked || state_ == StabilizationState::GraceHold;
    if (reliable)
    {
        const double newX = dx / agreed, newY = dy / agreed;
        if (dt > 0)
        {
            // A time average of the measured displacement suppresses seeing
            // in the speed readout without smoothing the actual alignment.
            const double alpha = -std::expm1(-dt / 3.0);
            speedX_ += alpha * ((newX - shiftX_) / (dt + lostSeconds_) - speedX_);
            speedY_ += alpha * ((newY - shiftY_) / (dt + lostSeconds_) - speedY_);
        }
        shiftX_ = newX; shiftY_ = newY;
        lostSeconds_ = 0;
        consecutiveMatches_ = std::min(3, consecutiveMatches_ + 1);
        if (consecutiveMatches_ == 3 || wasAligned) state_ = StabilizationState::Locked;
        if (!wasAligned && state_ == StabilizationState::Locked)
        {
            // Initialize the reference on the frame that establishes the lock.
            anchorX_ -= shiftX_; anchorY_ -= shiftY_;
            shiftX_ = shiftY_ = 0;
            result.resetDetector = true;
            result.logEvent = "registration_locked method=star_field";
        }
        if (sinceAnchors_ >= 2)
        {
            findAnchors(frame);
            sinceAnchors_ = 0;
        }
    }
    else
    {
        consecutiveMatches_ = 0;
        lostSeconds_ += dt;
        if (wasAligned && lostSeconds_ <= FrameStabilizer::kDefaultGraceSeconds)
            state_ = StabilizationState::GraceHold;
        else
        {
            if (wasAligned)
            {
                result.resetDetector = true;
                result.logEvent = "registration_lost reason=stars_disagree";
            }
            if (wasAligned || state_ == StabilizationState::LostFallback) state_ = StabilizationState::LostFallback;
            if (sinceAnchors_ >= 1)
            {
                anchors_.clear();
                shiftX_ = shiftY_ = speedX_ = speedY_ = 0;
                findAnchors(frame);
                sinceAnchors_ = 0;
            }
        }
    }
    const bool aligned = state_ == StabilizationState::Locked || state_ == StabilizationState::GraceHold;
    if (state_ == StabilizationState::Locked)
    {
        const int bin = frame.bayer != BayerPattern::None ? 2 : 1;
        const auto recenter = [bin](double shift) {
            return std::abs(shift) >= FrameStabilizer::kDefaultRecenterMarginPx ? bin * static_cast<int>(shift / bin) : 0;
        };
        result.recenterStepX = recenter(shiftX_); result.recenterStepY = recenter(shiftY_);
        shiftX_ -= result.recenterStepX; shiftY_ -= result.recenterStepY;
        anchorX_ -= result.recenterStepX; anchorY_ -= result.recenterStepY;
    }
    result.shift = {aligned ? ShiftMode::Subpixel : ShiftMode::Off, aligned ? shiftX_ : 0, aligned ? shiftY_ : 0,
        state_, StabilizationMethod::StarField};
    result.shift.estimatorMs = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
    result.shift.driftSpeed = std::hypot(speedX_, speedY_);
    return result;
}
