#pragma once

#include "core/frame.h"

#include <QtCore/QPointF>
#include <QtCore/QRect>
#include <QtCore/QString>

#include <optional>
#include <vector>

// Feature-79: the width of a point of light (the FWHM of the point spread:
// seeing, optics and focus together), measured on one mono frame.
//
// On the Moon's limb: the edge between the lit disk and the sky is a step
// blurred by the point spread. The pixels of a short strip across the edge,
// at their distance from it, follow that step; the integral of a Gaussian is
// fitted to them (the slanted-edge method), which resolves the width below a
// pixel. The pixel's own size is taken out. Only the limb counts: the dark
// side must be sky joined to the area's border, so crater walls and ridges
// inside the disk do not; nor does an edge whose fit does not hold
// (saturated, faint, or not a sharp step, such as the terminator).
// The frame's width is the median of its edges.
//
// On stars: a Gaussian integrated over each pixel is fitted to each
// unsaturated star, and the frame's width is the median of its stars.
struct FrameWidth
{
    std::optional<double> fwhmPixels;
    int used{0};      // Edges or stars that passed.
    int saturated{0}; // Edges or stars left out because they reached full scale.
    QString problem;  // Why there is no width.
    std::vector<QPointF> places; // Where the edges or stars that passed are, in frame pixels.
};

// region is in frame pixels; an empty region means the whole frame.
[[nodiscard]] FrameWidth measureLimbWidth(const Frame& frame, const QRect& region = {});
// stars are centres in frame pixels, for example measureStarField's candidates.
[[nodiscard]] FrameWidth measureStarWidth(const Frame& frame, const std::vector<QPointF>& stars);

// The widths of several frames. Seeing changes from frame to frame, and a
// flash may fall on a sharp one, so the night's width is the lower quartile.
struct WidthSummary
{
    double lowerQuartile{0}, median{0}, upperQuartile{0};
    int frames{0};
};
[[nodiscard]] std::optional<WidthSummary> summarizeWidths(std::vector<double> widths);

// The fewest frames a summary is made from.
inline constexpr int kMinWidthFrames = 5;
