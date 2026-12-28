#include "ui/flash_ready.h"

#include <QtCore/QStringList>

#include <algorithm>

using Need = ReadyStep::Need;
using Mark = ReadyStep::Mark;

namespace {

const QString kStartPreview = "Start Preview first.";

QString percent(double share) { return QString("%1%").arg(100 * share, 0, 'f', share < 0.0995 ? 1 : 0); }

// It shows no place: a picture of this window may go anywhere.
ReadyStep site(const FlashReadyFacts& f)
{
    ReadyStep s{"Your place and telescope", Need::Recommended, Mark::Open, {}, "Site and instrument…", {}};
    QStringList missing;
    if (!f.site) missing << "your latitude and longitude";
    if (f.apertureMm <= 0) missing << "the aperture";
    if (f.focalLengthMm <= 0) missing << "the focal length";
    if (!missing.isEmpty()) s.text = "Still missing: " + missing.join(", ") + ".";
    else
    {
        s.mark = Mark::Done;
        s.text = QString("Set: your place, and a telescope of %1 mm with %2 mm focal length. Still right tonight?")
            .arg(f.apertureMm, 0, 'f', 0).arg(f.focalLengthMm, 0, 'f', 0);
    }
    return s;
}

ReadyStep brightness(const FlashReadyFacts& f)
{
    ReadyStep s{"Brightness of the dark side", Need::Recommended, Mark::Open, {}, "Measure…", f.running ? QString() : kStartPreview};
    const QString good = QString("%1–%2%").arg(100 * f.groundLow, 0, 'f', 0).arg(100 * f.groundHigh, 0, 'f', 0);
    if (!f.ground) s.text = QString("Not measured. Draw an area on the ground that only the Earth lights. %1 of full scale is good.").arg(good);
    else if (f.groundOld)
    {
        s.mark = Mark::Again;
        s.text = "The exposure or the gain has changed since. Measure again.";
    }
    else if (*f.ground < f.groundLow)
        s.text = QString("%1 of full scale. Too dark: more exposure or gain. %2 is good.").arg(percent(*f.ground), good);
    else if (*f.ground > f.groundHigh)
        s.text = QString("%1 of full scale. Too bright: less gain or exposure. %2 is good.").arg(percent(*f.ground), good);
    else
    {
        s.mark = Mark::Done;
        s.text = QString("%1 of full scale. %2 is good.").arg(percent(*f.ground), good);
    }
    return s;
}

ReadyStep stabilization(const FlashReadyFacts& f)
{
    ReadyStep s{"Stabilization", Need::Recommended, Mark::Open, {}, {}, {}};
    if (!f.stabilize)
    {
        s.text = "Off. It follows the Moon, so that its movement does not look like a flash.";
        s.button = "Turn on";
    }
    else if (!f.running) s.text = "On. It looks for the Moon when Preview runs.";
    else if (f.stabilization == StabilizationState::Locked || f.stabilization == StabilizationState::GraceHold)
    {
        s.mark = Mark::Done;
        s.text = "It holds the Moon.";
    }
    else if (f.stabilization == StabilizationState::LostFallback)
        s.text = "On, but it has lost the Moon. Is the Moon in the picture, and sharp?";
    else
    {
        s.mark = Mark::Working;
        s.text = "On. Looking for the Moon…";
    }
    return s;
}

ReadyStep guiding(const FlashReadyFacts& f)
{
    ReadyStep s{"Guiding", Need::Optional, Mark::Open, {}, "Guiding…", {}};
    if (!f.mount) s.text = "No mount is connected. It works without, but the Moon drifts out of the picture in time.";
    else if (f.guiding && f.lockHolds)
    {
        s.mark = Mark::Done;
        s.text = QString("Guiding. The Moon is %1 px from its place.").arg(f.guidingError, 0, 'f', 1);
    }
    else if (f.guiding) s.text = "On, but it has lost the Moon.";
    else if (f.calibrating)
    {
        s.mark = Mark::Working;
        s.text = "Calibrating…";
    }
    else s.text = f.calibrated ? "Calibrated, but not guiding yet. Press Start guiding." : "The mount is connected. Calibrate, then start guiding.";
    return s;
}

ReadyStep seeing(const FlashReadyFacts& f)
{
    ReadyStep s{"Seeing", Need::Optional, Mark::Open, {}, "Measure…", f.running ? QString() : kStartPreview};
    if (!f.mono)
    {
        s.text = "Only for mono cameras.";
        s.button.clear();
    }
    else if (f.measuringPointWidth)
    {
        s.mark = Mark::Working;
        s.text = "Measuring the edge of the Moon…";
    }
    else if (f.pointWidth > 0)
    {
        s.mark = Mark::Done;
        s.text = QString("A point of light is %1 px wide, %2.").arg(f.pointWidth, 0, 'f', 1)
            .arg(f.pointWidthMeasured ? "measured on the edge of the Moon" : "from the seeing that you typed");
    }
    else s.text = "Not known. With it, the report can tell a flash from a hit on the sensor more surely.";
    return s;
}

ReadyStep notWatched(const FlashReadyFacts& f)
{
    ReadyStep s{"What is not watched", Need::Recommended, Mark::Open, {}, f.leftOutShown ? "Hide it" : "Show it", f.running ? QString() : kStartPreview};
    QStringList left;
    if (f.ignoreAbove > 0)
        left << QString("ground brighter than %1%2").arg(percent(f.ignoreAbove))
            .arg(f.ignoreMargin > 0 ? QString(" and %1 px around it").arg(f.ignoreMargin) : QString());
    else s.button.clear(); // There is no picture of drawn shapes alone; the preview outlines them anyway.
    if (f.maskShapes > 0) left << QString("%1 drawn %2").arg(f.maskShapes).arg(f.maskShapes == 1 ? "shape" : "shapes");
    if (left.isEmpty())
    {
        s.text = "Everything is watched, also the bright side. Set Ignore brighter than.";
        return s;
    }
    s.text = "Left out: " + left.join(", and ") + ". ";
    if (!f.ground || f.groundOld) s.text += "Whether the dark side stays free shows after step 2.";
    else if ((f.ignoreAbove > 0 && f.groundBrightest.value_or(0) >= f.ignoreAbove) || f.groundMasked > 0.02)
        s.text += "That takes a part of the ground of step 2 too.";
    else
    {
        s.mark = Mark::Done;
        s.text += "The ground of step 2 is watched.";
    }
    return s;
}

ReadyStep noise(const FlashReadyFacts& f)
{
    const QString now = QString("K %1 with %2 px").arg(f.sigma, 0, 'f', 1).arg(f.minPixels);
    ReadyStep s{"Noise, K and minimum patch", Need::Recommended, Mark::Open, {}, "Measure noise level",
        f.preview ? QString() : f.running ? QString("Only in Preview.") : kStartPreview};
    if (f.measuringNoise)
    {
        s.mark = Mark::Working;
        s.button = "Stop";
        s.why.clear();
        s.text = QString("Measuring… %1%").arg(100 * f.noiseProgress, 0, 'f', 0);
    }
    else if (!f.noiseMeasured) s.text = QString("Not measured. Now %1. It takes about 20 seconds.").arg(now);
    else if (f.noiseOld)
    {
        s.mark = Mark::Again;
        s.text = "The exposure, the gain or a detection setting has changed since. Measure again.";
    }
    else if (!f.noise)
    {
        s.mark = Mark::Again;
        s.text = QString("The noise was not measured for a minimum patch of %1 px. Measure again.").arg(f.minPixels);
    }
    else if (f.sigma > *f.noise)
    {
        s.mark = Mark::Done;
        s.text = QString("The noise reaches about K %1. Now %2, above it.").arg(*f.noise, 0, 'f', 1).arg(now);
    }
    else s.text = QString("The noise reaches about K %1. Now %2: expect many false finds. The panel offers a K above it.")
        .arg(*f.noise, 0, 'f', 1).arg(now);
    return s;
}

ReadyStep place(const FlashReadyFacts& f)
{
    using Place = FlashReadyFacts::Place;
    const bool holds = f.running && f.stabilize && f.stabilization == StabilizationState::Locked;
    ReadyStep s{"Lunar coordinates", f.checksPartners ? Need::Needed : Need::Optional, Mark::Open, {}, "Determine",
        !f.running ? kStartPreview : holds ? QString() : QString("The stabilization must hold the Moon first.")};
    switch (f.place)
    {
    case Place::Known:
        s.mark = Mark::Done;
        s.text = "Known. Each flash gets its latitude and longitude on the Moon.";
        break;
    case Place::Finding:
        s.mark = Mark::Working;
        s.text = "Comparing the picture with the maps of the Moon…";
        s.why = "It is under way.";
        break;
    case Place::Lost:
        s.mark = Mark::Again;
        s.text = "Lost, because the stabilization lost the Moon. Determine them again when it holds.";
        break;
    case Place::Unknown:
        if (!f.placeProblem.isEmpty()) s.text = "Not found: " + f.placeProblem;
        else s.text = f.checksPartners ? "Not known. Without them your station cannot look for the flashes of the others."
            : "Not known. A flash gets its place on the Moon later, from its clip.";
        break;
    }
    return s;
}

} // namespace

int FlashReadiness::done() const
{
    return static_cast<int>(std::ranges::count(steps, Mark::Done, &ReadyStep::mark));
}

bool FlashReadiness::ready() const
{
    return std::ranges::all_of(steps, [](const ReadyStep& s) { return s.need == Need::Optional || s.mark == Mark::Done; });
}

FlashReadiness judgeFlashReadiness(const FlashReadyFacts& f)
{
    FlashReadiness r{{site(f), brightness(f), stabilization(f), guiding(f), seeing(f), notWatched(f), noise(f), place(f)}, {}, {}};
    if (!f.running || !f.camera)
    {
        r.clock.text = "The clock matters only with a camera.";
        r.frames.text = "Lost frames are counted only with a camera.";
        return r;
    }
    if (!f.clockWarning) r.clock.text = "The clock of this computer was not checked yet.";
    else if (f.clockWarning->isEmpty()) r.clock = {true, "The clock of this computer agrees with the time server."};
    else r.clock = {false, *f.clockWarning};
    if (f.recentDrops.value_or(0) > 0) r.frames = {false, QString("The camera lost %1 frames a moment ago. Try a smaller area or fewer frames a second.").arg(*f.recentDrops)};
    else if (f.behind) r.frames = {false, "This computer is too slow for so many frames. Try a smaller area or fewer frames a second."};
    else if (f.recentDrops) r.frames = {true, "The camera loses no frames."};
    else r.frames.text = "This camera does not report lost frames.";
    return r;
}
