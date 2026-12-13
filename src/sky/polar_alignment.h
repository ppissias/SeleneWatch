#pragma once

#include "sky/horizon.h"
#include "sky/plate_solve.h"

#include <span>

// Immutable snapshot of a manual plan. Angles in degrees, east longitude
// positive. A positive step is west about the mechanical RA axis.
struct PolarPlan
{
    double latitude, longitude;
    SkyDirection first;
    double step;
    std::chrono::minutes interval, adjustment;
    Horizon horizon;
    Atmosphere air{};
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

// Degrees of knob movement converted to arcminutes, positive up and east
// at the visible pole. Total is the angular distance between the axes.
struct PolarCorrection
{
    double total, raise, east;
    // Linearised axis RMS in arcminutes for independent 1″ centre scatter
    // per tangent coordinate. Excludes systematic errors.
    double modelRms;
    double middleSensitivity; // arcminutes per arcminute across the arc
};

// A failed check never returns a correction. With one or two accepted
// views only the latest local centre is available.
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
// The first three samples define the axis. An optional fourth is a
// fresh check after a base adjustment, always relative to view three.
[[nodiscard]] PolarReport measurePolar(const PolarPlan& plan, std::span<const PolarSample> samples);
// Approximate amplification of a transverse offset in the middle view.
[[nodiscard]] double polarSensitivity(const PolarPlan& plan);
[[nodiscard]] QString checkPolarPlan(const PolarPlan& plan, std::chrono::system_clock::time_point start);
// Conservative sight-line check along an ideal mechanical RA turn and
// sidereal drift, including a one-degree allowance. No driver path inference.
[[nodiscard]] QString checkPolarArc(const PolarPlan& plan, SkyDirection from, double turn,
    std::chrono::system_clock::time_point start, std::chrono::seconds duration);
[[nodiscard]] QString checkPolarRoute(const PolarPlan& plan, std::chrono::system_clock::time_point start);
[[nodiscard]] SkyDirection nextPolarField(const PolarPlan& plan, std::span<const PolarSample> samples,
    std::chrono::system_clock::time_point at);
[[nodiscard]] StarPosition polarHint(const PolarPlan& plan, SkyDirection field,
    std::chrono::system_clock::time_point at);
// Recheck the next move from the solved view, including tracking drift.
[[nodiscard]] QString checkPolarTarget(const PolarPlan& plan, std::span<const PolarSample> samples,
    std::chrono::system_clock::time_point at);
