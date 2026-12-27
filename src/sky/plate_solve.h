#pragma once

#include "core/frame.h"

#include <QtCore/QString>
#include <QtCore/QPointF>
#include <vector>
#include <atomic>
#include <optional>

// Local command-line solvers. Neither receives a mount connection or a site.
enum class StarSolver { Astap, Watney };

// Approximate J2000 field centre in degrees, supplied by the observer.
struct StarPosition
{
    double raDeg, decDeg;
};

// One immutable Preview frame. Zero field height asks for the solver's
// default range. An engaged fallback names the other solver, tried once.
struct SolveOptions
{
    StarSolver solver = StarSolver::Astap;
    QString executable;
    double heightDeg = 0;
    int timeoutMs = 90000;
    std::optional<StarPosition> centre;
    double searchDeg = 3; // How far around the centre. Both solvers search from it outwards.
    bool fullResolution = false;
    std::optional<QString> fallbackExecutable;
};

// Tangent-plane solution at the image centre, in degrees (J2000).
// The position angle is that of image up, measured from north toward east.
struct StarSolution
{
    double raDeg, decDeg, arcsecPerPixel, upAngleDeg;
    bool mirrored;
};

// A heuristic for choosing the next trial exposure, not a star catalogue.
struct StarField
{
    int peaks = 0;
    double background = 0;
    double clipped = 0;
    std::vector<QPointF> candidates{}; // unsaturated peak centres, native pixels from top left
};

// One worker result. A requested exposure means skip solving this frame
// and wait for a new one. The caller owns camera settings and restoration.
struct SolveResult
{
    StarField field;
    std::optional<double> nextSeconds;
    std::optional<StarSolution> solution;
    QString message;
};

// Parameters for a bounded automatic search. A zero ceiling disables it.
struct ExposureTrial
{
    double seconds = 0;
    double minimum = 0;
    double maximum = 0;
    int changes = 0;
    int direction = 0;
};

[[nodiscard]] StarField measureStarField(const Frame& frame);
[[nodiscard]] std::optional<double> nextStarExposure(StarField field, ExposureTrial trial);
// Blocking. Call only on a worker. Cancellation never touches the input frame.
[[nodiscard]] SolveResult solveStarField(FramePtr frame, SolveOptions options,
    ExposureTrial trial, const std::atomic_bool& cancel);
