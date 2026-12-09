#include "guiding/calibrator.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

namespace {

double seconds(std::chrono::steady_clock::duration duration)
{
    return std::chrono::duration<double>(duration).count();
}

// Component of v perpendicular to a non-zero reference axis, preserving the
// side of axis that v lies on (handles both normal and mirrored optics).
ImageVector perpendicularComponent(const ImageVector& v, const ImageVector& axis)
{
    const double lenSq = dot(axis, axis);
    if (lenSq <= 1e-18) return v;
    return v - axis * (dot(v, axis) / lenSq);
}

} // namespace

std::string mountRefusal(const MountState& state)
{
    if (!state.connected) return "The mount is not connected.";
    if (!state.canPulseGuide) return "The mount's driver cannot pulse-guide.";
    if (state.altAzimuth) return "The mount is alt-azimuth. Only equatorial mounts are guided in this version.";
    if (state.parked) return "The mount is parked.";
    if (state.slewing) return "The mount is slewing.";
    if (!state.tracking) return "The mount is not tracking. Turn tracking on in the mount's driver.";
    return {};
}

void Calibrator::fail(std::string reason)
{
    if (failureDiagnostics_.empty()) recordFailureDiagnostics();
    phase_ = Phase::Failed;
    failure_ = "Calibration failed: " + std::move(reason);
}

void Calibrator::recordFailureDiagnostics(std::optional<ImageVector> northRate, std::optional<double> angle)
{
    std::string text = std::format("west_px_per_s={:.3f},{:.3f} drift_px_per_s={:.3f},{:.3f} west_ms={} backlash_ms={} north_ms={}",
        west_.x * 1000.0, west_.y * 1000.0, drift_.x, drift_.y, westMs_, backlashMs_, northMs_);
    if (northRate)
        text += std::format(" north_px_per_s={:.3f},{:.3f}", northRate->x * 1000.0, northRate->y * 1000.0);
    if (angle)
        text += std::format(" axis_angle_deg={:.1f}", *angle);
    failureDiagnostics_ = std::move(text);
}

std::string Calibrator::progress() const
{
    switch (phase_)
    {
    case Phase::Drift:
    {
        const double elapsed = driftSamples_.size() >= 2
            ? seconds(driftSamples_.back().time - driftSamples_.front().time) : 0.0;
        return std::format("measuring field drift ({:.0f} / {:.0f} s)", elapsed, kDriftMeasureSeconds);
    }
    case Phase::WestStart:
        return "measuring the start position";
    case Phase::West:
        return std::format("pulsing west ({:.1f} s)", legMs_ / 1000.0);
    case Phase::WestEnd:
        return "measuring after the west pulses";
    case Phase::East:
        return std::format("returning east ({:.1f} of {:.1f} s)", eastMs_ / 1000.0, westMs_ / 1000.0);
    case Phase::EastEnd:
        return "measuring after the east pulses";
    case Phase::BacklashStart:
    case Phase::Backlash:
        return std::format("taking up declination backlash ({:.1f} s)", backlashMs_ / 1000.0);
    case Phase::NorthStart:
        return "measuring before the north pulses";
    case Phase::North:
        return std::format("pulsing north ({:.1f} s)", legMs_ / 1000.0);
    case Phase::NorthEnd:
        return "measuring after the north pulses";
    case Phase::South:
        return std::format("returning south ({:.1f} of {:.1f} s)", southMs_ / 1000.0, (northMs_ + backlashMs_) / 1000.0);
    case Phase::Done:
        return "done";
    case Phase::Failed:
        return failure_;
    }
    return {};
}

bool Calibrator::pulseRunning(const GuideObservation& o)
{
    if (!pulseEnd_) return false;
    if (o.now < *pulseEnd_ || o.mount.pulseGuiding)
    {
        if (seconds(o.now - *pulseEnd_) > kPulseOverrunSeconds)
            fail(std::format("the mount still reports pulse guiding {:.0f} s after the pulse should have ended.", kPulseOverrunSeconds));
        return true;
    }
    pulseEnd_.reset();
    settleUntil_ = o.now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(kSettleSeconds));
    return false;
}

std::optional<Calibrator::Point> Calibrator::fresh(const GuideObservation& o, GuideDecision& decision)
{
    if (!awaitingFresh_)
    {
        if (o.now < settleUntil_) return std::nullopt;
        decision.restartEstimate = true;
        awaitingFresh_ = true;
        return std::nullopt;
    }
    if (!o.estimateValid || o.estimateSamples < kFreshSamples) return std::nullopt;
    awaitingFresh_ = false;
    return Point{{o.estimateDx, o.estimateDy}, o.now};
}

GuideDecision Calibrator::send(GuideDirection direction, int milliseconds, const GuideObservation& o)
{
    GuideDecision decision;
    decision.pulse = GuidePulse{direction, milliseconds};
    pulseEnd_ = o.now + std::chrono::milliseconds{milliseconds};
    return decision;
}

ImageVector Calibrator::driftSince(const Point& from, std::chrono::steady_clock::time_point now) const
{
    return drift_ * seconds(now - from.time);
}

GuideDecision Calibrator::step(const GuideObservation& o)
{
    GuideDecision decision;
    if (finished()) return decision;
    if (const std::string refusal = mountRefusal(o.mount); !refusal.empty())
    {
        fail(refusal);
        return decision;
    }
    if (!pierSide_) pierSide_ = o.mount.pierSide;
    if (o.mount.pierSide != *pierSide_)
    {
        fail("the mount changed its side of pier.");
        return decision;
    }
    if (!o.locked)
    {
        fail("the lock was lost. Lock on a feature with clear detail and calibrate again.");
        return decision;
    }
    if (pulseRunning(o) || finished()) return decision;

    const ImageVector found{o.foundDx, o.foundDy};
    switch (phase_)
    {
    case Phase::Drift:
        // Reuse LockTracker's live unpulsed drift fit if already long enough;
        // otherwise observe unpulsed for kDriftMeasureSeconds so every leg
        // subtracts pure drift unaffected by RA backlash.
        if (o.driftRateValid && o.driftRateSpanSeconds >= kDriftMeasureSeconds)
        {
            drift_ = {o.driftRateDx, o.driftRateDy};
            phase_ = Phase::WestStart;
            return decision;
        }
        if (driftSamples_.empty() || o.now > driftSamples_.back().time)
            driftSamples_.push_back({found, o.now});
        if (static_cast<int>(driftSamples_.size()) >= kMinDriftSamples
            && seconds(driftSamples_.back().time - driftSamples_.front().time) >= kDriftMeasureSeconds)
        {
            const auto t0 = driftSamples_.front().time;
            const double n = static_cast<double>(driftSamples_.size());
            double meanT = 0, meanX = 0, meanY = 0;
            for (const Point& p : driftSamples_)
            {
                meanT += seconds(p.time - t0);
                meanX += p.position.x;
                meanY += p.position.y;
            }
            meanT /= n;
            meanX /= n;
            meanY /= n;
            double varT = 0, covTX = 0, covTY = 0;
            for (const Point& p : driftSamples_)
            {
                const double dt = seconds(p.time - t0) - meanT;
                varT += dt * dt;
                covTX += dt * (p.position.x - meanX);
                covTY += dt * (p.position.y - meanY);
            }
            if (varT > 1e-9) drift_ = {covTX / varT, covTY / varT};
            phase_ = Phase::WestStart;
        }
        return decision;

    case Phase::WestStart:
        if (auto point = fresh(o, decision))
        {
            westStart_ = *point;
            legMs_ = 0;
            phase_ = Phase::West;
        }
        return decision;

    case Phase::West:
        if ((found - westStart_.position - driftSince(westStart_, o.now)).length() >= kTargetPixels || legMs_ >= kMaxLegMs)
        {
            westMs_ = legMs_;
            phase_ = Phase::WestEnd;
            return decision;
        }
        legMs_ += kStepMs;
        return send(GuideDirection::West, kStepMs, o);

    case Phase::WestEnd:
        if (auto point = fresh(o, decision))
        {
            westEnd_ = *point;
            const ImageVector westMove = westEnd_.position - westStart_.position - driftSince(westStart_, westEnd_.time);
            if (westMove.length() < kMinMovePixels)
            {
                fail(std::format("{:.1f} s of west pulses moved the feature {:.1f} pixels, less than {:.0f}. "
                    "The mount does not respond to pulses, or its guide rate is far too low.",
                    westMs_ / 1000.0, westMove.length(), kMinMovePixels));
                return decision;
            }
            west_ = westMove / westMs_;
            eastMs_ = 0;
            phase_ = Phase::East;
        }
        return decision;

    case Phase::East:
        if (eastMs_ >= westMs_)
        {
            phase_ = Phase::EastEnd;
            return decision;
        }
        {
            const int milliseconds = std::min(kStepMs, westMs_ - eastMs_);
            eastMs_ += milliseconds;
            return send(GuideDirection::East, milliseconds, o);
        }

    case Phase::EastEnd:
        if (fresh(o, decision))
        {
            backlashMs_ = 0;
            phase_ = Phase::BacklashStart;
        }
        return decision;

    case Phase::BacklashStart:
        if (auto point = fresh(o, decision))
        {
            backlashStart_ = *point;
            phase_ = Phase::Backlash;
        }
        return decision;

    case Phase::Backlash:
    {
        // Require backlash clearance perpendicular to RA so RA periodic error or
        // seeing wobble along RA cannot end Dec backlash clearance prematurely.
        const ImageVector move = found - backlashStart_.position - driftSince(backlashStart_, o.now);
        if (perpendicularComponent(move, west_).length() >= kBacklashPixels
            || backlashMs_ >= kMaxBacklashMs)
        {
            phase_ = Phase::NorthStart;
            return decision;
        }
        backlashMs_ += kStepMs;
        return send(GuideDirection::North, kStepMs, o);
    }

    case Phase::NorthStart:
        if (auto point = fresh(o, decision))
        {
            northStart_ = *point;
            legMs_ = 0;
            phase_ = Phase::North;
        }
        return decision;

    case Phase::North:
    {
        const ImageVector move = found - northStart_.position - driftSince(northStart_, o.now);
        if (perpendicularComponent(move, west_).length() >= kTargetPixels || legMs_ >= kMaxLegMs)
        {
            northMs_ = legMs_;
            phase_ = Phase::NorthEnd;
            return decision;
        }
        legMs_ += kStepMs;
        return send(GuideDirection::North, kStepMs, o);
    }

    case Phase::NorthEnd:
        if (auto point = fresh(o, decision))
        {
            const ImageVector northMove = point->position - northStart_.position - driftSince(northStart_, point->time);
            const ImageVector northPerpMove = perpendicularComponent(northMove, west_);
            const ImageVector measuredNorth = northMs_ > 0 ? (northMove / northMs_) : ImageVector{};
            if (northMove.length() < kMinMovePixels || northPerpMove.length() < kMinMovePixels)
            {
                recordFailureDiagnostics(measuredNorth);
                fail(std::format("{:.1f} s of north pulses moved the feature {:.1f} pixels ({:.1f} px perpendicular to RA), less than {:.0f}. "
                    "The mount does not respond to declination pulses, or its backlash exceeds {:.0f} s of pulses.",
                    northMs_ / 1000.0, northMove.length(), northPerpMove.length(), kMinMovePixels, kMaxBacklashMs / 1000.0));
                return decision;
            }
            const double cosine = dot(west_, measuredNorth) / (west_.length() * measuredNorth.length());
            const double angle = std::acos(std::clamp(cosine, -1.0, 1.0)) * 180.0 / std::numbers::pi;
            const double skew = std::abs(angle - 90.0);
            if (skew > kMaxSkewDegrees)
            {
                recordFailureDiagnostics(measuredNorth, angle);
                fail(std::format("the RA and declination directions are {:.0f} degrees apart on the image, too far from 90. "
                    "The field may have drifted unevenly, or the lock may have slipped; calibrate again.", angle));
                return decision;
            }
            const bool orthogonalized = skew > kWarnSkewDegrees;
            const ImageVector north = orthogonalized ? (northPerpMove / northMs_) : measuredNorth;
            GuideCalibration calibration;
            calibration.west = west_;
            calibration.north = north;
            calibration.drift = drift_;
            calibration.pierSide = *pierSide_;
            calibration.axisAngleDegrees = angle;
            calibration.orthogonalized = orthogonalized;
            calibration.westMs = westMs_;
            calibration.northMs = northMs_;
            calibration.backlashMs = backlashMs_;
            if (o.mount.guideRateDec && *o.mount.guideRateDec > 0)
                calibration.arcsecPerPixel = *o.mount.guideRateDec * 3600.0 / (north.length() * 1000.0);
            result_ = calibration;
            southMs_ = 0;
            phase_ = Phase::South;
        }
        return decision;

    case Phase::South:
        if (southMs_ >= northMs_ + backlashMs_)
        {
            phase_ = Phase::Done;
            return decision;
        }
        {
            const int milliseconds = std::min(kStepMs, northMs_ + backlashMs_ - southMs_);
            southMs_ += milliseconds;
            return send(GuideDirection::South, milliseconds, o);
        }

    case Phase::Done:
    case Phase::Failed:
        break;
    }
    return decision;
}
