#include "sky/equator.h"

#include <opencv2/core/matx.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

constexpr double kDegree = std::numbers::pi / 180;

cv::Matx33d turnZ(double degrees)
{
    const double c = std::cos(degrees * kDegree), s = std::sin(degrees * kDegree);
    return {c, -s, 0, s, c, 0, 0, 0, 1};
}

cv::Matx33d turnY(double degrees)
{
    const double c = std::cos(degrees * kDegree), s = std::sin(degrees * kDegree);
    return {c, 0, s, 0, 1, 0, -s, 0, c};
}

StarPosition turned(StarPosition p, const cv::Matx33d& by)
{
    const double ra = p.raDeg * kDegree, dec = p.decDeg * kDegree;
    const cv::Vec3d v = by * cv::Vec3d(std::cos(dec) * std::cos(ra), std::cos(dec) * std::sin(ra), std::sin(dec));
    return {std::fmod(std::atan2(v[1], v[0]) / kDegree + 360, 360), std::asin(std::clamp(v[2], -1.0, 1.0)) / kDegree};
}

cv::Matx33d toDate(std::chrono::system_clock::time_point utc)
{
    const Precession p = precession(utc);
    return turnZ(p.z) * turnY(-p.theta) * turnZ(p.zeta);
}

} // namespace

Precession precession(std::chrono::system_clock::time_point utc)
{
    const double t = (std::chrono::duration<double>(utc.time_since_epoch()).count() / 86400 - 10957.5) / 36525;
    return {t * (2306.2181 + t * (0.30188 + t * 0.017998)) / 3600, t * (2004.3109 - t * (0.42665 + t * 0.041833)) / 3600,
        t * (2306.2181 + t * (1.09468 + t * 0.018203)) / 3600};
}

StarPosition equatorOfDate(StarPosition j2000, std::chrono::system_clock::time_point utc)
{
    return turned(j2000, toDate(utc));
}

StarPosition equatorOf2000(StarPosition ofDate, std::chrono::system_clock::time_point utc)
{
    return turned(ofDate, toDate(utc).t());
}

double siderealOverGreenwich(std::chrono::system_clock::time_point utc)
{
    // UTC is within a second of the turning Earth: 15 arcseconds.
    const double days = std::chrono::duration<double>(utc.time_since_epoch()).count() / 86400 - 10957.5, t = days / 36525;
    return std::fmod(std::fmod(280.46061837 + 360.98564736629 * days + t * t * (0.000387933 - t / 38710000), 360.0) + 360, 360);
}

SkyDirection directionOf(StarPosition ofDate, double latitudeDeg, double longitudeDeg, std::chrono::system_clock::time_point utc)
{
    const double hour = (siderealOverGreenwich(utc) + longitudeDeg - ofDate.raDeg) * kDegree;
    const double dec = ofDate.decDeg * kDegree, lat = latitudeDeg * kDegree;
    const double east = -std::cos(dec) * std::sin(hour);
    const double north = std::sin(dec) * std::cos(lat) - std::cos(dec) * std::cos(hour) * std::sin(lat);
    const double up = std::sin(lat) * std::sin(dec) + std::cos(lat) * std::cos(dec) * std::cos(hour);
    return {std::fmod(std::atan2(east, north) / kDegree + 360, 360), std::asin(std::clamp(up, -1.0, 1.0)) / kDegree};
}
