#pragma once

#include <chrono>
#include <optional>

// The Sun's and the Moon's altitude, for the end of a session (Feature-32):
// at dawn, or when the Moon sinks below an altitude.

// Local direction in degrees, azimuth clockwise from true north.
struct SkyDirection
{
    double azimuth;
    double altitude;
};

// Local station conditions. Zero pressure disables refraction.
struct Atmosphere
{
    double pressureHpa = 1010;
    double temperatureC = 10;
};

// Apparent minus geometric altitude, degrees. For fields above the horizon.
[[nodiscard]] double refractionDegrees(double altitude, Atmosphere air);

// Approximate centres for a visibility chart, with the same site, time
// and accuracy as the altitude functions below.
[[nodiscard]] SkyDirection sunDirection(double latitudeDeg, double longitudeDeg,
    std::chrono::system_clock::time_point utc);
[[nodiscard]] SkyDirection moonDirection(double latitudeDeg, double longitudeDeg,
    std::chrono::system_clock::time_point utc);

// The Sun's geometric altitude in degrees (no refraction), seen from a place
// (degrees, north and east positive) at a UTC time. The NOAA solar
// calculator's formulas; within a few hundredths of a degree for this century.
[[nodiscard]] double sunAltitudeDegrees(double latitudeDeg, double longitudeDeg,
    std::chrono::system_clock::time_point utc);

// The Moon's topocentric altitude in degrees (its parallax included, no
// refraction). The Astronomical Almanac's low-precision lunar position;
// within a few tenths of a degree, a few hundredths against JPL Horizons.
[[nodiscard]] double moonAltitudeDegrees(double latitudeDeg, double longitudeDeg,
    std::chrono::system_clock::time_point utc);

// Which way a body passes an altitude.
enum class Crossing { Rising, Setting };

// The next time, after from and within the next two days, at which the body
// passes the given altitude in that direction, to the second. None when it
// does not (polar day or night).
[[nodiscard]] std::optional<std::chrono::system_clock::time_point> nextSunCrossing(double latitudeDeg,
    double longitudeDeg, double altitudeDeg, std::chrono::system_clock::time_point from, Crossing direction);
[[nodiscard]] std::optional<std::chrono::system_clock::time_point> nextMoonCrossing(double latitudeDeg,
    double longitudeDeg, double altitudeDeg, std::chrono::system_clock::time_point from, Crossing direction);
