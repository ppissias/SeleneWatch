#pragma once

#include "mounts/mount.h"

#include <QtCore/QString>

// Compare fresh driver readings to a planned relative turn. Only a simulator
// departure from home may also move in declination. Single owner, degrees.
class PolarTurn
{
public:
    using Time = std::chrono::steady_clock::time_point;
    PolarTurn(MountPointing origin, double step, Time start, std::optional<double> departureDec = {});
    [[nodiscard]] QString observe(const MountPointing& current, Time now);
    [[nodiscard]] bool settled() const { return settled_; }
    [[nodiscard]] double progress() const { return progress_; }
private:
    MountPointing origin_;
    double step_, progress_ = 0, arrivalAngle_ = 0;
    std::optional<double> departureDec_;
    double decProgress_ = 0, arrivalDec_ = 0;
    Time start_, last_;
    std::optional<Time> arrived_;
    bool settled_ = false;
};

// Validate site and UTC before trusting a read-only mount snapshot.
[[nodiscard]] QString pointingProblem(const MountPointing& mount, double latitude,
    double longitude, std::chrono::system_clock::time_point utc);
