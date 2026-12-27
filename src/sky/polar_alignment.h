#pragma once

#include "sky/horizon.h"
#include "sky/plate_solve.h"

#include <span>

// Immutable snapshot of a polar-alignment plan. Angles in degrees, east
// longitude positive. A positive step is west about the mechanical RA axis.
struct PolarPlan
{
    double latitude, longitude;
    SkyDirection first;
    double step;
    std::chrono::minutes interval, adjustment;
    Horizon horizon;
    Atmosphere air{};
    bool extraChecks = false;
    // Feature-124: practice with drawn stars and a telescope simulator. Only then the Sun may
    // be up. Who sets it makes sure that no real mount and no real camera is used.
    bool simulated = false;
    [[nodiscard]] size_t views() const { return extraChecks ? 5 : 3; }
};

// One solved live frame. Host arrival times are retained as captured.
// A separate midpoint estimate subtracts half the read-back exposure.
struct PolarSample
{
    StarSolution solution;
    std::chrono::system_clock::time_point utc;
    std::chrono::steady_clock::time_point steady;
    double exposureSeconds;
};

// Feature-125. Up to here the knobs set the error right (the fine step). Above it
// the whole tripod is turned first (the rough step), and then measured again.
constexpr double kPolarRoughDegrees = 5;
// The most that the assistant helps with.
constexpr double kPolarLargestDegrees = 15;

// Degrees of knob movement converted to arcminutes, positive up and east
// at the visible pole. Total is the angular distance between the axes.
struct PolarCorrection
{
    double total, raise, east;
    // Linearised axis RMS in arcminutes for independent 1″ centre scatter
    // per tangent coordinate. Excludes systematic errors. In the rough step
    // for 1′ scatter of the image angles instead.
    double modelRms;
    double middleSensitivity; // arcminutes per arcminute across the arc
    [[nodiscard]] bool rough() const { return total > 60*kPolarRoughDegrees; }
};
// The same in words and degrees, for the rough step: "turn the tripod 11.8° west and raise the axis 3.1°".
[[nodiscard]] QString polarAdvice(const PolarCorrection& correction);

// A failed check never returns a correction. With one or two accepted
// views only the latest local centre is available, unless the second one
// already shows an error for the rough step.
struct PolarReport
{
    QString problem;
    SkyDirection field{};
    std::optional<PolarCorrection> correction;
};

// Predicted location of one fixed star after turning the base in azimuth,
// then altitude. All coordinates in pixels from the frame centre, y down.
struct PolarPath
{
    QPointF azimuth, target;
};
[[nodiscard]] std::optional<PolarPath> polarPath(const PolarPlan& plan, const PolarSample& shot,
    const PolarCorrection& correction, QPointF star);

// Pure geometry and validation. No mount, camera or clock access.
// First, middle and last define the axis. Optional intervening views
// check that circle. One more solve refreshes relative to the final view.
[[nodiscard]] PolarReport measurePolar(const PolarPlan& plan, std::span<const PolarSample> samples);
// The rough step: the error now, from one solve after the views of the run. The
// mount only tracks, so its axis is fixed as seen from the camera. The base may
// turn and tilt in any way.
[[nodiscard]] PolarReport followPolar(const PolarPlan& plan, std::span<const PolarSample> views, const PolarSample& latest);
// Approximate amplification of a transverse offset in the middle view.
[[nodiscard]] double polarSensitivity(const PolarPlan& plan);
[[nodiscard]] QString checkPolarPlan(const PolarPlan& plan, std::chrono::system_clock::time_point start);
// Conservative check along an ideal mechanical RA turn and sidereal drift,
// including a one-degree allowance. Both ends need open sky, because the camera
// takes images there. The way between them only keeps the limits of altitude and
// meridian: the telescope may pass behind an obstruction. A nonzero turn always
// covers at least the movement time limit. No driver path inference.
[[nodiscard]] QString checkPolarArc(const PolarPlan& plan, SkyDirection from, double turn,
    std::chrono::system_clock::time_point start, std::chrono::seconds duration);
[[nodiscard]] QString checkPolarRoute(const PolarPlan& plan, std::chrono::system_clock::time_point start);
// A point on the great circle from pole home (fraction 0) to view 1
// (fraction 1). The run checks the home position and its route with it.
[[nodiscard]] SkyDirection poleHomeField(const PolarPlan& plan, double fraction);
// Approach from the visible pole (used by the mount sequence and simulator
// test path). Angles in degrees, west positive. No usable command when the
// plan or the route fails validation.
struct PolarDeparture
{
    QString problem;
    double westDeg = 0, decDeg = 0;
    // The verified home reading allowed an hour angle that advanced with
    // sidereal tracking since then. The geometry uses the current reading.
    bool homeTracked = false;
};
[[nodiscard]] PolarDeparture polarDeparture(const PolarPlan& plan, double hourAngleDeg,
    std::chrono::system_clock::time_point now, bool homeTracked = false);
// Angular distance in degrees between equatorial positions.
[[nodiscard]] double equatorialFieldDistance(StarPosition a, StarPosition b);
[[nodiscard]] double polarFieldDistance(SkyDirection a, SkyDirection b);
// Ranked alternatives for the same site, weather and observing window.
// The separation is the smallest predicted distance from the meridian, in degrees.
struct PolarChoice
{
    SkyDirection first;
    double step, meridianDistance;
};
// Ranked plans, best first. problem explains an empty list.
struct PolarChoices
{
    std::vector<PolarChoice> views;
    QString problem;
};
[[nodiscard]] PolarChoices recommendedPolarViews(PolarPlan plan, std::chrono::system_clock::time_point start,
    std::optional<double> homeHour = {});

[[nodiscard]] std::optional<double> suggestedPolarStep(PolarPlan plan, std::chrono::system_clock::time_point start);
[[nodiscard]] SkyDirection nextPolarField(const PolarPlan& plan, std::span<const PolarSample> samples,
    std::chrono::system_clock::time_point at);
[[nodiscard]] StarPosition polarHint(const PolarPlan& plan, SkyDirection field,
    std::chrono::system_clock::time_point at);
// Recheck the next view from the solved ones, including tracking drift. After one
// view this is only a guess: the error of the axis is not known yet.
[[nodiscard]] QString checkPolarTarget(const PolarPlan& plan, std::span<const PolarSample> samples,
    std::chrono::system_clock::time_point at);
