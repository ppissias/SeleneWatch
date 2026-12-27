#include "simulation/star_direction.h"

#include <opencv2/core/matx.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

constexpr double kDegrees = std::numbers::pi / 180.0;
constexpr double kArcsec = kDegrees / 3600.0;

SkyVector plain(const cv::Vec3d& v) { return {v[0], v[1], v[2]}; }

double centuries(std::chrono::system_clock::time_point utc)
{
    // Days since 1 January 2000, 12:00. UTC stands for the other clocks here: a
    // difference of a minute moves nothing by more than a hundredth of an arcsecond.
    return (std::chrono::duration<double>(utc.time_since_epoch()).count() / 86400.0 - 10957.5) / 36525.0;
}

cv::Matx33d turnZ(double angle)
{
    const double c = std::cos(angle), s = std::sin(angle);
    return {c, -s, 0, s, c, 0, 0, 0, 1};
}

cv::Matx33d turnY(double angle)
{
    const double c = std::cos(angle), s = std::sin(angle);
    return {c, 0, s, 0, 1, 0, -s, 0, c};
}

cv::Matx33d turnX(double angle)
{
    const double c = std::cos(angle), s = std::sin(angle);
    return {1, 0, 0, 0, c, -s, 0, s, c};
}

// From the equator of date to J2000: the precession of 2006 (Capitaine and others).
cv::Matx33d toJ2000(double t)
{
    const double zeta = 2.650545 + t * (2306.083227 + t * (0.2988499 + t * 0.01801828));
    const double z = -2.650545 + t * (2306.077181 + t * (1.0927348 + t * 0.01826837));
    const double theta = t * (2004.191903 - t * (0.4294934 + t * 0.04182264));
    return turnZ(-zeta * kArcsec) * turnY(theta * kArcsec) * turnZ(-z * kArcsec);
}

// How much higher something seems to stand than it does, by the height at which it is
// seen (Bennett's formula), in degrees.
double lift(double seenDeg)
{
    return std::max(0.0, 1.0 / std::tan((seenDeg + 7.31 / (seenDeg + 4.4)) * kDegrees)) / 60.0;
}

} // namespace

double greenwichSiderealDeg(std::chrono::system_clock::time_point utc)
{
    const double t = centuries(utc), days = t * 36525.0;
    const double turns = 0.7790572732640 + 0.00273781191135448 * days + std::fmod(days, 1.0);
    const double degrees = 360.0 * std::fmod(turns, 1.0) + (0.014506 + t * (4612.156534 + t * 1.3915817)) / 3600.0;
    return std::fmod(degrees + 720.0, 360.0);
}

std::optional<SkyPose> skyPose(const MountStance& mount, const AxisError& error,
    double latitudeDeg, double longitudeDeg, std::chrono::system_clock::time_point utc)
{
    const double sidereal = greenwichSiderealDeg(utc);
    // What the mount has turned, on its own axes: the hour angle to the west, and the
    // declination. Seen from its own pole, which it takes for that of the sky.
    const double hour = (sidereal + mount.longitudeDeg - mount.raDeg) * kDegrees, dec = mount.decDeg * kDegrees;
    // x to the meridian, y to the east, z to the pole.
    const cv::Vec3d centre(std::cos(dec) * std::cos(hour), -std::cos(dec) * std::sin(hour), std::sin(dec));
    const cv::Vec3d north(-std::sin(dec) * std::cos(hour), std::sin(dec) * std::sin(hour), std::cos(dec));

    // On the ground: x east, y north, z up. The knobs move the pole that stands above
    // the horizon, so in the south both work the other way round.
    const double latitude = latitudeDeg * kDegrees, side = latitudeDeg >= 0 ? 1 : -1;
    const cv::Matx33d onGround(0, 1, 0, -std::sin(latitude), 0, std::cos(latitude), std::cos(latitude), 0, std::sin(latitude));
    const cv::Matx33d base = turnZ(-side * error.eastArcmin / 60 * kDegrees) * turnX(side * error.upArcmin / 60 * kDegrees) * onGround;
    const cv::Vec3d seen = base * centre;
    const double height = std::asin(std::clamp(seen[2], -1.0, 1.0)) / kDegrees;
    if (height < 0) return {};

    // The light comes from a little lower than it seems to.
    const double heading = std::atan2(seen[0], seen[1]);
    const cv::Matx33d lower = turnZ(-heading) * turnX(-lift(height) * kDegrees) * turnZ(heading);
    // Back to the sky, over the true pole and the true meridian.
    const cv::Matx33d toStars = toJ2000(centuries(utc)) * turnZ((sidereal + longitudeDeg) * kDegrees) * onGround.t() * lower * base;
    return SkyPose{plain(toStars * centre), plain((mount.flipped ? -1.0 : 1.0) * (toStars * north))};
}

CameraAxes cameraAxes(const SkyPose& pose, double angleDeg, bool mirrored)
{
    const double angle = angleDeg * kDegrees;
    // Seen from inside the sky, east is to the left when north is up.
    const cv::Vec3d north(pose.north.data()), west = cv::Vec3d(pose.centre.data()).cross(north);
    const cv::Vec3d up = std::cos(angle) * north + std::sin(angle) * west;
    const cv::Vec3d right = std::cos(angle) * west - std::sin(angle) * north;
    return {pose.centre, plain(mirrored ? -right : right), plain(up)};
}
