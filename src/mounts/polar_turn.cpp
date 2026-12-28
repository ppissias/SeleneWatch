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

namespace {
// One sidereal day is 86164.09 s. With a fixed RA at pole home a driver's
// hour angle can advance at this rate while tracking.
constexpr double kSiderealDegreesPerSecond = 360 / 86164.09;
const QString kHomeAction = QString(" ")+kReturnToPoleHome;
}

QString poleHomeProblem(const MountPointing& p)
{
    if (p.equatorialSystem != 0 && p.equatorialSystem != 1)
        return QString("Unsupported home coordinate system %1. Check the ASCOM driver.").arg(p.equatorialSystem);
    const double pole = std::copysign(90.,p.latitude);
    if (!(std::abs(p.decDeg-pole) <= 0.1))
        return QString("Home declination is %1°. Expected %2° within 0.1°.").arg(p.decDeg,0,'f',4).arg(pole)+kHomeAction;
    if (!p.hourAngleDeg || !std::isfinite(*p.hourAngleDeg))
        return "Home hour angle unavailable. Check the driver's sidereal time and RA readings.";
    const double hour = *p.hourAngleDeg;
    if (std::abs(std::abs(hour)-90) > 1)
        return QString("Home hour angle %1° is outside −91° to −89° or +89° to +91° (±90° within 1°). "
                       "LST %2, RA %3.")
            .arg(hour,0,'f',4).arg(polarRa(std::fmod(p.raDeg+hour+360,360)),polarRa(p.raDeg))+kHomeAction;
    return {};
}

QString homeProblem(const MountPointing& p, const MountPointing* verified, bool* tracked)
{
    if (tracked) *tracked = false;
    const auto plain = poleHomeProblem(p);
    if (plain.isEmpty() || !verified) return plain;
    // Only an hour-angle failure at home may be explained by sidereal
    // tracking. The rest of the reading must still be pole home.
    if (p.equatorialSystem != 0 && p.equatorialSystem != 1) return plain;
    const double pole = std::copysign(90.,p.latitude);
    if (!(std::abs(p.decDeg-pole) <= 0.1)) return plain;
    if (!p.hourAngleDeg || !std::isfinite(*p.hourAngleDeg) ||
        !verified->hourAngleDeg || !std::isfinite(*verified->hourAngleDeg)) return plain;
    const double home = *verified->hourAngleDeg;
    if (std::abs(std::abs(home)-90) > 1) return plain;
    const double seconds = duration<double>(p.utc-verified->utc).count();
    if (!(seconds >= 0)) return plain;
    if (verified->setupConnection != p.setupConnection || verified->pier != p.pier ||
        verified->equatorialSystem != p.equatorialSystem)
        return plain+" The mount connection or pier side changed since home was checked.";
    const double expected = std::remainder(home+seconds*kSiderealDegreesPerSecond,360.);
    const double off = std::remainder(*p.hourAngleDeg-expected,360.);
    if (std::abs(off) <= 1)
    {
        if (tracked) *tracked = true;
        return {};
    }
    return plain+QString(" Earlier home reading %1° at %2 s before this check; sidereal tracking would give %3° ±1°.")
        .arg(home,0,'f',4).arg(seconds,0,'f',0).arg(expected,0,'f',4);
}

QString siteProblem(const MountPointing& mount, double latitude, double longitude)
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
                       "Difference in latitude %4°, longitude %5°. Check the driver's site settings or the saved site; "
                       "longitude is east positive.")
            .arg(lat > limit ? (lon > limit ? "latitude and longitude" : "latitude") : "longitude",
                 site(latitude,longitude),site(mount.latitude,mount.longitude))
            .arg(lat,0,'f',6).arg(lon,0,'f',6);
    }
    return {};
}

QString pointingProblem(const MountPointing& mount, double latitude, double longitude, system_clock::time_point utc)
{
    if (auto issue = siteProblem(mount,latitude,longitude); !issue.isEmpty()) return issue;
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

bool PolarTurn::atTarget(const MountPointing& current) const
{
    return progress_ >= std::abs(step_)-0.5 && std::abs(current.decDeg-departureDec_.value_or(origin_.decDeg)) <= 0.5;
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
