#pragma once

#include "sky/sky_schedule.h"
#include "sky/plate_solve.h"

#include <QtCore/QString>

#include <chrono>

// Feature-129: where to send a mount so that the camera looks at the Moon.
// Pure geometry, angles in degrees. No mount, camera or clock access.

// Lower down the air, houses and trees are in the way.
constexpr double kMoonLowestDegrees = 10;
// A mount that is farther off than this has a wrong place, time or home position.
// Its limits and its choice of the pier side would then be wrong too.
constexpr double kMoonLargestErrorDegrees = 10;

// The observer's place. In practice the stars are drawn and only a telescope
// simulator moves: then, and only then, the Sun may be up.
struct MoonPlace
{
    double latitude, longitude;
    bool simulated = false;
};

// Why no slew to the Moon is possible now. Empty when it is.
[[nodiscard]] QString moonSlewProblem(const MoonPlace& place, std::chrono::system_clock::time_point utc);

// What a slew to the Moon has to do, from one solved picture.
struct MoonAim
{
    QString problem;
    SkyDirection moon{};      // Without refraction.
    StarPosition target{};    // What the mount must be told, in its own coordinates.
    double mountOff = 0;      // From where the mount says it looks to where the camera looks.
    double moonFromCamera = 0;// From the middle of the solved picture to the middle of the Moon.
};
// solved: the middle of the picture (J2000). mount: what the mount said meanwhile, in
// the coordinates that ASCOM numbers equatorialSystem.
//
// The smallest turn that carries the mount's reading to the solved place is taken for
// its error everywhere. Near the solved place that is exact. Far from it the Moon can
// be missed by up to twice the error, and a second solve beside the Moon corrects this.
[[nodiscard]] MoonAim aimAtMoon(const MoonPlace& place, StarPosition solved, StarPosition mount, int equatorialSystem,
    std::chrono::system_clock::time_point utc);

// The mount's reading as a J2000 position, to look for the stars there.
[[nodiscard]] StarPosition mountInJ2000(StarPosition mount, int equatorialSystem, std::chrono::system_clock::time_point utc);
