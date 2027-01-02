#pragma once

// Feature-148: drawn pictures of a meteor in a sky with camera-like noise, for the tests of the
// search for faint meteors.

#include "core/frame.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <numbers>
#include <random>

inline constexpr int kWidth = 320, kHeight = 240;
inline constexpr double kNoise = 3, kLevel = 28;
using Light = std::function<double(int frame, int x, int y)>;

// How the samples of a picture are stored.
struct Layout
{
    PixelFormat format{PixelFormat::Mono8};
    int bits{8};
    BitAlignment alignment{BitAlignment::Low};
    BayerPattern bayer{BayerPattern::None};
};

// The light of a meteor that moves on by (vx, vy) during each exposure, as it falls on one pixel.
inline double streak(double x, double y, double fromX, double fromY, double vx, double vy, double light)
{
    constexpr double width = 0.9;
    const double length = std::hypot(vx, vy), ux = vx / length, uy = vy / length;
    const double along = (x - fromX) * ux + (y - fromY) * uy, beside = (x - fromX) * uy - (y - fromY) * ux;
    const double share = 0.5 * (std::erf((length - along) / (width * std::numbers::sqrt2)) - std::erf(-along / (width * std::numbers::sqrt2)));
    return light / length * share * std::exp(-beside * beside / (2 * width * width));
}

// A meteor on the frames from first on, so many of them. Its light is the height of its line times the length of it.
inline Light meteor(int first, int frames, double x, double y, double vx, double vy, double light)
{
    return [=](int frame, int px, int py) {
        const int i = frame - first;
        return i < 0 || i >= frames ? 0.0 : streak(px, py, x + i * vx, y + i * vy, vx, vy, light);
    };
}

inline Frame picture(int index, const Light& light, double fps = 30, const Layout& layout = {}, double noise = kNoise)
{
    Frame frame;
    frame.width = kWidth;
    frame.height = kHeight;
    frame.format = layout.format;
    frame.significantBits = layout.bits;
    frame.alignment = layout.alignment;
    frame.bayer = layout.bayer;
    frame.frameIndex = static_cast<uint64_t>(index) + 1000;
    frame.timestamp = std::chrono::sys_days(std::chrono::year(2027) / 1 / 2)
        + std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::duration<double>(index / fps));
    frame.data.resize(frameBytes(kWidth, kHeight, frame.format));
    std::mt19937 random(static_cast<unsigned>(index) * 7919U + 11U);
    std::normal_distribution<double> spread(0, noise);
    const int shift = layout.bits - 8;
    size_t i = 0;
    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x, ++i)
        {
            const double value = std::clamp(kLevel + spread(random) + (light ? light(index, x, y) : 0), 0.0, 255.0);
            if (layout.format == PixelFormat::Mono16)
            {
                const int code = static_cast<int>(std::lround(value * (1 << shift))) << (layout.alignment == BitAlignment::High ? 16 - layout.bits : 0);
                frame.data[2 * i] = static_cast<uint8_t>(code & 0xff);
                frame.data[2 * i + 1] = static_cast<uint8_t>(code >> 8);
            }
            else if (layout.format == PixelFormat::RGB888)
                std::fill_n(frame.data.begin() + static_cast<ptrdiff_t>(3 * i), 3, static_cast<uint8_t>(std::lround(value)));
            else frame.data[i] = static_cast<uint8_t>(std::lround(value));
        }
    return frame;
}

// A meteor that no single pixel shows well: 12 pixels a frame, and at most 9 above a noise of 3.
inline Light faintMeteor(int first = 60) { return meteor(first, 6, 80, 60, 10.4, 6, 110); }
