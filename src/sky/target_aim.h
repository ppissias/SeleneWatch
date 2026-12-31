#pragma once

#include "sky/plate_solve.h"
#include "sky/sky_schedule.h"

#include <QtCore/QString>

#include <chrono>

// Features 129, 143 and 144: where to send a mount so that the camera looks at the Moon, at
// a planet or at a star. Pure geometry, angles in degrees. No mount, camera or clock access.

enum class SkyTarget { Moon, Jupiter, Saturn, Uranus, Neptune, Star };
// The Moon and the planets are calculated. A star comes with its name and place.
struct GotoTarget
{
    GotoTarget(SkyTarget body = SkyTarget::Moon) : kind(body) {}
    // j2000: with the star's own motion until tonight.
    GotoTarget(QString name, StarPosition j2000) : kind(SkyTarget::Star), star(std::move(name)), place(j2000) {}
    SkyTarget kind;
    QString star;
    StarPosition place{};
};
// In a sentence: "the Moon", "Jupiter", "UCAC4 380-168166".
[[nodiscard]] QString targetName(const GotoTarget& target);

// Lower down the air, houses and trees are in the way.
constexpr double kTargetLowestDegrees = 10;
// Closer to the pole than this a solved place says little about how far the mount has
// turned in right ascension. A Sync there could do harm.
constexpr double kPoleDegrees = 15;
// The Moon's light hides the stars around it. The last stars are solved this far away.
constexpr double kBesideMoonDegrees = 5;

// The observer's place. In practice the stars are drawn and only a telescope
// simulator moves: then, and only then, the Sun may be up.
struct TargetSite
{
    double latitude, longitude;
    bool simulated = false;
};

// Where the target is, as the observer sees it.
struct TargetPlace
{
    StarPosition j2000{};
    SkyDirection direction{}; // Without refraction.
};
[[nodiscard]] TargetPlace targetPlace(const GotoTarget& target, const TargetSite& site, std::chrono::system_clock::time_point utc);

// Why no slew to it is possible now. Empty when it is.
[[nodiscard]] QString targetProblem(const GotoTarget& target, const TargetSite& site, std::chrono::system_clock::time_point utc);

// What a slew has to do, from one solved picture.
struct TargetAim
{
    QString problem;
    TargetPlace place;
    bool beside = false;      // This slew ends beside the Moon, where stars can be solved.
    bool nearPole = false;    // Of the solved picture: too close for a Sync.
    StarPosition slewTo{};    // What the mount must be told, in its own coordinates.
    double mountOff = 0;      // From where the mount says it looks to where the camera looks.
    double fromCamera = 0;    // From the middle of the solved picture to the middle of the target.
};
// solved: the middle of the picture (J2000). mount: what the mount said meanwhile, in
// the coordinates that ASCOM numbers equatorialSystem.
//
// The smallest turn that carries the mount's reading to the solved place is taken for
// its error everywhere. Near the solved place that is exact. Far from it the target can
// be missed by up to twice the error, and a second solve beside the target corrects this.
// After a Sync the reading is the solved place, and nothing is left to correct.
[[nodiscard]] TargetAim aimAt(const GotoTarget& target, const TargetSite& site, StarPosition solved, StarPosition mount,
    int equatorialSystem, std::chrono::system_clock::time_point utc);

// Between J2000 and the mount's own coordinates.
[[nodiscard]] StarPosition mountInJ2000(StarPosition mount, int equatorialSystem, std::chrono::system_clock::time_point utc);
[[nodiscard]] StarPosition mountFromJ2000(StarPosition j2000, int equatorialSystem, std::chrono::system_clock::time_point utc);
