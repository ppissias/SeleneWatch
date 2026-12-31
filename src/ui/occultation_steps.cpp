#include "ui/occultation_steps.h"

#include "sky/star_lookup.h"

#include <algorithm>
#include <cmath>

namespace {

using Mark = ReadyStep::Mark;
using State = OccultationWatch::State;

QString durationText(double seconds)
{
    const auto whole = static_cast<int64_t>(std::llround(seconds));
    if (whole < 120) return QString("%1 s").arg(whole);
    if (whole < 7200) return QString("%1 min").arg(whole / 60);
    if (whole < 48 * 3600) return QString("%1 h %2 min").arg(whole / 3600).arg(whole % 3600 / 60);
    return QString("%1 days").arg(whole / 86400);
}

QString direction(double azimuth)
{
    constexpr std::array<const char*, 8> names{"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
    return names[static_cast<size_t>(std::lround(azimuth / 45)) % 8];
}

ReadyStep starStep(const OccultationFacts& f)
{
    ReadyStep step{"Star and time", {}, Mark::Open, {}, "Look up", {}};
    if (!f.lookingUp.isEmpty())
    {
        step.mark = Mark::Working;
        step.text = f.lookingUp;
        step.button = "Stop";
        return step;
    }
    if (!f.star)
    {
        step.text = f.starProblem.isEmpty() ? "Type the star as the prediction names it, or its coordinates (J2000), and the predicted time." : f.starProblem;
        if (!f.starProblem.isEmpty()) step.mark = Mark::Again;
        return step;
    }
    const KnownStar& star = *f.star;
    QStringList text;
    text << QString("%1%2: %3, %4.").arg(QString::fromStdString(star.name),
        star.catalogue.empty() || star.catalogue == star.name ? QString() : QString(" (%1)").arg(QString::fromStdString(star.catalogue)),
        coordinatesText({star.raDeg, star.decDeg}), star.magnitude ? QString("magnitude %1").arg(*star.magnitude, 0, 'f', 1) : QString("magnitude unknown"));
    if (star.neighbours && !star.neighbours->empty())
        text << QString("Another star of magnitude %1 is only %2″ away. Its light can hide a part of the drop.").arg(star.neighbours->front().magnitude, 0, 'f', 1)
            .arg(star.neighbours->front().arcsec, 0, 'f', 0);
    if (!f.starRemark.isEmpty()) text << f.starRemark;
    bool good = f.predicted.has_value();
    if (!f.predicted) text << "Enter the predicted time.";
    else
    {
        text << QString("The event is %1.").arg(untilText(*f.predicted, f.now));
        if (f.height)
        {
            text << (*f.height > 0 ? QString("The star is then %1° high in the %2.").arg(*f.height, 0, 'f', 0).arg(direction(f.azimuth.value_or(0)))
                : QString("The star is then below your horizon."));
            good &= *f.height > 0;
        }
        if (f.sunHeight && *f.sunHeight > -12)
        {
            text << (*f.sunHeight > 0 ? QString("The Sun is up then.") : QString("It is twilight then: the Sun is only %1° below the horizon.").arg(-*f.sunHeight, 0, 'f', 0));
            good &= *f.sunHeight <= 0;
        }
        good &= f.until > f.now || f.state == State::Done;
    }
    step.text = text.join(' ');
    step.mark = good ? Mark::Done : Mark::Again;
    return step;
}

ReadyStep findStep(const OccultationFacts& f)
{
    ReadyStep step{"Find it", {}, Mark::Open, {}, "Find it in the picture", f.solveProblem};
    const auto& view = f.stars;
    if (f.solving || view.marking)
    {
        step.mark = Mark::Working;
        step.text = f.solving ? "Solving the stars of the picture…" : "Looking which star it is…";
        step.button.clear();
        return step;
    }
    if (!f.star) step.text = "Choose the star first.";
    else if (!view.mark)
        step.text = "Go to… leads the telescope to the star. Or point it yourself, and let SeleneWatch find the star in the picture.";
    else if (!view.mark->inPicture)
    {
        step.mark = Mark::Again;
        step.text = view.mark->reason;
    }
    else if (!view.place)
    {
        step.mark = Mark::Again;
        step.text = "The stars were lost, by a cloud, a movement of the telescope or another region of the camera. The mark comes back when at least three of them are recognised. Otherwise find it again.";
    }
    else
    {
        const QString seen = view.by == StarFollower::By::Others ? QString("The mark follows %1 other star%2.").arg(view.others).arg(view.others == 1 ? "" : "s")
            : view.by == StarFollower::By::Itself ? QString("The mark follows the star itself: no other star is bright enough.")
            : QString("No star stands out just now, so the mark waits at its last place.");
        step.mark = view.mark->identified ? Mark::Done : Mark::Again;
        step.text = view.mark->identified ? "Found: a star stands at its place, about as bright as expected. " + (view.mark->reason.isEmpty() ? QString() : view.mark->reason + ' ') + seen
            : "Only its calculated place is marked. " + view.mark->reason + ' ' + seen;
    }
    if (!f.star) step.why = "Choose the star first.";
    return step;
}

ReadyStep exposureStep(const OccultationFacts& f)
{
    ReadyStep step{"Exposure", {}, Mark::Open, {}, {}, {}};
    QString frames;
    if (f.framesPerSecond > 0)
    {
        frames = QString("%1 frames a second").arg(f.framesPerSecond, 0, 'f', f.framesPerSecond < 10 ? 1 : 0);
        if (f.exposureSeconds > 0)
        {
            const double open = std::min(1.0, f.exposureSeconds * f.framesPerSecond);
            frames += QString(" of %1 ms each, so the camera looks for %2 % of the time").arg(1000 * f.exposureSeconds, 0, 'f', f.exposureSeconds < 0.01 ? 1 : 0).arg(100 * open, 0, 'f', 0);
        }
        frames += '.';
    }
    const auto& light = f.stars.light;
    if (!f.preview) step.text = "Start Preview.";
    else if (!f.stars.place || light.frames < 5)
        step.text = ("Set exposure and gain in the camera's panel. When the star is found, its light is measured here. " + frames).trimmed();
    else
    {
        QStringList text;
        if (light.overexposed)
        {
            step.mark = Mark::Again;
            text << "Overexposed: a small drop of the light would not be seen. Lower the gain or the exposure.";
        }
        else if (light.notSeen)
        {
            step.mark = Mark::Again;
            text << QString("The star did not stand out in %1 of the last %2 frames. Raise the exposure or the gain.").arg(light.notSeen).arg(light.frames);
        }
        else
        {
            step.mark = Mark::Done;
            text << QString("The star stood out in all of the last %1 frames.").arg(light.frames);
        }
        if (light.ratio > 0) text << QString("Its light is %1 times its scatter from frame to frame.").arg(light.ratio, 0, 'f', light.ratio < 10 ? 1 : 0);
        text << QString("Its brightest pixel is at %1 % of the range.").arg(100 * light.peak, 0, 'f', 0) << frames;
        step.text = text.join(' ').trimmed();
    }
    return step;
}

ReadyStep guidingStep(const OccultationFacts& f)
{
    ReadyStep step{"Guiding", {}, Mark::Open, {}, "Guiding…", {}};
    if (f.guiding)
    {
        step.mark = f.lockHolds ? Mark::Done : Mark::Again;
        step.text = f.lockHolds ? QString("On. The guide star is %1 pixels from its place.").arg(f.guidingError, 0, 'f', 1)
            : "On, but the guide star is lost. SeleneWatch looks for it.";
    }
    else if (f.calibrating) step.mark = Mark::Working, step.text = "Calibrating: the mount moves the picture a little in each direction.";
    else if (!f.mount) step.text = "Recommended. It keeps the star at its place, and other programs then measure the video more easily. Connect your mount in the Guiding window.";
    else if (!f.lock)
    {
        step.button = "Take a guide star";
        step.text = f.guideStarProblem.isEmpty() ? "SeleneWatch chooses another star for it: the star of the event vanishes." : f.guideStarProblem;
        if (!f.guideStarProblem.isEmpty()) step.mark = Mark::Again;
        if (!f.stars.place) step.why = "Find the star first.";
    }
    else step.text = QString("Locked on another star. Now %1 in the guiding panel.").arg(f.calibrated ? "press Start guiding" : "press Calibrate, and then Start guiding");
    return step;
}

ReadyStep clockStep(const OccultationFacts& f)
{
    ReadyStep step{"Clock", {}, Mark::Open, {}, "Compare now", {}};
    if (f.comparing)
    {
        step.mark = Mark::Working;
        step.text = "Asking the time server…";
        step.button.clear();
        return step;
    }
    const QString later = " It is compared again shortly before and after the recording.";
    if (f.clock.record.empty()) step.text = "Not compared yet." + later;
    else if (!f.clock.offsetMs)
    {
        step.mark = Mark::Again;
        step.text = "The time server did not answer. Without it the times are only as good as the clock of this computer." + later;
    }
    else
    {
        const double off = *f.clock.offsetMs;
        step.mark = Mark::Done;
        step.text = QString("%1, this computer was %2 ms %3 the time server, known to about %4 ms. This is noted beside the video, and the times in it stay as they are.")
            .arg(f.clockAge && f.clockAge->count() >= 5 ? QString("%1 ago").arg(durationText(static_cast<double>(f.clockAge->count()))) : QString("Just now"))
            .arg(std::abs(off), 0, 'f', 0).arg(off >= 0 ? "behind" : "ahead of").arg(std::max(1.0, f.clock.roundTripMs / 2), 0, 'f', 0) + later;
        if (f.clockAge && f.clockAge->count() > 3600) step.mark = Mark::Again;
    }
    return step;
}

ReadyStep delayStep(const OccultationFacts& f)
{
    ReadyStep step{"Delay of the camera", ReadyStep::Need::Optional, Mark::Open, {}, "Enter…", {}};
    if (f.camera.isEmpty())
    {
        step.text = "Known when a camera runs.";
        step.why = "Start Preview with your camera first.";
        return step;
    }
    if (!f.delay)
    {
        step.text = QString("Not measured for %1. The times in the video are later than the events by an unknown part of a second. It can also be measured afterwards.").arg(f.camera);
        return step;
    }
    step.button = "Change…";
    step.text = QString("%1 ms, ± %2 ms%3.").arg(f.delay->ms, 0, 'f', 1).arg(f.delay->uncertaintyMs, 0, 'f', 1)
        .arg(f.delay->measured.isEmpty() ? QString() : ", measured on " + f.delay->measured);
    step.mark = f.delay->settings == f.settings ? Mark::Done : Mark::Again;
    if (step.mark == Mark::Again) step.text += QString(" It was measured with other settings (%1), so it may be another one now.").arg(f.delay->settings);
    return step;
}

ReadyStep recordStep(const OccultationFacts& f)
{
    ReadyStep step{"Record", {}, Mark::Open, {}, "Record it", f.recordProblem};
    const double seconds = std::chrono::duration<double>(f.until - f.from).count();
    const double bytes = seconds * f.framesPerSecond * static_cast<double>(f.frameBytes);
    QString size;
    if (f.predicted && bytes > 0)
    {
        size = QString(" About %1 GB for %2.").arg(bytes / 1e9, 0, 'f', bytes < 1e10 ? 1 : 0).arg(durationText(seconds));
        if (f.freeBytes && bytes > static_cast<double>(*f.freeBytes))
            size += QString(" There is room for only %1 GB. Use a smaller region of the camera (ROI) or free the disk.").arg(static_cast<double>(*f.freeBytes) / 1e9, 0, 'f', 1);
    }
    switch (f.state)
    {
    case State::Off:
        step.text = f.result.isEmpty() ? "It starts and ends by itself around the predicted time." + size : f.result;
        if (!f.result.isEmpty()) step.mark = Mark::Again;
        break;
    case State::Waiting:
        step.mark = Mark::Working;
        step.button = "Cancel the recording";
        step.why.clear();
        step.text = QString("Switched on. It starts %1 and ends %2. Leave Preview running, and keep the star in the picture.").arg(untilText(f.from, f.now), untilText(f.until, f.now)) + size;
        break;
    case State::Recording:
        step.mark = Mark::Working;
        step.button = "End it now";
        step.why.clear();
        step.text = QString("Recording, %1 frames. It ends %2.").arg(f.recordedFrames).arg(untilText(f.until, f.now));
        break;
    case State::Finishing:
        step.mark = Mark::Working;
        step.button.clear();
        step.text = "Recorded. The clock is compared once more…";
        break;
    case State::Done:
        step.mark = f.result.startsWith("The whole time") ? Mark::Done : Mark::Again;
        step.button = "Open the folder";
        step.why.clear();
        step.text = f.result;
        break;
    }
    return step;
}

} // namespace

QString untilText(std::chrono::system_clock::time_point time, std::chrono::system_clock::time_point now)
{
    const double left = std::chrono::duration<double>(time - now).count();
    if (std::abs(left) < 0.5) return "now";
    return left > 0 ? "in " + durationText(left) : durationText(-left) + " ago";
}

OccultationSteps judgeOccultation(const OccultationFacts& facts)
{
    return {{starStep(facts), findStep(facts), exposureStep(facts), guidingStep(facts), clockStep(facts), delayStep(facts), recordStep(facts)}};
}
