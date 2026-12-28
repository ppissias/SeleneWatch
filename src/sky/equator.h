#pragma once

#include "sky/plate_solve.h"

#include <chrono>

// The equator and its zero point turn slowly: about 0.35° since 2000. Star catalogues
// and the plate solvers give positions for 2000 (J2000), the Moon's position and most
// mounts use those of today. Angles in degrees. Nutation and aberration, together below
// 0.01°, are left out.

// The three turns from J2000 to the mean equator of date (IAU 1976).
struct Precession
{
    double zeta, theta, z;
};
[[nodiscard]] Precession precession(std::chrono::system_clock::time_point utc);

[[nodiscard]] StarPosition equatorOfDate(StarPosition j2000, std::chrono::system_clock::time_point utc);
[[nodiscard]] StarPosition equatorOf2000(StarPosition ofDate, std::chrono::system_clock::time_point utc);
