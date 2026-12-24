#include "detection/shadow_motion.h"

#include <algorithm>
#include <cmath>
#include <numbers>

ShadowMotion::ShadowMotion(MemoryBudget budget)
    : pixels(BudgetAllocator<size_t>(budget)), strengths(BudgetAllocator<float>(budget))
{
}

void ShadowMotion::reset(bool releaseBuffers)
{
    older_.clear();
    previous_.clear();
    current_.clear();
    confirmed.clear();
    if (releaseBuffers)
    {
        pixels = BudgetVector<size_t>(pixels.get_allocator());
        strengths = BudgetVector<float>(strengths.get_allocator());
    }
}

void ShadowMotion::begin(double intervalSeconds)
{
    older_.swap(previous_);
    previous_.swap(current_);
    current_.clear();
    previousInterval_ = interval_;
    interval_ = intervalSeconds;
    pixels.clear();
    strengths.clear();
    confirmed.clear();
    limbChecks = 0;
    limited = false;
}

void ShadowMotion::collect(size_t pixel, double sigma)
{
    if (pixels.size() == kPixelLimit)
    {
        limited = true;
        return;
    }
    pixels.push_back(pixel);
    strengths.push_back(static_cast<float>(sigma));
}

void ShadowMotion::consider(const DetectionSummary& patch, int referenceX, int referenceY)
{
    Patch end{patch.boxX + 0.5 * (patch.boxWidth - 1), patch.boxY + 0.5 * (patch.boxHeight - 1),
              patch.brightPixels, referenceX, referenceY, patch.boxWidth, patch.boxHeight,
              std::max(patch.boxWidth, patch.boxHeight) <= 96};
    // Keep even ineligible boxes for the next frame's continuation test.
    for (const auto& prior : previous_)
    {
        if (end.left <= prior.left + prior.width && prior.left <= end.left + end.width
            && end.top <= prior.top + prior.height && prior.top <= end.top + end.height)
        {
            end.eligible = false;
            break;
        }
    }
    current_.push_back(end);
    if (!end.eligible) return;
    if (const auto speed = pathSpeed(end))
    {
        confirmed.push_back(patch);
        confirmed.back().motionSpeed = *speed;
    }
}

std::optional<double> ShadowMotion::pathSpeed(const Patch& end) const
{
    // See docs/shadow-motion.md. All distances are native camera pixels.
    // Interpolate at the actual middle exposure time, even at uneven cadence.
    const double fraction = previousInterval_ / (previousInterval_ + interval_);
    static const double minCosine = std::cos(std::numbers::pi / 12);
    for (const auto& mid : previous_)
    {
        if (!mid.eligible) continue;
        const double vx = end.x - mid.x, vy = end.y - mid.y;
        const double second = std::hypot(vx, vy);
        if (second < 12 || second > 400) continue;
        for (const auto& start : older_)
        {
            if (!start.eligible) continue;
            const double ux = mid.x - start.x, uy = mid.y - start.y;
            const double first = std::hypot(ux, uy);
            if (first < 12 || first > 400 || second < 0.4 * first || second > 2.5 * first) continue;
            if (ux * vx + uy * vy < minCosine * first * second) continue;
            if (std::max({start.area, mid.area, end.area}) > 4 * std::min({start.area, mid.area, end.area})) continue;
            if (std::hypot(ux - fraction * (ux + vx), uy - fraction * (uy + vy)) <= 8)
                return (first + second) / (previousInterval_ + interval_);
        }
    }
    return std::nullopt;
}
