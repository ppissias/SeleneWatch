#include "core/frame_intensity.h"
#include "recording/flash_photometry.h"
#include "recording/flash_neighbours.h"
#include "recording/flash_light_curve.h"

#include "display/local_lunar_solver.h"
#include "display/lunar_atlas.h"
#include "display/preview_image.h"
#include "recording/metadata_text.h"
#include "recording/nightly_report_style.h"
#include "recording/ser_writer.h"
#include "selenewatch_version.h"

#include <QtCore/QBuffer>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>
#include <QtCore/QUuid>
#include <QtGui/QPainter>
#include <algorithm>
#include <cmath>
#include <exception>
#include <map>
#include <vector>

namespace
{
// Aperture sum, ceiling flags, and annulus samples for one native channel.
struct Aperture
{
    double sum{};
    int pixels{};
    bool apertureCeiling{};
    bool annulusCeiling{};
    std::vector<int> skySamples;
};

// Sigma-clipped annulus mean and sample variance so hot pixels or a bright
// crater rim do not bias the background or inflate its noise estimate.
struct BackgroundEstimate
{
    double mean{};
    double variance{};
    int usedPixels{};
};

double sortedMedian(const std::vector<int>& sorted)
{
    const size_t n = sorted.size();
    return (n % 2 == 1) ? double(sorted[n / 2]) : 0.5 * (sorted[n / 2 - 1] + sorted[n / 2]);
}

BackgroundEstimate robustBackground(std::vector<int>& samples, int ceiling)
{
    const size_t n = samples.size();
    const size_t minKeep = std::max<size_t>(2, (n + 1) / 2);
    std::sort(samples.begin(), samples.end());
    const double med = sortedMedian(samples);

    std::vector<int> absDev;
    absDev.reserve(n);
    for (int v : samples)
        absDev.push_back(static_cast<int>(std::llround(std::abs(v - med))));
    std::sort(absDev.begin(), absDev.end());
    const double mad = sortedMedian(absDev);

    std::vector<int> kept;
    kept.reserve(n);
    if (mad > 0.0)
    {
        const double cutoff = 3.5 * 1.4826 * mad;
        for (int v : samples)
            if (std::abs(v - med) <= cutoff)
                kept.push_back(v);
        if (kept.size() < minKeep)
            kept = samples;
    }
    else
    {
        for (int v : samples)
            if (v < ceiling)
                kept.push_back(v);
        if (kept.size() < minKeep)
            kept = samples;
        for (int iter = 0; iter < 3; ++iter)
        {
            double sum = 0.0;
            for (int v : kept) sum += v;
            const double mean = sum / kept.size();
            double sq = 0.0;
            for (int v : kept) { const double d = v - mean; sq += d * d; }
            const double sigma = std::sqrt(sq / (kept.size() - 1));
            if (sigma <= 0.0) break;
            std::vector<int> next;
            next.reserve(kept.size());
            for (int v : kept)
                if (std::abs(v - mean) <= 3.0 * sigma)
                    next.push_back(v);
            if (next.size() == kept.size() || next.size() < minKeep) break;
            kept = std::move(next);
        }
    }

    double sum = 0.0;
    for (int v : kept) sum += v;
    const double mean = sum / kept.size();
    double sq = 0.0;
    for (int v : kept) { const double d = v - mean; sq += d * d; }
    return {mean, sq / (kept.size() - 1), static_cast<int>(kept.size())};
}

QJsonArray measure(const Frame& f, int cx, int cy, int radius, int inner, int outer)
{
    Aperture bands[3];
    const bool rgb = f.format == PixelFormat::RGB888;
    const bool mosaic = f.bayer != BayerPattern::None && !rgb;
    const char* cell = bayerPatternName(f.bayer);
    const int ceiling = frameMaxCode(f);
    for (int y = std::max(0, cy - outer); y <= std::min(f.height - 1, cy + outer); ++y)
    {
        for (int x = std::max(0, cx - outer); x <= std::min(f.width - 1, cx + outer); ++x)
        {
            const int r2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            if (r2 > outer * outer || (r2 > radius * radius && r2 < inner * inner))
                continue;
            const size_t pos = (size_t(y) * f.width + x) * bytesPerPixel(f.format);
            for (int c = 0; c < (rgb ? 3 : 1); ++c)
            {
                const char filter = mosaic ? cell[(y % 2) * 2 + x % 2] : 'R';
                auto& a = bands[mosaic ? (filter == 'R' ? 0 : filter == 'G' ? 1 : 2) : c];
                const int sample = f.format == PixelFormat::Mono16
                    ? mono16Sample(f.data.data() + pos, frameBitShift(f)) : f.data[pos + c];
                if (r2 <= radius * radius)
                {
                    a.apertureCeiling |= sample >= ceiling;
                    a.sum += sample;
                    ++a.pixels;
                }
                else
                {
                    a.annulusCeiling |= sample >= ceiling;
                    a.skySamples.push_back(sample);
                }
            }
        }
    }
    QJsonArray result;
    for (int c = 0; c < (rgb || mosaic ? 3 : 1); ++c)
    {
        auto& a = bands[c];
        const int skyPixels = static_cast<int>(a.skySamples.size());
        QJsonObject row{{"pixels", a.pixels},
                        {"sky_pixels", skyPixels},
                        {"aperture_at_ceiling", a.apertureCeiling},
                        {"annulus_at_ceiling", a.annulusCeiling}};
        if (a.pixels && skyPixels > 1)
        {
            const BackgroundEstimate bg = robustBackground(a.skySamples, ceiling);
            row["sky_used_pixels"] = bg.usedPixels;
            row["background_adu_per_pixel"] = bg.mean;
            row["net_adu"] = a.sum - a.pixels * bg.mean;
            row["background_sigma_adu"] = std::sqrt(bg.variance * a.pixels * (1. + double(a.pixels) / bg.usedPixels));
        }
        result.append(row);
    }
    return result;
}

QByteArray markedFrame(const Frame& frame, int x, int y, int radius, int inner, int outer)
{
    auto image = frameToPreviewImage(frame).scaled(720, 540, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                     .convertToFormat(QImage::Format_RGB32);
    QPainter painter(&image);
    painter.setPen(QPen(Qt::yellow, 2));
    const QPointF centre((x + 0.5) * image.width() / frame.width, (y + 0.5) * image.height() / frame.height);
    const double scale = double(image.width()) / frame.width;
    painter.drawEllipse(centre, radius * scale, radius * scale);
    painter.setPen(QPen(Qt::cyan, 1, Qt::DashLine));
    painter.drawEllipse(centre, inner * scale, inner * scale);
    painter.drawEllipse(centre, outer * scale, outer * scale);
    painter.end();
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes.toBase64();
}
void setFlashPositions(FlashSolveOutcome& outcome, const LunarView& view)
{
    for (SolvedFlash& flash : outcome.flashes)
    {
        const auto coord = flash.stackPixel ? view.unproject(flash.stackPixel->x(), flash.stackPixel->y()) : std::nullopt;
        if (!coord) continue;
        flash.solved = true;
        flash.latitudeDeg = coord->latDeg;
        flash.longitudeDeg = coord->lonDeg;
        flash.positionErrorKm = lunarPositionErrorKm(view);
    }
}

QJsonObject localSolveToJson(const LunarView& lv, const MoonSolveStack& solveStack)
{
    if (!isAcceptableLunarSolution(lv) || solveStack.nativeWidth <= 0 || solveStack.nativeHeight <= 0)
        return {};
    const double sx = double(solveStack.width) / solveStack.nativeWidth;
    const double sy = double(solveStack.height) / solveStack.nativeHeight;
    const double sAvg = 0.5 * (sx + sy);
    QJsonObject viewObj{
        {"cx", lv.cx * sx},
        {"cy", lv.cy * sy},
        {"R", lv.radiusPx * sAvg},
        {"rho", lv.rhoDeg},
        {"par", lv.parity},
        {"lon0", lv.lon0Deg},
        {"lat0", lv.lat0Deg},
    };
    return QJsonObject{
        {"service", lv.isLocalSolve() ? QStringLiteral("local-offline (NASA LRO/LOLA)") : QStringLiteral("SkySolver")},
        {"is_local", lv.isLocalSolve()},
        {"solved", lv.solved},
        {"verdict", lv.verdict},
        {"path", lv.path},
        {"variant", lv.variant},
        {"undated_estimate", lv.undatedEstimate},
        {"libration_fitted", lv.librationFitted},
        {"confidence", lv.confidence},
        {"runner_up", lv.runnerUp},
        {"scale_km_px", lv.scaleKmPerPx / std::max(1e-6, sAvg)},
        {"view", viewObj},
    };
}

// The craters with a name, for the page: [name, longitude, latitude]. The report
// names the nearest one from the same list.
QByteArray namedCraters()
{
    QJsonArray craters;
    for (const LunarFeature& f : lunarCatalog())
        if (f.kind == LunarFeatureKind::Crater) craters.append(QJsonArray{QString::fromUtf8(f.name), f.lonDeg, f.latDeg});
    return QJsonDocument(craters).toJson(QJsonDocument::Compact).replace("<", "\\u003c");
}

// Feature-135: what the faint search itself measured, for the top of Flash evidence.
QJsonObject faintSearchJson(const FaintFind& find)
{
    QJsonArray used, readings;
    for (const uint64_t frame : framesOfScore(find)) used.append(QString::number(frame));
    for (const FaintFind::Reading& reading : find.readings)
        readings.append(QJsonObject{{"frame", QString::number(reading.frameIndex)}, {"sigma", std::round(10.0 * reading.sigma) / 10.0}});
    return {{"id", find.id}, {"frames_summed", find.framesSummed}, {"frames_used", used}, {"readings", readings},
        {"search_width_px", find.searchWidthPixels}, {"width_px", find.widthPixels}};
}
} // namespace

QString writeFlashPhotometry(const QDir& folder, const EventClip& clip,
    LocalLunarSolver* localSolver, PendingFlashSolve* pendingSolveOut, QStringList* support,
    const LockedLunarSolve* lockedSolve, QString* lockedCoordNoteOut)
try
{
    if (support) support->clear();
    if (pendingSolveOut)
    {
        *pendingSolveOut = {};
        pendingSolveOut->outcome.runId = clip.runId;
        pendingSolveOut->outcome.clipNumber = clip.number;
    }
    if (clip.captureSettings.target != Target::Moon || clip.frames.empty())
        return {};
    const auto& first = *clip.frames.front();
    const auto isFlash = [](const ClipTrigger& t) {
        return t.kind == TriggerKind::Automatic && t.change == ChangeKind::Rise && !t.settings.darkening;
    };
    // Feature-104: a find of the faint search has the same worksheet.
    const auto hasSheet = [&isFlash](const ClipTrigger& t) { return isFlash(t) || t.kind == TriggerKind::Faint; };
    // A group is not told about a test flash, the rest of a flash that the clip
    // before already holds, or a faint find at the very end of the frames.
    const auto isReportable = [](const ClipTrigger& t) { return !t.testFlash && !t.continuesPreviousClip && !t.faint.endedAfter; };
    const auto sigma = [](const ClipTrigger& t) { return t.kind == TriggerKind::Faint ? t.faint.score : t.peakSigma; };
    // The strongest flash of each moment, with the one that the group heard of
    // first. A find of the faint search stands for a moment only when the live
    // detection saw nothing in it: the two measure on different scales.
    struct Reported { const ClipTrigger* first; const ClipTrigger* strongest; };
    std::vector<Reported> reported;
    for (const auto& t : clip.triggers)
    {
        if (!hasSheet(t) || !isReportable(t)) continue;
        const auto same = std::find_if(reported.begin(), reported.end(), [&](const Reported& r) { return r.first->momentFrame == t.momentFrame; });
        if (same == reported.end()) reported.push_back({&t, &t});
        else if (isFlash(t) != isFlash(*same->strongest) ? isFlash(t) : sigma(t) > sigma(*same->strongest)) same->strongest = &t;
    }
    // The stack is aligned on the frame of the first flash that a group is
    // told about. Any other is used only when there is none, and the clip's
    // first frame when the trigger frames are missing.
    const Frame* stackRef = &first;
    const ClipTrigger* reference = nullptr;
    int referenceRank = -1;
    for (const auto& t : clip.triggers)
    {
        if (!hasSheet(t)) continue;
        const auto found = std::find_if(clip.frames.begin(), clip.frames.end(), [&](const FramePtr& f) {
            return f->frameIndex == t.triggerFrameIndex;
        });
        const bool told = std::any_of(reported.begin(), reported.end(), [&](const Reported& r) { return r.strongest == &t; });
        const int rank = (told ? 2 : 0) + (found != clip.frames.end() ? 1 : 0);
        if (rank <= referenceRank) continue;
        referenceRank = rank;
        reference = &t;
        stackRef = found != clip.frames.end() ? found->get() : &first;
    }
    bool stackBuilt = false;
    MoonSolveStack solveStack;
    QByteArray solveImagesJson;
    LocalLunarSolveOptions solveOpts;
    bool eligibleForOfflineSolve = false;
    bool usedLockedSolve = false;
    LunarView lockedView;
    QStringList writtenHtmlPaths;
    std::map<const ClipTrigger*, QPointF> stackShifts; // How far each trigger's frame lies from the stack.
    // Where the clip's flashes are. A wide change of brightness is no flash and stays in the picture.
    std::vector<QRect> flashPlaces;
    for (const auto& t : clip.triggers)
    {
        const QRect place = t.boxWidth > 0 && t.boxHeight > 0 ? QRect(t.boxX, t.boxY, t.boxWidth, t.boxHeight) : QRect(t.peakX, t.peakY, 1, 1);
        if (hasSheet(t) && std::max(place.width(), place.height()) <= std::min(first.width, first.height) / 8) flashPlaces.push_back(place);
    }
    int written = 0;
    for (size_t i = 0; i < clip.triggers.size(); ++i)
    {
        const auto& t = clip.triggers[i];
        if (!hasSheet(t)) continue;
        const auto triggerFrame = std::find_if(clip.frames.begin(), clip.frames.end(), [&](const FramePtr& f) {
            return f->frameIndex == t.triggerFrameIndex;
        });
        const bool hasExactTriggerFrame = (triggerFrame != clip.frames.end());
        const Frame& trigRef = hasExactTriggerFrame ? **triggerFrame : first;
        if (!stackBuilt)
        {
            solveStack = buildMoonSolveStack(clip.frames, *stackRef, /*includeGlareFlat=*/true, 120);
            QJsonObject imgs{{"width", solveStack.width},
                             {"height", solveStack.height},
                             {"stacked_frames", solveStack.stackedFrames},
                             {"clahe", QString::fromLatin1(solveStack.claheJpegB64)},
                             {"flat", QString::fromLatin1(solveStack.flatJpegB64)}};
            QString ineligibleReason;
            if (lockedSolve && lockedSolve->view.valid
                && (reference->stabilizationState == StabilizationState::Locked
                    || reference->stabilizationState == StabilizationState::GraceHold))
            {
                const double trigCumDx = (reference->sensorDx - std::lround(reference->stabilizationDx)) + reference->stabilizationDx;
                const double trigCumDy = (reference->sensorDy - std::lround(reference->stabilizationDy)) + reference->stabilizationDy;
                LunarView clipView = lockedSolve->view;
                clipView.cx += (trigCumDx - lockedSolve->baseSensorDx);
                clipView.cy += (trigCumDy - lockedSolve->baseSensorDy);
                if (stackRef->timestampKnown && stackRef->timestamp.time_since_epoch().count() != 0)
                {
                    const LunarEphemeris eph = computeLunarEphemeris(
                        stackRef->timestamp, clip.site.latitudeDeg, clip.site.longitudeDeg);
                    clipView.lon0Deg = eph.lon0Deg;
                    clipView.lat0Deg = eph.lat0Deg;
                    clipView.hasSun = true;
                    clipView.sunLonDeg = eph.sunLonDeg;
                    clipView.sunLatDeg = eph.sunLatDeg;
                    clipView.phaseFraction = eph.phaseFraction;
                    clipView.phaseName = eph.phaseName;
                    clipView.waxing = eph.waxing;
                }
                // The path also tells by whose limits the match is judged.
                clipView.path = lockedSolve->view.isLocalSolve() ? QStringLiteral("local-locked") : QStringLiteral("skysolver-locked");
                clipView.frameCenter = clipView.unproject(solveStack.nativeWidth * 0.5, solveStack.nativeHeight * 0.5);
                const QJsonObject lsObj = localSolveToJson(clipView, solveStack);
                if (!lsObj.isEmpty())
                {
                    imgs.insert("local_solve", lsObj);
                    imgs.insert("local_solve_status", QStringLiteral("solved"));
                    usedLockedSolve = true;
                    lockedView = clipView;
                    eligibleForOfflineSolve = false;
                    if (lockedCoordNoteOut)
                    {
                        if (const auto coord = clipView.unproject(reference->peakX, reference->peakY))
                        {
                            *lockedCoordNoteOut = QStringLiteral("locked lat=%1 lon=%2 km_per_px=%3")
                                .arg(coord->latDeg, 0, 'f', 3)
                                .arg(coord->lonDeg, 0, 'f', 3)
                                .arg(clipView.scaleKmPerPx, 0, 'f', 3);
                        }
                    }
                }
            }
            if (!usedLockedSolve)
            {
                if (stackRef->testSource)
                    ineligibleReason = QStringLiteral("A test source: the place on the Moon is known only when Determine Lunar Coordinates was used before the flash.");
                else if (solveStack.width < 300 || solveStack.height < 240)
                    ineligibleReason = QStringLiteral("Frame smaller than 300x240.");
                else if (defaultLunarMapDirectory().isEmpty())
                    ineligibleReason = QStringLiteral("Bundled NASA lunar maps unavailable.");
                eligibleForOfflineSolve = ineligibleReason.isEmpty();
                if (!eligibleForOfflineSolve)
                {
                    imgs.insert("local_solve_status", QStringLiteral("not_applicable"));
                    imgs.insert("local_solve_note", ineligibleReason);
                }
                else
                {
                    solveOpts.utc = stackRef->timestamp;
                    solveOpts.timestampReliable = stackRef->timestampKnown && (stackRef->timestamp.time_since_epoch().count() != 0);
                    solveOpts.arcsecPerPixel = clip.site.arcsecPerPixel();
                    solveOpts.observerLatDeg = clip.site.latitudeDeg;
                    solveOpts.observerLonDeg = clip.site.longitudeDeg;
                    // Keep flash-report solving fast: impact flashes occur on earthshine/full-disk
                    // views, so skip the heavy 2220 px sunlit close-up and blind multi-phase sweeps.
                    solveOpts.allowHighResShaded = false;
                    solveOpts.allowBlindPhaseFallback = false;

                    if (pendingSolveOut)
                    {
                        imgs.insert("local_solve_status", QStringLiteral("pending"));
                        imgs.insert("local_solve_note", QStringLiteral("Offline lunar plate solve queued in background."));
                    }
                    else
                    {
                        std::unique_ptr<LocalLunarSolver> ownedSolver;
                        LocalLunarSolver* solver = localSolver;
                        if (!solver)
                        {
                            ownedSolver = std::make_unique<LocalLunarSolver>();
                            solver = ownedSolver.get();
                        }
                        const LunarView lv = solver->solve(solveStack, solveOpts);
                        const QJsonObject lsObj = localSolveToJson(lv, solveStack);
                        if (!lsObj.isEmpty())
                        {
                            imgs.insert("local_solve", lsObj);
                            imgs.insert("local_solve_status", QStringLiteral("solved"));
                        }
                        else
                        {
                            imgs.insert("local_solve_status", QStringLiteral("no_match"));
                            imgs.insert("local_solve_note",
                                lv.error.isEmpty() ? QStringLiteral("No confident offline lunar match found.") : lv.error);
                        }
                    }
                }
            }
            solveImagesJson = QJsonDocument(imgs).toJson(QJsonDocument::Compact).replace("<", "\\u003c");
            stackBuilt = true;
        }
        // Register this trigger's exact frame onto the common stack reference frame so later triggers
        // after drift project to their true lunar position. Never register a substitute frame when
        // the trigger frame itself is missing from the clip.
        double trigStackDx = 0.0;
        double trigStackDy = 0.0;
        double trigStackCorr = 1.0;
        const bool trigRegistered = hasExactTriggerFrame
            && measureClipShiftToReference(clip.frames, *stackRef, trigRef, flashPlaces, trigStackDx, trigStackDy, trigStackCorr);
        if (trigRegistered) stackShifts.emplace(&t, QPointF(trigStackDx, trigStackDy));
        QFile page(":/src/recording/flash_review.html");
        if (!page.open(QIODevice::ReadOnly))
            return "flash review template unavailable";
        const auto string = [](const std::string& value) { return QString::fromStdString(value); };
        // Leave a margin beyond the farthest corner of the native trigger box.
        const int dx = std::max(t.peakX - t.boxX, t.boxX + t.boxWidth - 1 - t.peakX);
        const int dy = std::max(t.peakY - t.boxY, t.boxY + t.boxHeight - 1 - t.peakY);
        // A faint spot drowns in the noise of a wide aperture. This one holds
        // about nine tenths of the light of a point of the find's width.
        const int radius = t.kind == TriggerKind::Faint ? std::max(3, static_cast<int>(std::ceil(0.85 * t.faint.widthPixels)))
                           : t.boxWidth > 0 && t.boxHeight > 0
                               ? std::max(3, static_cast<int>(std::ceil(std::hypot(dx, dy))) + 2)
                               : 3;
        const int inner = radius + std::max(2, radius / 2);
        const int outer = inner + std::max(3, radius / 2);
        QJsonObject data{{"candidate_id", QUuid::createUuid().toString(QUuid::WithoutBraces)},
                         {"software", "SeleneWatch " SELENEWATCH_VERSION},
                         {"clip", folder.dirName()},
                         {"onset_frame", QString::number(t.onsetFrameIndex)},
                         {"trigger_frame", QString::number(t.triggerFrameIndex)},
                         {"trigger_utc", t.timestampKnown ? utcText(t.triggerTime) : QString()},
                         {"trigger_relative_s", t.timestampKnown ? QString() : sourceOffsetText(t.triggerTime)},
                         {"trigger_timing_estimated", t.fallbackTiming},
                         {"x", t.peakX},
                         {"y", t.peakY},
                         {"trigger_stack_dx", trigStackDx},
                         {"trigger_stack_dy", trigStackDy},
                         {"trigger_stack_registered", trigRegistered},
                         {"trigger_frame_present", hasExactTriggerFrame},
                         {"roi", string(clip.stream.roi)},
                         {"site", string(clip.site.site)},
                         {"observer", string(clip.site.observer)},
                         {"camera", string(clip.stream.camera)},
                         {"camera_serial", string(clip.stream.serial)},
                         {"telescope", string(clip.site.telescope)},
                         {"exposure", string(clip.stream.exposure)},
                         {"camera_gain_setting", string(clip.stream.gain)},
                         {"camera_offset", string(clip.stream.offset)},
                         {"binning", string(clip.stream.binning)},
                         {"clock_check", QString::fromStdString(clockCheckSummary(clip.clockRecord))},
                         {"frame_time", string(clip.stream.frameTime)},
                         {"frame_index_basis", string(clip.stream.frameIndex)},
                         {"width_px", first.width},
                         {"height_px", first.height},
                         {"continuation", t.continuesPreviousClip},
                         {"pixel_format", pixelFormatName(first.format)},
                         {"bayer", bayerPatternName(first.bayer)},
                         {"significant_bits", first.significantBits},
                         {"bit_alignment", first.alignment == BitAlignment::High ? "high" : "low"},
                         {"code_ceiling", frameMaxCode(first)},
                         {"sensor_adc_bits", string(clip.stream.sensorBits)},
                         {"sample_layout_policy", string(clip.stream.sampleLayout)},
                         {"stabilization", stabilizationStateName(t.stabilizationState)},
                         {"aperture_radius_px", radius},
                         {"annulus_inner_px", inner},
                         {"annulus_outer_px", outer},
                         {"edge", t.peakX < outer || t.peakY < outer || t.peakX + outer >= first.width ||
                                      t.peakY + outer >= first.height}};
        if (t.kind == TriggerKind::Faint)
        {
            data["faint_score"] = t.faint.score;
            data["faint_search"] = faintSearchJson(t.faint);
        }
        if (clip.site.latitudeDeg)
            data["site_latitude_deg"] = *clip.site.latitudeDeg;
        if (clip.site.longitudeDeg)
            data["site_longitude_deg"] = *clip.site.longitudeDeg;
        if (clip.site.heightM)
            data["site_height_m"] = *clip.site.heightM;
        if (const auto scale = clip.site.arcsecPerPixel())
            data["arcsec_per_pixel"] = *scale;
        data["baseline_before_frame"] = QString::number(std::min(clip.triggers.front().onsetFrameIndex, t.onsetFrameIndex));
        const auto neighbours = flashNeighbours(clip.frames, t);
        data["neighbours"] = neighbours;
        data["test_data"] = std::any_of(clip.frames.begin(), clip.frames.end(), [](const FramePtr& f) {
            return isTestFrame(*f);
        });
        const bool hasSer = QFileInfo(folder.filePath("event.ser")).isFile();
        const QString showTarget = hasSer ? QStringLiteral("event.ser") : QStringLiteral("event.txt");
        const QString openSerLink = hasSer ? reportOpenLinkHtml("event.ser", "open", "Open SER") : QString();
        const QString viewSerLink = hasSer ? reportViewLinkHtml("event.ser") : QString();
        const QString showFolderLink = reportOpenLinkHtml(showTarget, "show", "Show in folder");
        const QString metadataLink = reportFileLinkHtml("event.txt", "Clip metadata");
        QString fileLinks = viewSerLink + openSerLink + showFolderLink + metadataLink;
        if (QFileInfo(folder.filePath("00_overview.png")).isFile())
            fileLinks += reportFileLinkHtml("00_overview.png", "Overview");
        if (QFileInfo(folder.filePath("03_diff_annotated.png")).isFile())
            fileLinks += reportFileLinkHtml("03_diff_annotated.png", "Difference image");
        QString navLinks = viewSerLink + openSerLink + showFolderLink + metadataLink;
        navLinks += reportFileLinkHtml("../../report.html", "← Nightly report");

        auto html = page.readAll();
        html.replace("@@BASE_STYLE@@", QByteArray(reportBaseCss));
        html.replace("@@NAV_LINKS@@", navLinks.toUtf8());
        html.replace("@@FILE_LINKS@@", fileLinks.toUtf8());
        html.replace("@@OPEN_LINKS_HINT@@", QByteArray(reportOpenLinksHint));
        html.replace("@@OPEN_LINKS_JS@@", QByteArray(reportOpenLinksJs));
        html.replace("@@IMAGE@@", triggerFrame == clip.frames.end()
                                      ? QByteArray{}
                                      : markedFrame(**triggerFrame, t.peakX, t.peakY, radius, inner, outer));
        html.replace("@@SOLVE_IMAGES@@", solveImagesJson);
        html.replace("@@CRATERS@@", namedCraters());
        const auto slot = html.indexOf("@@DATA@@");
        if (slot < 0)
            return "invalid flash review template";
        // Measure every frame first: the light curve and its headline numbers
        // are worked out once here and stored, so the page only shows them.
        QJsonArray rows;
        for (const auto& frame : clip.frames)
        {
            QJsonObject row{{"frame", QString::number(frame->frameIndex)},
                            {"utc", frame->timestampKnown ? utcText(frame->timestamp) : QStringLiteral("unknown")},
                            {"ser_utc_ticks", frame->timestampKnown ? QString::number(timeToSerTicks(frame->timestamp)) : QString()},
                            {"test", isTestFrame(*frame)},
                            {"bands", measure(*frame, t.peakX, t.peakY, radius, inner, outer)}};
            if (frame->sourceDroppedFrames)
                row["source_drops"] = QString::number(*frame->sourceDroppedFrames);
            rows.append(row);
        }
        data["photometry"] = flashPhotometryJson(flashCurveInput(data, rows));
        auto header = QJsonDocument(data).toJson(QJsonDocument::Compact).replace("<", "\\u003c");
        header.chop(1);
        header += ",\"frames\":[";
        const QString outPath = folder.filePath(QString("flash-%1.html").arg(i + 1));
        QSaveFile output(outPath);
        if (!output.open(QIODevice::WriteOnly))
            return "could not write flash review: " + output.errorString();
        output.write(html.constData(), slot);
        output.write(header);
        for (qsizetype r = 0; r < rows.size(); ++r)
        {
            if (r)
                output.write(",");
            output.write(QJsonDocument(rows[r].toObject()).toJson(QJsonDocument::Compact));
        }
        output.write("]}");
        output.write(html.mid(slot + 8));
        if (!output.commit())
            return "could not write flash review: " + output.errorString();
        writtenHtmlPaths.push_back(outPath);
        if (support && !t.continuesPreviousClip)
        {
            support->resize(static_cast<qsizetype>(i + 1));
            support->last() = neighbours.value("support").toString();
        }
        ++written;
    }
    if (pendingSolveOut && reference)
    {
        FlashSolveOutcome& outcome = pendingSolveOut->outcome;
        for (const auto& [earliest, t] : reported)
        {
            SolvedFlash flash;
            flash.momentFrame = t->momentFrame;
            // A group gets the first lit frame, as from the live detection.
            // The faint search's trigger is on the brightest one.
            flash.delay = (t->intervalTime - t->faint.litBefore) - (earliest->intervalTime - earliest->faint.litBefore);
            if (clip.stream.liveExposureSeconds > 0) flash.exposureMs = clip.stream.liveExposureSeconds * 1000.0;
            if (t->timestampKnown)
                flash.captureUtc = t->triggerTime - std::chrono::duration_cast<std::chrono::system_clock::duration>(t->faint.litBefore);
            flash.frameCount = t->kind == TriggerKind::Faint ? t->faint.framesLit : framesFollowed(clip.patches, *t);
            flash.durationMs = flash.frameCount * flash.exposureMs;
            flash.peakSigma = std::max(3.0, sigma(*t));
            if (t == reference) flash.stackPixel = QPointF(t->peakX, t->peakY);
            else if (const auto shift = stackShifts.find(t); shift != stackShifts.end())
                flash.stackPixel = QPointF(t->peakX, t->peakY) - shift->second;
            outcome.flashes.push_back(flash);
        }
        if (usedLockedSolve) setFlashPositions(outcome, lockedView);
        if (eligibleForOfflineSolve && !usedLockedSolve && !writtenHtmlPaths.isEmpty())
        {
            pendingSolveOut->htmlPaths = std::move(writtenHtmlPaths);
            pendingSolveOut->stack = std::move(solveStack);
            pendingSolveOut->options = solveOpts;
        }
    }
    return written ? QString("%1 %2").arg(written).arg(written == 1 ? "flash analysis" : "flash analyses") : QString{};
}
catch (const std::exception& error)
{
    return "could not produce flash photometry: " + QString::fromUtf8(error.what());
}

namespace
{
bool patchFlashSolveImagesJson(const QStringList& htmlPaths, const QJsonObject* localSolveObj,
    const QString& status, const QString& note)
try
{
    if (htmlPaths.isEmpty())
        return false;
    const QByteArray startTag = "<script id=\"solve_images\" type=\"application/json\">";
    const QByteArray endTag = "</script>";
    bool anyUpdated = false;
    for (const QString& path : htmlPaths)
    {
        QFile in(path);
        if (!in.open(QIODevice::ReadOnly))
            continue;
        const QByteArray html = in.readAll();
        in.close();
        const qsizetype sIdx = html.indexOf(startTag);
        if (sIdx < 0)
            continue;
        const qsizetype jsonStart = sIdx + startTag.size();
        const qsizetype jsonEnd = html.indexOf(endTag, jsonStart);
        if (jsonEnd < 0)
            continue;
        QJsonParseError err{};
        const QJsonDocument doc = QJsonDocument::fromJson(html.mid(jsonStart, jsonEnd - jsonStart), &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject())
            continue;
        QJsonObject imgs = doc.object();
        // Never downgrade an already-solved worksheet to a non-solved status.
        if (!localSolveObj && imgs.value("local_solve_status").toString() == QStringLiteral("solved"))
            continue;
        if (localSolveObj)
            imgs.insert("local_solve", *localSolveObj);
        if (!status.isEmpty())
            imgs.insert("local_solve_status", status);
        if (!note.isEmpty())
            imgs.insert("local_solve_note", note);
        else if (localSolveObj)
            imgs.remove("local_solve_note");
        const QByteArray updatedJson = QJsonDocument(imgs).toJson(QJsonDocument::Compact).replace("<", "\\u003c");
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly))
            continue;
        out.write(html.constData(), jsonStart);
        out.write(updatedJson);
        out.write(html.constData() + jsonEnd, html.size() - jsonEnd);
        if (out.commit())
            anyUpdated = true;
    }
    return anyUpdated;
}
catch (...)
{
    return false;
}
} // namespace

bool updateFlashSolveStatus(const QStringList& htmlPaths, const QString& status, const QString& note)
{
    return patchFlashSolveImagesJson(htmlPaths, nullptr, status, note);
}

bool applyOfflineFlashSolve(const PendingFlashSolve& job, LocalLunarSolver& solver,
    FlashSolveOutcome* outcomeOut)
try
{
    if (outcomeOut) *outcomeOut = job.outcome;
    if (job.htmlPaths.isEmpty())
        return false;
    const auto isCancelled = [&]() {
        return job.options.activeGeneration
            && job.options.activeGeneration->load(std::memory_order_acquire) != job.options.expectedGeneration;
    };
    if (isCancelled())
    {
        (void)patchFlashSolveImagesJson(job.htmlPaths, nullptr, QStringLiteral("cancelled"),
            QStringLiteral("Offline lunar solve was cancelled when SeleneWatch closed."));
        return false;
    }
    const LunarView lv = solver.solve(job.stack, job.options);
    if (isCancelled())
    {
        (void)patchFlashSolveImagesJson(job.htmlPaths, nullptr, QStringLiteral("cancelled"),
            QStringLiteral("Offline lunar solve was cancelled when SeleneWatch closed."));
        return false;
    }
    const QJsonObject lsObj = localSolveToJson(lv, job.stack);
    if (!lsObj.isEmpty())
    {
        if (outcomeOut) setFlashPositions(*outcomeOut, lv);
        return patchFlashSolveImagesJson(job.htmlPaths, &lsObj, QStringLiteral("solved"), {});
    }
    (void)patchFlashSolveImagesJson(job.htmlPaths, nullptr, QStringLiteral("no_match"),
        lv.error.isEmpty() ? QStringLiteral("No confident offline lunar match found.") : lv.error);
    return false;
}
catch (...)
{
    return false;
}
