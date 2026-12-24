#pragma once

#include "core/observing_site.h"
#include "display/lunar_atlas.h"
#include "sky/moon_position.h"

#include <QtCore/QPointF>
#include <QtCore/QString>
#include <QtGui/QTransform>

#include <atomic>
#include <functional>
#include <optional>
#include <vector>

// How much the Moon's picture shrank or grew during a time-lapse, measured in
// its stacks and calculated from the site and the time (Feature-99). The two are
// independent: the calculation never looks at the pictures, and the measurement
// takes from it only the libration, which moves the ground in the picture but
// does not change the Moon's size.

// The Moon's size in two directions, in percent of a size it is compared with.
// The air presses the disk together from top to bottom only.
struct MoonSizePercent
{
    double level{0};
    double upDown{0};
};

// One stack, compared with the reference stack.
struct MoonSizeSample
{
    QString file;
    MoonMoment moon;
    MoonSizePercent calculated;
    MoonSizePercent measured;
    double error{0}; // standard error of both, from how well the points agree
    int points{0};
    // Towards the zenith on the picture, one pixel long.
    QPointF up;
    // Puts the reference's pixels onto this stack with a turn and a shift only,
    // so that what is left between the two is the size and the light.
    QTransform turnAndShift;
};

// The result for a whole time-lapse, or why there is none.
struct MoonSizeMeasurement
{
    // Why nothing was measured, in plain words. Empty when it was.
    QString notMeasured;
    // The reference stack solved against the lunar maps, and the scale from it.
    LunarView view;
    QString referenceFile;
    double arcsecPerPixel{0};
    std::vector<MoonSizeSample> samples; // in time order, without the reference
    // From the first sample to the last, from a smooth curve through all of them.
    MoonSizePercent calculatedChange;
    MoonSizePercent measuredChange;
    MoonSizePercent changeError;

    [[nodiscard]] bool measured() const { return notMeasured.isEmpty() && !samples.empty(); }
};

// stacks: original, dated stacks of the Moon in time order, as the capture saved
// them. Stacks from Process time-lapse will not do: tile alignment takes out the
// very change that is looked for. The site needs its latitude and longitude.
// Reads up to 60 of the stacks and changes none.
[[nodiscard]] MoonSizeMeasurement measureMoonSize(const std::vector<QString>& stacks, const ObservingSite& site,
    const std::function<void(int done, int total)>& progress = {}, const std::atomic<bool>* cancel = nullptr);
