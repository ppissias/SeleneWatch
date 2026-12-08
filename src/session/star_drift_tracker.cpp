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
constexpr size_t kMaxStars = 9; // one for each of 3 x 3 tiles
constexpr double kAgreementPixels = 0.8;
constexpr double kMinMatchScore = 0.72;
// Replacing stars.
constexpr double kReplaceSeconds = 1.0;
constexpr size_t kMaxReplaced = 2;
// A turning field moves old stars off the others' shift; measured best at 6 s.
constexpr double kMaxStarSeconds = 6.0;
// Half a second of a fast watch averages seeing; a slow watch's exposures
// already do, and its stars cross a tile in a few frames.
constexpr int kCalibrationFrames = 2;
constexpr double kCalibrationSeconds = 0.5;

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
    shiftX_ = shiftY_ = speedX_ = speedY_ = 0;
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

void StarDriftTracker::moveOrigins(double x, double y)
{
    for (Anchor& anchor : anchors_)
    {
        anchor.originX += x; anchor.originY += y;
        anchor.sumX += x * anchor.samples; anchor.sumY += y * anchor.samples;
    }
}

void StarDriftTracker::addAnchors(const Frame& frame, bool asReference)
{
    // The brightest local details in each of nine tiles give the matches
    // spatial separation. FeatureLock rejects flat regions and straight edges,
    // and the next brightest is tried when it refuses one. A raw mosaic is
    // searched by whole colour cells.
    constexpr int kTiles = 3;
    constexpr size_t kCandidates = 3;
    const int cell = isMosaic(frame) ? 2 : 1;
    const int box = cell == 2 ? kMosaicBox : kBox;
    const int margin = box / 2 + kSearch + 2;
    const auto aligned = [cell](int value) { return (value + cell - 1) / cell * cell; };
    // Where each kept star is now.
    std::vector<StarPosition> stars;
    for (const Anchor& anchor : anchors_)
        stars.push_back({anchor.starX + shiftX_ - anchor.originX, anchor.starY + shiftY_ - anchor.originY});
    const auto taken = [&stars, box](double x, double y) {
        return std::any_of(stars.begin(), stars.end(), [=](const StarPosition& star) {
            return std::abs(star.x - x) < box && std::abs(star.y - y) < box;
        });
    };
    std::vector<Anchor> found;
    for (int row = 0; row < kTiles; ++row)
    {
        for (int column = 0; column < kTiles; ++column)
        {
            const int x0 = column * frame.width / kTiles, x1 = (column + 1) * frame.width / kTiles;
            const int y0 = row * frame.height / kTiles, y1 = (row + 1) * frame.height / kTiles;
            if (std::any_of(stars.begin(), stars.end(), [=](const StarPosition& star) {
                    return star.x >= x0 && star.x < x1 && star.y >= y0 && star.y < y1;
                })) continue;
            struct Candidate { int local, x, y; };
            std::array<Candidate, kCandidates> best{};
            for (int y = aligned(std::max(margin, y0)); y < std::min(frame.height - margin, y1); y += 2)
            {
                for (int x = aligned(std::max(margin, x0)); x < std::min(frame.width - margin, x1); x += 2)
                {
                    const size_t i = static_cast<size_t>(y) * frame.width + x;
                    if (!excluded_.empty() && excluded_[i]) continue;
                    const int background = cellBrightness(frame, x - 6, y, cell) + cellBrightness(frame, x + 6, y, cell)
                        + cellBrightness(frame, x, y - 6, cell) + cellBrightness(frame, x, y + 6, cell);
                    const int local = 4 * cellBrightness(frame, x, y, cell) - background;
                    if (local <= best.back().local) continue;
                    const int neighbours = cellBrightness(frame, x - cell, y, cell) + cellBrightness(frame, x + cell, y, cell)
                        + cellBrightness(frame, x, y - cell, cell) + cellBrightness(frame, x, y + cell, cell);
                    // An isolated hot pixel can be brighter than every star.
                    if (neighbours - background < local / 4) continue;
                    if (!clearRegion(x - margin, y - margin, 2 * margin)) continue;
                    // One candidate for each star: a brighter pixel of a star
                    // already listed takes its place.
                    auto same = std::find_if(best.begin(), best.end(), [&](const Candidate& c) {
                        return c.local > 0 && std::abs(c.x - x) < box && std::abs(c.y - y) < box;
                    });
                    if (same != best.end())
                    {
                        if (local <= same->local) continue;
                        *same = {local, x, y};
                    }
                    else best.back() = {local, x, y};
                    std::sort(best.begin(), best.end(), [](const Candidate& a, const Candidate& b) { return a.local > b.local; });
                }
            }
            for (const Candidate& candidate : best)
            {
                if (candidate.local <= 0 || stars.size() >= kMaxStars) break;
                // A cell's light is centred half a pixel past its corner.
                const double half = (cell - 1) / 2.0;
                const auto star = starCentre(frame, candidate.x + half, candidate.y + half, cell);
                if (!star || taken(star->x, star->y)) continue;
                std::string refusal;
                auto lock = FeatureLock::take(frame, {candidate.x - box / 2, candidate.y - box / 2, box, box}, refusal, false);
                if (!lock) continue;
                Anchor anchor{std::move(*lock), star->x, star->y, shiftX_, shiftY_};
                anchor.calibrated = asReference;
                found.push_back(std::move(anchor));
                stars.push_back(*star);
                break;
            }
        }
    }
    if (asReference && found.size() < kMinStars) return;
    for (Anchor& anchor : found) anchors_.push_back(std::move(anchor));
}

void StarDriftTracker::replaceAnchors(const Frame& frame)
{
    // At most two stars a time, so the others keep the reference; a star
    // that still agrees is given up only while enough others agree.
    size_t agreeing = static_cast<size_t>(std::count_if(anchors_.begin(), anchors_.end(),
        [](const Anchor& anchor) { return anchor.calibrated && anchor.agrees; }));
    size_t removed = 0;
    const auto removeWhere = [&](auto&& condition) {
        for (auto it = anchors_.begin(); it != anchors_.end() && removed < kMaxReplaced;)
        {
            const bool counts = it->calibrated && it->agrees;
            if (condition(*it) && (!counts || agreeing > kMinStars + 1))
            {
                if (counts) --agreeing;
                it = anchors_.erase(it);
                ++removed;
            }
            else ++it;
        }
    };
    removeWhere([](const Anchor& anchor) { return !anchor.matched || (anchor.calibrated && !anchor.agrees); });
    // A star whose search would reach the frame edge or the mask within a second.
    removeWhere([&](const Anchor& anchor) {
        const LockRegion box = anchor.lock.region();
        const double x = box.x + shiftX_ - anchor.originX + speedX_, y = box.y + shiftY_ - anchor.originY + speedY_;
        return !clearRegion(static_cast<int>(std::lround(x)) - kSearch, static_cast<int>(std::lround(y)) - kSearch,
            box.width + 2 * kSearch);
    });
    // The oldest, as the field slowly turns on an alt-azimuth tripod.
    const auto oldest = std::max_element(anchors_.begin(), anchors_.end(),
        [](const Anchor& a, const Anchor& b) { return a.seconds < b.seconds; });
    if (removed < kMaxReplaced && oldest != anchors_.end() && oldest->seconds > kMaxStarSeconds
        && (!(oldest->calibrated && oldest->agrees) || agreeing > kMinStars + 1))
        anchors_.erase(oldest);
    addAnchors(frame, false);
}

FrameStabilizer::StepResult StarDriftTracker::step(const Frame& frame, const DetectionMask& mask)
{
    using Clock = std::chrono::steady_clock;
    const auto started = Clock::now();
    FrameStabilizer::StepResult result;
    const auto finish = [&] {
        const bool aligned = state_ == StabilizationState::Locked || state_ == StabilizationState::GraceHold;
        // While holding, the stars are taken to keep moving at their measured speed.
        const double coast = state_ == StabilizationState::GraceHold ? lostSeconds_ : 0;
        result.shift = {aligned ? ShiftMode::Subpixel : ShiftMode::Off, aligned ? shiftX_ + speedX_ * coast : 0,
            aligned ? shiftY_ + speedY_ * coast : 0, state_, StabilizationMethod::StarField};
        result.shift.estimatorMs = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
        result.shift.driftSpeed = std::hypot(speedX_, speedY_);
        return result;
    };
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
        // A new set of stars is first matched on the next frame.
        addAnchors(frame, true);
        lastTime_ = frame.intervalTime();
        return finish();
    }
    const double dt = lastTime_ ? std::clamp(std::chrono::duration<double>(frame.intervalTime() - *lastTime_).count(), 0.0, 5.0) : 0;
    lastTime_ = frame.intervalTime();
    sinceAnchors_ += dt;
    for (Anchor& anchor : anchors_) anchor.seconds += dt;

    // The stars keep their speed through frames without a measurement.
    const double sinceMeasured = dt + lostSeconds_;
    const double predictedX = shiftX_ + speedX_ * sinceMeasured;
    const double predictedY = shiftY_ + speedY_ * sinceMeasured;
    // A site with long exposures can have tens of pixels of drift between
    // frames before the speed has settled. Keep the search bounded.
    const int radius = kSearch + std::min(32, static_cast<int>(16 * sinceMeasured));
    const int cell = isMosaic(frame) ? 2 : 1;
    std::array<double, kMaxStars> x{}, y{};
    size_t matches = 0;
    for (Anchor& anchor : anchors_)
    {
        anchor.matched = anchor.agrees = false;
        const LockRegion box = anchor.lock.region();
        const auto match = anchor.lock.find(frame, predictedX - anchor.originX, predictedY - anchor.originY, radius);
        if (!match.valid || match.score < kMinMatchScore) continue;
        if (!clearRegion(box.x + static_cast<int>(std::lround(match.dx)),
                         box.y + static_cast<int>(std::lround(match.dy)), box.width)) continue;
        const auto star = starCentre(frame, anchor.starX + match.dx, anchor.starY + match.dy, cell);
        if (!star) continue;
        anchor.dx = star->x - anchor.starX;
        anchor.dy = star->y - anchor.starY;
        // The template and the centroid must describe the same star.
        if (std::abs(anchor.dx - match.dx) > 1.5 || std::abs(anchor.dy - match.dy) > 1.5) continue;
        anchor.matched = true;
        if (!anchor.calibrated || matches == kMaxStars) continue;
        x[matches] = anchor.dx + anchor.originX;
        y[matches] = anchor.dy + anchor.originY;
        ++matches;
    }
    size_t agreed = 0;
    double sumX = 0, sumY = 0;
    if (matches >= kMinStars)
    {
        auto sortedX = x, sortedY = y;
        auto midX = sortedX.begin() + matches / 2, midY = sortedY.begin() + matches / 2;
        std::nth_element(sortedX.begin(), midX, sortedX.begin() + matches);
        std::nth_element(sortedY.begin(), midY, sortedY.begin() + matches);
        for (Anchor& anchor : anchors_)
        {
            if (!anchor.matched || !anchor.calibrated) continue;
            const double atX = anchor.dx + anchor.originX, atY = anchor.dy + anchor.originY;
            if (std::hypot(atX - *midX, atY - *midY) > kAgreementPixels) continue;
            anchor.agrees = true;
            sumX += atX; sumY += atY;
            ++agreed;
        }
    }
    const bool reliable = agreed >= kMinStars && agreed > matches / 2;
    const bool wasAligned = state_ == StabilizationState::Locked || state_ == StabilizationState::GraceHold;
    if (reliable)
    {
        const double newX = sumX / agreed, newY = sumY / agreed;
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
            moveOrigins(-shiftX_, -shiftY_);
            shiftX_ = shiftY_ = 0;
            result.resetDetector = true;
            result.logEvent = "registration_locked method=star_field";
        }
        // A new star's origin is where the others put it.
        for (Anchor& anchor : anchors_)
        {
            if (anchor.calibrated || !anchor.matched) continue;
            anchor.sumX += shiftX_ - anchor.dx; anchor.sumY += shiftY_ - anchor.dy;
            ++anchor.samples;
            anchor.sampledSeconds += dt;
            if (anchor.samples >= kCalibrationFrames && anchor.sampledSeconds >= kCalibrationSeconds)
            {
                anchor.originX = anchor.sumX / anchor.samples; anchor.originY = anchor.sumY / anchor.samples;
                // It now sits at the others' mean.
                anchor.calibrated = anchor.agrees = true;
            }
        }
        if (sinceAnchors_ >= kReplaceSeconds)
        {
            replaceAnchors(frame);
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
                // New stars start a new measurement, first matched on the
                // next frame. The sky's speed on a fixed tripod does not
                // change, so it is kept.
                anchors_.clear();
                shiftX_ = shiftY_ = 0;
                lostSeconds_ = 0;
                addAnchors(frame, true);
                sinceAnchors_ = 0;
            }
        }
    }
    if (state_ == StabilizationState::Locked)
    {
        const int bin = isMosaic(frame) ? 2 : 1;
        const auto recenter = [bin](double shift) {
            return std::abs(shift) >= FrameStabilizer::kDefaultRecenterMarginPx ? bin * static_cast<int>(shift / bin) : 0;
        };
        result.recenterStepX = recenter(shiftX_); result.recenterStepY = recenter(shiftY_);
        shiftX_ -= result.recenterStepX; shiftY_ -= result.recenterStepY;
        moveOrigins(-result.recenterStepX, -result.recenterStepY);
    }
    return finish();
}
