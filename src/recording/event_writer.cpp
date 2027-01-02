#include "recording/event_writer.h"
#include "recording/output_paths.h"
#include "recording/nightly_report.h"
#include "recording/meteor_filter.h"
#include <QtCore/QSaveFile>
#include "recording/flash_photometry.h"
#include "recording/frame_comparison.h"
#include "core/frame_intensity.h"
#include "display/local_lunar_solver.h"
#include "display/preview_image.h"
#include "detection/flash_detector.h"
#include "recording/clip_overview.h"
#include "recording/frame_timing.h"
#include "recording/metadata_text.h"
#include "recording/ser_writer.h"
#include "recording/spot_checks.h"
#include "recording/streak_trace.h"
#include "selenewatch_version.h"
#include "recording/ffmpeg_video.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMetaObject>
#include <QtCore/QStorageInfo>
#include <QtCore/QTextStream>
#include <QtCore/QTimeZone>
#include <QtCore/QUuid>
#include <QtGui/QImage>
#include <QtGui/QPainter>

#include <algorithm>
#include <exception>
#include <map>
#include <utility>

namespace {

QString frameFileName(size_t index)
{
    return QString("%1").arg(static_cast<int>(index), 4, 10, QChar('0'));
}

bool containsTestSignal(const EventClip& clip)
{
    return std::any_of(clip.frames.begin(), clip.frames.end(), [](const FramePtr& frame) {
        return isTestFrame(*frame);
    });
}

// Only called for a newly completed, journalled clip in an opted-in watch.
// The sidecar is the decision. Absence of the SER confirms actual removal.
// A crash or failure before the decision is committed leaves the SER intact.
void filterNewSkyClip(const QFileInfo& saved, MemoryBudget budget)
{
    const QDir folder = saved.dir();
    const QString note = folder.filePath("meteor.txt");
    if (QFileInfo::exists(note) || saved.isSymLink() || !saved.isFile()) return;
    const auto result = reviewMeteorClip(folder.absolutePath(), budget);
    QSaveFile decision(note);
    if (!decision.open(QIODevice::WriteOnly)) return;
    const auto text = QString("decision: %1\nreason: %2\nanalysis: %3\n")
        .arg(result.label(), result.reason, result.examinedFrames ? "video" : "metadata").toUtf8();
    if (decision.write(text) != text.size() || !decision.commit()) return;
    if (result.decision != MeteorReview::Decision::Reject) return;
    const QFileInfo current(saved.absoluteFilePath());
    if (current.isFile() && !current.isSymLink() && current.size() == saved.size()
        && current.lastModified() == saved.lastModified()
        && current.canonicalFilePath() == saved.canonicalFilePath())
        QFile::remove(current.absoluteFilePath());
}

// Per-injection settings and per-frame marks live beside the evidence. A
// clip may start halfway through an injection, or hold several injections.
void writeTestSignalLines(QTextStream& out, const EventClip& clip)
{
    out << "contains_test_signal: " << (containsTestSignal(clip) ? "yes" : "no") << "\n";
    std::vector<uint64_t> written;
    for (const FramePtr& frame : clip.frames)
    {
        if (!frame->blip)
        {
            continue;
        }
        const BlipMark& mark = *frame->blip;
        if (std::find(written.begin(), written.end(), mark.firstFrameIndex) != written.end())
        {
            continue;
        }
        written.push_back(mark.firstFrameIndex);
        out << "blip: first_frame_index=" << mark.firstFrameIndex
            << " centre_x=" << mark.settings.x << " centre_y=" << mark.settings.y
            << " fwhm_px=" << QString::number(mark.settings.fwhm, 'g', 17)
            << " amplitude_adu=" << QString::number(mark.settings.amplitude, 'g', 17)
            << " duration_frames=" << mark.settings.frames;
        if (mark.settings.kind != BlipKind::BrightFlash || mark.settings.vx != 0.0 || mark.settings.vy != 0.0)
        {
            out << " kind=" << blipKindName(mark.settings.kind)
                << " vx=" << QString::number(mark.settings.vx, 'g', 17)
                << " vy=" << QString::number(mark.settings.vy, 'g', 17);
        }
        out << "\n";
    }
}

// The model settings, and the Sky settings (Feature-11) when they are on.
QString detectorModelFields(const DetectionSettings& settings)
{
    QString text = QString(" max_patch_box_ratio=%1 reference_time_constant_seconds=%2 min_noise_adu=%3")
        .arg(settings.maxPatchBoxRatio, 0, 'g', 17).arg(settings.referenceTimeConstantSeconds, 0, 'g', 17)
        .arg(settings.minNoiseAdu, 0, 'g', 17);
    if (settings.brighteningShare > 0) text += QString(" brightening_share=%1").arg(settings.brighteningShare, 0, 'g', 17);
    if (settings.releaseSeconds > 0) text += QString(" release_seconds=%1").arg(settings.releaseSeconds, 0, 'g', 17);
    // The mask's shapes, separated by ';', their corners x,y by '_'.
    if (!settings.mask.empty()) text += " mask=" + QString::fromStdString(settings.mask.text()).replace(' ', '_');
    // Feature-13, when on.
    if (settings.darkening)
        text += QString(" darkening=yes max_dark_pixels=%1 max_dark_box_ratio=%2")
            .arg(settings.maxDarkPixels).arg(settings.maxDarkBoxRatio, 0, 'g', 17);
    if (settings.darkeningShare > 0) text += QString(" darkening_share=%1").arg(settings.darkeningShare, 0, 'g', 17);
    // Feature-31: flashes on the earthlit side leave out the sunlit side.
    if (settings.ignoreAboveShare > 0) text += QString(" ignore_above_share=%1").arg(settings.ignoreAboveShare, 0, 'g', 17);
    // Feature-79: the margin grown around that area.
    if (settings.ignoreAboveShare > 0 && settings.ignoreMarginPixels > 0)
        text += QString(" ignore_margin_px=%1").arg(settings.ignoreMarginPixels);
    // Feature-50: optional runtime sub-pixel shift stabilization.
    if (settings.enhancedShadows) text += " enhanced_shadows=yes";
    if (settings.enhancedFlashes)
        text += QString(" enhanced_flashes=yes min_flash_score=%1").arg(settings.minFlashScore, 0, 'g', 17);
    if (settings.stabilizeDetection) text += " stabilize_detection=yes";
    if (settings.darkening) text += settings.filterLunarArtifacts ? " lunar_artifacts=filter" : " lunar_artifacts=keep";
    if (settings.compensateStarDrift) text += " compensate_star_drift=yes";
    return text;
}

// How the trigger's frame lay on the reference picture.
QString stabilizationFields(const ClipTrigger& trigger)
{
    if (!trigger.settings.stabilizeDetection && !trigger.settings.compensateStarDrift
        && trigger.stabilizationState == StabilizationState::Off)
        return {};
    return QString(" stabilization_state=%1 stabilization_method=%2 shift=(%3,%4) shift_step=(%5,%6)")
        .arg(stabilizationStateName(trigger.stabilizationState), stabilizationMethodName(trigger.stabilizationMethod))
        .arg(trigger.stabilizationDx, 0, 'f', 3).arg(trigger.stabilizationDy, 0, 'f', 3)
        .arg(trigger.stabilizationStepDx, 0, 'f', 3).arg(trigger.stabilizationStepDy, 0, 'f', 3);
}

QString sensorOffsetField(const ClipTrigger& trigger)
{
    if (!trigger.sensorDx && !trigger.sensorDy && !trigger.settings.stabilizeDetection && !trigger.settings.compensateStarDrift)
        return {};
    return QString(" sensor_offset=(%1,%2)").arg(trigger.sensorDx).arg(trigger.sensorDy);
}

uint64_t framesOf(const StreakPlace& place) { return place.lastFrame - place.firstFrame + 1; }

QString triggerFields(const ClipTrigger& trigger)
{
    QString text = QString("onset_frame_index=%1 trigger_frame_index=%2")
        .arg(trigger.onsetFrameIndex).arg(trigger.triggerFrameIndex);
    if (trigger.kind==TriggerKind::Manual)
    {
        text += " kind=manual requested_host_utc=" + utcText(trigger.requestedAt);
        text += " requested_source_utc=" + captureUtcText(trigger.requestSourceTime, trigger.requestSourceTimeKnown);
        if (!trigger.requestSourceTimeKnown)
            text += " requested_source_relative_s=" + sourceOffsetText(trigger.requestSourceTime);
        text += QString(" detection_sigma=%1 detection_min_pixels=%2 detection_max_pixels=%3 detection_one_frame=%4")
            .arg(trigger.settings.sigma,0,'g',17).arg(trigger.settings.minPixels).arg(trigger.settings.maxPixels).arg(trigger.settings.oneFrame?"yes":"no");
    }
    else if (trigger.kind == TriggerKind::Faint)
    {
        // Feature-104: the values of the find's line in faint/faint.txt.
        const FaintFind& f = trigger.faint;
        text += QString(" kind=faint faint_id=%1 faint_score=%2 faint_frames_summed=%3 faint_height_adu=%4 faint_background_adu=%5"
                " faint_width_px=%6 faint_frames_lit=%7 faint_lit_before_ms=%8").arg(f.id, 3, 10, QChar('0')).arg(f.score, 0, 'f', 1).arg(f.framesSummed)
            .arg(f.heightAdu, 0, 'f', 1).arg(f.backgroundAdu, 0, 'f', 1).arg(f.widthPixels, 0, 'f', 1).arg(f.framesLit)
            .arg(std::chrono::duration_cast<std::chrono::milliseconds>(f.litBefore).count());
        if (f.endedAfter) text += QString(" faint_ended_after=%1").arg(*f.endedAfter);
        if (f.searchWidthPixels > 0) text += QString(" faint_search_width_px=%1").arg(f.searchWidthPixels, 0, 'f', 2);
        QStringList readings;
        for (const FaintFind::Reading& reading : f.readings) readings << QString("%1:%2").arg(reading.frameIndex).arg(reading.sigma, 0, 'f', 1);
        if (!readings.isEmpty()) text += " faint_readings=" + readings.join(',');
        text += QString(" peak=(%1,%2) box=(%3,%4,%5,%6)").arg(trigger.peakX).arg(trigger.peakY)
            .arg(trigger.boxX).arg(trigger.boxY).arg(trigger.boxWidth).arg(trigger.boxHeight);
        text += stabilizationFields(trigger) + sensorOffsetField(trigger);
    }
    else if (trigger.kind == TriggerKind::Streak)
    {
        // Feature-148: the values of the find's line in faint_meteors.txt. Its places have lines of their own.
        const TriggerPoint find = triggerPointOf(trigger);
        const auto placeText = [](QPointF p) { return QString("(%1,%2)").arg(p.x(), 0, 'f', 1).arg(p.y(), 0, 'f', 1); };
        text += QString(" kind=streak streak_id=%1 streak_pictures=%2 streak_frames_together=%3 streak_cell_px=%4 streak_seconds=%5")
            .arg(find.faintId, 3, 10, QChar('0')).arg(find.path.frames).arg(framesOf(trigger.streak.places.front()))
            .arg(trigger.streak.cellPixels).arg(find.path.seconds, 0, 'f', 6);
        text += QString(" streak_px_s=%1 streak_sigma=%2 streak_from=%3 streak_to=%4 peak=(%5,%6) box=(%7,%8,%9,%10)")
            .arg(find.path.pixelsPerSecond, 0, 'f', 1).arg(find.sigma, 0, 'f', 1).arg(placeText(find.path.from), placeText(find.path.to))
            .arg(trigger.peakX).arg(trigger.peakY).arg(trigger.boxX).arg(trigger.boxY).arg(trigger.boxWidth).arg(trigger.boxHeight);
        text += stabilizationFields(trigger) + sensorOffsetField(trigger);
    }
    else
    {
        text += QString(" bright_pixel_count=%1").arg(trigger.brightPixelCount);
        text += QString(" sigma=%1 min_pixels=%2 max_pixels=%3 one_frame=%4 peak_sigma=%5 noise_floor_adu=%6 peak=(%7,%8) box=(%9,%10,%11,%12)")
        .arg(trigger.settings.sigma, 0, 'g', 17).arg(trigger.settings.minPixels).arg(trigger.settings.maxPixels)
        .arg(trigger.settings.oneFrame ? "yes" : "no").arg(trigger.peakSigma, 0, 'g', 17)
        .arg(trigger.noiseFloor, 0, 'g', 17).arg(trigger.peakX).arg(trigger.peakY)
        .arg(trigger.boxX).arg(trigger.boxY).arg(trigger.boxWidth).arg(trigger.boxHeight);
        // For a fall, the pixel count, peak_sigma and peak describe the dark
        // patch: its size, its depth in sigma, and its deepest pixel.
        switch (trigger.change)
        {
        case ChangeKind::Rise: text += " kind=automatic"; break;
        case ChangeKind::Fall: text += QString(" kind=darkening fall_adu=%1").arg(-trigger.peakAdu, 0, 'g', 17); break;
        case ChangeKind::LargeRise:
        case ChangeKind::LargeFall:
            text += QString(" kind=%1 share=%2 median_difference_adu=%3")
                .arg(trigger.change == ChangeKind::LargeRise ? "brightening" : "large_darkening")
                .arg(trigger.share, 0, 'g', 17).arg(trigger.medianDifferenceAdu, 0, 'g', 17);
            break;
        }
        text += QString(" active_patches=%1 protected_pixels=%2 learning_frames=%3 longest_active_seconds=%4")
            .arg(trigger.activePatches).arg(trigger.protectedPixels).arg(trigger.learningFrames).arg(trigger.longestActiveSeconds,0,'g',17);
        text += stabilizationFields(trigger);
        if (trigger.settings.compensateStarDrift
            && (trigger.stabilizationState == StabilizationState::Locked || trigger.stabilizationState == StabilizationState::GraceHold))
            text += QString(" star_drift_px_s=%1").arg(trigger.starDriftSpeed, 0, 'f', 3);
        if (trigger.settings.enhancedShadows)
        {
            if (trigger.motionOnly)
                text += QString(" shadow_method=motion motion_k=%1 motion_min_pixels=%2 path_px_s=%3")
                    .arg(DetectionSettings::kMotionSigma).arg(DetectionSettings::kMotionMinPixels)
                    .arg(trigger.motionSpeed, 0, 'f', 1);
            else text += " shadow_method=standard";
            if (trigger.motionSkipped) text += " shadow_motion_skipped=yes";
        }
        if (trigger.settings.enhancedFlashes)
        {
            text += QString(" flash_method=%1").arg(trigger.flash.method());
            if (trigger.flash.width)
                text += QString(" flash_score=%1 flash_fwhm_px=%2").arg(trigger.flash.score, 0, 'g', 17).arg(trigger.flash.width);
            if (trigger.flash.limited) text += " flash_fit_limited=yes";
            if (trigger.flash.unsupported) text += " flash_fit_unsupported=yes";
        }
        if (trigger.track) text += QString(" patch_track=%1").arg(trigger.track);
        text += sensorOffsetField(trigger);
        if (trigger.freshReference) text += " fresh_reference=yes";
        if (trigger.limbMotion) text += " limb_motion=yes";
        if (trigger.groundMotion) text += " ground_motion=yes";
        if (trigger.limbUnchecked) text += " limb_unchecked=yes";
        if (trigger.patchSearchLimited) text += " patch_search_limited=yes";
    }
    text += detectorModelFields(trigger.settings);
    if (trigger.continuesPreviousClip)
    {
        text += " continues_previous_clip";
    }
    return text;
}

double seconds(std::chrono::system_clock::duration duration)
{
    return std::chrono::duration<double>(duration).count();
}

QString captionTime(std::chrono::system_clock::time_point time)
{
    return utcDateTime(time).toString("yyyy-MM-dd HH:mm:ss.zzz") + " UTC";
}

bool isLarge(const ClipTrigger& trigger)
{
    return trigger.kind == TriggerKind::Automatic && (trigger.change == ChangeKind::LargeRise || trigger.change == ChangeKind::LargeFall);
}

bool isFaintFind(const ClipTrigger& trigger) { return trigger.kind == TriggerKind::Faint || trigger.kind == TriggerKind::Streak; }

// How far a faint search's find stands out. A watch has only one of these searches.
double scoreOf(const ClipTrigger& find) { return find.kind == TriggerKind::Streak ? find.streak.sigma : find.faint.score; }

// The trigger that a clip's text and pictures are about: the strongest of the live
// detection. Without one, the find of a faint search that stands out most.
const ClipTrigger& featuredTrigger(const EventClip& clip)
{
    const ClipTrigger* featured = &clip.triggers.front();
    for (const ClipTrigger& trigger : clip.triggers)
    {
        if (trigger.kind == TriggerKind::Manual) continue;
        if (isFaintFind(trigger))
        {
            if (featured->kind == TriggerKind::Manual || (isFaintFind(*featured) && scoreOf(trigger) > scoreOf(*featured))) featured = &trigger;
            continue;
        }
        if (featured->kind != TriggerKind::Automatic) { featured = &trigger; continue; }
        if (isLarge(trigger))
        {
            if (!isLarge(*featured) || trigger.share > featured->share) featured = &trigger;
            continue;
        }
        if (isLarge(*featured)) continue;
        if (trigger.peakSigma > featured->peakSigma
            || (trigger.peakSigma == featured->peakSigma && trigger.brightPixelCount > featured->brightPixelCount))
            featured = &trigger;
    }
    return *featured;
}

// The same with a light that moves through a sky clip: the strongest trigger on its path, also
// when something else was brighter, for example a particle that hit the sensor. When only the
// search for faint meteors saw such a light, its find.
const ClipTrigger& shownTrigger(const EventClip& clip, const ClipDescription& description)
{
    const ClipTrigger* shown = nullptr;
    if (description.movingPeak)
        for (size_t i = 0; i < clip.triggers.size(); ++i)
            if (description.onMovingTrack(i) && clip.triggers[i].kind == TriggerKind::Automatic
                && (!shown || clip.triggers[i].peakSigma > shown->peakSigma)) shown = &clip.triggers[i];
    if (!description.movingPeak && description.group != ClipGroup::Wide)
        for (const ClipTrigger& trigger : clip.triggers)
            if (trigger.kind == TriggerKind::Streak && (!shown || trigger.streak.sigma > shown->streak.sigma)) shown = &trigger;
    return shown ? *shown : featuredTrigger(clip);
}

// Which find it is, and on which frames its score rests.
QString faintFactsLine(const ClipTrigger& trigger)
{
    const FaintFind& find = trigger.faint;
    QStringList frames;
    for (const uint64_t frame : framesOfScore(find)) frames << QString::number(frame);
    QString from = find.framesSummed <= 1 ? QString("on one frame") : QString("in %1 frames together").arg(find.framesSummed);
    if (find.framesSummed > 1) from += frames.isEmpty() ? QString(", up to frame %1").arg(trigger.triggerFrameIndex) : " (" + frames.join(", ") + ")";
    return (find.id > 0 ? QString("F%1 · ").arg(find.id, 3, 10, QChar('0')) : QString())
        + QString("score %1 %2 · at (%3, %4) · %5 px wide, %6 ADU above a background of %7").arg(find.score, 0, 'f', 1).arg(from)
            .arg(trigger.peakX).arg(trigger.peakY).arg(find.widthPixels, 0, 'f', 1).arg(find.heightAdu, 0, 'f', 1).arg(find.backgroundAdu, 0, 'f', 1)
        + (find.endedAfter ? QString(" · only %1 frames after it").arg(*find.endedAfter) : QString());
}

// The same of a find of the search for faint meteors.
QString streakFactsLine(const ClipTrigger& trigger)
{
    const TriggerPoint find = triggerPointOf(trigger);
    const uint64_t together = framesOf(trigger.streak.places.front());
    return QString("M%1 · %2 σ in three pictures together · on %3 pictures%4 over %5 s, at %6 px/s")
        .arg(find.faintId, 3, 10, QChar('0')).arg(find.sigma, 0, 'f', 1).arg(find.path.frames)
        .arg(together > 1 ? QString(" of %1 frames each").arg(together) : QString())
        .arg(find.path.seconds, 0, 'f', 3).arg(find.path.pixelsPerSecond, 0, 'f', 0);
}

// The overview's lines about the clip: when and how it was triggered, the
// measurement of the trigger that it is about, the clip's extent, and its flags.
QStringList overviewCaption(const EventClip& clip, const ClipTrigger& shown, bool duringCorrection)
{
    const ClipTrigger* featured = &shown;
    // A find of a faint search is named with its own time and frame, which the pictures show.
    const ClipTrigger& first = isFaintFind(*featured) ? *featured : clip.triggers.front();
    QStringList lines;
    const bool manual = featured->kind == TriggerKind::Manual;
    const bool large = isLarge(*featured), faint = isFaintFind(*featured), streak = featured->kind == TriggerKind::Streak;
    const QString kind = manual ? "Save now" : streak ? "found by the search for faint meteors" : faint ? "found by the faint search"
        : featured->change == ChangeKind::LargeRise ? "large brightening"
        : featured->change == ChangeKind::LargeFall ? "large darkening"
        : featured->change == ChangeKind::Fall ? "darkening" : "automatic trigger";
    const QString targetLabel = clip.captureSettings.target == Target::Sky ? "Sky"
        : first.settings.darkening ? "Moon / Sun" : "Moon";
    const QString triggerWhen = first.timestampKnown
        ? captionTime(first.triggerTime)
        : QString("Unknown UTC (+%1 s)").arg(seconds(first.triggerTime.time_since_epoch()), 0, 'f', 2);
    QString heading = QString("%1 · frame %2 · %3 · %4 mode").arg(triggerWhen).arg(first.triggerFrameIndex)
        .arg(kind, targetLabel);
    if (featured->motionOnly) heading += " · enhanced shadow (motion)";
    if (first.fallbackTiming) heading += " · timing estimated";
    const auto finds = std::count_if(clip.triggers.begin(), clip.triggers.end(), isFaintFind);
    if (const auto others = static_cast<std::ptrdiff_t>(clip.triggers.size()) - finds; others > 1)
        heading += QString(" · %1 triggers").arg(others);
    if (finds > (faint ? 1 : 0))
        heading += QString(" · %1 of the %2").arg(finds).arg(std::any_of(clip.triggers.begin(), clip.triggers.end(),
            [](const ClipTrigger& t) { return t.kind == TriggerKind::Streak; }) ? "search for faint meteors" : "faint search");
    if (clip.triggers.front().continuesPreviousClip) heading += " · continues the previous clip";
    lines << heading;
    const QString frameSuffix = clip.triggers.size() > 1 && featured->triggerFrameIndex != first.triggerFrameIndex
        ? QString(" (frame %1)").arg(featured->triggerFrameIndex) : QString();
    if (manual)
        lines << QString("Requested at %1 · K %2").arg(captionTime(featured->requestedAt)).arg(featured->settings.sigma, 0, 'g', 4);
    else if (faint)
        lines << (streak ? streakFactsLine(*featured) : faintFactsLine(*featured));
    else if (large)
        lines << QString("%1% of the frame at K at once, median difference %2 ADU%3 · K %4")
            .arg(100 * featured->share, 0, 'f', 1).arg(featured->medianDifferenceAdu, 0, 'f', 1).arg(frameSuffix)
            .arg(featured->settings.sigma, 0, 'g', 4);
    else if (featured->change == ChangeKind::Fall)
        lines << QString("Deepest fall %1 σ (%2 ADU) · %3 px in a %4 × %5 box at (%6, %7)%8 · K %9, dark patch %10 to %11 px")
            .arg(featured->peakSigma, 0, 'f', 1).arg(-featured->peakAdu, 0, 'f', 1).arg(featured->brightPixelCount)
            .arg(featured->boxWidth).arg(featured->boxHeight).arg(featured->peakX).arg(featured->peakY).arg(frameSuffix)
            .arg(featured->motionOnly ? DetectionSettings::kMotionSigma : featured->settings.sigma, 0, 'g', 4)
            .arg(featured->motionOnly ? DetectionSettings::kMotionMinPixels : featured->settings.minPixels)
            .arg(featured->settings.maxDarkPixels);
    else
        lines << QString("Peak %1 σ · %2 px in a %3 × %4 box at (%5, %6)%7 · K %8, patch %9 to %10 px")
            .arg(featured->peakSigma, 0, 'f', 1).arg(featured->brightPixelCount).arg(featured->boxWidth).arg(featured->boxHeight)
            .arg(featured->peakX).arg(featured->peakY).arg(frameSuffix).arg(featured->settings.sigma, 0, 'g', 4)
            .arg(featured->settings.minPixels).arg(featured->settings.maxPixels);

    const auto start = clip.frames.front()->intervalTime();
    uint64_t dropped = 0;
    for (size_t i = 1; i < clip.frames.size(); ++i)
        if (clip.frames[i]->frameIndex > clip.frames[i - 1]->frameIndex + 1)
            dropped += clip.frames[i]->frameIndex - clip.frames[i - 1]->frameIndex - 1;
    const QString event = streak ? "light" : faint ? "flash" : "trigger";
    const double before = std::chrono::duration<double>(first.intervalTime - start).count();
    lines << QString("Clip: %1 frames, %2 s, from %3 · ended: %4")
        .arg(clip.frames.size()).arg(std::chrono::duration<double>(clip.frames.back()->intervalTime() - start).count(), 0, 'f', 2)
        .arg(before < 0 ? "the frame after the " + event : QString("%1 s before the %2").arg(before, 0, 'f', 2).arg(event),
            QString::fromStdString(clip.endReason));
    QStringList flags;
    if (duringCorrection) flags << "during mount correction";
    if (dropped) flags << QString("%1 dropped frames").arg(dropped);
    if (containsTestSignal(clip)) flags << "contains a test signal";
    if (clip.endReason == "clip memory allowance") flags << "ended by the RAM allowance";
    if (!flags.isEmpty()) lines << "Flags: " + flags.join(" · ");
    lines << "Source: " + orUnknown(clip.stream.source);
    return lines;
}

// The guiding state nearest the first trigger, and every mount pulse whose
// motion or settling overlaps the clip's frames.
void writeGuidingLines(QTextStream& out, const EventClip& clip, const std::deque<GuidePulseRecord>& pulses,
    const std::deque<GuideStateRecord>& states)
{
    const auto trigger = clip.triggers.front().triggerTime;
    const GuideStateRecord* nearest = nullptr;
    for (const GuideStateRecord& state : states)
        if (!nearest || std::chrono::abs(state.time - trigger) < std::chrono::abs(nearest->time - trigger)) nearest = &state;
    if (nearest && std::chrono::abs(nearest->time - trigger) <= std::chrono::seconds{2})
    {
        out << "guiding_at_first_trigger: state=\"" << QString::fromStdString(nearest->state) << "\" offset_dx="
            << QString::number(nearest->dx, 'f', 2) << " offset_dy=" << QString::number(nearest->dy, 'f', 2)
            << " offset_time=" << utcText(nearest->time) << "\n";
    }
    else
    {
        out << "guiding_at_first_trigger: no lock record within 2 s\n";
    }

    std::vector<const GuidePulseRecord*> inside;
    if (!clip.frames.empty())
    {
        const auto first = clip.frames.front()->timestamp;
        const auto last = clip.frames.back()->timestamp;
        for (const GuidePulseRecord& pulse : pulses)
        {
            const auto end = pulse.start + std::chrono::milliseconds{pulse.milliseconds}
                + std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::duration<double>(pulse.settleSeconds));
            if (pulse.start <= last && end >= first) inside.push_back(&pulse);
        }
    }
    out << "mount_pulses_in_clip: " << inside.size() << "\n";
    for (const GuidePulseRecord* pulse : inside)
    {
        out << "mount_pulse: start=" << utcText(pulse->start) << " direction=" << QString::fromStdString(pulse->direction)
            << " ms=" << pulse->milliseconds << " settle_seconds=" << pulse->settleSeconds
            << " purpose=" << (pulse->calibration ? "calibration" : "guiding") << "\n";
    }
}

std::vector<QImage> preparePreviewGifFrames(const EventClip& clip, const ClipOverview* overview,
    const ClipDescription& description, int maxLongEdge, QString& failureNote)
{
    const auto& frames = clip.frames;
    if (frames.empty())
    {
        failureNote = "not written: no frames";
        return {};
    }

    size_t firstPos = 0, peakPos = frames.size() / 2, lastPos = 0;
    if (overview && overview->hasActiveRun && overview->mainPosition < frames.size())
    {
        firstPos = overview->firstActivePosition;
        peakPos = overview->mainPosition;
        lastPos = overview->lastActivePosition;
    }
    else
    {
        const uint64_t targetIdx = clip.peak.ready
            ? clip.peak.frameIndex
            : (!clip.triggers.empty() ? featuredTrigger(clip).triggerFrameIndex : frames[peakPos]->frameIndex);
        for (size_t i = 0; i < frames.size(); ++i)
        {
            if (frames[i]->frameIndex == targetIdx)
            {
                peakPos = i;
                break;
            }
        }
        firstPos = lastPos = peakPos;
    }
    // Include all automatic triggers in the preview span so fast-moving
    // transits (where frames jump further than the overview's link radius)
    // still show the full crossing in the animated preview. Beside a light that
    // moves through the sky, only the triggers on its path.
    for (size_t t = 0; t < clip.triggers.size(); ++t)
    {
        const ClipTrigger& trigger = clip.triggers[t];
        if (trigger.kind != TriggerKind::Automatic || (description.movingPeak && !description.onMovingTrack(t))) continue;
        for (size_t i = 0; i < frames.size(); ++i)
        {
            if (frames[i]->frameIndex == trigger.triggerFrameIndex)
            {
                firstPos = std::min(firstPos, i);
                lastPos = std::max(lastPos, i);
                break;
            }
        }
    }

    const std::vector<size_t> positions = selectEventGifFramePositions(
        frames.size(), firstPos, peakPos, lastPos, 2, 2, 10);
    if (positions.empty())
    {
        failureNote = "not written: no frames selected";
        return {};
    }

    std::vector<QImage> out;
    try
    {
        // Anchor auto-stretch levels on a quiet pre/post frame if available so a bright
        // flash or meteor does not dim the surrounding context frames.
        const size_t refPos = (positions.front() < firstPos) ? positions.front()
            : (positions.back() > lastPos ? positions.back() : positions.front());
        const Frame& refFrame = *frames[refPos];
        const AutoStretchCurve curve = computeAutoStretchCurve(refFrame);

        const QSize size = boundedEvenSize(refFrame.width, refFrame.height, maxLongEdge);
        const int outW = size.width();
        const int outH = size.height();

        out.reserve(positions.size());
        for (size_t pos : positions)
        {
            const Frame& f = *frames[pos];
            if (!sameFrameLayout(f, refFrame)) continue;
            QImage rendered = renderAutoStretchedFrame(f, curve, false, true);
            if (rendered.isNull())
            {
                failureNote = "not written: RAM limit";
                return {};
            }
            if (rendered.width() != outW || rendered.height() != outH)
                rendered = rendered.scaled(outW, outH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            if (rendered.format() != QImage::Format_RGB888)
                rendered = std::move(rendered).convertToFormat(QImage::Format_RGB888);
            if (rendered.isNull())
            {
                failureNote = "not written: image conversion failed";
                return {};
            }
            out.push_back(std::move(rendered));
        }
    }
    catch (const MemoryLimitError&)
    {
        failureNote = "not written: RAM limit";
        return {};
    }
    catch (const std::exception& ex)
    {
        failureNote = QString("not written: %1").arg(QString::fromUtf8(ex.what()));
        return {};
    }
    if (out.empty()) failureNote = "not written: no compatible frames";
    return out;
}

} // namespace

// A trigger as the clip's group sees it (Feature-46): what triggerFields
// writes into event.txt, which the nightly report reads back.
// Feature-75: the detector's patches on the clip's frames, at the frames'
// own times. A patch whose frame is not in the clip is left out.
std::vector<PatchPoint> patchPointsOf(const EventClip& clip)
{
    std::map<uint64_t, std::chrono::system_clock::time_point> times;
    for (const FramePtr& frame : clip.frames) times[frame->frameIndex] = frame->timestamp;
    std::vector<PatchPoint> points;
    for (const FramePatches& entry : clip.patches)
    {
        const auto time = times.find(entry.frameIndex);
        if (time == times.end()) continue;
        for (const PatchRecord& record : entry.patches)
        {
            PatchPoint point;
            point.frameIndex = entry.frameIndex;
            point.time = time->second;
            point.track = record.track;
            point.peak = QPoint(record.peakX, record.peakY);
            point.centre = QPointF(record.centreX, record.centreY);
            point.box = QRect(record.boxX, record.boxY, record.boxWidth, record.boxHeight);
            point.pixels = record.pixels;
            point.sigma = record.peakSigma;
            point.length = record.length;
            point.elongation = record.elongation;
            point.triggered = record.triggered;
            points.push_back(point);
        }
    }
    return points;
}

// Feature-145: what a sky clip's frames show beyond what the detector passed.
// None for the Moon. An extra must not cost the clip, so a failure is a note.
std::optional<StreakTraces> tracesIn(const EventClip& clip, const OverviewRequest& overview)
{
    if (clip.captureSettings.target != Target::Sky || !overview.patches) return std::nullopt;
    StreakTraces nothing;
    const DetectionSettings& settings = clip.triggers.front().settings;
    if (settings.darkening)
    {
        nothing.notLookedFor = "the watch looked for darkening";
        return nothing;
    }
    StreakTraceRequest request;
    request.patches = *overview.patches;
    for (const FrameOffset& offset : clip.offsets) request.offsets[offset.frameIndex] = QPoint(offset.x, offset.y);
    request.mask = settings.mask;
    request.ignoreAboveShare = settings.ignoreAboveShare;
    request.ignoreMarginPixels = settings.ignoreMarginPixels;
    request.minNoiseAdu = settings.minNoiseAdu;
    try { return traceStreaks(clip.frames, request); }
    catch (const MemoryLimitError&)
    {
        nothing.notLookedFor = "the RAM ceiling left no room for it";
        return nothing;
    }
    catch (const std::exception& ex)
    {
        nothing.notLookedFor = QString("it failed: %1").arg(QString::fromUtf8(ex.what()));
        return nothing;
    }
}

// Makes the clip's peak the strongest patch of the light that moves. False when it is that
// already. The detector kept its difference for the strongest patch of the clip only, so the
// one for the picture is taken from the clip's own frames.
bool showMovingLight(EventClip& clip, const PatchPoint& light, const ClipTrigger& trigger)
{
    DetectionSummary& peak = clip.peak;
    if (peak.ready && peak.frameIndex == light.frameIndex && peak.peakX == light.peak.x() && peak.peakY == light.peak.y()) return false;
    const auto at = std::find_if(clip.frames.begin(), clip.frames.end(), [&](const FramePtr& f) { return f->frameIndex == light.frameIndex; });
    if (at == clip.frames.end()) return false;
    const Frame& frame = **at;
    peak = {};
    peak.ready = peak.passed = true;
    peak.settings = trigger.settings;
    peak.change = trigger.settings.darkening ? ChangeKind::Fall : ChangeKind::Rise;
    peak.noiseFloor = trigger.noiseFloor;
    peak.frameIndex = light.frameIndex;
    peak.time = light.time;
    peak.timestampKnown = frame.timestampKnown;
    peak.testFlash = hasTestFlash(frame);
    peak.track = light.track;
    peak.peakSigma = light.sigma;
    peak.peakX = light.peak.x();
    peak.peakY = light.peak.y();
    peak.brightPixels = light.pixels;
    peak.boxX = light.box.x();
    peak.boxY = light.box.y();
    peak.boxWidth = light.box.width();
    peak.boxHeight = light.box.height();

    BudgetVector<float>& change = clip.peakDifference;
    change.clear();
    const std::vector<size_t> sky = framesOfSky(clip.frames.size(), static_cast<size_t>(at - clip.frames.begin()));
    if (sky.empty()) return true;
    try
    {
        change.assign(static_cast<size_t>(frame.width) * frame.height, 0.0f);
        const auto add = [&](const Frame& from, float share) {
            for (int y = 0; y < frame.height; ++y)
                for (int x = 0; x < frame.width; ++x)
                    change[static_cast<size_t>(y) * frame.width + x] += share * static_cast<float>(frameIntensity(from, x, y));
        };
        add(frame, 1);
        for (size_t position : sky) add(*clip.frames[position], -1.0f / static_cast<float>(sky.size()));
        peak.peakAdu = change[static_cast<size_t>(peak.peakY) * frame.width + peak.peakX];
    }
    catch (const MemoryLimitError&)
    {
        change.clear();
        clip.previewLimited = true;
    }
    return true;
}

// Feature-148: makes the pictures about a light that the search for faint meteors found: the
// brightest that each pixel was while it passed, less the frames before and after it.
void showFaintLight(EventClip& clip, const FaintStreak& streak)
{
    clip.peak = {};
    BudgetVector<float>& change = clip.peakDifference;
    change.clear();
    std::vector<const Frame*> with, before, after;
    for (const FramePtr& frame : clip.frames)
        (frame->frameIndex < streak.places.front().firstFrame ? before : frame->frameIndex > streak.places.back().lastFrame ? after : with)
            .push_back(frame.get());
    constexpr size_t kMost = 10; // On each side. More would only add the drift of the stars.
    std::vector<const Frame*> sky(before.end() - static_cast<std::ptrdiff_t>(std::min(kMost, before.size())), before.end());
    sky.insert(sky.end(), after.begin(), after.begin() + static_cast<std::ptrdiff_t>(std::min(kMost, after.size())));
    if (sky.empty() || with.empty()) return;
    const int width = with.front()->width, height = with.front()->height;
    try
    {
        change.assign(static_cast<size_t>(width) * height, 0.0f);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                double brightest = 0, dark = 0;
                for (const Frame* frame : with) brightest = std::max(brightest, static_cast<double>(frameIntensity(*frame, x, y)));
                for (const Frame* frame : sky) dark += frameIntensity(*frame, x, y);
                change[static_cast<size_t>(y) * width + x] = static_cast<float>(brightest - dark / static_cast<double>(sky.size()));
            }
    }
    catch (const MemoryLimitError&)
    {
        change.clear();
        clip.previewLimited = true;
    }
}

const StreakPlace& brightestPlace(const FaintStreak& streak)
{
    return *std::max_element(streak.places.begin(), streak.places.end(),
        [](const StreakPlace& a, const StreakPlace& b) { return a.sigma < b.sigma; });
}

uint64_t middleFrame(const StreakPlace& place) { return place.firstFrame + (place.lastFrame - place.firstFrame) / 2; }

OverviewRequest::FaintLight faintLightOf(const FaintStreak& streak)
{
    OverviewRequest::FaintLight light;
    for (const StreakPlace& place : streak.places)
        light.places.emplace_back(middleFrame(place), QPointF(place.x, place.y).toPoint());
    light.lengthPixels = std::hypot(streak.places[1].x - streak.places[0].x, streak.places[1].y - streak.places[0].y);
    return light;
}

void writeStreakTraces(QTextStream& out, const StreakTraces& traces, std::chrono::system_clock::time_point origin)
{
    if (!traces.notLookedFor.isEmpty())
    {
        out << "streak_traces: not looked for; " << traces.notLookedFor << "\n";
        return;
    }
    out << "streak_traces: paths=" << traces.paths.size() << " tried=" << traces.tried << " left_out=" << traces.leftOut
        << "; light in the clip's frames on the path of what the detector passed, from 2.5 sigma a pixel;"
           " detected=no: too faint for the detector; centre as in the patch lines, place on the sensor\n";
    for (size_t path = 0; path < traces.paths.size(); ++path)
        for (const TracePoint& point : traces.paths[path].points)
            out << "streak_trace: path=" << path + 1 << " frame_index=" << point.frameIndex
                << " after_s=" << QString::number(std::chrono::duration<double>(point.time - origin).count(), 'f', 6)
                << " centre=(" << QString::number(point.centre.x(), 'f', 2) << "," << QString::number(point.centre.y(), 'f', 2) << ")"
                << " place=(" << point.place.x() << "," << point.place.y() << ")"
                << " pixels=" << point.pixels
                << " length_px=" << QString::number(point.length, 'f', 1)
                << " peak_sigma=" << QString::number(point.sigma, 'f', 2)
                << " summed_sigma=" << QString::number(point.summedSigma, 'f', 2)
                << " detected=" << (point.detected ? "yes" : "no") << "\n";
}

// Feature-148: where the search for faint meteors saw each light, picture by picture.
void writeStreakPlaces(QTextStream& out, const EventClip& clip)
{
    const auto origin = clip.triggers.front().triggerTime;
    const auto after = [&](std::chrono::system_clock::time_point time) {
        return QString::number(std::chrono::duration<double>(time - origin).count(), 'f', 6);
    };
    if (std::none_of(clip.triggers.begin(), clip.triggers.end(), [](const ClipTrigger& t) { return t.kind == TriggerKind::Streak; })) return;
    out << "streak_places: what the search for faint meteors saw; a picture is the frames from first to last, added together;"
           " sigma is that of the whole picture, never of one of its frames; place on the sensor\n";
    for (const ClipTrigger& trigger : clip.triggers)
        if (trigger.kind == TriggerKind::Streak)
            for (const StreakPlace& place : trigger.streak.places)
                out << "streak_place: streak=" << QString("%1").arg(trigger.streak.id, 3, 10, QChar('0'))
                    << " first_frame=" << place.firstFrame << " last_frame=" << place.lastFrame
                    << " after_s=" << after(place.firstTime) << " last_after_s=" << after(place.lastTime)
                    << " place=(" << QString::number(place.x, 'f', 1) << "," << QString::number(place.y, 'f', 1) << ")"
                    << " sigma=" << QString::number(place.sigma, 'f', 1) << "\n";
}

bool videoLeftInRecording(const EventClip& clip)
{
    return !clip.captureSettings.recordingClipVideo && !clip.meteorOnly && !clip.stream.looped && !clip.frames.empty()
        && std::all_of(clip.frames.begin(), clip.frames.end(), [](const FramePtr& frame) { return isInRecording(*frame); });
}

TriggerPoint triggerPointOf(const ClipTrigger& trigger)
{
    TriggerPoint point;
    point.time = trigger.triggerTime;
    point.frameIndex = trigger.triggerFrameIndex;
    if (trigger.kind == TriggerKind::Manual)
    {
        point.change = TriggerPoint::Change::Manual;
        return point;
    }
    if (trigger.kind == TriggerKind::Faint)
    {
        point.change = TriggerPoint::Change::Faint;
        point.faintId = trigger.faint.id;
    }
    else if (trigger.kind == TriggerKind::Streak)
    {
        const FaintStreak& streak = trigger.streak;
        const StreakPlace &first = streak.places.front(), &last = streak.places.back();
        point.change = TriggerPoint::Change::Streak;
        point.faintId = streak.id;
        point.path = {{first.x, first.y}, {last.x, last.y}, streak.pixelsPerSecond,
            std::chrono::duration<double>(last.firstTime - first.firstTime).count(), streak.places.size(), {}};
    }
    else switch (trigger.change)
    {
    case ChangeKind::Rise: point.change = TriggerPoint::Change::Rise; break;
    case ChangeKind::Fall: point.change = TriggerPoint::Change::Fall; break;
    case ChangeKind::LargeRise: point.change = TriggerPoint::Change::WideRise; break;
    case ChangeKind::LargeFall: point.change = TriggerPoint::Change::WideFall; break;
    }
    point.peak = QPoint(trigger.peakX, trigger.peakY);
    if (trigger.boxWidth > 0 && trigger.boxHeight > 0)
        point.box = QRect(trigger.boxX, trigger.boxY, trigger.boxWidth, trigger.boxHeight);
    point.pixels = trigger.brightPixelCount;
    point.sigma = trigger.kind == TriggerKind::Streak ? trigger.streak.sigma : trigger.peakSigma;
    point.track = trigger.track;
    point.sensorOffset = QPoint(trigger.sensorDx, trigger.sensorDy);
    point.continuation = trigger.continuesPreviousClip;
    point.share = trigger.share;
    return point;
}

EventWriter::EventWriter(QObject* context, QString outputRoot, size_t maxQueuedBytes, Finished finished)
    : context_(context)
    , outputRoot_(std::move(outputRoot))
    , maxQueuedBytes_(maxQueuedBytes)
    , finished_(std::move(finished))
    , freeSpace_(freeBytesAt)
{
    meteorWorker_.setMaxThreadCount(1);
    thread_ = std::jthread([this](std::stop_token stopToken) {
        run(stopToken);
    });
}

EventWriter::~EventWriter()
{
    shutdown();
}

void EventWriter::setByteLimit(size_t bytes)
{
    {
        std::lock_guard lock(mutex_);
        maxQueuedBytes_ = bytes;
    }
    spaceAvailable_.notify_all();
}

void EventWriter::setBlockOnQueueFull(bool block)
{
    {
        std::lock_guard lock(mutex_);
        blockOnQueueFull_ = block;
    }
    spaceAvailable_.notify_all();
}

void EventWriter::setFlashSolveEnabled(bool enabled)
{
    flashSolveEnabled_.store(enabled, std::memory_order_release);
}

void EventWriter::waitForFlashSolves()
{
    std::unique_lock lock(flashSolveMutex_);
    flashSolveIdleCv_.wait(lock, [&] {
        return flashSolveEnded_ || (flashSolveQueue_.empty() && !flashSolveActive_);
    });
}

QString EventWriter::pendingWork() const
{
    std::scoped_lock lock(mutex_, flashSolveMutex_);
    // First, because the report waits for it.
    if (flashSolveActive_ || !flashSolveQueue_.empty()) return QStringLiteral("Finding the lunar coordinates of the last flash");
    if (busy_ || !queue_.empty()) return QStringLiteral("Writing observation files and reports");
    return {};
}

QString EventWriter::pendingClip(uint64_t lastClip) const
{
    const auto included = [lastClip](uint64_t number) { return number != 0 && number <= lastClip; };
    std::scoped_lock lock(mutex_, flashSolveMutex_);
    if (included(activeClip_)
        || std::any_of(queue_.begin(), queue_.end(), [&](const Job& job) { return included(job.clip.number); }))
        return QStringLiteral("saving a flash clip");
    if ((flashSolveActive_ && included(activeSolveClip_))
        || std::any_of(flashSolveQueue_.begin(), flashSolveQueue_.end(),
            [&](const PendingFlashSolve& job) { return included(job.outcome.clipNumber); }))
        return QStringLiteral("finding the lunar position of a saved flash clip");
    return {};
}

void EventWriter::setOutputRoot(QString outputRoot, bool sessionLayout)
{
    {
        std::lock_guard lock(mutex_);
        if (ended_) return;
        Job job;
        job.sessionLayout = sessionLayout;
        job.setOutputRoot = std::move(outputRoot);
        queue_.push_back(std::move(job));
    }
    ready_.notify_one();
}

void EventWriter::setFreeSpace(FreeSpace freeSpace)
{
    std::lock_guard lock(mutex_);
    freeSpace_ = std::move(freeSpace);
}

void EventWriter::setLocalLunarSolver(std::shared_ptr<LocalLunarSolver> solver)
{
    std::lock_guard lock(flashSolveMutex_);
    localLunarSolver_ = std::move(solver);
}

void EventWriter::setClipWritten(Finished written)
{
    std::lock_guard lock(mutex_);
    clipWritten_ = std::move(written);
}

void EventWriter::setFlashSolveFinished(FlashSolveFinished finished)
{
    std::lock_guard lock(flashSolveMutex_);
    flashSolveFinished_ = std::move(finished);
}

void EventWriter::enqueueFlashSolve(PendingFlashSolve job)
{
    if (job.htmlPaths.isEmpty())
        return;
    std::vector<PendingFlashSolve> evicted;
    bool ended = false;
    {
        std::lock_guard lock(flashSolveMutex_);
        ended = flashSolveEnded_;
        if (ended)
        {
            evicted.push_back(std::move(job));
        }
        else
        {
            if (!localLunarSolver_)
                localLunarSolver_ = std::make_shared<LocalLunarSolver>();
            // Keep at most 4 pending optional solve jobs so memory stays strictly bounded during bursts.
            // Feature-104: a flash that a group may wait for goes before a clip without one.
            constexpr size_t kMaxPendingFlashSolves = 4;
            const auto withoutFlash = [](const PendingFlashSolve& waiting) { return waiting.outcome.flashes.empty(); };
            const auto firstWithout = [&] { return std::find_if(flashSolveQueue_.begin(), flashSolveQueue_.end(), withoutFlash); };
            while (flashSolveQueue_.size() >= kMaxPendingFlashSolves)
            {
                auto leaves = firstWithout();
                if (leaves == flashSolveQueue_.end()) leaves = flashSolveQueue_.begin();
                evicted.push_back(std::move(*leaves));
                flashSolveQueue_.erase(leaves);
            }
            flashSolveQueue_.insert(withoutFlash(job) ? flashSolveQueue_.end() : firstWithout(), std::move(job));
            if (!flashSolveThread_.joinable())
            {
                flashSolveThread_ = std::jthread([this](std::stop_token st) { runFlashSolver(st); });
            }
        }
    }
    if (!evicted.empty())
    {
        const QString status = ended ? QStringLiteral("cancelled") : QStringLiteral("skipped_queue_full");
        const QString note = ended
            ? QStringLiteral("Offline lunar solve was cancelled when SeleneWatch closed.")
            : QStringLiteral("Skipped during a clip burst to keep evidence writing responsive.");
        for (const PendingFlashSolve& skipped : evicted)
        {
            (void)updateFlashSolveStatus(skipped.htmlPaths, status, note);
            if (!ended) deliverFlashOutcome(skipped.outcome);
        }
    }
    if (!ended)
        flashSolveCv_.notify_one();
}

void EventWriter::deliverFlashOutcome(FlashSolveOutcome outcome)
{
    // A clip without a number was recovered for a partner's flash. It is not an
    // observation of this station's own, so nothing is reported.
    if (outcome.clipNumber == 0 || !context_) return;
    FlashSolveFinished finished;
    {
        std::lock_guard lock(flashSolveMutex_);
        finished = flashSolveFinished_;
    }
    if (!finished) return;
    QMetaObject::invokeMethod(context_, [finished = std::move(finished), outcome = std::move(outcome)] { finished(outcome); },
        Qt::QueuedConnection);
}

void EventWriter::runFlashSolver(std::stop_token stopToken)
{
    while (true)
    {
        PendingFlashSolve job;
        std::shared_ptr<LocalLunarSolver> solver;
        {
            std::unique_lock lock(flashSolveMutex_);
            flashSolveCv_.wait(lock, [&] {
                return flashSolveEnded_ || stopToken.stop_requested() || !flashSolveQueue_.empty();
            });
            if (flashSolveEnded_ || stopToken.stop_requested())
                return;
            job = std::move(flashSolveQueue_.front());
            flashSolveQueue_.pop_front();
            solver = localLunarSolver_;
            flashSolveActive_ = true;
            activeSolveClip_ = job.outcome.clipNumber;
        }
        struct ActiveGuard
        {
            std::mutex& mutex;
            bool& active;
            std::condition_variable& idleCv;
            ~ActiveGuard()
            {
                {
                    std::lock_guard lock(mutex);
                    active = false;
                }
                idleCv.notify_all();
            }
        } activeGuard{flashSolveMutex_, flashSolveActive_, flashSolveIdleCv_};
        if (solver)
        {
            job.options.activeGeneration = &flashSolveGen_;
            job.options.expectedGeneration = flashSolveGen_.load(std::memory_order_acquire);
            FlashSolveOutcome outcome;
            (void)applyOfflineFlashSolve(job, *solver, &outcome);
            deliverFlashOutcome(std::move(outcome));
        }
    }
}

bool EventWriter::belowDiskReserve(const Job& job, ClipWriteResult& result) const
{
    const uint64_t reserve = job.clip.captureSettings.diskReserveBytes;
    if (reserve == 0) return false;
    FreeSpace freeSpace;
    {
        std::lock_guard lock(mutex_);
        freeSpace = freeSpace_;
    }
    const auto free = freeSpace ? freeSpace(outputRoot_) : std::nullopt;
    const uint64_t video = videoLeftInRecording(job.clip) ? 0 : job.payloadBytes;
    if (!free || *free >= reserve + video) return false;
    result.notSaved = "disk reserve";
    result.diskReserve = true;
    result.freeBytes = *free;
    return true;
}

WriterUsage EventWriter::usage() const
{
    std::lock_guard lock(mutex_);
    return usage_;
}

void EventWriter::submit(EventClip clip, std::optional<LockedLunarSolve> lockedSolve)
{
    const bool testSignal = containsTestSignal(clip);
    // Frames of a refused clip are released after the lock is dropped.
    std::vector<FramePtr> dropped;
    BudgetVector<float> droppedDifference;
    bool ended = false;
    size_t clipPayloadBytes = 0;
    for (const auto& frame : clip.frames) clipPayloadBytes += frame->data.capacity();
    clipPayloadBytes += clip.peakDifference.capacity() * sizeof(float);
    {
        std::unique_lock<std::mutex> lock(mutex_);
        if (blockOnQueueFull_ && !ended_ && clipPayloadBytes > 0)
        {
            // Wait while earlier clips occupy the writer queue. Once the queue
            // is empty (retainedBytes == 0), proceed so a single oversized clip
            // can never deadlock.
            spaceAvailable_.wait(lock, [&] {
                return ended_ || !blockOnQueueFull_ || usage_.retainedBytes == 0
                    || clipPayloadBytes <= maxQueuedBytes_ - std::min(maxQueuedBytes_, usage_.retainedBytes);
            });
        }
        if (ended_)
        {
            ended = true;
            dropped.swap(clip.frames);
        }
        else
        {
            Job job;
            job.containsTestSignal = testSignal;
            job.lockedSolve = std::move(lockedSolve);
            clip.writerByteLimit = maxQueuedBytes_;
            job.recordId = QUuid::createUuid().toString(QUuid::WithoutBraces);
            job.payloadBytes = clipPayloadBytes;
            if (job.payloadBytes > maxQueuedBytes_ - std::min(maxQueuedBytes_, usage_.retainedBytes))
            {
                job.notSavedReason = "writer busy";
                dropped.swap(clip.frames);
                droppedDifference.swap(clip.peakDifference);
                job.payloadBytes = 0;
            }
            usage_.retainedBytes += job.payloadBytes;
            if (job.payloadBytes) ++usage_.outstandingClips;
            job.clip = std::move(clip);
            queue_.push_back(std::move(job));
        }
    }

    if (ended)
    {
        // Nothing can be written or logged any more. The window is told.
        deliver(ClipWriteResult{{}, "the writer has stopped", true});
        return;
    }
    ready_.notify_one();
}

void EventWriter::logSessionStart(const StreamInfo& stream, const ObservingSite& site, const std::string& clockRecord,
    bool testingTools)
{
    bool ended = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (ended_)
        {
            ended = true;
        }
        else
        {
            Job job;
            job.sessionStart = SessionStart{std::chrono::system_clock::now(), stream, site, clockRecord, testingTools};
            queue_.push_back(std::move(job));
        }
    }

    if (ended)
    {
        deliver(ClipWriteResult{{}, {}, true});
        return;
    }
    ready_.notify_one();
}

void EventWriter::finishReport(QString folder, std::function<void(QString, QString)> finished, bool afterSolves)
{
    {
        std::lock_guard lock(mutex_);
        if (!ended_)
        {
            Job job;
            job.folder = std::move(folder);
            job.reportFinished = std::move(finished);
            job.afterSolves = afterSolves;
            queue_.push_back(std::move(job));
            ready_.notify_one();
            return;
        }
    }
    deliverReport(std::move(finished), {}, QStringLiteral("The event writer has stopped."));
}

void EventWriter::afterQueued(std::function<void()> finished)
{
    {
        std::lock_guard lock(mutex_);
        if (!ended_)
        {
            Job job;
            job.drained = std::move(finished);
            queue_.push_back(std::move(job));
            ready_.notify_one();
            return;
        }
    }
    finished();
}

void EventWriter::logRecord(QString lines, QString folder, QString fileName)
{
    bool ended = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (ended_) ended = true;
        else
        {
            Job job;
            job.recordLines = std::move(lines);
            job.folder = std::move(folder);
            job.fileName = std::move(fileName);
            queue_.push_back(std::move(job));
        }
    }
    if (ended)
    {
        deliver(ClipWriteResult{{}, {}, true});
        return;
    }
    ready_.notify_one();
}

void EventWriter::logGuiding(QString lines, std::optional<GuidePulseRecord> pulse, std::optional<GuideStateRecord> state)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (ended_)
        {
            if (!lines.isEmpty()) ++usage_.guidingWriteFailures;
            return;
        }
        Job job;
        job.guiding = true;
        job.guidingLines = std::move(lines);
        job.pulse = std::move(pulse);
        job.guideState = std::move(state);
        queue_.push_back(std::move(job));
    }
    ready_.notify_one();
}

bool EventWriter::duringMountCorrection(std::chrono::system_clock::time_point time) const
{
    for (const GuidePulseRecord& pulse : pulses_)
    {
        const auto end = pulse.start + std::chrono::milliseconds{pulse.milliseconds}
            + std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::duration<double>(pulse.settleSeconds));
        if (time >= pulse.start && time <= end) return true;
    }
    return false;
}

void EventWriter::shutdown()
{
    // First, so that a report still to be written does not wait for them and says so.
    cancelFlashSolves();
    if (thread_.joinable())
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            thread_.request_stop();
        }
        ready_.notify_all();
        thread_.join();
    }
    meteorWorker_.waitForDone();
}

void EventWriter::cancelFlashSolves()
{
    std::deque<PendingFlashSolve> cancelledJobs;
    {
        std::lock_guard<std::mutex> lock(flashSolveMutex_);
        flashSolveEnded_ = true;
        cancelledJobs = std::move(flashSolveQueue_);
        flashSolveQueue_.clear();
        ++flashSolveGen_;
        if (flashSolveThread_.joinable())
            flashSolveThread_.request_stop();
    }
    flashSolveCv_.notify_all();
    flashSolveIdleCv_.notify_all();
    if (flashSolveThread_.joinable())
        flashSolveThread_.join();
    for (const PendingFlashSolve& job : cancelledJobs)
    {
        (void)updateFlashSolveStatus(job.htmlPaths, QStringLiteral("cancelled"),
            QStringLiteral("Offline lunar solve was cancelled when SeleneWatch closed."));
    }
}

void EventWriter::deliver(const ClipWriteResult& result)
{
    QMetaObject::invokeMethod(context_, [done = finished_, result] {
        done(result);
    }, Qt::QueuedConnection);
}

void EventWriter::deliverReport(std::function<void(QString, QString)> done, const QString& path, const QString& error)
{
    if (done)
        QMetaObject::invokeMethod(context_, [done = std::move(done), path, error] {
            done(path, error);
        }, Qt::QueuedConnection);
}

void EventWriter::run(std::stop_token stopToken)
{
    // An exception here is outside the writing of any one clip. It ends the
    // thread, and the window is told that the record has stopped.
    try
    {
        writeQueuedJobs(stopToken);
    }
    catch (const std::exception& ex)
    {
        try
        {
            deliver(ClipWriteResult{{}, QString::fromUtf8(ex.what()), true});
        }
        catch (...)
        {
        }
    }
    catch (...)
    {
        try
        {
            deliver(ClipWriteResult{{}, "the event writer failed", true});
        }
        catch (...)
        {
        }
    }

    // From here on submit refuses. What is still queued is let go.
    std::deque<Job> abandoned;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ended_ = true;
        busy_ = false;
        activeClip_ = 0;
        abandoned.swap(queue_);
        usage_.retainedBytes = 0;
        usage_.outstandingClips = 0;
    }
    spaceAvailable_.notify_all();
    for (auto& job : abandoned)
    {
        if (job.drained) job.drained();
        if (job.reportFinished)
            deliverReport(std::move(job.reportFinished), {}, QStringLiteral("The event writer has stopped."));
    }
}

void EventWriter::writeQueuedJobs(std::stop_token stopToken)
{
    for (;;)
    {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            busy_ = false;
            activeClip_ = 0;
            ready_.wait(lock, [&] {
                return stopToken.stop_requested() || !queue_.empty();
            });
            if (queue_.empty())
            {
                return;
            }
            job = std::move(queue_.front());
            queue_.pop_front();
            busy_ = true;
            activeClip_ = job.clip.number;
        }

        if (job.drained)
        {
            job.drained();
            continue;
        }

        if (job.reportFinished)
        {
            QString path;
            QString error;
            try
            {
                meteorWorker_.waitForDone();
                if (job.afterSolves) waitForFlashSolves();
                path = writeNightlyReport(job.folder, error);
            }
            catch (const std::exception& ex)
            {
                error = QString::fromUtf8(ex.what());
            }
            catch (...)
            {
                error = QStringLiteral("The nightly report could not be written.");
            }
            deliverReport(std::move(job.reportFinished), path, error);
            continue;
        }

        if (job.setOutputRoot)
        {
            sessionLayout_ = job.sessionLayout;
            if (outputRoot_ != *job.setOutputRoot)
            {
                outputRoot_ = std::move(*job.setOutputRoot);
                pulses_.clear();
                guideStates_.clear();
            }
            continue;
        }

        // Guiding lines are not part of the candidate record; a failure is counted.
        // The records are kept for the clips that follow, newest last.
        if (job.guiding)
        {
            // Each list keeps 15 minutes before its newest record; a recording's
            // frame times can be years old.
            constexpr auto kKeep = std::chrono::minutes{15};
            if (job.pulse) pulses_.push_back(*job.pulse);
            if (job.guideState) guideStates_.push_back(*job.guideState);
            while (!pulses_.empty() && pulses_.front().start < pulses_.back().start - kKeep) pulses_.pop_front();
            while (!guideStates_.empty() && guideStates_.front().time < guideStates_.back().time - kKeep) guideStates_.pop_front();
            if (!job.guidingLines.isEmpty() && !appendLog(job.guidingLines, "guiding.txt"))
            {
                std::lock_guard lock(mutex_);
                ++usage_.guidingWriteFailures;
            }
            continue;
        }

        // Record lines that are not about a clip; a failure breaks the record.
        if (!job.recordLines.isEmpty())
        {
            if (!appendLog(job.recordLines, job.fileName, job.folder)) deliver(ClipWriteResult{{}, {}, true});
            continue;
        }

        // A session_start line is reported only when it could not be written.
        const ClipWriteResult result = process(job);
        Finished written;
        {
            std::lock_guard lock(mutex_);
            usage_.retainedBytes -= job.payloadBytes;
            if (job.payloadBytes) --usage_.outstandingClips;
            written = clipWritten_;
        }
        if (written && !job.sessionStart) written(result);
        if (job.payloadBytes) spaceAvailable_.notify_all();
        if (!job.sessionStart || result.recordFailed)
        {
            deliver(result);
        }
    }
}

ClipWriteResult EventWriter::process(Job& job)
{
    ClipWriteResult result;
    result.runId = job.clip.runId;
    result.clipNumber = job.clip.number;
    result.collabEventId = QString::fromStdString(job.clip.collabEventId);
    result.memoryLimited = job.clip.endReason == "clip memory allowance";

    if (job.sessionStart)
    {
        firedPixels_.clear();
        result.recordFailed = !appendSessionStart(*job.sessionStart);
        return result;
    }

    // Flush discovery before touching clip data. A killed write leaves this
    // pending record, with no outcome, rather than erasing the candidate.
    result.recordFailed = !appendCandidates(job, result, true);

    if (!job.notSavedReason.isEmpty())
    {
        result.notSaved = job.notSavedReason;
    }
    else if (belowDiskReserve(job, result))
    {
        // The candidates are logged below, as not saved.
    }
    else
    {
        // One clip that cannot be written is one failed clip. The writer goes on.
        try
        {
            QString error;
            const QString folder = writeClip(job.clip, error, result.group, result.groupFacts,
                job.lockedSolve ? &*job.lockedSolve : nullptr);
            if (error.isEmpty())
            {
                result.folder = folder;
                const auto& trigger = job.clip.triggers.front();
                if (trigger.timestampKnown) result.captureUtc = trigger.triggerTime;
                else result.relativeSeconds = sourceOffsetText(trigger.triggerTime);
                result.fallbackTiming = trigger.fallbackTiming;
            }
            else
            {
                result.notSaved = error;
            }
        }
        catch (const std::exception& ex)
        {
            result.notSaved = QString::fromUtf8(ex.what());
        }
        catch (...)
        {
            result.notSaved = "unknown error while writing the clip";
        }
    }

    // The frames are not needed for the log line.
    job.clip.frames.clear();
    job.clip.peakDifference.clear();

    if (!appendCandidates(job, result, false))
    {
        result.recordFailed = true;
    }
    if (sessionLayout_ && job.clip.meteorOnly && job.clip.captureSettings.target == Target::Sky
        && !result.folder.isEmpty() && !result.recordFailed && !job.containsTestSignal
        && std::none_of(job.clip.triggers.begin(), job.clip.triggers.end(),
            [](const ClipTrigger& t) { return t.kind == TriggerKind::Manual; }))
    {
        try
        {
            const QFileInfo saved(QDir(result.folder).filePath("event.ser"));
            if (saved.isFile() && saved.size() > 0)
            {
                // A busy worker means keep this clip without review.
                const auto budget = job.clip.peakDifference.get_allocator().budget;
                meteorWorker_.tryStart([saved, budget] {
                    try { filterNewSkyClip(saved, budget); }
                    catch (...) { /* A review failure must not stop acquisition. */ }
                });
            }
        }
        catch (...) { /* The clip and its journal entry are already complete. */ }
    }
    return result;
}

QString EventWriter::writeClip(EventClip& clip, QString& error, QString& group, QString& groupFacts,
    const LockedLunarSolve* lockedSolve)
{
    if (clip.triggers.empty())
    {
        error = "the clip has no trigger";
        return {};
    }

    const auto writtenAt = std::chrono::system_clock::now();
    const auto folderTime = clip.triggers.front().timestampKnown ? clip.triggers.front().triggerTime : writtenAt;
    const QString folder = createUniqueOutputFolder(sessionLayout_ ? QDir(outputRoot_).filePath("clips") : outputRoot_, utcStamp(folderTime), error);
    if (folder.isEmpty())
    {
        return {};
    }

    const QDir dir(folder);
    QFile note(dir.filePath("event.txt"));
    if (!note.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        error = QString("could not write event.txt in %1").arg(folder);
        return {};
    }

    // Fit the detector record before labelling individual flashes. Keep
    // this description if the overview cannot be made.
    OverviewRequest overviewInput = overviewRequest(clip);
    const std::optional<StreakTraces> traces = tracesIn(clip, overviewInput);
    if (traces) overviewInput.traces = traces->paths;
    ClipDescription description = describeClip(overviewInput.triggers, {}, overviewInput.arcsecPerPixel,
        overviewInput.trackRules, overviewInput.patches, overviewInput.traces);
    const ClipTrigger& shown = shownTrigger(clip, description);
    const bool peakOfPath = description.movingPeak && showMovingLight(clip, *description.movingPeak, shown);
    if (peakOfPath)
    {
        overviewInput.peakFrameIndex = clip.peak.frameIndex;
        overviewInput.peakPoint = description.movingPeak->peak;
    }
    const bool aboutStreak = shown.kind == TriggerKind::Streak;
    if (aboutStreak)
    {
        showFaintLight(clip, shown.streak);
        const StreakPlace& brightest = brightestPlace(shown.streak);
        overviewInput.peakFrameIndex = middleFrame(brightest);
        overviewInput.peakPoint = QPointF(brightest.x, brightest.y).toPoint();
        overviewInput.faintLight = faintLightOf(shown.streak);
        overviewInput.referenceTime = shown.triggerTime;
    }
    overviewInput.caption = overviewCaption(clip, shown, std::any_of(clip.triggers.begin(), clip.triggers.end(),
        [this](const ClipTrigger& t) { return t.timestampKnown && duringMountCorrection(t.triggerTime); }));
    {
        QTextStream out(&note);
        out << "software: SeleneWatch " << SELENEWATCH_VERSION << "\n";
        out << "mode: " << targetName(clip.captureSettings.target) << "\n";
        if (clip.meteorOnly) out << "meteor_only: yes\n";
        out << "written_at_utc: " << utcText(writtenAt) << "\n";
        writeStreamLines(out, clip.stream, clip.frames.empty() ? nullptr : clip.frames.front().get());
        // Feature-14: where and with what, how far to trust the times, and
        // the continuous recording this clip fell in.
        writeSiteLines(out, clip.site);
        out << "clock_check: " << (clip.clockRecord.empty() ? QString("not made") : QString::fromStdString(clip.clockRecord)) << "\n";
        // Feature-79: the width a point of light has tonight, and the
        // sharpness limit the flash triggers below were judged by. Feature-92:
        // without a width, the diffraction limit or the one-pixel floor.
        const SharpnessLimit sharpness = sharpnessLimit(clip.pointWidth, clip.site);
        if (clip.captureSettings.target == Target::Moon)
        {
            out << "point_width: ";
            if (!clip.pointWidth.known()) out << "not known;";
            else
                out << "fwhm_px=" << QString::number(clip.pointWidth.fwhmPixels, 'f', 2)
                    << " source=" << QString::fromStdString(clip.pointWidth.source)
                    << " detail=\"" << QString::fromStdString(clip.pointWidth.detail).replace('"', '\'') << "\"";
            out << " limit_fwhm_px=" << QString::number(sharpness.fwhmPixels, 'f', 2)
                << " limit_peak_share=" << QString::number(*sharpness.share, 'f', 3)
                << (sharpness.diffraction ? " limit=diffraction" : !sharpness.widthKnown ? " limit=one_pixel" : "");
            out << "\n";
        }
        out << "frame_intervals: " << timingText(measureFrameTiming(clip.frames, !clip.frames.empty() && !clip.frames.front()->replayed &&
            clip.frames.front()->steadyTimestamp != std::chrono::steady_clock::time_point{})) << "\n";
        if (!clip.duringRecording.empty())
            out << "during_recording: " << QString::fromStdString(clip.duringRecording) << "\n";
        if (!clip.collabOrigin.empty())
            out << "collab_origin: " << QString::fromStdString(clip.collabOrigin) << "\n";
        writeTestSignalLines(out, clip);
        out << "triggers: " << clip.triggers.size() << "\n";
        // Feature-79: a flash trigger's place on the frames around it.
        const auto flashSpot = [&clip](const ClipTrigger& t) {
            return clip.captureSettings.target == Target::Moon && t.kind == TriggerKind::Automatic
                && t.change == ChangeKind::Rise && !t.settings.darkening && !t.continuesPreviousClip;
        };
        std::vector<std::pair<int, int>> firedHere;
        for (size_t i = 0; i < clip.triggers.size(); ++i)
        {
            const ClipTrigger& trigger = clip.triggers[i];
            out << "trigger: " << triggerFields(trigger)
                << " trigger_time=" << captureUtcText(trigger.triggerTime, trigger.timestampKnown);
            if (!trigger.timestampKnown) out << " relative_s=" << sourceOffsetText(trigger.triggerTime);
            if (trigger.fallbackTiming) out << " timing_estimated=yes";
            if (trigger.timestampKnown && duringMountCorrection(trigger.triggerTime)) out << " during_mount_correction=yes";
            if (flashSpot(trigger))
            {
                // Patches of one large flash lie close together; another
                // spot on the frame counts only when it is further away.
                const int spots = 1 + static_cast<int>(std::count_if(clip.triggers.begin(), clip.triggers.end(),
                    [&](const ClipTrigger& o) {
                        return flashSpot(o) && o.triggerFrameIndex == trigger.triggerFrameIndex
                            && std::hypot(o.peakX - trigger.peakX, o.peakY - trigger.peakY) > kSeparateSpotPixels;
                    }));
                const int earlier = static_cast<int>(std::count_if(firedPixels_.begin(), firedPixels_.end(),
                    [&](const auto& p) { return std::abs(p.first - trigger.peakX) <= 1 && std::abs(p.second - trigger.peakY) <= 1; }));
                const SpotCheck check = checkSpot(clip.frames, trigger.triggerFrameIndex, trigger.peakX, trigger.peakY,
                    trigger.settings.ignoreAboveShare);
                SpotVerdict verdict = judgeSpot(check, spots, earlier, sharpness);
                if (description.onMovingTrack(i)) verdict.label = SpotLabel::MovingTrack;
                out << " spot_label=" << spotLabelName(verdict.label);
                if (check.measured)
                    out << " spot_frames=" << check.framesLit << " spot_before=" << (check.litBefore ? "yes" : "no")
                        << " spot_after=" << (check.litAfter ? "yes" : "no")
                        << " spot_positive_adu=" << check.positiveAdu << " spot_net_adu=" << check.netAdu
                        << " spot_threshold_adu=" << check.thresholdAdu
                        << " spot_neighbours_available=" << (check.adjacentFramesAvailable ? "yes" : "no")
                        << " spot_peak_share=" << QString::number(check.peakShare, 'f', 3)
                        << " spot_elongation=" << QString::number(check.elongation, 'f', 2)
                        << " spot_drift_px=" << QString::number(check.drift, 'f', 1)
                        << " spot_saturated_px=" << check.saturatedPixels
                        << (check.glareDistance ? QString(" spot_glare_px=%1").arg(*check.glareDistance) : QString());
                out << " spots_on_frame=" << spots << " pixel_fired_before=" << earlier
                    << " spot_facts=\"" << QString(verdict.facts).replace('"', '\'') << "\"";
                firedHere.emplace_back(trigger.peakX, trigger.peakY);
            }
            out << "\n";
        }
        if (firedPixels_.size() < 100000) firedPixels_.insert(firedPixels_.end(), firedHere.begin(), firedHere.end());
        // Feature-75: what the detector followed, frame by frame. The report
        // groups the clip from these lines without opening the SER.
        if (overviewInput.patches)
        {
            const auto& points = *overviewInput.patches;
            int omitted = 0;
            for (const FramePatches& entry : clip.patches) omitted += entry.omitted;
            out << "patch_records: frames=" << clip.patches.size() << " patches=" << points.size()
                << " omitted=" << omitted << "; the detector's passing patches, the strongest "
                << FlashDetector::kMaxRecordedPatches << " a frame; after_s counts from the first trigger;"
                   " centre in the detector's reference coordinates\n";
            const auto origin = clip.triggers.front().triggerTime;
            for (const PatchPoint& point : points)
                out << "patch: frame_index=" << point.frameIndex
                    << " after_s=" << QString::number(std::chrono::duration<double>(point.time - origin).count(), 'f', 6)
                    << " track=" << point.track
                    << " peak=(" << point.peak.x() << "," << point.peak.y() << ")"
                    << " centre=(" << QString::number(point.centre.x(), 'f', 2) << "," << QString::number(point.centre.y(), 'f', 2) << ")"
                    << " box=(" << point.box.x() << "," << point.box.y() << "," << point.box.width() << "," << point.box.height() << ")"
                    << " pixels=" << point.pixels
                    << " peak_sigma=" << QString::number(point.sigma, 'f', 2)
                    << " length_px=" << QString::number(point.length, 'f', 1)
                    << " elongation=" << QString::number(point.elongation, 'f', 2)
                    << " triggered=" << (point.triggered ? "yes" : "no") << "\n";
        }
        if (traces) writeStreakTraces(out, *traces, clip.triggers.front().triggerTime);
        writeStreakPlaces(out, clip);
        writeGuidingLines(out, clip, pulses_, guideStates_);
        out << "detector: per-pixel sigma / compact patch\n";
        out << "reference_policy: update background outside passing patch boxes plus one pixel; clip collection does not hold learning\n";
        out << "persistence_policy: adjacent/overlapping patches inherit state; separate patches trigger independently\n";
        const auto& firstSettings = clip.triggers.front().settings;
        out << "detector_settings_scope: first trigger\n";
        out << "reference_time_constant_seconds: " << QString::number(firstSettings.referenceTimeConstantSeconds, 'g', 17) << "\n";
        out << "max_patch_box_ratio: " << QString::number(firstSettings.maxPatchBoxRatio, 'g', 17) << "\n";
        out << "min_noise_adu: " << QString::number(firstSettings.minNoiseAdu, 'g', 17) << "\n";
        out << "frames_before: " << clip.framesBefore << "\n";
        out << "frames_after: " << clip.framesAfter << "\n";
        if (videoLeftInRecording(clip))
            out << "video_not_saved: first_frame=" << clip.frames.front()->frameIndex << " last_frame=" << clip.frames.back()->frameIndex
                << "; the frames are in the recording that was played, named by source\n";
        out << "capture_history_seconds: " << clip.captureSettings.historySeconds << "\n";
        out << "capture_post_seconds: " << clip.captureSettings.postSeconds << "\n";
        out << "capture_max_post_seconds: " << clip.captureSettings.maxPostSeconds << "\n";
        out << "memory_limit_bytes: " << clip.captureSettings.memoryBytes << "\n";
        out << "history_available_seconds: " << clip.availableHistorySeconds << "\n";
        out << "history_byte_limit: " << clip.historyByteLimit << "\n";
        out << "collection_byte_limit: " << clip.collectionByteLimit << "\n";
        out << "writer_byte_limit: " << clip.writerByteLimit << "\n";
        out << "collection_end: " << QString::fromStdString(clip.endReason) << "\n";
        out << "disk_reserve_bytes: " << clip.captureSettings.diskReserveBytes << "\n";
        if (clip.continuesClipTriggeredAt)
            out << "continues_clip: " << utcStamp(*clip.continuesClipTriggeredAt) << "\n";
        for (const ReleaseRecord& release : clip.releases)
        {
            out << "released_to_background: frame_index=" << release.frameIndex << " utc=" << captureUtcText(release.time, release.timestampKnown);
            if (!release.timestampKnown) out << " relative_s=" << sourceOffsetText(release.time);
            out << "\n";
        }
        out << "difference_memory_limited: " << (clip.previewLimited ? "yes" : "no") << "\n";
        out << "frames:\n";
        for (size_t i = 0; i < clip.frames.size(); ++i)
        {
            const Frame& frame = *clip.frames[i];
            if (frame.timestampKnown)
            {
                out << frameFileName(i) << " " << frame.frameIndex << " " << utcText(frame.timestamp)
                    << " ser_utc_ticks=" << timeToSerTicks(frame.timestamp);
            }
            else
            {
                out << frameFileName(i) << " " << frame.frameIndex << " unknown"
                    << " relative_s=" << sourceOffsetText(frame.timestamp);
            }
            if (frame.fallbackTiming) out << " timing_estimated=yes";
            if (frame.blip)
            {
                out << " test_blip=" << frame.blip->firstFrameIndex << " blip_frame=" << frame.blip->frameNumber;
            }
            if (frame.syntheticFlash)
            {
                out << " synthetic_flash";
            }
            if (frame.testSource) out << " test_source";
            if (frame.sourceDroppedFrames) out << " sdk_dropped_frames=" << *frame.sourceDroppedFrames;
            else if (!clip.stream.sdkVersion.empty()) out << " sdk_dropped_frames=unknown";
            if (!clip.stream.sdkVersion.empty())
                out << " host_steady_ns=" << std::chrono::duration_cast<std::chrono::nanoseconds>(frame.steadyTimestamp.time_since_epoch()).count();
            out << "\n";
            if (i > 0 && frame.frameIndex > clip.frames[i - 1]->frameIndex + 1)
            {
                out << "gap: after=" << clip.frames[i - 1]->frameIndex << " before=" << frame.frameIndex
                    << " missing=" << frame.frameIndex - clip.frames[i - 1]->frameIndex - 1 << "\n";
            }
        }
        out.flush();
        if (out.status() != QTextStream::Ok || !note.flush())
        {
            error = "could not write clip metadata";
            return {};
        }
    }
    note.close();

    if (clip.frames.empty())
    {
        error = "the clip has no frames";
        return {};
    }
    if (!videoLeftInRecording(clip) && !writeVideo(clip, dir, folderTime, error)) return {};

    // Feature-12: the overview needs every frame, so it is made before the
    // frames are released. A review aid must not cost the evidence: when it
    // cannot be made, the clip is still complete and says why.
    ClipOverview overviewData;
    bool hasOverviewData = false;
    const QString overviewNote = writeOverview(clip, folder, overviewInput, description, &overviewData);
    QString comparisonNote;
    try { comparisonNote = writeFrameComparisons(dir, clip); }
    catch (const std::exception&) { comparisonNote = "could not render all frame comparisons"; }
    PendingFlashSolve pendingFlashSolve;
    QStringList flashSupport;
    QString lockedCoordNote;
    const QString photometryNote = writeFlashPhotometry(dir, clip, nullptr, &pendingFlashSolve, &flashSupport,
        lockedSolve, &lockedCoordNote);
    if (!pendingFlashSolve.htmlPaths.isEmpty() && flashSolveEnabled_.load(std::memory_order_acquire))
        enqueueFlashSolve(std::move(pendingFlashSolve));
    else
    {
        (void)updateFlashSolveStatus(pendingFlashSolve.htmlPaths, QStringLiteral("disabled"),
            QStringLiteral("Offline lunar plate solve disabled (--no-lunar-solve)."));
        deliverFlashOutcome(std::move(pendingFlashSolve.outcome));
    }
    group = groupName(description.group);
    groupFacts = description.facts;
    hasOverviewData = overviewData.mainPosition < clip.frames.size();

    QString previewGifNote;
    std::vector<QImage> previewGifFrames = preparePreviewGifFrames(
        clip, hasOverviewData ? &overviewData : nullptr, description, 512, previewGifNote);

    // A find of the faint search has its brightest frame as its trigger, and may be lit before it.
    const ClipTrigger& featured = aboutStreak ? shown : featuredTrigger(clip);
    const bool aboutFaint = isFaintFind(featured) && !clip.peak.ready;
    const uint64_t onset = !aboutFaint ? clip.triggers.front().onsetFrameIndex
        : featured.faint.firstLitFrame ? featured.faint.firstLitFrame : featured.onsetFrameIndex;
    FramePtr baseline;
    for (const FramePtr& frame : clip.frames)
    {
        if (frame->frameIndex < onset) baseline = frame;
    }
    const ClipTrigger& peakTrigger = aboutFaint ? featured : *std::max_element(clip.triggers.begin(), clip.triggers.end(),
        [](const ClipTrigger& a, const ClipTrigger& b) { return a.brightPixelCount < b.brightPixelCount; });
    const auto peakFrame = std::find_if(clip.frames.begin(), clip.frames.end(), [&](const FramePtr& frame) {
        return frame->frameIndex == (clip.peak.ready ? clip.peak.frameIndex
            : aboutStreak ? *overviewInput.peakFrameIndex : peakTrigger.triggerFrameIndex);
    });
    const FramePtr peak = peakFrame == clip.frames.end() ? clip.frames.front() : *peakFrame;
    // Metadata and native evidence are closed. Retain just the two frames
    // needed for display previews, freeing the remaining payload promptly.
    clip.frames.clear();
    const MemoryBudget budget = peak->data.get_allocator().budget;
    QString baselinePreviewNote, peakPreviewNote, differencePreviewNote;
    try
    {
        QImage baselineImage;
        if (baseline)
        {
            baselineImage = frameToPreviewImage(*baseline);
        }
        else
        {
            baselineImage = makeBudgetImage(peak->width, peak->height, QImage::Format_RGB32, budget);
            baselineImage.fill(Qt::black);
            QPainter painter(&baselineImage);
            painter.setPen(Qt::yellow);
            painter.drawText(baselineImage.rect(), Qt::AlignCenter, "No pre-onset baseline frame");
        }
        if (baselineImage.isNull() || !baselineImage.save(dir.filePath("01_baseline.png"), "PNG"))
            baselinePreviewNote = "not written: could not write 01_baseline.png";
    }
    catch (const MemoryLimitError&)
    {
        baselinePreviewNote = "not written: RAM limit reached";
    }
    catch (const std::exception& ex)
    {
        baselinePreviewNote = QString("not written: %1").arg(ex.what());
    }

    try
    {
        const QImage peakImage = frameToPreviewImage(*peak);
        if (peakImage.isNull() || !peakImage.save(dir.filePath("02_event_peak.png"), "PNG"))
            peakPreviewNote = "not written: could not write 02_event_peak.png";
    }
    catch (const MemoryLimitError&)
    {
        peakPreviewNote = "not written: RAM limit reached";
    }
    catch (const std::exception& ex)
    {
        peakPreviewNote = QString("not written: %1").arg(ex.what());
    }

    try
    {
        QImage difference = makeBudgetImage(peak->width, peak->height, QImage::Format_RGB32, budget);
        difference.fill(Qt::black);
        if (clip.peakDifference.size() == static_cast<size_t>(peak->width) * peak->height)
        {
            const bool peakFall = clip.peak.change == ChangeKind::Fall;
            float maximum = 0.001f;
            QRect streakBox;
            if (aboutStreak)
            {
                // A faint light would be lost beside a hot pixel or a lamp elsewhere.
                const SkyPath path = triggerPointOf(shown).path;
                streakBox = QRectF(path.from, path.to).normalized().adjusted(-8, -8, 8, 8).toAlignedRect() & difference.rect();
                for (int y = streakBox.top(); y <= streakBox.bottom(); ++y)
                    for (int x = streakBox.left(); x <= streakBox.right(); ++x)
                        maximum = std::max(maximum, clip.peakDifference[static_cast<size_t>(y) * peak->width + x]);
            }
            else for (float v : clip.peakDifference) maximum = std::max(maximum, peakFall ? -v : v);
            for (int y = 0; y < peak->height; ++y)
            {
                auto* row = reinterpret_cast<QRgb*>(difference.scanLine(y));
                for (int x = 0; x < peak->width; ++x)
                {
                    const float signedDelta = clip.peakDifference[static_cast<size_t>(y) * peak->width + x];
                    const int value = static_cast<int>(std::clamp((peakFall ? -signedDelta : signedDelta)
                        * 255.0f / maximum, 0.0f, 255.0f));
                    row[x] = qRgb(value, value, value);
                }
            }
            QPainter painter(&difference);
            painter.setPen(QPen(Qt::red, 1));
            if (aboutStreak)
            {
                painter.drawRect(streakBox);
                painter.drawText(8, 18, "Brightest while the light passed, less the frames before and after; display scaled");
            }
            else painter.drawRect(QRect(clip.peak.boxX, clip.peak.boxY, clip.peak.boxWidth, clip.peak.boxHeight));
            if (!aboutStreak) painter.drawText(8, 18, QString(peakOfPath
                ? "Difference from frames before and after; peak %1 sigma; display scaled" : peakFall
                ? "Pre-update reference fall; peak %1 sigma; display scaled"
                : "Pre-update reference difference; peak %1 sigma; display scaled")
                .arg(clip.peak.peakSigma, 0, 'f', 1));
        }
        else
        {
            QPainter painter(&difference);
            painter.setPen(Qt::yellow);
            painter.drawText(difference.rect(), Qt::AlignCenter, clip.previewLimited
                ? "Reference difference not retained: RAM limit" : "No measured reference difference available");
        }
        if (!difference.save(dir.filePath("03_diff_annotated.png"), "PNG"))
            differencePreviewNote = "not written: could not write 03_diff_annotated.png";
    }
    catch (const MemoryLimitError&)
    {
        differencePreviewNote = "not written: RAM limit reached";
    }
    catch (const std::exception& ex)
    {
        differencePreviewNote = QString("not written: %1").arg(ex.what());
    }

    if (previewGifNote.isEmpty())
    {
        EventPreviewGifOptions gifOptions;
        gifOptions.fps = 4;
        gifOptions.maxLongEdge = 512;
        gifOptions.maxBytes = 512 * 1024;
        int gifW = 0, gifH = 0;
        qint64 gifBytes = 0;
        QString gifErr;
        if (encodeEventPreviewGif(previewGifFrames, dir.filePath("04_event_preview.gif"),
                gifOptions, gifErr, &gifW, &gifH, &gifBytes))
        {
            previewGifNote = QString("04_event_preview.gif frames=%1 size=%2x%3 bytes=%4 fps=%5; display only, not evidence")
                .arg(previewGifFrames.size()).arg(gifW).arg(gifH).arg(gifBytes).arg(gifOptions.fps);
        }
        else
        {
            previewGifNote = QString("not written: %1").arg(gifErr);
        }
    }
    previewGifFrames.clear();

    // Record precisely which frames the display previews represent.
    if (!note.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
    {
        error = "could not finish clip metadata";
        return {};
    }
    {
        QTextStream out(&note);
        out << "baseline_frame_index: " << (baseline ? QString::number(baseline->frameIndex) : "unavailable") << "\n";
        if (!baselinePreviewNote.isEmpty()) out << "baseline_preview: " << baselinePreviewNote << "\n";
        out << "peak_preview_frame_index: " << peak->frameIndex << "\n";
        if (!peakPreviewNote.isEmpty()) out << "peak_preview: " << peakPreviewNote << "\n";
        out << "peak_preview_role: " << (peakOfPath ? "strongest patch of the light that moves; the difference is from frames before and after it"
            : clip.peak.ready ? "selected automatic passing patch"
            : aboutStreak ? "strongest picture of the light that the search for faint meteors found; the difference is the brightest while it passed, less the frames before and after"
            : peakTrigger.kind == TriggerKind::Faint ? "frame of the flash that the faint search found"
            : "capture request frame; no measured passing peak") << "\n";
        if (clip.peak.ready)
        {
            out << "peak_sigma: " << QString::number(clip.peak.peakSigma, 'g', 17) << "\n";
            out << "peak_delta_adu: " << QString::number(clip.peak.peakAdu, 'g', 17) << "\n";
            out << "peak_patch: pixels=" << clip.peak.brightPixels << " peak=(" << clip.peak.peakX << "," << clip.peak.peakY
                << ") box=(" << clip.peak.boxX << "," << clip.peak.boxY << "," << clip.peak.boxWidth << "," << clip.peak.boxHeight << ")\n";
            out << "peak_settings: sigma=" << QString::number(clip.peak.settings.sigma, 'g', 17)
                << " min_pixels=" << clip.peak.settings.minPixels << " max_pixels=" << clip.peak.settings.maxPixels
                << " one_frame=" << (clip.peak.settings.oneFrame ? "yes" : "no")
                << detectorModelFields(clip.peak.settings) << "\n";
            out << "difference_preview: " << (!differencePreviewNote.isEmpty() ? differencePreviewNote
                : clip.previewLimited ? QStringLiteral("unavailable: RAM limit")
                : clip.peak.change == ChangeKind::Fall
                    ? QStringLiteral("negative native-ADU difference (fall magnitude) scaled to its maximum; annotations are display only")
                    : QStringLiteral("positive native-ADU difference scaled to its maximum; annotations are display only")) << "\n";
        }
        else if (!differencePreviewNote.isEmpty())
        {
            out << "difference_preview: " << differencePreviewNote << "\n";
        }
        out << "overview: " << overviewNote << "\n";
        if (!photometryNote.isEmpty()) out << "flash_photometry: " << photometryNote << "\n";
        if (!lockedCoordNote.isEmpty()) out << "lunar_solve: " << lockedCoordNote << "\n";
        for (qsizetype i = 0; i < flashSupport.size(); ++i)
            if (!flashSupport[i].isEmpty())
                out << "flash_support_" << i + 1 << ": " << flashSupport[i] << "\n";
        if (!comparisonNote.isEmpty()) out << "frame_comparisons: " << comparisonNote << "\n";
        out << "preview_gif: " << previewGifNote << "\n";
        // Feature-46: measured, from the triggers and the run around the peak.
        out << "group: " << groupName(description.group) << " (" << description.facts << "); measured, not an identification\n";
        out.flush();
        if (out.status() != QTextStream::Ok || !note.flush())
        {
            error = "could not finish clip metadata";
            return {};
        }
    }
    note.close();

    // The completion marker. A folder without it is a partial clip.
    if (!note.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
    {
        error = QString("could not finish event.txt in %1").arg(folder);
        return {};
    }
    QTextStream done(&note);
    done << "complete: yes\n";
    done.flush();
    if (done.status() != QTextStream::Ok || !note.flush())
    {
        error = QString("could not finish event.txt in %1").arg(folder);
        return {};
    }
    return folder;
}

bool EventWriter::writeVideo(const EventClip& clip, const QDir& folder, std::chrono::system_clock::time_point undatedAnchor, QString& error)
{
    QFile evidence(folder.filePath("event.ser"));
    if (!evidence.open(QIODevice::WriteOnly))
    {
        error = "could not open event.ser";
        return false;
    }
    SerWriter ser(evidence);
    const auto writeStarted = std::chrono::steady_clock::now();
    if (!ser.start(*clip.frames.front(), clip.stream.camera, error, containsTestSignal(clip), clip.site.telescope, undatedAnchor)) return false;
    for (const FramePtr& frame : clip.frames)
    {
        if (!ser.append(*frame, error)) return false;
    }
    if (!ser.finish(error) || !evidence.flush())
    {
        if (error.isEmpty()) error = "could not flush event.ser";
        return false;
    }
    const auto evidenceBytes = evidence.size();
    evidence.close();
    std::lock_guard lock(mutex_);
    usage_.writtenBytes += static_cast<uint64_t>(evidenceBytes);
    usage_.writeSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - writeStarted).count();
    return true;
}

OverviewRequest EventWriter::overviewRequest(const EventClip& clip) const
{
    const ClipTrigger& first = clip.triggers.front();
    const ClipTrigger& featured = featuredTrigger(clip);
    const auto liveIt = std::find_if(clip.triggers.begin(), clip.triggers.end(),
        [](const ClipTrigger& t) { return !isFaintFind(t); });
    const ClipTrigger& settingsTrigger = liveIt != clip.triggers.end() ? *liveIt : first;
    OverviewRequest request;
    request.sigma = settingsTrigger.settings.sigma;
    request.referenceTimeConstantSeconds = settingsTrigger.settings.referenceTimeConstantSeconds;
    request.minNoiseAdu = settingsTrigger.settings.minNoiseAdu;
    request.minPixels = settingsTrigger.settings.minPixels;
    request.onsetFrameIndex = settingsTrigger.onsetFrameIndex;
    if (settingsTrigger.kind == TriggerKind::Automatic) request.darkening = settingsTrigger.settings.darkening;
    // The faint searches find only light. Falls are the edge of the drifting Moon.
    else if (isFaintFind(first)) request.darkening = false;
    request.referenceTime = settingsTrigger.triggerTime;
    if (clip.peak.ready)
    {
        request.peakFrameIndex = clip.peak.frameIndex;
        request.peakPoint = QPoint(clip.peak.peakX, clip.peak.peakY);
    }
    else if (featured.kind == TriggerKind::Faint)
    {
        request.peakFrameIndex = featured.triggerFrameIndex;
        request.peakPoint = QPoint(featured.peakX, featured.peakY);
        request.faintSpot = OverviewRequest::FaintSpot{featured.faint.firstLitFrame, featured.faint.lastLitFrame, featured.faint.widthPixels};
        request.referenceTime = featured.triggerTime;
    }
    request.arcsecPerPixel = clip.site.arcsecPerPixel();
    request.trackRules = clip.captureSettings.target == Target::Moon ? TrackRules::Moon : TrackRules::Sky;
    for (const ClipTrigger& trigger : clip.triggers) request.triggers.push_back(triggerPointOf(trigger));
    request.mask = settingsTrigger.settings.mask;
    if (clip.patchesRecorded) request.patches = patchPointsOf(clip);
    return request;
}

QString EventWriter::writeOverview(const EventClip& clip, const QString& folder, const OverviewRequest& request,
    ClipDescription& description, ClipOverview* outOverview) const
{
    try
    {
        const ClipOverview overview = makeClipOverview(clip.frames, request, clip.frames.front()->data.get_allocator().budget);
        if (outOverview)
        {
            *outOverview = overview;
            outOverview->image = {};
        }
        // The group is kept even if the picture cannot be saved.
        description = overview.description;
        if (!overview.image.save(QDir(folder).filePath("00_overview.png"), "PNG"))
            return "not written: could not save 00_overview.png";
        // The run around the peak is recorded so the nightly report can
        // group the clip again exactly as here.
        QString run;
        if (overview.run)
            run = QString(" run_frames=%1 run_seconds=%2 run_moved_px=%3")
                .arg(overview.run->frames).arg(overview.run->seconds, 0, 'g', 6).arg(overview.run->movedPixels, 0, 'f', 1);
        return QString("00_overview.png main_frame_index=%1 sigma=%2 active_frames=%3 changed_pixels=%4%5; display only, not evidence")
            .arg(overview.mainFrameIndex).arg(request.sigma, 0, 'g', 17).arg(overview.activeFrames).arg(overview.changedPixels).arg(run);
    }
    catch (const MemoryLimitError&)
    {
        return "not written: RAM limit";
    }
    catch (const std::exception& ex)
    {
        return QString("not written: %1").arg(QString::fromUtf8(ex.what()));
    }
}

// One line per candidate, saved or not. False when the log cannot be written.
bool EventWriter::appendCandidates(const Job& job, const ClipWriteResult& result, bool pending) const
{
    const EventClip& clip = job.clip;
    // The outcome comes last on the line, because a reason can contain spaces.
    const QString outcome = result.folder.isEmpty()
        ? QString("not_saved=%1").arg(result.notSaved)
        : QString("clip=%1").arg(QDir(outputRoot_).relativeFilePath(QFileInfo(result.folder).absoluteFilePath()));

    QString lines;
    QTextStream out(&lines);
    for (const ClipTrigger& trigger : clip.triggers)
    {
        out << captureUtcText(trigger.triggerTime, trigger.timestampKnown) << " ";
        if (pending)
            out << (trigger.kind == TriggerKind::Manual ? "manual_pending "
                : trigger.kind == TriggerKind::Faint ? "faint_pending "
                : trigger.kind == TriggerKind::Streak ? "streak_pending " : "candidate_pending ");
        out << triggerFields(trigger)
            << " mode=" << targetName(clip.captureSettings.target)
            << (trigger.timestampKnown && duringMountCorrection(trigger.triggerTime) ? " during_mount_correction=yes" : "")
            << (job.containsTestSignal ? " contains_test_signal=yes" : "")
            << " record_id=" << job.recordId;
        if (!trigger.timestampKnown) out << " relative_s=" << sourceOffsetText(trigger.triggerTime);
        if (trigger.fallbackTiming) out << " timing_estimated=yes";
        if (!pending && !result.group.isEmpty())
            out << " group=" << result.group;
        if (clip.meteorOnly) out << " meteor_only=yes";
        if (!pending) out << " " << outcome;
        out << "\n";
    }
    out.flush();
    return appendLog(lines);
}

// The line that opens each stream's entries. Its time is the host's clock
// at Start; the candidate lines that follow carry the frames' own times.
// The values are quoted, since a path or a description holds spaces.
bool EventWriter::appendSessionStart(const SessionStart& start) const
{
    QString line = utcText(start.time) + " session_start";
    line += QString(" camera=\"%1\"").arg(orUnknown(start.stream.camera));
    if (!start.stream.sdkVersion.empty())
    {
        line+=QString(" device_id=\"%1\" transfer_speed=\"%2\" sensor_adc_bits=\"%3\"")
            .arg(orUnknown(start.stream.deviceId),orUnknown(start.stream.transferSpeed),orUnknown(start.stream.sensorBits));
        line += QString(" sdk=\"%1\" serial=\"%2\" exposure=\"%3\" gain=\"%4\" offset=\"%5\" binning=\"%6\" roi=\"%7\" sample_layout=\"%8\" usb_bandwidth=\"%9\" high_speed=\"%10\" frame_time=\"%11\" frame_index=\"%12\"")
            .arg(orUnknown(start.stream.sdkVersion),orUnknown(start.stream.serial),orUnknown(start.stream.exposure),orUnknown(start.stream.gain),orUnknown(start.stream.offset),
                orUnknown(start.stream.binning),orUnknown(start.stream.roi),orUnknown(start.stream.sampleLayout),orUnknown(start.stream.usbBandwidth),orUnknown(start.stream.highSpeed),
                orUnknown(start.stream.frameTime),orUnknown(start.stream.frameIndex));
    }
    if (!start.stream.playback.empty())
    {
        line += QString(" playback=\"%1\"").arg(QString::fromStdString(start.stream.playback));
    }
    // Feature-14: where and with what, and the last clock check. Whether the
    // window's testing tools were on: injected frames carry their own marks.
    line += siteFields(start.site);
    line += QString(" software=\"SeleneWatch %1\"").arg(SELENEWATCH_VERSION);
    line += QString(" testing_tools=\"%1\"").arg(start.testingTools ? "on" : "off");
    line += QString(" clock_check=\"%1\"").arg(start.clockRecord.empty() ? QString("not made")
        : QString::fromStdString(start.clockRecord).replace('"', '\''));
    line += QString(" source=\"%1\"\n").arg(orUnknown(start.stream.source));
    return appendLog(line);
}

// Appends to candidates.txt, or to another log in the output folder. False
// when the log cannot be written.
bool EventWriter::appendLog(const QString& lines, const QString& fileName, const QString& folder) const
{
    const QDir location(folder.isEmpty() ? outputRoot_ : folder);
    if (!ensureOutputFolder(location.path()))
    {
        return false;
    }

    QFile log(location.filePath(fileName));
    if (!log.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
    {
        return false;
    }

    QTextStream out(&log);
    out << lines;
    out.flush();
    return out.status() == QTextStream::Ok && log.flush();
}
