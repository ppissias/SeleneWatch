#include "mounts/slew_watch.h"

#include <cmath>
#include <numbers>

using namespace std::chrono;

double mountDistance(double raDeg, double decDeg, double otherRaDeg, double otherDecDeg)
{
    constexpr double kDegree = std::numbers::pi / 180;
    const double dec = decDeg * kDegree, other = otherDecDeg * kDegree;
    const double a = std::sin((other - dec) / 2), b = std::sin((otherRaDeg - raDeg) * kDegree / 2);
    return 2 * std::asin(std::min(1.0, std::sqrt(a * a + std::cos(dec) * std::cos(other) * b * b))) / kDegree;
}

GotoWatch::GotoWatch(const MountPointing& origin, double raDeg, double decDeg, Time start, Time submitted)
    : origin_(origin), raDeg_(raDeg), decDeg_(decDeg), start_(start), last_(start), deadline_(submitted + kLimit)
{
}

bool GotoWatch::atTarget(const MountPointing& current) const
{
    return mountDistance(current.raDeg, current.decDeg, raDeg_, decDeg_) <= 0.5;
}

QString GotoWatch::observe(const MountPointing& current, Time now)
{
    if (now > deadline_) return QString("The mount did not arrive within %1 minutes.").arg(kLimit.count());
    if (now < last_ || now - last_ > 3s || abs((current.utc - origin_.utc) - (now - start_)) > 2s)
        return "The mount's readings are too old, or its clock changed.";
    last_ = now;
    if (current.equatorialSystem != origin_.equatorialSystem || !current.sidereal)
        return "The mount's tracking or coordinate system changed.";
    settled_ = false;
    if (current.slewing || !atTarget(current)) arrived_.reset();
    else if (!arrived_ || mountDistance(current.raDeg, current.decDeg, arrivedRa_, arrivedDec_) > 0.02)
    {
        arrived_ = now;
        arrivedRa_ = current.raDeg;
        arrivedDec_ = current.decDeg;
    }
    else settled_ = now - *arrived_ >= 3s;
    return {};
}
