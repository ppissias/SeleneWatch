#include "sky/moon_aim.h"

#include "sky/equator.h"
#include "sky/moon_position.h"
#include "sky/polar_alignment.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <opencv2/core/matx.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

constexpr double kDegree = std::numbers::pi / 180;
constexpr int kAscomJ2000 = 2; // 0 (other) and 1 (topocentric) are taken for the equator of today.

cv::Vec3d vectorOf(StarPosition p)
{
    const double ra = p.raDeg * kDegree, dec = p.decDeg * kDegree;
    return {std::cos(dec) * std::cos(ra), std::cos(dec) * std::sin(ra), std::sin(dec)};
}

StarPosition positionOf(const cv::Vec3d& v)
{
    return {std::fmod(std::atan2(v[1], v[0]) / kDegree + 360, 360), std::asin(std::clamp(v[2], -1.0, 1.0)) / kDegree};
}

// v, turned as the smallest turn carries a to b.
cv::Vec3d carried(const cv::Vec3d& v, const cv::Vec3d& a, const cv::Vec3d& b)
{
    cv::Vec3d axis = a.cross(b);
    const double s = cv::norm(axis), c = a.dot(b);
    if (s < 1e-12) return v;
    axis *= 1 / s;
    return v * c + axis.cross(v) * s + axis * (axis.dot(v) * (1 - c));
}

} // namespace

QString moonSlewProblem(const MoonPlace& place, std::chrono::system_clock::time_point utc)
{
    if (!place.simulated && sunAltitudeDegrees(place.latitude, place.longitude, utc) >= 0)
        return "The Sun is above the horizon. SeleneWatch does not know which way a mount turns, and it could pass the Sun. Wait for night.";
    const double height = moonAltitudeDegrees(place.latitude, place.longitude, utc);
    if (height >= kMoonLowestDegrees) return {};
    QString text = height < 0 ? QString("The Moon is below the horizon.") : QString("The Moon is only %1° high.").arg(height, 0, 'f', 0);
    if (const auto rises = nextMoonCrossing(place.latitude, place.longitude, kMoonLowestDegrees, utc, Crossing::Rising))
        text += QString(" It reaches %1° at %2 UTC.").arg(kMoonLowestDegrees).arg(QDateTime::fromSecsSinceEpoch(
            std::chrono::duration_cast<std::chrono::seconds>(rises->time_since_epoch()).count(), QTimeZone::UTC).toString("dd MMM HH:mm"));
    return text;
}

StarPosition mountInJ2000(StarPosition mount, int equatorialSystem, std::chrono::system_clock::time_point utc)
{
    return equatorialSystem == kAscomJ2000 ? mount : equatorOf2000(mount, utc);
}

MoonAim aimAtMoon(const MoonPlace& place, StarPosition solved, StarPosition mount, int equatorialSystem,
    std::chrono::system_clock::time_point utc)
{
    MoonAim aim;
    if (equatorialSystem < 0 || equatorialSystem > kAscomJ2000)
    {
        aim.problem = QString("The mount uses coordinate system %1, which SeleneWatch does not know. Choose JNow or J2000 in its driver.").arg(equatorialSystem);
        return aim;
    }
    const TopocentricMoon seen = topocentricMoon(geocentricMoon(utc), place.latitude, place.longitude);
    aim.moon = seen.direction;
    const StarPosition moon = mountInJ2000({seen.rightAscensionDeg, seen.declinationDeg}, 1, utc);
    const StarPosition says = mountInJ2000(mount, equatorialSystem, utc);
    aim.mountOff = equatorialFieldDistance(says, solved);
    aim.moonFromCamera = equatorialFieldDistance(solved, moon);
    // The mount's error backwards: from the camera's direction to the mount's reading.
    const StarPosition target = positionOf(carried(vectorOf(moon), vectorOf(solved), vectorOf(says)));
    aim.target = equatorialSystem == kAscomJ2000 ? target : equatorOfDate(target, utc);
    aim.problem = moonSlewProblem(place, utc);
    if (aim.problem.isEmpty() && aim.mountOff > kMoonLargestErrorDegrees)
        aim.problem = QString("The mount looks %1° away from where it says. Up to %2° can be corrected here. "
            "Check its place, its time and its home position, or align it on a star first.").arg(aim.mountOff, 0, 'f', 1).arg(kMoonLargestErrorDegrees);
    return aim;
}
