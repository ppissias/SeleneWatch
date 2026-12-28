#pragma once

#include "detection/detection_result.h"

#include <QtCore/QString>

#include <array>
#include <optional>

// What the program knows about the preparations of a flash watch (Feature-131).
// Shares are of full scale.
struct FlashReadyFacts
{
    bool site{false};        // The observer's place is set.
    double apertureMm{0}, focalLengthMm{0}; // 0 when they are not set.
    bool running{false};
    bool preview{false};   // Running, and not Monitoring.
    bool camera{false};    // Frames of a camera, not of a recording.
    bool mono{true};
    // The ground drawn in Measure → Area. "Old": the exposure or the gain has changed since.
    std::optional<double> ground, groundBrightest;
    bool groundOld{false};
    double groundLow{0.05}, groundHigh{0.15};
    double groundMasked{0}; // The share of it inside drawn mask shapes.
    bool leftOutShown{false}; // The preview marks what is left out.
    bool stabilize{false};
    StabilizationState stabilization{StabilizationState::Off};
    bool mount{false}, calibrating{false}, calibrated{false}, guiding{false}, lockHolds{false};
    double guidingError{0}; // Pixels.
    double pointWidth{0};   // Pixels, 0 when it is not known.
    bool pointWidthMeasured{false}, measuringPointWidth{false};
    double ignoreAbove{0};
    int ignoreMargin{0}, maskShapes{0};
    double sigma{0};
    int minPixels{0};
    bool measuringNoise{false}, noiseMeasured{false}, noiseOld{false};
    double noiseProgress{0};
    std::optional<double> noise; // The K that it reaches with the present minimum patch.
    enum class Place { Unknown, Finding, Known, Lost };
    Place place{Place::Unknown};
    QString placeProblem; // Why the last try failed.
    bool checksPartners{false}; // In a group, in the Recover role.
    // Empty while the clock was not checked.
    std::optional<QString> clockWarning;
    std::optional<uint64_t> recentDrops; // None when the camera does not report them.
    bool behind{false};
};

// One line of the list.
struct ReadyStep
{
    enum class Need { Recommended, Optional, Needed };
    enum class Mark { Open, Working, Again, Done };
    QString title;
    Need need{Need::Recommended};
    Mark mark{Mark::Open};
    QString text;   // What was measured, or what is missing.
    QString button; // Empty when there is nothing to press.
    QString why;    // Why the button cannot be used now. Empty when it can.
};

// A light that needs no work: good, bad, or none when it means nothing now.
struct ReadyLight
{
    std::optional<bool> good;
    QString text;
};

// The preparations of a flash watch, in the order in which they are best done,
// and two lights. It only judges the facts: it measures nothing and changes nothing.
struct FlashReadiness
{
    enum Step { Site, Brightness, Stabilization, Guiding, Seeing, NotWatched, Noise, Coordinates, Count };
    std::array<ReadyStep, Count> steps;
    ReadyLight clock, frames;
    [[nodiscard]] int done() const;
    // Every step that is recommended, or needed for the group, is done.
    [[nodiscard]] bool ready() const;
};
[[nodiscard]] FlashReadiness judgeFlashReadiness(const FlashReadyFacts& facts);
