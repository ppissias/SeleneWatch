#pragma once

#include "core/frame.h"

#include <optional>
#include <vector>

// Feature-141: the measurements of the helper for a planet's two exposures. No widgets
// and no threads. They say what the frames show and which exposure is worth a try;
// nothing here changes a camera.

// How well a planet is exposed in one frame. Levels are shares of the range.
struct PlanetExposure
{
    static constexpr double kLow = 0.50, kHigh = 0.75, kAim = 0.70;

    double level{0};          // its brightest part: 95% of its pixels are darker
    double background{0};     // the middle value of the frame, sky and black level
    bool burntOut{false};     // more than 1% of its pixels
    double secondsForAim{0};  // calculated from level; half the present exposure when burnt out
};
// The planet is the largest bright area of the frame. Nothing when none stands out.
[[nodiscard]] std::optional<PlanetExposure> measurePlanet(const Frame& frame, double exposureSeconds);

// What the long bursts of the time-lapse would collect.
struct LongBurstPlan
{
    double windowSeconds{20};
    double fastestFramesPerSecond{30}; // of the camera with a short exposure
    double longestExposureSeconds{0.9};
    int mostFrames{200};
    [[nodiscard]] double frames(double exposureSeconds) const;
};

// How a small spot beside the planet would look in a stack of a long burst. It can be a
// moon, a star or a hot pixel; the numbers are the same.
struct SpotExposure
{
    static constexpr double kClear = 10; // signal-to-noise
    // Nothing: no spot stands out at this place in the frames so far.
    enum class State { Nothing, BurntOut, Clear, TooFaint };

    State state{State::Nothing};
    double x{0}, y{0};           // where it was found, in frame pixels
    double signalToNoise{0};     // in one stack
    double secondsToTry{0};      // shorter when burnt out, longer when too faint; 0 when no exposure is enough
};

// Adds up the frames of a few seconds around the place the observer clicked.
class SpotMeasurement
{
public:
    static constexpr int kReach = 24; // cells to each side; a cell is a pixel, or 2 × 2 of a colour camera

    // x and y in frame pixels.
    SpotMeasurement(double x, double y) : x_(x), y_(y) {}
    // False when the place is too close to the edge or the layout of the frames has changed.
    bool add(const Frame& frame);
    [[nodiscard]] int frames() const { return frames_; }
    // From the third frame on. exposureSeconds is that of the frames added.
    [[nodiscard]] std::optional<SpotExposure> result(double exposureSeconds, const LongBurstPlan& plan) const;

private:
    static constexpr int kSide = 2 * kReach + 1;
    double x_{0}, y_{0};
    int cell_{0};              // frame pixels to a cell; 0 before the first frame
    int left_{0}, top_{0};     // of the box, in cells
    FrameInfo layout_;
    std::vector<double> mean_, squares_;
    std::vector<int> burntOut_;
    int frames_{0};
};
