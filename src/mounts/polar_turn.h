#pragma once

#include "mounts/slew_watch.h"

#include <QtCore/QString>

// Compare fresh readings to a planned turn. Only a departure from home
// may move in declination. Submitted commands include preflight in their
// deadline. Clock consistency uses the origin reading. Single owner, degrees.
class PolarTurn final : public SlewWatch
{
public:
    PolarTurn(MountPointing origin, double step, Time start, std::optional<double> departureDec = {},
        std::optional<Time> submitted = {});
    [[nodiscard]] QString observe(const MountPointing& current, Time now) override;
    [[nodiscard]] bool atTarget(const MountPointing& current) const override;
    [[nodiscard]] bool settled() const override { return settled_; }
private:
    MountPointing origin_;
    double step_, progress_ = 0, arrivalAngle_ = 0;
    std::optional<double> departureDec_;
    double decProgress_ = 0, arrivalDec_ = 0;
    Time start_, last_, deadline_;
    std::optional<Time> arrived_;
    bool settled_ = false;
};

// RA is supplied in degrees. Home uses the driver's signed hour angle.
[[nodiscard]] QString polarRa(double degrees);
// How a message about a mount that is not at pole home ends. It names the button of the
// run window; another window puts its own there.
inline constexpr char kReturnToPoleHome[] = "Return the mount to pole home on the controller, then press Check home again.";
// Pole home at rest: declination within 0.1° of the pole and an hour angle
// within 1° of ±90°.
[[nodiscard]] QString poleHomeProblem(const MountPointing& mount);
// Home check against an earlier verified reading. While the mount tracks
// at pole home its reported hour angle can advance at the sidereal rate.
// A reading that follows that drift from the verified reading within 1°,
// at the pole and on the same connection and pier side, is still home.
// tracked reports that only the drift rule accepted the reading.
[[nodiscard]] QString homeProblem(const MountPointing& mount, const MountPointing* verified = nullptr,
    bool* tracked = nullptr);
// Saved and mount site coordinates: invalid values or a difference over 0.05°.
[[nodiscard]] QString siteProblem(const MountPointing& mount, double latitude, double longitude);

// Validate site and UTC before trusting a read-only mount snapshot.
[[nodiscard]] QString pointingProblem(const MountPointing& mount, double latitude,
    double longitude, std::chrono::system_clock::time_point utc);
