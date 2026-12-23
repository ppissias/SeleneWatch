#include "recording/collab_recovery_checker.h"

#include "core/frame_intensity.h"
#include "detection/flash_spot_fit.h"
#include "display/lunar_atlas.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace {

// A pixel this far above the noise is worth fitting a spot to.
constexpr double kBrightPixelSigma = 2.5;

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

double sampleBilinear(const Frame& f, double x, double y)
{
    const int x0 = std::clamp(static_cast<int>(std::floor(x)), 0, f.width - 1);
    const int y0 = std::clamp(static_cast<int>(std::floor(y)), 0, f.height - 1);
    const int x1 = std::min(x0 + 1, f.width - 1);
    const int y1 = std::min(y0 + 1, f.height - 1);
    const double fx = std::clamp(x - x0, 0.0, 1.0);
    const double fy = std::clamp(y - y0, 0.0, 1.0);
    const double v00 = frameIntensity(f, x0, y0);
    const double v10 = frameIntensity(f, x1, y0);
    const double v01 = frameIntensity(f, x0, y1);
    const double v11 = frameIntensity(f, x1, y1);
    return (1.0 - fy) * ((1.0 - fx) * v00 + fx * v10)
        + fy * ((1.0 - fx) * v01 + fx * v11);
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

} // namespace

CollabRecoveryOutcome evaluateCollabRecovery(
    const CollabRecoveryRequest& req, const CollabAcquiredFrames& acquired)
{
    CollabRecoveryOutcome out;
    out.checkId = req.checkId;
    out.eventId = req.eventId;
    out.exposureMs = acquired.stream.liveExposureSeconds * 1000.0;
    out.apertureMm = req.apertureMm;
    out.sourceLabel = acquired.sourceLabel;

    if (!acquired.ok || acquired.frames.size() < 6 || !acquired.lockedSolve.view.valid)
    {
        out.result = QStringLiteral("unable_to_check");
        out.reason = !acquired.failReason.isEmpty()
            ? acquired.failReason : QStringLiteral("frames_or_solve_unavailable");
        return out;
    }

    const bool bothCalibrated = (req.senderTimeBasis != QStringLiteral("host_arrival_estimated")
        && req.localTimeBasis != QStringLiteral("host_arrival_estimated"));
    const double halfWinSec = bothCalibrated
        ? std::min(std::clamp(req.configuredHalfWinSec, 0.25, 2.0), 0.25)
        : std::clamp(req.configuredHalfWinSec, 0.5, 2.0);

    const LunarView& view = acquired.lockedSolve.view;
    const double baseDx = acquired.lockedSolve.baseSensorDx;
    const double baseDy = acquired.lockedSolve.baseSensorDy;
    const double searchRadiusKm = std::clamp(req.positionErrorKm + 4.0, 6.0, 35.0);
    const double kmPerPx = std::max(0.2, view.scaleKmPerPx);
    const int rPx = std::clamp(static_cast<int>(std::ceil(searchRadiusKm / kmPerPx)), 4, 20);
    const int roiR = rPx + kFlashSpotRadius + 2;
    const int gridSide = 2 * roiR + 1;

    std::vector<size_t> targetIdx;
    std::vector<size_t> controlIdx;
    std::vector<std::optional<QPointF>> proj(acquired.frames.size());
    double minDx = std::numeric_limits<double>::max();
    double maxDx = -std::numeric_limits<double>::max();
    double minDy = std::numeric_limits<double>::max();
    double maxDy = -std::numeric_limits<double>::max();
    int droppedInTarget = 0;
    bool testFlashInTarget = false;
    std::optional<uint64_t> prevTargetFrameIdx;
    std::optional<uint64_t> cameraDropsBefore; // The camera counts from the start of the stream.
    uint64_t cameraDrops = 0;

    for (size_t i = 0; i < acquired.frames.size(); ++i)
    {
        const auto& m = acquired.frames[i];
        if (!m.frame || m.frame->width <= 0 || m.frame->height <= 0) continue;
        if (m.frame->bayer != BayerPattern::None)
        {
            out.result = QStringLiteral("unable_to_check");
            out.reason = QStringLiteral("raw_bayer_unsupported");
            return out;
        }
        const double ddx = m.cumDx - baseDx;
        const double ddy = m.cumDy - baseDy;
        const auto pt = view.project(req.longitudeDeg, req.latitudeDeg, ddx, ddy);
        if (!pt) continue;
        const int margin = kFlashSpotRadius + 2;
        if (pt->x() < margin || pt->x() >= m.frame->width - margin
            || pt->y() < margin || pt->y() >= m.frame->height - margin)
        {
            continue;
        }
        proj[i] = pt;
        minDx = std::min(minDx, m.cumDx);
        maxDx = std::max(maxDx, m.cumDx);
        minDy = std::min(minDy, m.cumDy);
        maxDy = std::max(maxDy, m.cumDy);

        const double dtSec = std::chrono::duration<double>(m.collabUtc - req.captureUtc).count();
        const bool inTarget = std::abs(dtSec) <= halfWinSec;
        const bool testFlash = hasTestFlash(*m.frame); // Never evidence, for or against.
        if (inTarget)
        {
            testFlashInTarget |= testFlash;
            if (!testFlash) targetIdx.push_back(i);
            if (prevTargetFrameIdx && m.frame->frameIndex > *prevTargetFrameIdx + 1)
                droppedInTarget += static_cast<int>(m.frame->frameIndex - *prevTargetFrameIdx - 1);
            prevTargetFrameIdx = m.frame->frameIndex;
            if (const auto drops = m.frame->sourceDroppedFrames)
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
        const auto& f0 = acquired.frames.front().frame;
        const int margin = kFlashSpotRadius + 2;
        if (!refPt || !f0 || refPt->x() < margin || refPt->x() >= f0->width - margin
            || refPt->y() < margin || refPt->y() >= f0->height - margin)
        {
            out.result = QStringLiteral("unable_to_check");
            out.reason = QStringLiteral("outside_fov");
            return out;
        }
        out.result = QStringLiteral("unable_to_check");
        out.reason = testFlashInTarget ? QStringLiteral("test_flash_in_window") : QStringLiteral("insufficient_frames");
        return out;
    }

    out.checkedStartUtc = isoUtc(acquired.frames[targetIdx.front()].collabUtc);
    out.checkedEndUtc = isoUtc(acquired.frames[targetIdx.back()].collabUtc);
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
                const Frame& f = *acquired.frames[ci].frame;
                const QPointF& p = *proj[ci];
                samples.push_back(sampleBilinear(f, p.x() + lx, p.y() + ly));
            }
            const double med = medianOf(samples);
            for (double& s : samples) s = std::abs(s - med);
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
        const Frame& f = *acquired.frames[frameIdx].frame;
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
                if ((frameIntensity(f, nx, ny) - cBg) / cSig < kBrightPixelSigma) continue;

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
                        data[idx] = frameIntensity(f, nx + sx, ny + sy) - bVal;
                        wt[idx] = 1.0 / sVal;
                    }
                }
                const FlashFit fit = fitFlashSpot(data, bg, wt);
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

    if (controlMax >= out.limitSigma)
    {
        out.result = QStringLiteral("inconclusive");
        out.reason = QStringLiteral("elevated_control_noise");
        return out;
    }

    if (bestScore < out.limitSigma || bestScore < 1.3 * std::max(1.5, controlMax))
    {
        // The flash could be on a frame that was left out for its test flash.
        out.result = testFlashInTarget ? QStringLiteral("inconclusive") : QStringLiteral("checked_negative");
        if (testFlashInTarget) out.reason = QStringLiteral("test_flash_in_window");
        return out;
    }

    // Guard 4: fixed-sensor-pixel drift rejection (when cumulative drift >= 2 px).
    const double driftPx = std::hypot(maxDx - minDx, maxDy - minDy);
    if (driftPx >= 2.0)
    {
        int hotHits = 0;
        int checkedCtrl = 0;
        std::vector<double> ringVals;
        ringVals.reserve(16);
        for (size_t ci : controlIdx)
        {
            const Frame& f = *acquired.frames[ci].frame;
            if (bestX < 2 || bestX >= f.width - 2 || bestY < 2 || bestY >= f.height - 2) continue;
            ringVals.clear();
            for (int ry = -2; ry <= 2; ++ry)
            {
                for (int rx = -2; rx <= 2; ++rx)
                {
                    if (std::abs(rx) <= 1 && std::abs(ry) <= 1) continue;
                    ringVals.push_back(frameIntensity(f, bestX + rx, bestY + ry));
                }
            }
            const double rMed = medianOf(ringVals);
            for (double& rv : ringVals) rv = std::abs(rv - rMed);
            const double rSig = std::max(noiseFloor, 1.4826 * medianOf(ringVals));
            ++checkedCtrl;
            if ((frameIntensity(f, bestX, bestY) - rMed) / rSig >= 3.0)
                ++hotHits;
        }
        if (checkedCtrl >= 4 && hotHits * 2 >= checkedCtrl)
        {
            out.result = QStringLiteral("checked_negative");
            out.reason = QStringLiteral("fixed_sensor_pixel_rejected");
            return out;
        }
    }

    // Passed all 4 guards: promote unmodified raw frames around peak into events/.
    const auto& peakMeta = acquired.frames[bestFrameIdx];
    out.result = QStringLiteral("supporting_signal");
    out.peakUtc = isoUtc(peakMeta.collabUtc);
    if (const auto found = view.unproject(bestX, bestY, peakMeta.cumDx - baseDx, peakMeta.cumDy - baseDy))
        out.offsetKm = lunarSurfaceDistanceKm(req.longitudeDeg, req.latitudeDeg, found->lonDeg, found->latDeg);

    EventClip clip;
    clip.captureSettings.target = Target::Moon;
    clip.stream = acquired.stream;
    clip.site = acquired.site;
    clip.clockRecord = req.clockRecord.toStdString();
    clip.endReason = "collab recovery";
    clip.collabOrigin = QStringLiteral("recovery event_id=%1 station=%2")
        .arg(req.eventId, req.senderStationId).toStdString();
    clip.collabEventId = req.eventId.toStdString();

    const auto winStart = peakMeta.collabUtc - std::chrono::seconds(2);
    const auto winEnd = peakMeta.collabUtc + std::chrono::seconds(2);
    for (const auto& m : acquired.frames)
    {
        if (!m.frame) continue;
        if (m.collabUtc >= winStart && m.collabUtc <= winEnd)
            clip.frames.push_back(m.frame);
    }
    if (clip.frames.empty())
    {
        for (const auto& m : acquired.frames)
            if (m.frame) clip.frames.push_back(m.frame);
    }
    for (const auto& frame : clip.frames)
    {
        clip.payloadBytes += frame->data.capacity();
        if (frame->frameIndex < peakMeta.frame->frameIndex) ++clip.framesBefore;
        else if (frame->frameIndex > peakMeta.frame->frameIndex) ++clip.framesAfter;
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
            const double excess = frameIntensity(*peakMeta.frame, bestX + dx, bestY + dy) - sampleGridBilinear(bgGrid, gridSide, gx, gy);
            peakAdu = std::max(peakAdu, excess);
            if (excess >= kBrightPixelSigma * sampleGridBilinear(sigmaGrid, gridSide, gx, gy)) ++brightPixels;
        }
    }

    ClipTrigger trig;
    trig.kind = TriggerKind::Automatic;
    trig.change = ChangeKind::Rise;
    trig.onsetFrameIndex = peakMeta.frame->frameIndex;
    trig.triggerFrameIndex = peakMeta.frame->frameIndex;
    trig.triggerTime = peakMeta.frame->timestamp;
    trig.timestampKnown = peakMeta.frame->timestampKnown;
    trig.fallbackTiming = peakMeta.frame->fallbackTiming;
    trig.intervalTime = peakMeta.frame->intervalTime();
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
    out.promotedLockedSolve = acquired.lockedSolve;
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
        CollabAcquiredFrames acquired;
        if (acquire_) acquired = acquire_(req);
        CollabRecoveryOutcome outcome = evaluateCollabRecovery(req, acquired);
        if (finished_) finished_(outcome);
    }
}
