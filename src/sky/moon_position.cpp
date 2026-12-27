#include "sky/moon_position.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;
double radians(double degrees) { return degrees * kPi / 180; }
double degrees(double radians) { return radians * 180 / kPi; }
double turn(double degrees)
{
    const double rest = std::fmod(degrees, 360.0);
    return rest < 0 ? rest + 360 : rest;
}

// Meeus, table 47.A: multiples of D, M, M' and F, then the longitude's term in
// millionths of a degree and the distance's in metres.
struct LongitudeTerm { int d, m, mp, f; double longitude, distance; };
constexpr LongitudeTerm kLongitudeTerms[] = {
    {0, 0, 1, 0, 6288774, -20905355}, {2, 0, -1, 0, 1274027, -3699111}, {2, 0, 0, 0, 658314, -2955968},
    {0, 0, 2, 0, 213618, -569925}, {0, 1, 0, 0, -185116, 48888}, {0, 0, 0, 2, -114332, -3149},
    {2, 0, -2, 0, 58793, 246158}, {2, -1, -1, 0, 57066, -152138}, {2, 0, 1, 0, 53322, -170733},
    {2, -1, 0, 0, 45758, -204586}, {0, 1, -1, 0, -40923, -129620}, {1, 0, 0, 0, -34720, 108743},
    {0, 1, 1, 0, -30383, 104755}, {2, 0, 0, -2, 15327, 10321}, {0, 0, 1, 2, -12528, 0},
    {0, 0, 1, -2, 10980, 79661}, {4, 0, -1, 0, 10675, -34782}, {0, 0, 3, 0, 10034, -23210},
    {4, 0, -2, 0, 8548, -21636}, {2, 1, -1, 0, -7888, 24208}, {2, 1, 0, 0, -6766, 30824},
    {1, 0, -1, 0, -5163, -8379}, {1, 1, 0, 0, 4987, -16675}, {2, -1, 1, 0, 4036, -12831},
    {2, 0, 2, 0, 3994, -10445}, {4, 0, 0, 0, 3861, -11650}, {2, 0, -3, 0, 3665, 14403},
    {0, 1, -2, 0, -2689, -7003}, {2, 0, -1, 2, -2602, 0}, {2, -1, -2, 0, 2390, 10056}, {1, 0, 1, 0, -2348, 6322},
    {2, -2, 0, 0, 2236, -9884}, {0, 1, 2, 0, -2120, 5751}, {0, 2, 0, 0, -2069, 0}, {2, -2, -1, 0, 2048, -4950},
    {2, 0, 1, -2, -1773, 4130}, {2, 0, 0, 2, -1595, 0}, {4, -1, -1, 0, 1215, -3958}, {0, 0, 2, 2, -1110, 0},
    {3, 0, -1, 0, -892, 3258}, {2, 1, 1, 0, -810, 2616}, {4, -1, -2, 0, 759, -1897}, {0, 2, -1, 0, -713, -2117},
    {2, 2, -1, 0, -700, 2354}, {2, 1, -2, 0, 691, 0}, {2, -1, 0, -2, 596, 0}, {4, 0, 1, 0, 549, -1423},
    {0, 0, 4, 0, 537, -1117}, {4, -1, 0, 0, 520, -1571}, {1, 0, -2, 0, -487, -1739}, {2, 1, 0, -2, -399, 0},
    {0, 0, 2, -2, -381, -4421}, {1, 1, 1, 0, 351, 0}, {3, 0, -2, 0, -340, 0}, {4, 0, -3, 0, 330, 0},
    {2, -1, 2, 0, 327, 0}, {0, 2, 1, 0, -323, 1165}, {1, 1, -1, 0, 299, 0}, {2, 0, 3, 0, 294, 0},
    {2, 0, -1, -2, 0, 8752},
};

// Table 47.B, the latitude: the 20 largest of its 60 terms. Each of the others
// is below 0.002 degrees.
struct LatitudeTerm { int d, m, mp, f; double latitude; };
constexpr LatitudeTerm kLatitudeTerms[] = {
    {0, 0, 0, 1, 5128122}, {0, 0, 1, 1, 280602}, {0, 0, 1, -1, 277693}, {2, 0, 0, -1, 173237},
    {2, 0, -1, 1, 55413}, {2, 0, -1, -1, 46271}, {2, 0, 0, 1, 32573}, {0, 0, 2, 1, 17198}, {2, 0, 1, -1, 9266},
    {0, 0, 2, -1, 8822}, {2, -1, 0, -1, 8216}, {2, 0, -2, -1, 4324}, {2, 0, 1, 1, 4200}, {2, 1, 0, -1, -3359},
    {2, -1, -1, 1, 2463}, {2, -1, 0, 1, 2211}, {2, -1, -1, -1, 2065}, {0, 1, -1, -1, -1870}, {4, 0, -1, -1, 1828},
    {0, 1, 0, 1, -1794},
};

using Vector = std::array<double, 3>;
double dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vector cross(const Vector& a, const Vector& b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
Vector scaled(const Vector& v, double by) { return {v[0] * by, v[1] * by, v[2] * by}; }
Vector towards(double longitudeDeg, double latitudeDeg)
{
    const double l = radians(longitudeDeg), b = radians(latitudeDeg);
    return {std::cos(b) * std::cos(l), std::cos(b) * std::sin(l), std::sin(b)};
}
// A turn about the first axis, by the obliquity of the ecliptic: from the
// ecliptic to the equator with a positive angle.
Vector tilted(const Vector& v, double angle)
{
    return {v[0], v[1] * std::cos(angle) - v[2] * std::sin(angle), v[1] * std::sin(angle) + v[2] * std::cos(angle)};
}

} // namespace

GeocentricMoon geocentricMoon(std::chrono::system_clock::time_point utc)
{
    GeocentricMoon moon;
    moon.julianDay = std::chrono::duration<double>(utc.time_since_epoch()).count() / 86400.0 + 2440587.5;
    constexpr double kDynamicalSeconds = 69; // Dynamical time less UTC in these years.
    const double t = (moon.julianDay + kDynamicalSeconds / 86400.0 - 2451545.0) / 36525.0;
    moon.centuries = t;
    const double t2 = t * t, t3 = t2 * t, t4 = t3 * t;
    const double mean = turn(218.3164477 + 481267.88123421 * t - 0.0015786 * t2 + t3 / 538841.0 - t4 / 65194000.0);
    const double d = turn(297.8501921 + 445267.1114034 * t - 0.0018819 * t2 + t3 / 545868.0 - t4 / 113065000.0);
    const double m = turn(357.5291092 + 35999.0502909 * t - 0.0001536 * t2 + t3 / 24490000.0);
    const double mp = turn(134.9633964 + 477198.8675055 * t + 0.0087414 * t2 + t3 / 69699.0 - t4 / 14712000.0);
    const double f = turn(93.2720950 + 483202.0175233 * t - 0.0036539 * t2 - t3 / 3526000.0 + t4 / 863310000.0);
    const double a1 = turn(119.75 + 131.849 * t), a2 = turn(53.09 + 479264.290 * t), a3 = turn(313.45 + 481266.484 * t);
    const double e = 1.0 - 0.002516 * t - 0.0000074 * t2;
    const auto s = [](double angle) { return std::sin(radians(angle)); };
    const auto share = [e](int sun) { return sun == 0 ? 1.0 : std::abs(sun) == 1 ? e : e * e; };

    double longitude = 3958.0 * s(a1) + 1962.0 * s(mean - f) + 318.0 * s(a2);
    double distance = 0;
    for (const LongitudeTerm& term : kLongitudeTerms)
    {
        const double angle = radians(term.d * d + term.m * m + term.mp * mp + term.f * f);
        longitude += term.longitude * share(term.m) * std::sin(angle);
        distance += term.distance * share(term.m) * std::cos(angle);
    }
    double latitude = -2235.0 * s(mean) + 382.0 * s(a3) + 175.0 * s(a1 - f) + 175.0 * s(a1 + f) + 127.0 * s(mean - mp)
        - 115.0 * s(mean + mp);
    for (const LatitudeTerm& term : kLatitudeTerms)
        latitude += term.latitude * share(term.m) * s(term.d * d + term.m * m + term.mp * mp + term.f * f);

    moon.longitudeDeg = turn(mean + longitude / 1e6);
    moon.latitudeDeg = latitude / 1e6;
    moon.distanceKm = 385000.56 + distance / 1000;
    moon.latitudeArgumentDeg = f;
    moon.nodeDeg = turn(125.0445479 - 1934.1362891 * t + 0.0020754 * t2 + t3 / 467441.0 - t4 / 60616000.0);
    return moon;
}

TopocentricMoon topocentricMoon(const GeocentricMoon& moon, double latitudeDeg, double longitudeDeg, double heightM)
{
    const double obliquity = radians(23.4392911 - 0.0130042 * moon.centuries);
    const Vector centre = tilted(scaled(towards(moon.longitudeDeg, moon.latitudeDeg), moon.distanceKm), obliquity);

    // The site, from the centre of the Earth, turned with the sidereal time.
    const double days = moon.julianDay - 2451545.0, t = days / 36525.0;
    const double sidereal = turn(280.46061837 + 360.98564736629 * days + 0.000387933 * t * t - t * t * t / 38710000.0
        + longitudeDeg);
    constexpr double kEquatorKm = 6378.137, kFlattening = 1 / 298.257223563, kSquared = kFlattening * (2 - kFlattening);
    const double phi = radians(latitudeDeg), heightKm = heightM / 1000;
    const double normal = kEquatorKm / std::sqrt(1 - kSquared * std::sin(phi) * std::sin(phi));
    const Vector up = towards(sidereal, latitudeDeg);
    const Vector site{(normal + heightKm) * up[0], (normal + heightKm) * up[1],
        (normal * (1 - kSquared) + heightKm) * up[2]};
    const Vector east{-std::sin(radians(sidereal)), std::cos(radians(sidereal)), 0};

    TopocentricMoon seen;
    const Vector line{centre[0] - site[0], centre[1] - site[1], centre[2] - site[2]};
    seen.distanceKm = std::sqrt(dot(line, line));
    const Vector sight = scaled(line, 1 / seen.distanceKm);
    seen.direction = {turn(degrees(std::atan2(dot(sight, east), dot(sight, cross(up, east))))),
        degrees(std::asin(std::clamp(dot(sight, up), -1.0, 1.0)))};
    seen.rightAscensionDeg = turn(degrees(std::atan2(sight[1], sight[0])));
    seen.declinationDeg = degrees(std::asin(std::clamp(sight[2], -1.0, 1.0)));
    const Vector ecliptic = tilted(sight, -obliquity);
    seen.longitudeDeg = turn(degrees(std::atan2(ecliptic[1], ecliptic[0])));
    seen.latitudeDeg = degrees(std::asin(std::clamp(ecliptic[2], -1.0, 1.0)));

    // Celestial east and north at the Moon. Its pole leans 1.54242 degrees from
    // the pole of the ecliptic, 90 degrees after the node.
    const double level = std::hypot(sight[0], sight[1]);
    const Vector skyEast{-sight[1] / level, sight[0] / level, 0}, skyNorth = cross(sight, skyEast);
    const auto angleOf = [&](const Vector& v) { return turn(degrees(std::atan2(dot(v, skyEast), dot(v, skyNorth)))); };
    seen.northAngleDeg = angleOf(tilted(towards(moon.nodeDeg + 90, 90 - 1.54242), obliquity));
    seen.zenithAngleDeg = angleOf(up);
    return seen;
}

MoonMoment moonMoment(std::chrono::system_clock::time_point utc, double latitudeDeg, double longitudeDeg, double heightM)
{
    const GeocentricMoon moon = geocentricMoon(utc);
    const TopocentricMoon seen = topocentricMoon(moon, latitudeDeg, longitudeDeg, heightM);
    MoonMoment moment{utc, seen.direction, moon.distanceKm, seen.distanceKm};
    const double radius = degrees(std::asin(kMoonRadiusKm / seen.distanceKm));
    moment.diameterArcsec = 2 * radius * 3600;
    const double lower = seen.direction.altitude - radius, upper = seen.direction.altitude + radius;
    if (lower >= 0)
        moment.flatteningArcsec = (refractionDegrees(lower, {}) - refractionDegrees(upper, {})) * 3600;
    return moment;
}

MoonChange moonChange(const MoonMoment& from, const MoonMoment& to)
{
    MoonChange change;
    change.distanceKm = to.distanceKm - from.distanceKm;
    change.orbitKm = to.geocentricKm - from.geocentricKm;
    change.rotationKm = change.distanceKm - change.orbitKm;
    change.diameterArcsec = to.diameterArcsec - from.diameterArcsec;
    change.diameterPercent = from.diameterArcsec > 0 ? 100 * change.diameterArcsec / from.diameterArcsec : 0;
    if (from.flatteningArcsec && to.flatteningArcsec) change.flatteningArcsec = *to.flatteningArcsec - *from.flatteningArcsec;
    return change;
}
