#pragma once

#include "core/frame.h"

#include <QtCore/QRect>
#include <QtCore/QString>
#include <QtGui/QImage>

#include <memory>
#include <optional>
#include <vector>

struct DetectionMap;

// Feature-119: which picture `live look` draws.
struct LivePictureRequest
{
    // Ground: the dark side of the Moon fills the grey scale and the sunlit part is
    // white. Sunlit: the brightest part fills it. None: black to full scale.
    enum class Stretch { Ground, Sunlit, None };
    Stretch stretch{Stretch::Ground};
    QRect region;                            // In frame pixels; empty for the whole frame.
    std::shared_ptr<const DetectionMap> excluded; // What the detector does not test: mask, glare and its margin.
    bool showExcluded{true};
    std::optional<QRect> lock;
    std::vector<QPoint> triggers;
};

// The picture and what is needed to read it.
struct LivePicture
{
    QImage image;
    QRect region;                 // The part of the frame that it shows.
    double pixelsPerFramePixel{1};
    double black{0}, white{1};    // Shares of full scale shown as black and as white.
    std::optional<double> excludedShare; // Of the region, when the map is known.
};

// The mean of the frames, for less noise: a Mono16 frame over the full 16 bits. The
// last frame alone when there is only one, or for RGB frames.
[[nodiscard]] FramePtr meanFrame(const std::vector<FramePtr>& frames);
// Draws the region with frame coordinates along its edges, at most kLongestSide wide or
// high without them. For a worker thread; the frames are only read.
[[nodiscard]] LivePicture drawLivePicture(const Frame& frame, const LivePictureRequest& request);
