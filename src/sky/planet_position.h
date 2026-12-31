#pragma once

#include "sky/plate_solve.h"

#include <chrono>

// The bright outer planets among the stars, without the internet (Feature-143).
enum class Planet { Jupiter, Saturn, Uranus, Neptune };

// The middle of the planet as the centre of the Earth sees it, J2000. From any place on
// the ground it is at most 2.2 arcseconds elsewhere. Simon and others, Astronomy and
// Astrophysics 282, 663 (1994): mean orbits with the largest disturbances, for 1000 to
// 3000. Within 1.2 arcminutes of JPL Horizons on 487 dates from 2026 to 2045.
[[nodiscard]] StarPosition planetPosition(Planet planet, std::chrono::system_clock::time_point utc);
