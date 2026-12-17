#pragma once

#include "mounts/mount.h"

#include <QtCore/QString>

// Compare fresh readings to a planned turn. Only a departure from home
// may move in declination. Submitted commands include preflight in their
// deadline. Clock consistency uses the origin reading. Single owner, degrees.
class PolarTurn
{
public:
    using Time = std::chrono::steady_clock::time_point;
    PolarTurn(MountPointing origin, double step, Time start, std::optional<double> departureDec = {},
        std::optional<Time> submitted = {});
    [[nodiscard]] QString observe(const MountPointing& current, Time now);
    [[nodiscard]] bool settled() const { return settled_; }
    [[nodiscard]] double progress() const { return progress_; }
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
[[nodiscard]] QString poleHomeProblem(const MountPointing& mount);

// Validate site and UTC before trusting a read-only mount snapshot.
[[nodiscard]] QString pointingProblem(const MountPointing& mount, double latitude,
    double longitude, std::chrono::system_clock::time_point utc);
