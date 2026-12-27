#pragma once

#include "sky/sky_schedule.h"

#include <chrono>
#include <optional>

// Where the Moon is and how large it looks, from the time and the site alone
// (Feature-99). The only lunar theory in the program: the plate solver's
// ephemeris and the end of a session use it too.

// The Moon from the centre of the Earth: Meeus, Astronomical Algorithms, chapter
// 47 with all its terms. Angles in degrees, in the ecliptic of the date. The
// distance is within 13 km of JPL Horizons on ten dates from 2016 to 2026.
struct GeocentricMoon
{
    double julianDay{0};         // UTC, taken as UT.
    double centuries{0};         // Julian centuries of dynamical time since 2000.
    double longitudeDeg{0};
    double latitudeDeg{0};
    double distanceKm{0};
    double latitudeArgumentDeg{0}; // Meeus's F.
    double nodeDeg{0};             // The mean ascending node.
};
[[nodiscard]] GeocentricMoon geocentricMoon(std::chrono::system_clock::time_point utc);

// The same Moon from a place on the ground. The Earth is the WGS84 ellipsoid.
// All without refraction.
struct TopocentricMoon
{
    SkyDirection direction{};
    double distanceKm{0};
    // In the ecliptic of the date, for the libration.
    double longitudeDeg{0};
    double latitudeDeg{0};
    // Among the stars, in the equator of the date.
    double rightAscensionDeg{0};
    double declinationDeg{0};
    // The Moon's own north, and up to the zenith, on the sky at the Moon: from
    // celestial north through east, 0 to 360.
    double northAngleDeg{0};
    double zenithAngleDeg{0};
};
[[nodiscard]] TopocentricMoon topocentricMoon(const GeocentricMoon& moon, double latitudeDeg, double longitudeDeg,
    double heightM = 0);

// How the Moon looked at one moment.
struct MoonMoment
{
    std::chrono::system_clock::time_point utc{};
    SkyDirection direction{};
    double geocentricKm{0};
    double distanceKm{0};
    double diameterArcsec{0};
    // How much shorter the air makes the disk from top to bottom: it lifts the
    // lower edge more than the upper one. For standard air (1010 hPa, 10 °C).
    // None when the lower edge is below the horizon.
    std::optional<double> flatteningArcsec;
};
[[nodiscard]] MoonMoment moonMoment(std::chrono::system_clock::time_point utc, double latitudeDeg, double longitudeDeg,
    double heightM = 0);

// What changed between two moments, later less earlier.
struct MoonChange
{
    double distanceKm{0};
    // Its two causes: the turning Earth carries the observer, and the Moon
    // moves on its orbit.
    double rotationKm{0};
    double orbitKm{0};
    double diameterArcsec{0};
    double diameterPercent{0};
    std::optional<double> flatteningArcsec;
};
[[nodiscard]] MoonChange moonChange(const MoonMoment& from, const MoonMoment& to);

// The Moon's mean radius, km.
inline constexpr double kMoonRadiusKm = 1737.4;
