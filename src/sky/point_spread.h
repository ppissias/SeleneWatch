#pragma once

#include "core/frame.h"

#include <QtCore/QPointF>
#include <QtCore/QRect>
#include <QtCore/QSize>
#include <QtCore/QString>

#include <optional>
#include <vector>

// Minimum usable limb-box dimensions matching measureLimbWidth(): a 10 px
// inset on every side leaves at least 4 px across and 52 px along the edge so
// at least five stretches spaced 12 px apart can fit.
inline constexpr int kMinLimbBoxShortSide = 24;
inline constexpr int kMinLimbBoxLongSide = 72;

// Empty when box overlaps frameSize with enough room to measure five stretches
// of the limb, or a plain explanation otherwise.
[[nodiscard]] QString limbBoxProblem(const QRect& box, QSize frameSize);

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
struct FrameWidth
{
    std::optional<double> fwhmPixels;
    int used{0};      // Edges that passed.
    int saturated{0}; // Edges left out because they reached full scale.
    QString problem;  // Why there is no width.
    std::vector<QPointF> places; // Where the edges that passed are, in frame pixels.
};

// region is in frame pixels; an empty region means the whole frame.
[[nodiscard]] FrameWidth measureLimbWidth(const Frame& frame, const QRect& region = {});

// Feature-110: the same width from the earthlit limb, which measureLimbWidth()
// cannot use: it is too faint for one frame, or an overexposed crescent is in
// the picture as well. The frames must follow each other closely, with the
// mount tracking; they are averaged. The limb is a long arc with nothing but
// sky outside it. Stretches of 60 px along it are fitted together with one
// width, which must be certain to about 17%. The relief of the ground at the
// limb adds to the width, so it is an upper limit.
[[nodiscard]] FrameWidth measureEarthlitLimbWidth(const std::vector<FramePtr>& frames, const QRect& region = {});
// Frames to average for it, about a third of a second at 30 frames a second.
inline constexpr int kEarthlitFrames = 11;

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
