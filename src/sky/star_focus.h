#pragma once

#include "core/frame.h"
#include "detection/detection_mask.h"

#include <QtCore/QPointF>

#include <optional>
#include <vector>

// Feature-147: how wide the stars of one frame are, to focus a wide lens by hand. Works on
// mono, RGB and raw Bayer frames of 8 to 16 bits. Raw Bayer is read in blocks of 2 x 2
// pixels. Places are native pixels; the middle of the first pixel is at 0.5.

// One star, as wide as it is in this frame. Out of focus, the same light covers more pixels.
struct StarWidth
{
    QPointF place;
    double width{0};         // Across, where it has half its brightness (FWHM), in native pixels.
    double light{0};         // The sum above the sky around it. 1 is one pixel at the end of the camera's range.
    double clear{0};         // This light against its noise.
    double peak{0};          // Its brightest sample, as a share of the camera's range.
    bool overexposed{false}; // Then it looks wider than it is.
    int block{1};            // Pixels across one block: 2 for raw Bayer.

    // Narrower than this, a star and a hot pixel look the same.
    [[nodiscard]] bool tiny() const { return width < 1.5 * block; }
};

// Everything that stands out near a place, hot pixels too. Fast.
[[nodiscard]] std::vector<StarWidth> starsNear(const Frame& frame, QPointF place, double within);

// The stars that are good for focusing: alone, on clear sky, outside the mask and no hot
// pixels. The clearest first. Takes a noticeable part of a second.
[[nodiscard]] std::vector<StarWidth> starsToFocus(const Frame& frame, const DetectionMask& mask);

// How far around a star nothing else may stand out, in native pixels. So far it is looked
// for again when the camera has moved.
inline constexpr double kFocusReach = 40;

// Feature-149: is the ground around the spot as even as empty sky?
[[nodiscard]] bool onPlainSky(const Frame& frame, const StarWidth& star);
