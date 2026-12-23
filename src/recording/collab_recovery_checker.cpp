#include "recording/collab_recovery_checker.h"

#include "core/frame_intensity.h"
#include "detection/flash_spot_fit.h"
#include "display/lunar_atlas.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <vector>

namespace {

// A pixel this far above the noise is worth fitting a spot to.
constexpr double kBrightPixelSigma = 2.5;
// How much stronger than the strongest spot in the quiet frames a flash must be.
constexpr double kClearlyStronger = 1.3;
// An image shift that takes a small feature off its pixel.
constexpr double kMovedPixels = 2.0;
// The longest time without a frame, for a camera of 30 or more frames a second.
constexpr double kLongestGapSeconds = 0.1;
// A saved clip begins this long before the flash and ends as long after it.
constexpr double kClipSeconds = 2.0;

using Clock = std::chrono::system_clock;

double secondsBetween(Clock::time_point from, Clock::time_point to)
{
    return std::chrono::duration<double>(to - from).count();
}

Clock::duration fromSeconds(double seconds)
{
    return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
}

QString isoUtc(std::chrono::system_clock::time_point tp)
{
    const qint64 ms = std::chrono::duration_cast<std::chrono::milliseconds>(tp.time_since_epoch()).count();
    return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::utc()).toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
}

// Acklam inverse standard normal CDF approximation (error < 1.15e-9).
double invNormCdf(double p)
{
    if (p <= 0.0) return -8.0;
    if (p >= 1.0) return 8.0;
    constexpr double a[] = {-3.969683028665376e+01, 2.209460984245205e+02, -2.759285104469687e+02,
                            1.383577518672690e+02, -3.066479806614716e+01, 2.506628277459239e+00};
    constexpr double b[] = {-5.447609879822406e+01, 1.615858368580409e+02, -1.556989798598866e+02,
                            6.680131188771972e+01, -1.328068155288572e+01};
    constexpr double c[] = {-7.784894002430293e-03, -3.223964580411365e-01, -2.400758277161838e+00,
                            -2.549732539343734e+00, 4.374664141464968e+00, 2.938163982698783e+00};
    constexpr double d[] = {7.784695709041462e-03, 3.224671290700398e-01, 2.445134137142996e+00,
                            3.754408661907416e+00};
    constexpr double pLow = 0.02425;
    constexpr double pHigh = 1.0 - pLow;
    if (p < pLow)
    {
        const double q = std::sqrt(-2.0 * std::log(p));
        return (((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5])
            / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1.0);
    }
    if (p > pHigh)
    {
        const double q = std::sqrt(-2.0 * std::log(1.0 - p));
        return -(((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5])
            / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1.0);
    }
    const double q = p - 0.5;
    const double r = q * q;
    return (((((a[0] * r + a[1]) * r + a[2]) * r + a[3]) * r + a[4]) * r + a[5]) * q
        / (((((b[0] * r + b[1]) * r + b[2]) * r + b[3]) * r + b[4]) * r + 1.0);
}

// The square of a frame around the place to search. Outside the image it
// repeats the edge.
struct Patch
{
    int left{0};
    int top{0};
    int side{0};
    std::vector<float> values;

    Patch() = default;
    Patch(const Frame& frame, int centreX, int centreY, int radius)
        : left(centreX - radius), top(centreY - radius), side(2 * radius + 1)
    {
        values.reserve(static_cast<size_t>(side) * side);
        for (int y = top; y < top + side; ++y)
            for (int x = left; x < left + side; ++x)
                values.push_back(frameIntensity(frame, std::clamp(x, 0, frame.width - 1), std::clamp(y, 0, frame.height - 1)));
    }
    [[nodiscard]] double at(int x, int y) const
    {
        const int column = std::clamp(x - left, 0, side - 1);
        const int row = std::clamp(y - top, 0, side - 1);
        return values[static_cast<size_t>(row) * side + column];
    }
};

double sampleBilinear(const Patch& patch, double x, double y)
{
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const double fx = x - x0;
    const double fy = y - y0;
    return (1.0 - fy) * ((1.0 - fx) * patch.at(x0, y0) + fx * patch.at(x0 + 1, y0))
        + fy * ((1.0 - fx) * patch.at(x0, y0 + 1) + fx * patch.at(x0 + 1, y0 + 1));
}

// Reading between pixels averages up to four of them, so the values are quieter
// than the pixels of the frame that is searched. This is by how much.
double noiseLostBetweenPixels(const QPointF& place)
{
    const auto kept = [](double at) {
        const double f = at - std::floor(at);
        return (1.0 - f) * (1.0 - f) + f * f;
    };
    return 1.0 / std::sqrt(kept(place.x()) * kept(place.y()));
}

double sampleGridBilinear(const std::vector<double>& grid, int side, double gx, double gy)
{
    const int x0 = std::clamp(static_cast<int>(std::floor(gx)), 0, side - 1);
    const int y0 = std::clamp(static_cast<int>(std::floor(gy)), 0, side - 1);
    const int x1 = std::min(x0 + 1, side - 1);
    const int y1 = std::min(y0 + 1, side - 1);
    const double fx = std::clamp(gx - x0, 0.0, 1.0);
    const double fy = std::clamp(gy - y0, 0.0, 1.0);
    const double v00 = grid[static_cast<size_t>(y0) * side + x0];
    const double v10 = grid[static_cast<size_t>(y0) * side + x1];
    const double v01 = grid[static_cast<size_t>(y1) * side + x0];
    const double v11 = grid[static_cast<size_t>(y1) * side + x1];
    return (1.0 - fy) * ((1.0 - fx) * v00 + fx * v10)
        + fy * ((1.0 - fx) * v01 + fx * v11);
}

double medianOf(std::vector<double>& v)
{
    if (v.empty()) return 0.0;
    const size_t mid = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<ptrdiff_t>(mid), v.end());
    double m = v[mid];
    if (v.size() % 2 == 0)
    {
        const double low = *std::max_element(v.begin(), v.begin() + static_cast<ptrdiff_t>(mid));
        m = 0.5 * (low + m);
    }
    return m;
}

// Whether the place was seen during the whole search time. Some cameras drop
// single frames, which is reported as such; a longer hole can hide a flash.
bool coversSearch(const std::vector<Clock::time_point>& seen, Clock::time_point from, Clock::time_point to)
{
    if (seen.size() < 2) return false;
    std::vector<double> gaps;
    for (size_t i = 1; i < seen.size(); ++i) gaps.push_back(secondsBetween(seen[i - 1], seen[i]));
    const double allowed = std::max(kLongestGapSeconds, 3.0 * medianOf(gaps));
    Clock::time_point covered = from;
    for (const auto time : seen)
    {
        if (time < from) continue;
        if (secondsBetween(covered, std::min(time, to)) > allowed) return false;
        if (time >= to) return true;
        covered = time;
    }
    return secondsBetween(covered, to) <= allowed;
}

// The raw frames around the flash. When they do not all fit in the memory, the
// clip is shorter. Empty when the frame of the flash itself cannot be read.
std::vector<FramePtr> loadClip(const CollabKeptFrames& kept, size_t peak)
{
    std::deque<FramePtr> frames;
    size_t bytes = 0;
    const auto load = [&](size_t index) -> FramePtr {
        if (secondsBetween(kept.frames[peak].collabUtc, kept.frames[index].collabUtc) > kClipSeconds
            || secondsBetween(kept.frames[index].collabUtc, kept.frames[peak].collabUtc) > kClipSeconds) return {};
        try
        {
            FramePtr frame = kept.load(index);
            if (!frame || (bytes + frame->data.capacity() > kept.clipByteLimit && !frames.empty())) return {};
            bytes += frame->data.capacity();
            return frame;
        }
        catch (const std::bad_alloc&) { return {}; }
        catch (const MemoryLimitError&) { return {}; }
    };
    if (FramePtr frame = load(peak)) frames.push_back(std::move(frame));
    bool before = !frames.empty();
    bool after = before;
    for (size_t step = 1; before || after; ++step)
    {
        FramePtr frame = after && peak + step < kept.frames.size() ? load(peak + step) : nullptr;
        after = frame != nullptr;
        if (frame) frames.push_back(std::move(frame));
        frame = before && step <= peak ? load(peak - step) : nullptr;
        before = frame != nullptr;
        if (frame) frames.push_front(std::move(frame));
    }
    return {frames.begin(), frames.end()};
}

} // namespace

CollabRecoveryOutcome evaluateCollabRecovery(
    const CollabRecoveryRequest& req, const CollabKeptFrames& kept)
{
    CollabRecoveryOutcome out;
    out.checkId = req.checkId;
    out.eventId = req.eventId;
    out.exposureMs = kept.stream.liveExposureSeconds * 1000.0;
    out.apertureMm = req.apertureMm;
    out.sourceLabel = kept.sourceLabel;

    const auto unable = [&out](const QString& reason) {
        out.result = QStringLiteral("unable_to_check");
        out.reason = reason;
        return out;
    };
    if (!kept.ok || !kept.lockedSolve.view.valid)
        return unable(!kept.failReason.isEmpty() ? kept.failReason : QStringLiteral("frames_or_solve_unavailable"));

    const bool bothCalibrated = (req.senderTimeBasis != QStringLiteral("host_arrival_estimated")
        && req.localTimeBasis != QStringLiteral("host_arrival_estimated"));
    const double halfWinSec = bothCalibrated
        ? std::min(std::clamp(req.configuredHalfWinSec, 0.25, 2.0), 0.25)
        : std::clamp(req.configuredHalfWinSec, 0.5, 2.0);

    const LunarView& view = kept.lockedSolve.view;
    const double baseDx = kept.lockedSolve.baseSensorDx;
    const double baseDy = kept.lockedSolve.baseSensorDy;
    // Both positions can be wrong: the partner's, and ours.
    const double searchRadiusKm = std::clamp(req.positionErrorKm + lunarPositionErrorKm(view), 6.0, 35.0);
    const double kmPerPx = std::max(0.2, view.scaleKmPerPx);
    const int rPx = std::clamp(static_cast<int>(std::ceil(searchRadiusKm / kmPerPx)), 4, 20);
    const int roiR = rPx + kFlashSpotRadius + 2;
    const int gridSide = 2 * roiR + 1;

    std::vector<size_t> targetIdx;
    std::vector<size_t> controlIdx;
    std::vector<std::optional<QPointF>> proj(kept.frames.size());
    std::vector<Clock::time_point> seen; // When the place was in the image.
    // The quiet frames come from this long before and after the flash. Later
    // ones in the same copy can have another flash.
    const double spanSec = std::clamp(req.configuredHalfWinSec, 0.5, 2.0) + req.controlSpanSec;
    int droppedInTarget = 0;
    bool testFlashInTarget = false;
    std::optional<uint64_t> prevTargetFrameIdx;
    std::optional<uint64_t> cameraDropsBefore; // The camera counts from the start of the stream.
    uint64_t cameraDrops = 0;

    for (size_t i = 0; i < kept.frames.size(); ++i)
    {
        const auto& m = kept.frames[i];
        const double dtSec = secondsBetween(req.captureUtc, m.collabUtc);
        if (std::abs(dtSec) > spanSec) continue;
        const double ddx = m.cumDx - baseDx;
        const double ddy = m.cumDy - baseDy;
        const auto pt = view.project(req.longitudeDeg, req.latitudeDeg, ddx, ddy);
        if (!pt) continue;
        const int margin = kFlashSpotRadius + 2;
        if (pt->x() < margin || pt->x() >= m.info.width - margin
            || pt->y() < margin || pt->y() >= m.info.height - margin)
        {
            continue;
        }
        proj[i] = pt;
        seen.push_back(m.collabUtc);

        const bool inTarget = std::abs(dtSec) <= halfWinSec;
        const bool testFlash = hasTestFlash(m.info); // Never evidence, for or against.
        if (inTarget)
        {
            testFlashInTarget |= testFlash;
            if (!testFlash) targetIdx.push_back(i);
            if (prevTargetFrameIdx && m.info.frameIndex > *prevTargetFrameIdx + 1)
                droppedInTarget += static_cast<int>(m.info.frameIndex - *prevTargetFrameIdx - 1);
            prevTargetFrameIdx = m.info.frameIndex;
            if (const auto drops = m.info.sourceDroppedFrames)
            {
                if (!cameraDropsBefore) cameraDropsBefore = drops;
                cameraDrops = std::max(cameraDrops, *drops - std::min(*drops, *cameraDropsBefore));
            }
        }
        else if (!testFlash)
        {
            controlIdx.push_back(i);
        }
    }

    if (targetIdx.size() < 2 || controlIdx.size() < 4)
    {
        // Determine whether this was off-disk / out-of-FOV vs missing frames.
        const auto refPt = view.project(req.longitudeDeg, req.latitudeDeg, 0.0, 0.0);
        const FrameInfo& f0 = kept.frames.front().info;
        const int margin = kFlashSpotRadius + 2;
        if (!refPt || refPt->x() < margin || refPt->x() >= f0.width - margin
            || refPt->y() < margin || refPt->y() >= f0.height - margin)
        {
            return unable(QStringLiteral("outside_fov"));
        }
        return unable(testFlashInTarget ? QStringLiteral("test_flash_in_window") : QStringLiteral("insufficient_frames"));
    }

    // Only the square around the place is kept of every frame.
    std::vector<Patch> patches(kept.frames.size());
    for (const auto* indices : {&targetIdx, &controlIdx})
        for (size_t i : *indices)
        {
            const FramePtr frame = kept.load(i);
            if (!frame) return unable(QStringLiteral("temporary_copy_unreadable"));
            patches[i] = Patch(*frame, static_cast<int>(std::lround(proj[i]->x())), static_cast<int>(std::lround(proj[i]->y())), roiR + 2);
        }

    out.checkedStartUtc = isoUtc(kept.frames[targetIdx.front()].collabUtc);
    out.checkedEndUtc = isoUtc(kept.frames[targetIdx.back()].collabUtc);
    out.searchRadiusKm = rPx * kmPerPx; // After the limits in pixels.
    out.validFrames = static_cast<int>(targetIdx.size());
    // Some cameras also leave a gap in the frame numbers for the same drops.
    out.droppedFramesInWindow = std::max(droppedInTarget, static_cast<int>(cameraDrops));

    // Build lunar-aligned background median & robust MAD sigma map from control frames ONLY.
    const size_t gridCount = static_cast<size_t>(gridSide) * gridSide;
    std::vector<double> bgGrid(gridCount, 0.0);
    std::vector<double> sigmaGrid(gridCount, 1.0);
    std::vector<double> samples;
    samples.reserve(controlIdx.size());
    std::vector<double> noiseLost;
    for (size_t ci : controlIdx) noiseLost.push_back(noiseLostBetweenPixels(*proj[ci]));
    std::vector<double> allMads;
    allMads.reserve(gridCount);

    for (int gy = 0; gy < gridSide; ++gy)
    {
        const double ly = static_cast<double>(gy - roiR);
        for (int gx = 0; gx < gridSide; ++gx)
        {
            const double lx = static_cast<double>(gx - roiR);
            samples.clear();
            for (size_t ci : controlIdx)
            {
                const QPointF& p = *proj[ci];
                samples.push_back(sampleBilinear(patches[ci], p.x() + lx, p.y() + ly));
            }
            std::vector<double> sorted = samples;
            const double med = medianOf(sorted);
            for (size_t i = 0; i < samples.size(); ++i) samples[i] = std::abs(samples[i] - med) * noiseLost[i];
            const double madSigma = 1.4826 * medianOf(samples);
            const size_t k = static_cast<size_t>(gy) * gridSide + gx;
            bgGrid[k] = med;
            sigmaGrid[k] = madSigma;
            if (madSigma > 0.0) allMads.push_back(madSigma);
        }
    }
    const double noiseFloor = std::max(0.5, allMads.empty() ? 1.0 : 0.75 * medianOf(allMads));
    for (double& s : sigmaGrid) s = std::max(s, noiseFloor);

    struct FramePeak
    {
        double score{0.0};
        int sensorX{0};
        int sensorY{0};
        int width{2};
    };

    auto scoreFrame = [&](size_t frameIdx) -> FramePeak {
        FramePeak best;
        const FrameInfo& f = kept.frames[frameIdx].info;
        const Patch& patch = patches[frameIdx];
        const QPointF& p = *proj[frameIdx];
        const int cx0 = static_cast<int>(std::lround(p.x()));
        const int cy0 = static_cast<int>(std::lround(p.y()));

        std::array<double, kFlashSpotCount> data{};
        std::array<double, kFlashSpotCount> bg{};
        std::array<double, kFlashSpotCount> wt{};

        for (int dy = -rPx; dy <= rPx; ++dy)
        {
            const int ny = cy0 + dy;
            if (ny - kFlashSpotRadius < 0 || ny + kFlashSpotRadius >= f.height) continue;
            for (int dx = -rPx; dx <= rPx; ++dx)
            {
                if (dx * dx + dy * dy > rPx * rPx) continue;
                const int nx = cx0 + dx;
                if (nx - kFlashSpotRadius < 0 || nx + kFlashSpotRadius >= f.width) continue;

                // Quick pre-screen at center pixel before populating full 9x9 stencil.
                const double cgx = (nx - p.x()) + roiR;
                const double cgy = (ny - p.y()) + roiR;
                const double cBg = sampleGridBilinear(bgGrid, gridSide, cgx, cgy);
                const double cSig = std::max(noiseFloor, sampleGridBilinear(sigmaGrid, gridSide, cgx, cgy));
                if ((patch.at(nx, ny) - cBg) / cSig < kBrightPixelSigma) continue;

                for (int sy = -kFlashSpotRadius; sy <= kFlashSpotRadius; ++sy)
                {
                    for (int sx = -kFlashSpotRadius; sx <= kFlashSpotRadius; ++sx)
                    {
                        const size_t idx = static_cast<size_t>(sy + kFlashSpotRadius) * kFlashSpotSide
                            + (sx + kFlashSpotRadius);
                        const double gx = (nx + sx - p.x()) + roiR;
                        const double gy = (ny + sy - p.y()) + roiR;
                        const double bVal = sampleGridBilinear(bgGrid, gridSide, gx, gy);
                        const double sVal = std::max(noiseFloor, sampleGridBilinear(sigmaGrid, gridSide, gx, gy));
                        bg[idx] = bVal;
                        data[idx] = patch.at(nx + sx, ny + sy) - bVal;
                        wt[idx] = 1.0 / sVal;
                    }
                }
                const FlashFit fit = fitFlashSpot(data, bg, wt, kFlashSpotNoise);
                if (fit.score > best.score)
                {
                    best.score = fit.score;
                    best.sensorX = nx;
                    best.sensorY = ny;
                    best.width = fit.width;
                }
            }
        }
        return best;
    };

    // Guard 2: trials-corrected significance floor (target false-alarm rate alpha = 0.005).
    const double spatialTrials = std::max(1.0, (static_cast<double>(rPx) * rPx) / 2.25);
    out.trialsTested = std::max(1, static_cast<int>(std::lround(spatialTrials * static_cast<double>(targetIdx.size()))));
    const double alphaPerTrial = 0.005 / static_cast<double>(out.trialsTested);
    out.limitSigma = std::clamp(invNormCdf(1.0 - alphaPerTrial), 3.5, 5.2);

    // Guard 3: empirical off-time control windows scored identically.
    double controlMax = 0.0;
    for (size_t ci : controlIdx)
        controlMax = std::max(controlMax, scoreFrame(ci).score);
    out.controlMaxSigma = controlMax;

    double bestScore = 0.0;
    size_t bestFrameIdx = targetIdx.front();
    int bestX = 0;
    int bestY = 0;
    for (size_t ti : targetIdx)
    {
        const FramePeak pk = scoreFrame(ti);
        if (pk.score > bestScore)
        {
            bestScore = pk.score;
            bestFrameIdx = ti;
            bestX = pk.sensorX;
            bestY = pk.sensorY;
        }
    }
    out.peakSigma = bestScore;

    // A hot pixel stays on the sensor while the Moon moves. Only frames that
    // have moved away from the flash can tell: in the others a small bright
    // feature of the Moon is still on the same pixel.
    const auto isHotPixel = [&] {
        int moved = 0;
        int bright = 0;
        std::vector<double> ring;
        const CollabFrameMeta& flash = kept.frames[bestFrameIdx];
        for (size_t ci : controlIdx)
        {
            const CollabFrameMeta& m = kept.frames[ci];
            if (std::hypot(m.cumDx - flash.cumDx, m.cumDy - flash.cumDy) < kMovedPixels) continue;
            const FramePtr frame = kept.load(ci);
            if (!frame) continue;
            ring.clear();
            for (int ry = -2; ry <= 2; ++ry)
                for (int rx = -2; rx <= 2; ++rx)
                    if (std::abs(rx) > 1 || std::abs(ry) > 1) ring.push_back(frameIntensity(*frame, bestX + rx, bestY + ry));
            const double median = medianOf(ring);
            for (double& value : ring) value = std::abs(value - median);
            const double sigma = std::max(noiseFloor, 1.4826 * medianOf(ring));
            ++moved;
            if ((frameIntensity(*frame, bestX, bestY) - median) / sigma >= 3.0) ++bright;
        }
        return moved >= 4 && bright * 2 >= moved;
    };

    // Good enough to keep: it passes the limit and is stronger than anything
    // in the quiet frames. Clearly stronger makes it a supporting signal.
    bool possible = bestScore >= out.limitSigma && bestScore > controlMax;
    const bool hotPixel = possible && isHotPixel();
    possible = possible && !hotPixel;
    if (controlMax >= out.limitSigma)
    {
        out.result = QStringLiteral("inconclusive");
        out.reason = QStringLiteral("elevated_control_noise");
    }
    else if (possible && bestScore >= kClearlyStronger * controlMax) out.result = QStringLiteral("supporting_signal");
    else if (possible)
    {
        out.result = QStringLiteral("inconclusive");
        out.reason = QStringLiteral("possible_flash");
    }
    else if (testFlashInTarget)
    {
        // The flash could be on a frame that was left out for its test flash.
        out.result = QStringLiteral("inconclusive");
        out.reason = QStringLiteral("test_flash_in_window");
    }
    else if (!coversSearch(seen, req.captureUtc - fromSeconds(halfWinSec), req.captureUtc + fromSeconds(halfWinSec)))
        return unable(QStringLiteral("frames_missing_in_window"));
    else
    {
        out.result = QStringLiteral("checked_negative");
        if (hotPixel) out.reason = QStringLiteral("fixed_sensor_pixel_rejected");
    }
    if (!possible) return out;

    // Unmodified raw frames around the flash, for events/.
    const auto& peakMeta = kept.frames[bestFrameIdx];
    const bool supporting = out.result == QStringLiteral("supporting_signal");
    if (supporting) out.peakUtc = isoUtc(peakMeta.collabUtc);
    if (const auto found = !supporting ? std::nullopt : view.unproject(bestX, bestY, peakMeta.cumDx - baseDx, peakMeta.cumDy - baseDy))
        out.offsetKm = lunarSurfaceDistanceKm(req.longitudeDeg, req.latitudeDeg, found->lonDeg, found->latDeg);

    EventClip clip;
    clip.captureSettings.target = Target::Moon;
    clip.stream = kept.stream;
    clip.site = kept.site;
    clip.clockRecord = req.clockRecord.toStdString();
    clip.endReason = "collab recovery";
    clip.collabOrigin = QStringLiteral("recovery event_id=%1 station=%2 result=%3")
        .arg(req.eventId, req.senderStationId, out.result).toStdString();
    clip.collabEventId = req.eventId.toStdString();

    clip.frames = loadClip(kept, bestFrameIdx);
    out.clipWanted = true;
    if (clip.frames.empty()) return out;
    for (const auto& frame : clip.frames)
    {
        clip.payloadBytes += frame->data.capacity();
        if (frame->frameIndex < peakMeta.info.frameIndex) ++clip.framesBefore;
        else if (frame->frameIndex > peakMeta.info.frameIndex) ++clip.framesAfter;
    }

    // How bright the spot is, against the median and noise of the quiet frames.
    double peakAdu = 0.0;
    int brightPixels = 0;
    for (int dy = -kFlashSpotRadius; dy <= kFlashSpotRadius; ++dy)
    {
        for (int dx = -kFlashSpotRadius; dx <= kFlashSpotRadius; ++dx)
        {
            const QPointF& p = *proj[bestFrameIdx];
            const double gx = (bestX + dx - p.x()) + roiR;
            const double gy = (bestY + dy - p.y()) + roiR;
            const double excess = patches[bestFrameIdx].at(bestX + dx, bestY + dy) - sampleGridBilinear(bgGrid, gridSide, gx, gy);
            peakAdu = std::max(peakAdu, excess);
            if (excess >= kBrightPixelSigma * sampleGridBilinear(sigmaGrid, gridSide, gx, gy)) ++brightPixels;
        }
    }

    ClipTrigger trig;
    trig.kind = TriggerKind::Automatic;
    trig.change = ChangeKind::Rise;
    trig.onsetFrameIndex = peakMeta.info.frameIndex;
    trig.triggerFrameIndex = peakMeta.info.frameIndex;
    trig.triggerTime = peakMeta.info.timestamp;
    trig.timestampKnown = peakMeta.info.timestampKnown;
    trig.fallbackTiming = peakMeta.info.fallbackTiming;
    trig.intervalTime = peakMeta.info.intervalTime();
    trig.peakAdu = peakAdu;
    trig.brightPixelCount = std::max(1, brightPixels);
    trig.peakSigma = bestScore;
    trig.noiseFloor = noiseFloor;
    trig.peakX = bestX;
    trig.peakY = bestY;
    trig.boxX = std::max(0, bestX - kFlashSpotRadius);
    trig.boxY = std::max(0, bestY - kFlashSpotRadius);
    trig.boxWidth = kFlashSpotSide;
    trig.boxHeight = kFlashSpotSide;
    trig.stabilizationState = peakMeta.stabState;
    trig.sensorDx = static_cast<int>(std::lround(peakMeta.cumDx));
    trig.sensorDy = static_cast<int>(std::lround(peakMeta.cumDy));
    trig.stabilizationDx = peakMeta.cumDx - trig.sensorDx;
    trig.stabilizationDy = peakMeta.cumDy - trig.sensorDy;
    trig.settings.sigma = out.limitSigma;
    clip.triggers.push_back(std::move(trig));

    out.promotedClip = std::move(clip);
    out.promotedLockedSolve = kept.lockedSolve;
    return out;
}

CollabRecoveryChecker::CollabRecoveryChecker(AcquireFn acquire, FinishedFn finished)
    : acquire_(std::move(acquire))
    , finished_(std::move(finished))
    , worker_([this](std::stop_token stop) { workerLoop(stop); })
{
}

CollabRecoveryChecker::~CollabRecoveryChecker()
{
    shutdown();
}

void CollabRecoveryChecker::enqueue(CollabRecoveryRequest req)
{
    {
        std::lock_guard lock(mutex_);
        if (stopping_) return;
        queue_.push_back(std::move(req));
    }
    cv_.notify_one();
}

void CollabRecoveryChecker::shutdown()
{
    {
        std::lock_guard lock(mutex_);
        if (stopping_) return;
        stopping_ = true;
        queue_.clear();
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void CollabRecoveryChecker::workerLoop(std::stop_token stop)
{
    while (true)
    {
        CollabRecoveryRequest req;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [&] { return !queue_.empty() || stopping_ || stop.stop_requested(); });
            if (stopping_ || stop.stop_requested()) break;
            req = std::move(queue_.front());
            queue_.pop_front();
        }
        CollabRecoveryOutcome outcome;
        const auto failed = [&](const QString& reason) {
            outcome = {};
            outcome.checkId = req.checkId;
            outcome.eventId = req.eventId;
            outcome.apertureMm = req.apertureMm;
            outcome.result = QStringLiteral("unable_to_check");
            outcome.reason = reason;
        };
        // No memory or no file is never a flash that was not seen.
        try { outcome = evaluateCollabRecovery(req, acquire_(req)); }
        catch (const MemoryLimitError&) { failed(QStringLiteral("not_enough_memory")); }
        catch (const std::bad_alloc&) { failed(QStringLiteral("not_enough_memory")); }
        catch (const std::exception&) { failed(QStringLiteral("check_failed")); }
        if (finished_) finished_(outcome);
    }
}
