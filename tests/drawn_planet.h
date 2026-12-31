#pragma once

#include "timelapse/fits_io.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

// A round planet and point-like moons, blurred by the seeing: a core as wide
// as fwhm, and the wide wings of a real star (a Moffat profile). Levels are
// shares of full scale for each pixel, before the blur.
struct DrawnMoon { double dx, dy, light; };
inline FitsImage drawnPlanet(int side, double cx, double cy, double radius, double fwhm, double level,
    const std::vector<DrawnMoon>& moons = {}, double sky = 0.02, double noiseLevel = 0.0004)
{
    constexpr int kReach = 40, kUp = 4;
    const double a = fwhm / 2 / std::sqrt(std::pow(2.0, 1 / 2.6) - 1);
    const auto profile = [&](double x, double y) { return std::pow(1 + (x * x + y * y) / (a * a), -2.6); };
    double whole = 0;
    for (int y = -kReach; y <= kReach; ++y)
        for (int x = -kReach; x <= kReach; ++x) whole += profile(x, y);

    std::vector<double> light(static_cast<size_t>(side) * side, 0.0);
    const auto addPoint = [&](double px, double py, double amount) {
        const int ix = static_cast<int>(std::lround(px)), iy = static_cast<int>(std::lround(py));
        for (int y = std::max(0, iy - kReach); y <= std::min(side - 1, iy + kReach); ++y)
            for (int x = std::max(0, ix - kReach); x <= std::min(side - 1, ix + kReach); ++x)
                light[static_cast<size_t>(y) * side + x] += amount / whole * profile(x - px, y - py);
    };
    const int reach = static_cast<int>(std::ceil(radius)) + 1;
    for (int y = -reach; y <= reach; ++y)
        for (int x = -reach; x <= reach; ++x)
        {
            const double px = std::floor(cx) + x, py = std::floor(cy) + y;
            int inside = 0;
            for (int v = 0; v < kUp; ++v)
                for (int u = 0; u < kUp; ++u)
                    if (std::hypot(px + (u + 0.5) / kUp - 0.5 - cx, py + (v + 0.5) / kUp - 0.5 - cy) <= radius) ++inside;
            if (inside > 0) addPoint(px, py, level * inside / (kUp * kUp));
        }
    for (const DrawnMoon& moon : moons) addPoint(cx + moon.dx, cy + moon.dy, moon.light);

    FitsImage out;
    out.width = side;
    out.height = side;
    out.channels = 1;
    out.pixels.resize(light.size());
    std::mt19937 random(77);
    std::normal_distribution<double> noise(0.0, 1.0);
    for (size_t i = 0; i < light.size(); ++i)
        out.pixels[i] = static_cast<float>(std::clamp(sky + light[i] + noiseLevel * noise(random), 0.0, 1.0));
    return out;
}
