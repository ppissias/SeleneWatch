#include "core/frame_intensity.h"
#include "session/frame_stabilizer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

std::string sanitizeReason(const std::string& raw)
{
    if (raw.empty()) return "lock_lost";
    std::string out;
    out.reserve(raw.size());
    for (char ch : raw)
        out.push_back((ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') ? '_' : ch);
    return out;
}

// A disk this large, and at least half as large as the picture, is the Moon or
// the Sun. Its surface holds better than its middle: the edge of the lit part
// moves with every small change of brightness. A planet turns, so its middle is the better hold.
constexpr int kMoonDiameter = 600;

// A Moon with dark sky around it.
bool isWholeMoon(const Frame& frame)
{
    const auto disk = FeatureLock::isolatedDisk(frame, {0, 0, frame.width, frame.height});
    return disk && std::max(disk->width, disk->height) >= std::max(kMoonDiameter, std::min(frame.width, frame.height) / 2);
}

// How far from the picture's border the wide region stays: the Moon may drift
// half of it before the region is taken anew.
int wideMargin(const Frame& frame)
{
    return std::max(40, std::max(frame.width, frame.height) / 20);
}

// Less than a chosen box or a small patch needs: a bright edge of the Moon
// outweighs the rest of the picture, but the rest still fixes the place along it.
constexpr double kWideStructureRatio = 0.03;

// Nearly the whole picture. The Moon's edge, the terminator and all craters
// together lock where a small patch of faint ground has too little detail.
LockRegion wideRegion(const Frame& frame)
{
    const int margin = wideMargin(frame) / 2 * 2;
    return {margin, margin, frame.width - 2 * margin, frame.height - 2 * margin};
}

std::optional<FeatureLock> takeWide(const Frame& frame)
{
    std::string refusal;
    return FeatureLock::take(frame, wideRegion(frame), refusal, false, kWideStructureRatio);
}

bool isWide(const FeatureLock& lock, const Frame& frame)
{
    const LockRegion region = lock.region(), wide = wideRegion(frame);
    return region.x == wide.x && region.y == wide.y && region.width > wide.width / 2 && region.height > wide.height / 2;
}

} // namespace

void FrameStabilizer::reset()
{
    width_ = height_ = bits_ = 0;
    state_ = StabilizationState::Off;
    method_ = StabilizationMethod::None;
    source_ = StabilizationSource::None;
    initialized_ = false;
    refCx_ = refCy_ = refWeight_ = 0.0;
    alternate_.reset();
    lock_.reset();
    anchorDx_ = anchorDy_ = 0.0;
    preferredApplied_ = false;
    appliedPreferred_ = {};
    lastDx_ = lastDy_ = 0.0;
    graceElapsedSec_ = 0.0;
    sinceRefreshSec_ = 0.0;
    reacquireStreak_ = 0;
    reacquireDx_ = reacquireDy_ = 0.0;
}

bool FrameStabilizer::sameLayout(const Frame& frame) const
{
    return width_ == frame.width && height_ == frame.height && format_ == frame.format
        && bits_ == frame.significantBits && alignment_ == frame.alignment && bayer_ == frame.bayer;
}

bool FrameStabilizer::initDiskCentroid(const Frame& frame)
{
    const DiskCentroidSample c = FeatureLock::measureDiskCentroid(frame, {0, 0, frame.width, frame.height});
    if (!c.valid) return false;
    refCx_ = c.cx;
    refCy_ = c.cy;
    refWeight_ = c.weight;
    method_ = StabilizationMethod::DiskCentroid;
    source_ = StabilizationSource::IsolatedDisk;
    lock_.reset();
    return true;
}

bool FrameStabilizer::initFeatureLock(const Frame& frame, std::optional<LockRegion> preferredLockRegion)
{
    std::string refusal;
    if (preferredLockRegion && preferredLockRegion->width >= FeatureLock::kMinTemplateSide
        && preferredLockRegion->height >= FeatureLock::kMinTemplateSide)
    {
        auto locked = FeatureLock::take(frame, *preferredLockRegion, refusal, false);
        if (locked)
        {
            lock_ = std::move(locked);
            anchorDx_ = 0.0;
            anchorDy_ = 0.0;
            method_ = StabilizationMethod::FeatureLock;
            source_ = StabilizationSource::GuidingBox;
            preferredApplied_ = true;
            appliedPreferred_ = *preferredLockRegion;
            return true;
        }
    }

    std::vector<FeatureLock> found;
    if (auto wide = takeWide(frame)) found.push_back(std::move(*wide));
    for (FeatureLock& patch : takePatches(frame, 2 - found.size())) found.push_back(std::move(patch));
    if (found.empty()) return false;
    lock_ = std::move(found.front());
    if (found.size() > 1) alternate_ = std::move(found.back());
    anchorDx_ = 0.0;
    anchorDy_ = 0.0;
    method_ = StabilizationMethod::FeatureLock;
    source_ = StabilizationSource::AutoPatch;
    preferredApplied_ = false;
    return true;
}

std::vector<FeatureLock> FrameStabilizer::takePatches(const Frame& frame, size_t most)
{
    std::vector<FeatureLock> found;
    std::string refusal;
    const int side = std::clamp(std::min(frame.width, frame.height) / 4, 64, 128);
    const int box = (side / 2) * 2;
    int margin = std::clamp(std::min(frame.width, frame.height) / 8, 24, 96);
    if (frame.width < box + 2 * margin || frame.height < box + 2 * margin)
        margin = std::max(8, std::min(frame.width - box, frame.height - box) / 4);
    if (frame.width < box + 2 * margin || frame.height < box + 2 * margin) return found;

    struct Candidate { LockRegion r; double variance; };
    std::vector<Candidate> candidates;
    const int spanX = frame.width - 2 * margin - box;
    const int spanY = frame.height - 2 * margin - box;
    const int nx = std::max(1, std::min(7, spanX / (box / 2) + 1));
    const int ny = std::max(1, std::min(7, spanY / (box / 2) + 1));
    const double burntOut = frameBurntOutCode(frame);

    for (int gy = 0; gy < ny; ++gy)
    {
        for (int gx = 0; gx < nx; ++gx)
        {
            int rx = margin + (nx > 1 ? gx * spanX / (nx - 1) : 0);
            int ry = margin + (ny > 1 ? gy * spanY / (ny - 1) : 0);
            rx = (rx / 2) * 2;
            ry = (ry / 2) * 2;
            double sum = 0.0, sumSq = 0.0;
            int count = 0, saturated = 0;
            for (int y = ry; y < ry + box; y += 4)
            {
                for (int x = rx; x < rx + box; x += 4)
                {
                    const double v = frameIntensity(frame, x, y);
                    sum += v; sumSq += v * v; ++count;
                    if (v >= burntOut - 1.0) ++saturated;
                }
            }
            if (count == 0 || static_cast<double>(saturated) / count > 0.15) continue;
            const double m = sum / count;
            candidates.push_back({{rx, ry, box, box}, std::max(0.0, sumSq / count - m * m)});
        }
    }
    std::sort(candidates.begin(), candidates.end(),
        [](const Candidate& a, const Candidate& b) { return a.variance > b.variance; });

    for (const Candidate& candidate : candidates)
    {
        if (found.size() >= most) break;
        if (!found.empty() && std::abs(candidate.r.x - found.front().region().x) < box
            && std::abs(candidate.r.y - found.front().region().y) < box) continue;
        if (auto patch = FeatureLock::take(frame, candidate.r, refusal, false)) found.push_back(std::move(*patch));
    }
    return found;
}

bool FrameStabilizer::initEstimator(const Frame& frame, std::optional<LockRegion> preferredLockRegion)
{
    alternate_.reset();
    initialized_ = false;
    method_ = StabilizationMethod::None;
    source_ = StabilizationSource::None;
    const bool isolatedFrame = FeatureLock::isIsolatedDisk(frame);
    const bool byMiddle = isolatedFrame && !isWholeMoon(frame);
    // Harmonised with FeatureLock: a guiding box drawn around an isolated
    // planet/disk uses DiskCentroid (rotation-invariant); a guiding box on
    // lunar terrain uses Feature Lock on the observer's chosen crater patch.
    if (preferredLockRegion)
    {
        const bool boxAroundDisk = byMiddle && FeatureLock::isIsolatedDisk(frame, *preferredLockRegion);
        if (boxAroundDisk && initDiskCentroid(frame))
        {
            preferredApplied_ = true;
            appliedPreferred_ = *preferredLockRegion;
            initialized_ = true;
            return true;
        }
        if (initFeatureLock(frame, preferredLockRegion))
        {
            initialized_ = true;
            return true;
        }
    }
    if (byMiddle && initDiskCentroid(frame))
    {
        initialized_ = true;
        return true;
    }
    if (initFeatureLock(frame, std::nullopt) || (isolatedFrame && initDiskCentroid(frame)))
    {
        initialized_ = true;
        return true;
    }
    return false;
}

FrameStabilizer::Measurement FrameStabilizer::measureDiskCentroid(const Frame& frame) const
{
    const auto t0 = std::chrono::steady_clock::now();
    Measurement out;
    const DiskCentroidSample c = FeatureLock::measureDiskCentroid(frame, {0, 0, frame.width, frame.height});
    out.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (!c.valid) { out.reason = c.reason; return out; }
    const double areaRatio = refWeight_ > 0.0 ? c.weight / refWeight_ : 0.0;
    if (areaRatio < 0.65 || areaRatio > 1.45)
    {
        out.reason = "disk_area_changed";
        out.score = std::max(0.0, 1.0 - std::abs(1.0 - areaRatio));
        return out;
    }
    out.valid = true;
    out.dx = c.cx - refCx_;
    out.dy = c.cy - refCy_;
    out.score = std::clamp(1.0 - std::abs(1.0 - areaRatio), 0.0, 1.0);
    return out;
}

FrameStabilizer::Measurement FrameStabilizer::measure(
    const Frame& frame, double expectedDx, double expectedDy, int searchRadiusPx) const
{
    if (method_ == StabilizationMethod::DiskCentroid) return measureDiskCentroid(frame);
    Measurement out;
    if (method_ != StabilizationMethod::FeatureLock || !lock_)
    {
        out.reason = "uninitialized";
        return out;
    }
    const auto t0 = std::chrono::steady_clock::now();
    const LockMatch m = lock_->find(frame, expectedDx - anchorDx_, expectedDy - anchorDy_, searchRadiusPx);
    out.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    out.valid = m.valid;
    out.dx = anchorDx_ + m.dx;
    out.dy = anchorDy_ + m.dy;
    out.score = m.score;
    out.reason = m.reason;
    return out;
}

bool FrameStabilizer::refreshFeatureLock(const Frame& frame, double currentDx, double currentDy)
{
    if (method_ != StabilizationMethod::FeatureLock || !lock_) return false;
    // Between the template's coarse pixels a match is a little wrong, always to the
    // same side, and each new template would keep that for good. A second look
    // with the pixels laid where the first one ended has them in place.
    if (const LockMatch m = lock_->find(frame, currentDx - anchorDx_, currentDy - anchorDy_, 1); m.valid)
    {
        currentDx = anchorDx_ + m.dx;
        currentDy = anchorDy_ + m.dy;
    }
    const bool bayer = frame.bayer != BayerPattern::None && frame.format != PixelFormat::RGB888;
    const int shiftX = bayer ? 2 * static_cast<int>(std::lround((currentDx - anchorDx_) / 2.0))
                             : static_cast<int>(std::lround(currentDx - anchorDx_));
    const int shiftY = bayer ? 2 * static_cast<int>(std::lround((currentDy - anchorDy_) / 2.0))
                             : static_cast<int>(std::lround(currentDy - anchorDy_));
    // The wide region stays in the picture's middle and holds whatever is there now; a patch moves with the Moon.
    const auto renewed = [&](const FeatureLock& old, int border) -> std::optional<FeatureLock> {
        if (source_ == StabilizationSource::AutoPatch && isWide(old, frame)) return takeWide(frame);
        LockRegion next = old.region();
        next.x += shiftX;
        next.y += shiftY;
        if (next.x < border || next.y < border || next.x + next.width > frame.width - border || next.y + next.height > frame.height - border)
            return std::nullopt;
        std::string refusal;
        return FeatureLock::take(frame, next, refusal, false);
    };
    auto fresh = renewed(*lock_, 16);
    if (!fresh) return false;
    if (alternate_) alternate_ = renewed(*alternate_, 0);
    lock_ = std::move(fresh);
    anchorDx_ = currentDx;
    anchorDy_ = currentDy;
    return true;
}

void FrameStabilizer::adoptPreferredRegion(const Frame& frame, LockRegion region, StepResult& out)
{
    if (FeatureLock::isIsolatedDisk(frame) && FeatureLock::isIsolatedDisk(frame, region) && !isWholeMoon(frame))
    {
        preferredApplied_ = true;
        appliedPreferred_ = region;
        if (method_ == StabilizationMethod::DiskCentroid && initialized_) return;
        if (initDiskCentroid(frame))
        {
            initialized_ = true;
            if (state_ == StabilizationState::Locked || state_ == StabilizationState::GraceHold)
            {
                refCx_ -= lastDx_;
                refCy_ -= lastDy_;
            }
            else
            {
                lastDx_ = lastDy_ = 0.0;
                graceElapsedSec_ = 0.0;
                reacquireStreak_ = 0;
                state_ = StabilizationState::Locked;
                out.resetDetector = true;
                out.logEvent = "registration_locked method=disk_centroid";
            }
        }
        return;
    }

    std::string refusal;
    auto fresh = FeatureLock::take(frame, region, refusal, false);
    if (!fresh) return;
    alternate_.reset();
    lock_ = std::move(fresh);
    method_ = StabilizationMethod::FeatureLock;
    source_ = StabilizationSource::GuidingBox;
    initialized_ = true;
    preferredApplied_ = true;
    appliedPreferred_ = region;
    sinceRefreshSec_ = 0.0;
    if (state_ == StabilizationState::Locked || state_ == StabilizationState::GraceHold)
    {
        anchorDx_ = lastDx_;
        anchorDy_ = lastDy_;
    }
    else
    {
        anchorDx_ = anchorDy_ = 0.0;
        lastDx_ = lastDy_ = 0.0;
        graceElapsedSec_ = 0.0;
        reacquireStreak_ = 0;
        state_ = StabilizationState::Locked;
        out.resetDetector = true;
        out.logEvent = "registration_locked method=feature_lock";
    }
}

void FrameStabilizer::adoptAutoRegion(const Frame& frame, StepResult& out)
{
    const bool wasTracking = (state_ == StabilizationState::Locked || state_ == StabilizationState::GraceHold);
    if (initEstimator(frame, std::nullopt))
    {
        sinceRefreshSec_ = 0.0;
        if (wasTracking)
        {
            if (method_ == StabilizationMethod::DiskCentroid)
            {
                refCx_ -= lastDx_;
                refCy_ -= lastDy_;
            }
            else
            {
                anchorDx_ = lastDx_;
                anchorDy_ = lastDy_;
            }
        }
        else
        {
            anchorDx_ = anchorDy_ = 0.0;
            lastDx_ = lastDy_ = 0.0;
            graceElapsedSec_ = 0.0;
            reacquireStreak_ = 0;
            state_ = StabilizationState::Locked;
            out.resetDetector = true;
            out.logEvent = std::string("registration_locked method=") + stabilizationMethodName(method_);
        }
        return;
    }
    initialized_ = false;
    lock_.reset();
    method_ = StabilizationMethod::None;
    source_ = StabilizationSource::None;
    state_ = StabilizationState::LostFallback;
    lastDx_ = lastDy_ = 0.0;
    graceElapsedSec_ = 0.0;
    reacquireStreak_ = 0;
    out.resetDetector = true;
    out.logEvent = "registration_lost reason=no_lockable_feature";
}

FrameStabilizer::StepResult FrameStabilizer::step(
    const Frame& frame, double frameIntervalSec, std::optional<LockRegion> preferredLockRegion)
{
    StepResult out;
    if (!(frameIntervalSec > 0.0) || !std::isfinite(frameIntervalSec)) frameIntervalSec = 1.0 / 30.0;
    frameIntervalSec = std::min(frameIntervalSec, 1.0);

    const auto stamp = [&](FrameShift s) {
        populateLockBounds(s);
        return s;
    };

    if (state_ == StabilizationState::Off || !sameLayout(frame))
    {
        reset();
        width_ = frame.width; height_ = frame.height; bits_ = frame.significantBits;
        format_ = frame.format; alignment_ = frame.alignment; bayer_ = frame.bayer;
        if (initEstimator(frame, preferredLockRegion))
        {
            state_ = StabilizationState::Locked;
            out.shift = stamp({ShiftMode::Subpixel, 0.0, 0.0, state_, method_, source_, 0.0});
            out.logEvent = std::string("registration_locked method=") + stabilizationMethodName(method_);
        }
        else
        {
            state_ = StabilizationState::LostFallback;
            out.shift = {ShiftMode::Off, 0.0, 0.0, state_, StabilizationMethod::None, StabilizationSource::None, 0.0};
            out.logEvent = "registration_lost reason=no_lockable_feature";
        }
        return out;
    }

    if (!preferredLockRegion && preferredApplied_)
    {
        preferredApplied_ = false;
        appliedPreferred_ = {};
        if (source_ == StabilizationSource::GuidingBox)
        {
            adoptAutoRegion(frame, out);
            if (out.resetDetector)
            {
                out.shift = state_ == StabilizationState::Locked
                    ? stamp({ShiftMode::Subpixel, 0.0, 0.0, state_, method_, source_, 0.0})
                    : FrameShift{ShiftMode::Off, 0.0, 0.0, state_, method_, source_, 0.0};
                return out;
            }
        }
    }

    const auto regionChanged = [&]() {
        if (!preferredLockRegion) return false;
        if (!preferredApplied_) return true;
        return preferredLockRegion->x != appliedPreferred_.x || preferredLockRegion->y != appliedPreferred_.y
            || preferredLockRegion->width != appliedPreferred_.width || preferredLockRegion->height != appliedPreferred_.height;
    };
    if (regionChanged())
    {
        adoptPreferredRegion(frame, *preferredLockRegion, out);
        if (out.resetDetector)
        {
            out.shift = stamp({ShiftMode::Subpixel, 0.0, 0.0, state_, method_, source_, 0.0});
            return out;
        }
    }

    const int searchRadius = (state_ == StabilizationState::Locked) ? 16 : 32;
    // The wide region is tried first on every frame; a patch only stands in for it.
    if (source_ == StabilizationSource::AutoPatch && alternate_ && isWide(*alternate_, frame)) lock_.swap(alternate_);
    Measurement m = initialized_ ? measure(frame, lastDx_, lastDy_, searchRadius) : Measurement{};
    // A passing obstruction or low contrast in one patch need not interrupt
    // learning. Keep the same correlation and jump checks on the second patch.
    if (source_ == StabilizationSource::AutoPatch && alternate_ && state_ != StabilizationState::LostFallback
        && (!m.valid || std::hypot(m.dx - lastDx_, m.dy - lastDy_) > maxStepPx))
    {
        lock_.swap(alternate_);
        auto other = measure(frame, lastDx_, lastDy_, searchRadius);
        if (other.valid && std::hypot(other.dx - lastDx_, other.dy - lastDy_) <= maxStepPx)
        {
            other.elapsedMs += m.elapsedMs;
            m = std::move(other);
        }
        else
        {
            lock_.swap(alternate_);
            m.elapsedMs += other.elapsedMs;
        }
    }
    const bool plausible = m.valid && (state_ == StabilizationState::LostFallback
        || std::hypot(m.dx - lastDx_, m.dy - lastDy_) <= maxStepPx);

    if (state_ == StabilizationState::Locked || state_ == StabilizationState::GraceHold)
    {
        if (plausible)
        {
            state_ = StabilizationState::Locked;
            graceElapsedSec_ = 0.0;
            lastDx_ = m.dx;
            lastDy_ = m.dy;
            sinceRefreshSec_ += frameIntervalSec;

            if (std::abs(lastDx_) >= recenterMarginPx || std::abs(lastDy_) >= recenterMarginPx)
            {
                const bool bayer = frame.bayer != BayerPattern::None && frame.format != PixelFormat::RGB888;
                const int sx = bayer ? 2 * static_cast<int>(std::trunc(lastDx_ / 2.0)) : static_cast<int>(std::trunc(lastDx_));
                const int sy = bayer ? 2 * static_cast<int>(std::trunc(lastDy_ / 2.0)) : static_cast<int>(std::trunc(lastDy_));
                if (sx != 0 || sy != 0)
                {
                    lastDx_ -= sx;
                    lastDy_ -= sy;
                    if (method_ == StabilizationMethod::DiskCentroid) { refCx_ += sx; refCy_ += sy; }
                    else if (method_ == StabilizationMethod::FeatureLock) { anchorDx_ -= sx; anchorDy_ -= sy; }
                    out.recenterStepX = sx;
                    out.recenterStepY = sy;
                }
            }

            const bool drifted = source_ == StabilizationSource::AutoPatch && lock_ && isWide(*lock_, frame)
                && std::max(std::abs(lastDx_ - anchorDx_), std::abs(lastDy_ - anchorDy_)) >= wideMargin(frame) / 2.0;
            if (method_ == StabilizationMethod::FeatureLock
                && (sinceRefreshSec_ >= templateRefreshSeconds || drifted
                    || (m.score >= 0.72 && m.score < 0.85 && sinceRefreshSec_ >= 5.0)))
            {
                if (refreshFeatureLock(frame, lastDx_, lastDy_)) sinceRefreshSec_ = 0.0;
            }

            out.shift = stamp({ShiftMode::Subpixel, lastDx_, lastDy_, state_, method_, source_, m.elapsedMs});
            return out;
        }

        graceElapsedSec_ += frameIntervalSec;
        if (graceElapsedSec_ <= graceSeconds)
        {
            state_ = StabilizationState::GraceHold;
            out.shift = stamp({ShiftMode::Subpixel, lastDx_, lastDy_, state_, method_, source_, m.elapsedMs});
            return out;
        }

        state_ = StabilizationState::LostFallback;
        reacquireStreak_ = 0;
        lastDx_ = lastDy_ = 0.0;
        out.resetDetector = true;
        out.shift = {ShiftMode::Off, 0.0, 0.0, state_, method_, source_, m.elapsedMs};
        out.logEvent = "registration_lost reason=" + sanitizeReason(m.valid ? "step_too_large" : m.reason);
        return out;
    }

    if (!initialized_) initEstimator(frame, preferredLockRegion);
    if (initialized_)
    {
        if (m.valid && (reacquireStreak_ == 0 || std::hypot(m.dx - reacquireDx_, m.dy - reacquireDy_) <= maxStepPx))
        {
            ++reacquireStreak_;
            reacquireDx_ = m.dx;
            reacquireDy_ = m.dy;
        }
        else if (!m.valid && method_ == StabilizationMethod::FeatureLock)
        {
            reacquireStreak_ = 0;
            initEstimator(frame, preferredLockRegion);
        }
        else
        {
            reacquireStreak_ = 0;
        }

        if (reacquireStreak_ >= reacquireFrames && initEstimator(frame, preferredLockRegion))
        {
            state_ = StabilizationState::Locked;
            lastDx_ = lastDy_ = 0.0;
            graceElapsedSec_ = 0.0;
            sinceRefreshSec_ = 0.0;
            reacquireStreak_ = 0;
            out.resetDetector = true;
            out.shift = stamp({ShiftMode::Subpixel, 0.0, 0.0, state_, method_, source_, m.elapsedMs});
            out.logEvent = std::string("registration_locked method=") + stabilizationMethodName(method_);
            return out;
        }
    }

    out.shift = {ShiftMode::Off, 0.0, 0.0, StabilizationState::LostFallback, method_, source_, m.elapsedMs};
    return out;
}

void FrameStabilizer::populateLockBounds(FrameShift& shift) const
{
    if (shift.state != StabilizationState::Locked && shift.state != StabilizationState::GraceHold)
        return;
    if (method_ == StabilizationMethod::FeatureLock && lock_)
    {
        const LockRegion r = lock_->region();
        shift.lockX = r.x + static_cast<int>(std::lround(shift.dx - anchorDx_));
        shift.lockY = r.y + static_cast<int>(std::lround(shift.dy - anchorDy_));
        shift.lockWidth = r.width;
        shift.lockHeight = r.height;
    }
    else if (method_ == StabilizationMethod::DiskCentroid && refWeight_ > 0.0)
    {
        const double cx = refCx_ + shift.dx;
        const double cy = refCy_ + shift.dy;
        const int radius = std::clamp(static_cast<int>(std::lround(std::sqrt(refWeight_ / 3.14159265358979) * 1.15)), 24, 240);
        shift.lockX = static_cast<int>(std::lround(cx)) - radius;
        shift.lockY = static_cast<int>(std::lround(cy)) - radius;
        shift.lockWidth = radius * 2;
        shift.lockHeight = radius * 2;
    }
}
