#pragma once

#include <array>
#include <chrono>
#include <optional>

// Feature-124: where the simulated telescope really looks, when its mount stands
// crooked and does not know it.
//
// This is a second calculation of the sky on purpose. The polar alignment assistant
// has its own in sky/polar_alignment. If the simulated camera used that one, an error
// in it would cancel itself out, and every simulated run would look perfect. The tests
// compare this one with positions from ERFA.

// A direction on the sky: x to 0 h, y to 6 h on the equator, z to the north pole.
using SkyVector = std::array<double, 3>;

// How a mount says that it stands.
struct MountStance
{
    double raDeg{0}, decDeg{0}; // Of date, as the mount believes.
    // The longitude that its sidereal clock belongs to, east positive. With raDeg it
    // gives the angle that the mount has really turned.
    double longitudeDeg{0};
    bool flipped{false}; // The tube is on the other side of the pier: the camera is upside down.
    // It has not slewed since then.
    std::chrono::steady_clock::time_point since{};
};

// How far the pole of the mount stands too high, and too far east, in arcminutes.
// These are the two knobs of a real mount: first the altitude, then the whole base.
struct AxisError
{
    double upArcmin{0}, eastArcmin{0};
    bool operator==(const AxisError&) const = default;
};

// The direction of the tube, and the mount's own north in the picture. Two unit
// vectors at right angles in the coordinates of the star catalogue (J2000).
struct SkyPose
{
    SkyVector centre{}, north{};
};

// The camera on that tube. right and up are those of the picture.
struct CameraAxes
{
    SkyVector centre{}, right{}, up{};
};

[[nodiscard]] double greenwichSiderealDeg(std::chrono::system_clock::time_point utc);
// With the air of an ordinary evening (1010 hPa, 10 °C). Empty below the horizon.
[[nodiscard]] std::optional<SkyPose> skyPose(const MountStance& mount, const AxisError& error,
    double latitudeDeg, double longitudeDeg, std::chrono::system_clock::time_point utc);
// angleDeg: the mount's north, counter-clockwise from the top of the picture before a
// star diagonal mirrors it.
[[nodiscard]] CameraAxes cameraAxes(const SkyPose& pose, double angleDeg, bool mirrored);
