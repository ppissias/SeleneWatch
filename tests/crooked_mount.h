#pragma once

// A mount that stands crooked and turns only in right ascension, by plain rotations in a
// frame of east, north and up. It shares no formula with the measurement that it tests,
// except polarHint, which gives a direction of the sky its J2000 coordinates.

#include "sky/polar_alignment.h"

#include <array>
#include <chrono>
#include <cmath>
#include <numbers>

namespace crooked {

using Vector = std::array<double, 3>;
constexpr double kDegree = std::numbers::pi / 180;

inline double dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vector cross(const Vector& a, const Vector& b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
inline Vector rotated(const Vector& v, const Vector& axis, double degrees)
{
    const double c = std::cos(degrees * kDegree), s = std::sin(degrees * kDegree), k = dot(axis, v) * (1 - c);
    const Vector side = cross(axis, v);
    return {v[0] * c + side[0] * s + axis[0] * k, v[1] * c + side[1] * s + axis[1] * k, v[2] * c + side[2] * s + axis[2] * k};
}
inline Vector vectorOf(SkyDirection d)
{
    const double az = d.azimuth * kDegree, alt = d.altitude * kDegree;
    return {std::cos(alt) * std::sin(az), std::cos(alt) * std::cos(az), std::sin(alt)};
}
inline SkyDirection directionOf(const Vector& v)
{
    return {std::fmod(std::atan2(v[0], v[1]) / kDegree + 360, 360), std::atan2(v[2], std::hypot(v[0], v[1])) / kDegree};
}
constexpr Vector kEast{1, 0, 0}, kUp{0, 0, 1};

// For a place in the north. The time of the first shot is that of its first view.
class Mount
{
public:
    // The axis is too high and too far east by these degrees. With an offset of the home
    // the first view is also that much too high.
    Mount(const PolarPlan& plan, double upDeg, double eastDeg, double homeDeg = 0)
        : plan_(plan), axis_(vectorOf({0, plan.latitude})), centre_(vectorOf({plan.first.azimuth, plan.first.altitude + homeDeg}))
    {
        const Vector side = cross(centre_, kUp);
        const double length = std::sqrt(dot(side, side));
        up_ = {side[0] / length, side[1] / length, side[2] / length};
        turnTripod(kEast, upDeg);
        turnTripod(kUp, -eastDeg);
    }
    // Turns everything, right-handed.
    void turnTripod(const Vector& about, double degrees)
    {
        for (Vector* v : {&axis_, &centre_, &up_}) *v = rotated(*v, about, degrees);
    }
    // The true error now: the total, and too high and too far east. In degrees.
    [[nodiscard]] std::array<double, 3> error() const
    {
        const Vector pole = vectorOf({0, plan_.latitude}), side = cross(axis_, pole);
        const SkyDirection now = directionOf(axis_);
        return {std::atan2(std::sqrt(dot(side, side)), dot(axis_, pole)) / kDegree, now.altitude - plan_.latitude, std::remainder(now.azimuth, 360.0)};
    }
    // The solved image of an exposure that ended now, after these turns to the west.
    [[nodiscard]] PolarSample shot(double westDeg, std::chrono::system_clock::time_point utc, std::chrono::steady_clock::time_point steady, double exposure)
    {
        using namespace std::chrono;
        const auto middle = utc - duration_cast<system_clock::duration>(duration<double>(exposure / 2));
        if (began_ == system_clock::time_point{}) began_ = middle;
        const double angle = westDeg + duration<double>(middle - began_).count() * 360 / 86164.09;
        const Vector v = rotated(centre_, axis_, -angle), u = rotated(up_, axis_, -angle);
        const StarPosition place = polarHint(plan_, directionOf(v), middle);
        const Vector here = catalogue(v, middle), above = catalogue({v[0] + 1e-4 * u[0], v[1] + 1e-4 * u[1], v[2] + 1e-4 * u[2]}, middle);
        const Vector step{above[0] - here[0], above[1] - here[1], above[2] - here[2]};
        const Vector east{-std::sin(place.raDeg * kDegree), std::cos(place.raDeg * kDegree), 0};
        const double upAngle = std::atan2(dot(step, east), dot(step, cross(here, east))) / kDegree;
        return {{place.raDeg, place.decDeg, 1, upAngle, false}, utc, steady, exposure};
    }

private:
    [[nodiscard]] Vector catalogue(const Vector& v, std::chrono::system_clock::time_point at) const
    {
        const StarPosition place = polarHint(plan_, directionOf(v), at);
        const double ra = place.raDeg * kDegree, dec = place.decDeg * kDegree;
        return {std::cos(dec) * std::cos(ra), std::cos(dec) * std::sin(ra), std::sin(dec)};
    }

    const PolarPlan plan_;
    Vector axis_, centre_, up_;
    std::chrono::system_clock::time_point began_{};
};

} // namespace crooked
