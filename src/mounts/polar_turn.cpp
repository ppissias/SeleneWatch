#include "mounts/polar_turn.h"
#include "core/polar_timing.h"

#include <cmath>

using namespace std::chrono;

QString polarRa(double degrees)
{
    if (!std::isfinite(degrees) || degrees < 0 || degrees > 360) return "unavailable";
    const int seconds = qRound(degrees*240) % 86400;
    return QString("%1h %2m %3s (%4°)").arg(seconds/3600).arg(seconds/60%60,2,10,QChar('0'))
        .arg(seconds%60,2,10,QChar('0')).arg(degrees,0,'f',4);
}

QString poleHomeProblem(const MountPointing& p)
{
    if (p.equatorialSystem != 0 && p.equatorialSystem != 1)
        return QString("Unsupported home coordinate system %1. Check the ASCOM driver.").arg(p.equatorialSystem);
    const double pole = std::copysign(90.,p.latitude);
    if (!(std::abs(p.decDeg-pole) <= 0.1))
        return QString("Home declination is %1°. Expected %2° within 0.1°. Check pole home at the controller.")
            .arg(p.decDeg,0,'f',4).arg(pole);
    if (!p.hourAngleDeg || !std::isfinite(*p.hourAngleDeg))
        return "Home hour angle unavailable. Check the driver's sidereal time and RA readings.";
    const double hour = *p.hourAngleDeg;
    if (std::abs(std::abs(hour)-90) > 1)
        return QString("Home hour angle %1° is outside −91° to −89° or +89° to +91° (±90° within 1°). "
                       "LST %2, RA %3. Check home and tracking at the controller.")
            .arg(hour,0,'f',4).arg(polarRa(std::fmod(p.raDeg+hour+360,360)),polarRa(p.raDeg));
    return {};
}

QString pointingProblem(const MountPointing& mount, double latitude, double longitude, system_clock::time_point utc)
{
    if (!(std::abs(mount.latitude) <= 90 && std::abs(mount.longitude) <= 180))
        return "Mount (ASCOM) site coordinates are invalid or unavailable. Check the driver site settings.";
    if (!(std::abs(latitude) <= 90 && std::abs(longitude) <= 180))
        return "Saved site coordinates are invalid. Edit the observing site.";
    const double lat = std::abs(mount.latitude-latitude);
    const double lon = std::abs(std::remainder(mount.longitude-longitude,360.));
    constexpr double limit = 0.05 + 1e-12; // Include exact decimal boundary after subtraction.
    if (lat > limit || lon > limit)
    {
        const auto site = [](double y, double x) {
            return QString("%1° %2, %3° %4").arg(std::abs(y),0,'f',6).arg(y < 0 ? "S" : "N")
                .arg(std::abs(x),0,'f',6).arg(x < 0 ? "W" : "E");
        };
        return QString("Site mismatch — %1 exceeds 0.05°. Saved site %2. Mount (ASCOM) %3. "
                       "Difference in latitude %4°, longitude %5°. Check the site and longitude sign (east positive).")
            .arg(lat > limit ? (lon > limit ? "latitude and longitude" : "latitude") : "longitude",
                 site(latitude,longitude),site(mount.latitude,mount.longitude))
            .arg(lat,0,'f',6).arg(lon,0,'f',6);
    }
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
    const auto movement = [&] {
        return QString("Expected RA change %1°, Dec change %2°. Observed RA change %3°, Dec change %4°.")
            .arg(-step_,0,'f',3).arg(departureDec_.value_or(origin_.decDeg)-origin_.decDeg,0,'f',3)
            .arg(-sign*amount,0,'f',3).arg(current.decDeg-origin_.decDeg,0,'f',3);
    };
    if (departureDec_)
    {
        const double travel = (origin_.decDeg-current.decDeg)*(origin_.decDeg > 0 ? 1 : -1);
        if (!(travel >= decProgress_-0.2 && travel <= std::abs(*departureDec_-origin_.decDeg)+0.5))
            return "Departure reversed or overshot the field. "+movement();
        decProgress_ = std::max(decProgress_,travel);
    }
    if (!((departureDec_ || std::abs(current.decDeg-origin_.decDeg) <= 0.1) && amount >= progress_-0.2 &&
        amount <= std::abs(step_)+0.5 && amount >= -0.2))
        return "Unexpected RA direction, overshoot or declination change. "+movement();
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
