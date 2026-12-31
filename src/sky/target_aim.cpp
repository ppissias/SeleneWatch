#include "sky/target_aim.h"

#include "sky/equator.h"
#include "sky/moon_position.h"
#include "sky/planet_position.h"
#include "sky/polar_alignment.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <opencv2/core/matx.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

using std::chrono::system_clock;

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

// The next time that the target stands this high, by the hour angle alone: in a day even
// the Moon is only some minutes later, and a planet some seconds.
std::optional<system_clock::time_point> rises(const GotoTarget& target, const TargetSite& site, system_clock::time_point utc)
{
    if (target.kind == SkyTarget::Moon) return nextMoonCrossing(site.latitude, site.longitude, kTargetLowestDegrees, utc, Crossing::Rising);
    const StarPosition p = equatorOfDate(targetPlace(target, site, utc).j2000, utc);
    const double lat = site.latitude * kDegree, dec = p.decDeg * kDegree;
    const double cosine = (std::sin(kTargetLowestDegrees * kDegree) - std::sin(lat) * std::sin(dec)) / (std::cos(lat) * std::cos(dec));
    if (!(std::abs(cosine) < 1)) return std::nullopt;
    const double hour = siderealOverGreenwich(utc) + site.longitude - p.raDeg;
    const double wait = std::fmod(-std::acos(cosine) / kDegree - hour + 1080, 360) / 360.98565; // Days.
    return utc + std::chrono::duration_cast<system_clock::duration>(std::chrono::duration<double>(wait * 86400));
}

} // namespace

QString targetName(const GotoTarget& target)
{
    if (target.kind == SkyTarget::Star) return target.star;
    static const char* const names[] = {"the Moon", "Jupiter", "Saturn", "Uranus", "Neptune"};
    return names[static_cast<int>(target.kind)];
}

TargetPlace targetPlace(const GotoTarget& target, const TargetSite& site, system_clock::time_point utc)
{
    if (target.kind == SkyTarget::Moon)
    {
        const TopocentricMoon moon = topocentricMoon(geocentricMoon(utc), site.latitude, site.longitude);
        return {equatorOf2000({moon.rightAscensionDeg, moon.declinationDeg}, utc), moon.direction};
    }
    const StarPosition p = target.kind == SkyTarget::Star ? target.place
        : planetPosition(static_cast<Planet>(static_cast<int>(target.kind) - 1), utc);
    return {p, directionOf(equatorOfDate(p, utc), site.latitude, site.longitude, utc)};
}
static_assert(static_cast<int>(SkyTarget::Jupiter) - 1 == static_cast<int>(Planet::Jupiter)
    && static_cast<int>(SkyTarget::Neptune) - 1 == static_cast<int>(Planet::Neptune));

QString targetProblem(const GotoTarget& target, const TargetSite& site, system_clock::time_point utc)
{
    if (!site.simulated && sunAltitudeDegrees(site.latitude, site.longitude, utc) >= 0)
        return "The Sun is above the horizon. SeleneWatch does not know which way a mount turns, and it could pass the Sun. Wait for night.";
    const double height = targetPlace(target, site, utc).direction.altitude;
    if (height >= kTargetLowestDegrees) return {};
    QString name = targetName(target);
    if (!name.isEmpty()) name[0] = name[0].toUpper();
    QString text = name + (height < 0 ? QString(" is below the horizon.") : QString(" is only %1° high.").arg(height, 0, 'f', 0));
    if (const auto next = rises(target, site, utc))
        text += QString(" It reaches %1° at %2 UTC.").arg(kTargetLowestDegrees).arg(QDateTime::fromSecsSinceEpoch(
            std::chrono::duration_cast<std::chrono::seconds>(next->time_since_epoch()).count(), QTimeZone::UTC).toString("dd MMM HH:mm"));
    return text;
}

StarPosition mountInJ2000(StarPosition mount, int equatorialSystem, system_clock::time_point utc)
{
    return equatorialSystem == kAscomJ2000 ? mount : equatorOf2000(mount, utc);
}

StarPosition mountFromJ2000(StarPosition j2000, int equatorialSystem, system_clock::time_point utc)
{
    return equatorialSystem == kAscomJ2000 ? j2000 : equatorOfDate(j2000, utc);
}

TargetAim aimAt(const GotoTarget& target, const TargetSite& site, StarPosition solved, StarPosition mount, int equatorialSystem,
    system_clock::time_point utc)
{
    TargetAim aim;
    if (equatorialSystem < 0 || equatorialSystem > kAscomJ2000)
    {
        aim.problem = QString("The mount uses coordinate system %1, which SeleneWatch does not know. Choose JNow or J2000 in its driver.").arg(equatorialSystem);
        return aim;
    }
    aim.problem = targetProblem(target, site, utc);
    aim.place = targetPlace(target, site, utc);
    const StarPosition says = mountInJ2000(mount, equatorialSystem, utc);
    aim.nearPole = std::abs(equatorOfDate(solved, utc).decDeg) > 90 - kPoleDegrees;
    aim.mountOff = equatorialFieldDistance(says, solved);
    aim.fromCamera = equatorialFieldDistance(solved, aim.place.j2000);
    StarPosition wanted = aim.place.j2000;
    // The stars of a picture this close to the Moon were solved, so from here the way is short enough.
    if (target.kind == SkyTarget::Moon && aim.fromCamera > 1.6 * kBesideMoonDegrees)
    {
        // On the same hour angle, so on the same side of the pier, and higher in the sky.
        aim.beside = true;
        wanted.decDeg += site.latitude > wanted.decDeg ? kBesideMoonDegrees : -kBesideMoonDegrees;
    }
    // The mount's error backwards: from the camera's direction to the mount's reading.
    aim.slewTo = mountFromJ2000(positionOf(carried(vectorOf(wanted), vectorOf(solved), vectorOf(says))), equatorialSystem, utc);
    return aim;
}
