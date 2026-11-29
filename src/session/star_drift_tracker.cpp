#include "session/star_drift_tracker.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace {

constexpr int kBox = 10;
// FeatureLock bins a raw mosaic by 2, so 16 pixels make the 8 x 8 cells of
// its smallest template.
constexpr int kMosaicBox = 16;
constexpr int kSearch = 6;
constexpr size_t kMinStars = 3;
constexpr double kAgreementPixels = 0.8;

bool isMosaic(const Frame& frame)
{
    return frame.bayer != BayerPattern::None && frame.format != PixelFormat::RGB888;
}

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

struct StarPosition
{
    double x{0}, y{0};
};

// The star near (x, y), from Gaussian-windowed centroids. Each colour plane of
// a raw mosaic has its own background and centroid, so channel gains drop
// out, and their mean cancels most of the bias of sampling every second
// pixel. Empty when the window leaves the frame or a plane holds no light.
std::optional<StarPosition> starCentre(const Frame& frame, double x, double y, int cell)
{
    constexpr int radius = 6;
    constexpr double sigma = 2.0;
    const int cx = static_cast<int>(std::lround(x)), cy = static_cast<int>(std::lround(y));
    if (cx - radius < 0 || cy - radius < 0 || cx + radius >= frame.width || cy + radius >= frame.height) return std::nullopt;
    const int planes = cell * cell;
    const auto plane = [cell](int px, int py) { return (py % cell) * cell + px % cell; };
    // A border two pixels wide holds every colour plane.
    std::array<std::vector<int>, 4> border;
    for (int py = cy - radius; py <= cy + radius; ++py)
        for (int px = cx - radius; px <= cx + radius; ++px)
            if (std::max(std::abs(px - cx), std::abs(py - cy)) >= radius - 1)
                border[plane(px, py)].push_back(brightness(frame, px, py));
    std::array<double, 4> background{};
    for (int p = 0; p < planes; ++p)
    {
        auto middle = border[p].begin() + border[p].size() / 2;
        std::nth_element(border[p].begin(), middle, border[p].end());
        background[p] = *middle;
    }
    StarPosition at{x, y};
    for (int iteration = 0; iteration < 5; ++iteration)
    {
        std::array<double, 4> weight{}, sumX{}, sumY{};
        for (int py = cy - radius; py <= cy + radius; ++py)
            for (int px = cx - radius; px <= cx + radius; ++px)
            {
                const int p = plane(px, py);
                const double light = brightness(frame, px, py) - background[p];
                if (light <= 0) continue;
                const double w = light * std::exp(-((px - at.x) * (px - at.x) + (py - at.y) * (py - at.y)) / (2 * sigma * sigma));
                weight[p] += w; sumX[p] += w * px; sumY[p] += w * py;
            }
        StarPosition next;
        for (int p = 0; p < planes; ++p)
        {
            if (!(weight[p] > 0)) return std::nullopt;
            next.x += sumX[p] / weight[p] / planes;
            next.y += sumY[p] / weight[p] / planes;
        }
        at = next;
    }
    if (std::abs(at.x - cx) > radius / 2.0 || std::abs(at.y - cy) > radius / 2.0) return std::nullopt;
    return at;
}

// The brightness of the cell-sized block at (x, y). On a raw mosaic a cell
// is one 2 x 2 colour cell, so stars are compared in all colours alike.
int cellBrightness(const Frame& frame, int x, int y, int cell)
{
    if (cell == 1) return brightness(frame, x, y);
    return brightness(frame, x, y) + brightness(frame, x + 1, y)
        + brightness(frame, x, y + 1) + brightness(frame, x + 1, y + 1);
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
    speedSamples_ = 0;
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
    // A raw mosaic is searched by whole colour cells.
    constexpr int kTiles = 3;
    const int cell = isMosaic(frame) ? 2 : 1;
    const int box = cell == 2 ? kMosaicBox : kBox;
    const int margin = box / 2 + kSearch + 2;
    const auto aligned = [cell](int value) { return (value + cell - 1) / cell * cell; };
    std::vector<Anchor> found;
    for (int row = 0; row < kTiles; ++row)
    {
        for (int column = 0; column < kTiles; ++column)
        {
            int best = 0, bestX = 0, bestY = 0;
            for (int y = aligned(std::max(margin, row * frame.height / kTiles));
                 y < std::min(frame.height - margin, (row + 1) * frame.height / kTiles); y += 2)
            {
                for (int x = aligned(std::max(margin, column * frame.width / kTiles));
                     x < std::min(frame.width - margin, (column + 1) * frame.width / kTiles); x += 2)
                {
                    const size_t i = static_cast<size_t>(y) * frame.width + x;
                    if (!excluded_.empty() && excluded_[i]) continue;
                    const int background = cellBrightness(frame, x - 6, y, cell) + cellBrightness(frame, x + 6, y, cell)
                        + cellBrightness(frame, x, y - 6, cell) + cellBrightness(frame, x, y + 6, cell);
                    const int local = 4 * cellBrightness(frame, x, y, cell) - background;
                    if (local <= best) continue;
                    const int neighbours = cellBrightness(frame, x - cell, y, cell) + cellBrightness(frame, x + cell, y, cell)
                        + cellBrightness(frame, x, y - cell, cell) + cellBrightness(frame, x, y + cell, cell);
                    // An isolated hot pixel can be brighter than every star.
                    if (neighbours - background < local / 4) continue;
                    if (!clearRegion(x - margin, y - margin, 2 * margin)) continue;
                    best = local; bestX = x; bestY = y;
                }
            }
            if (best == 0) continue;
            std::string refusal;
            // A cell's light is centred half a pixel past its corner.
            const double half = (cell - 1) / 2.0;
            const auto star = starCentre(frame, bestX + half, bestY + half, cell);
            if (!star) continue;
            if (auto lock = FeatureLock::take(frame, {bestX - box / 2, bestY - box / 2, box, box}, refusal, false))
                found.push_back({std::move(*lock), star->x, star->y});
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
        || (!anchors_.empty() && !anchors_.front().lock.sameLayout(frame)))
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
    // The stars keep their speed through frames without a measurement.
    const double sinceMeasured = dt + lostSeconds_;
    const double expectedX = shiftX_ - anchorX_ + speedX_ * sinceMeasured;
    const double expectedY = shiftY_ - anchorY_ + speedY_ * sinceMeasured;
    // A site with long exposures can have tens of pixels of drift between
    // frames before the speed has settled. Keep the search bounded.
    const int radius = kSearch + std::min(32, static_cast<int>(16 * sinceMeasured));
    const int cell = isMosaic(frame) ? 2 : 1;
    for (const Anchor& anchor : anchors_)
    {
        const LockRegion box = anchor.lock.region();
        const auto match = anchor.lock.find(frame, expectedX, expectedY, radius);
        if (!match.valid || match.score < 0.72) continue;
        if (!clearRegion(box.x + static_cast<int>(std::lround(match.dx)),
                         box.y + static_cast<int>(std::lround(match.dy)), box.width)) continue;
        const auto star = starCentre(frame, anchor.starX + match.dx, anchor.starY + match.dy, cell);
        if (!star) continue;
        const double starDx = star->x - anchor.starX, starDy = star->y - anchor.starY;
        // The template and the centroid must describe the same star.
        if (std::abs(starDx - match.dx) > 1.5 || std::abs(starDy - match.dy) > 1.5) continue;
        x[matches] = starDx + anchorX_;
        y[matches] = starDy + anchorY_;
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
            // in the speed without smoothing the actual alignment. The first
            // measurements are averaged evenly, so the speed is usable for
            // coasting within a second of the first lock.
            ++speedSamples_;
            const double alpha = std::max(1.0 / speedSamples_, -std::expm1(-dt / 3.0));
            speedX_ += alpha * ((newX - shiftX_) / sinceMeasured - speedX_);
            speedY_ += alpha * ((newY - shiftY_) / sinceMeasured - speedY_);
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
        // A slow watch's frames are seconds apart: hold through one missed frame.
        const double grace = std::max(FrameStabilizer::kDefaultGraceSeconds, 2 * dt);
        if (wasAligned && lostSeconds_ <= grace)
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
                // New stars start a new measurement. The sky's speed on a
                // fixed tripod does not change, so it is kept.
                anchors_.clear();
                shiftX_ = shiftY_ = 0;
                lostSeconds_ = 0;
                findAnchors(frame);
                sinceAnchors_ = 0;
            }
        }
    }
    const bool aligned = state_ == StabilizationState::Locked || state_ == StabilizationState::GraceHold;
    if (state_ == StabilizationState::Locked)
    {
        const int bin = isMosaic(frame) ? 2 : 1;
        const auto recenter = [bin](double shift) {
            return std::abs(shift) >= FrameStabilizer::kDefaultRecenterMarginPx ? bin * static_cast<int>(shift / bin) : 0;
        };
        result.recenterStepX = recenter(shiftX_); result.recenterStepY = recenter(shiftY_);
        shiftX_ -= result.recenterStepX; shiftY_ -= result.recenterStepY;
        anchorX_ -= result.recenterStepX; anchorY_ -= result.recenterStepY;
    }
    // While holding, the stars are taken to keep moving at their measured speed.
    const double coast = state_ == StabilizationState::GraceHold ? lostSeconds_ : 0;
    result.shift = {aligned ? ShiftMode::Subpixel : ShiftMode::Off, aligned ? shiftX_ + speedX_ * coast : 0,
        aligned ? shiftY_ + speedY_ * coast : 0, state_, StabilizationMethod::StarField};
    result.shift.estimatorMs = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
    result.shift.driftSpeed = std::hypot(speedX_, speedY_);
    return result;
}
