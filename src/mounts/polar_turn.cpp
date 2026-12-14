#include "mounts/polar_turn.h"
#include "core/polar_timing.h"

#include <cmath>

using namespace std::chrono;

QString pointingProblem(const MountPointing& mount, double latitude, double longitude, system_clock::time_point utc)
{
    if (!(std::abs(mount.latitude-latitude) <= 0.05 && std::abs(std::remainder(mount.longitude-longitude,360.)) <= 0.05
        && std::abs(mount.longitude) <= 180 && std::abs(mount.latitude) <= 90))
        return "Mount and saved site differ. Check the location and longitude sign.";
    if (abs(utc-mount.utc) > 5s) return "Mount and PC clocks differ by more than five seconds. Check UTC on both.";
    if (!(mount.azimuth >= 0 && mount.azimuth <= 360 && mount.altitude >= 0 && mount.altitude <= 90
        && mount.raDeg >= 0 && mount.raDeg <= 360 && std::abs(mount.decDeg) <= 90))
        return "The mount did not report valid coordinates above the horizon.";
    if (!mount.sidereal) return "Select sidereal tracking on the mount.";
    return {};
}

PolarTurn::PolarTurn(MountPointing origin, double step, Time start, std::optional<double> departureDec,
    std::optional<Time> submitted)
    : origin_(origin), step_(step), departureDec_(departureDec), start_(start), last_(start),
      deadline_(submitted.value_or(start) + (departureDec ? kPolarDepartureLimit : kPolarTurnLimit))
{
}

QString PolarTurn::observe(const MountPointing& current, Time now)
{
    if (now < last_ || now-last_ > 3s || now > deadline_ || abs((current.utc-origin_.utc)-(now-start_)) > 2s)
        return "Stale position, clock change or timeout. Check the mount.";
    last_ = now;
    if (origin_.pier == PierSide::Unknown || current.pier != origin_.pier || origin_.slewing ||
        current.equatorialSystem != origin_.equatorialSystem || !current.sidereal)
        return "Check tracking, pier side and coordinate system.";
    const double sign = step_ > 0 ? 1 : -1;
    const double amount = sign * std::remainder(origin_.raDeg-current.raDeg,360.);
    if (departureDec_)
    {
        const double travel = (origin_.decDeg-current.decDeg)*(origin_.decDeg > 0 ? 1 : -1);
        if (!(travel >= decProgress_-0.2 && travel <= std::abs(*departureDec_-origin_.decDeg)+0.5))
            return "Departure reversed or overshot the field.";
        decProgress_ = std::max(decProgress_,travel);
    }
    if (!((departureDec_ || std::abs(current.decDeg-origin_.decDeg) <= 0.1) && amount >= progress_-0.2 &&
        amount <= std::abs(step_)+0.5 && amount >= -0.2))
        return "Unexpected RA direction, overshoot or declination change. Check the mount.";
    progress_ = std::max(amount,progress_);
    settled_ = false;
    if (current.slewing || std::abs(amount-std::abs(step_)) > 0.5 ||
        (departureDec_ && std::abs(current.decDeg-*departureDec_) > 0.5)) arrived_.reset();
    else if (!arrived_ || std::abs(amount-arrivalAngle_) > 0.02 ||
        (departureDec_ && std::abs(current.decDeg-arrivalDec_) > 0.02))
    {
        arrived_ = now;
        arrivalAngle_ = amount;
        arrivalDec_ = current.decDeg;
    }
    else settled_ = now-*arrived_ >= 3s;
    return {};
}
