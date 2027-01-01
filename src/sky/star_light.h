#pragma once

#include "core/frame_intensity.h"

#include <QtCore/QPointF>

#include <algorithm>
#include <vector>

// How the light of stars is read from a frame, for finding and following stars (Feature-144)
// and for the width of a star (Feature-147).

// A frame as brightness: pixel by pixel, or in blocks of 2 x 2 pixels for a raw colour
// sensor, so that its colours do not disturb. Refers to the frame and copies nothing.
class FrameLight
{
public:
    explicit FrameLight(const Frame& frame)
        : frame_(frame), step_(isRawBayer(frame) ? 2 : 1), width_(frame.width / step_), height_(frame.height / step_)
        , burntOut_(frameBurntOutCode(frame))
    {
    }
    // Pixels across one block.
    [[nodiscard]] int step() const { return step_; }
    [[nodiscard]] int width() const { return width_; }
    [[nodiscard]] int height() const { return height_; }
    [[nodiscard]] double at(int x, int y) const
    {
        if (step_ == 1) return frameIntensity(frame_, x, y);
        return 0.25 * (frameIntensity(frame_, 2 * x, 2 * y) + frameIntensity(frame_, 2 * x + 1, 2 * y)
            + frameIntensity(frame_, 2 * x, 2 * y + 1) + frameIntensity(frame_, 2 * x + 1, 2 * y + 1));
    }
    // The highest single sample there.
    [[nodiscard]] double highest(int x, int y) const
    {
        double high = 0;
        for (int j = 0; j < step_; ++j)
            for (int i = 0; i < step_; ++i)
            {
                const int px = step_ * x + i, py = step_ * y + j;
                if (frame_.format == PixelFormat::RGB888)
                {
                    const uint8_t* rgb = &frame_.data[3 * (static_cast<size_t>(py) * frame_.width + px)];
                    high = std::max({high, double(rgb[0]), double(rgb[1]), double(rgb[2])});
                }
                else high = std::max(high, double(frameIntensity(frame_, px, py)));
            }
        return high;
    }
    [[nodiscard]] double burntOut() const { return burntOut_; }
    [[nodiscard]] double range() const { return frameMaxCode(frame_); }
    [[nodiscard]] bool has(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }
    [[nodiscard]] QPointF native(double x, double y) const { return {(x + 0.5) * step_, (y + 0.5) * step_}; }
    [[nodiscard]] QPointF block(QPointF native) const { return {native.x() / step_ - 0.5, native.y() / step_ - 0.5}; }

private:
    const Frame& frame_;
    int step_, width_, height_;
    double burntOut_;
};

// The sky around a star: its brightness, and the scatter of single pixels or blocks.
struct SkyLevel
{
    double level{0}, noise{0};
};

// Puts the values in another order.
[[nodiscard]] double middleOf(std::vector<double>& values);
// The mean and the scatter without the stars, which only make pixels brighter.
[[nodiscard]] SkyLevel skyOf(std::vector<double>& values);
