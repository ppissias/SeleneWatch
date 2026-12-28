#pragma once

#include "mounts/mount.h"

#include <QtCore/QString>

#include <chrono>
#include <optional>

// Judges the readings of a mount during one slew. Single owner, degrees.
class SlewWatch
{
public:
    using Time = std::chrono::steady_clock::time_point;
    virtual ~SlewWatch() = default;
    // A reason to abort, or empty.
    [[nodiscard]] virtual QString observe(const MountPointing& current, Time now) = 0;
    [[nodiscard]] virtual bool atTarget(const MountPointing& current) const = 0;
    // At the target and still for three seconds.
    [[nodiscard]] virtual bool settled() const = 0;
};

// A slew to any place in the sky (Feature-129). The way there is the mount's own: it may
// go over the pole and change its side of the pier. So only the time, the clock, the
// tracking and the arrival are judged here. Submitted commands include preflight in
// their deadline.
class GotoWatch final : public SlewWatch
{
public:
    static constexpr std::chrono::minutes kLimit{5};
    GotoWatch(const MountPointing& origin, double raDeg, double decDeg, Time start, Time submitted);
    [[nodiscard]] QString observe(const MountPointing& current, Time now) override;
    [[nodiscard]] bool atTarget(const MountPointing& current) const override;
    [[nodiscard]] bool settled() const override { return settled_; }

private:
    MountPointing origin_;
    double raDeg_, decDeg_;
    Time start_, last_, deadline_;
    std::optional<Time> arrived_;
    double arrivedRa_ = 0, arrivedDec_ = 0;
    bool settled_ = false;
};

// Between two positions of a mount, also near the pole.
[[nodiscard]] double mountDistance(double raDeg, double decDeg, double otherRaDeg, double otherDecDeg);
