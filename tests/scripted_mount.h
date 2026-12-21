#pragma once

// A scripted mount for the polar alignment tests: pole home, asynchronous
// slews and fault injection chosen before connection. No COM, driver or
// saved settings take part.

#include "guiding/guider.h"
#include "sky/polar_alignment.h"

#include <atomic>
#include <cmath>
#include <stdexcept>
#include <thread>

namespace scripted {
using namespace std::chrono;

PolarPlan sequencePlan(double longitude)
{
    // At 40 N, declination +50 culminates at altitude 80 due north.
    return {40,longitude,trialField({0,80},40,-70,0s),15,1min,3min,{}, {0,10}};
}

MountPointing origin()
{
    return {110,35,40,10,system_clock::now(),true,true,5,20,0,PierSide::East,false};
}

// Faults chosen before connection. The test only reads the atomic counters
// until the guide thread finishes the command.
struct Script
{
    enum Fault { None, NoAccess, Parked, NoAsync, Flip, Stale, Slip, Dropped, ThrowAfterSend,
        StuckAbort, SlowCheck, Moving, LateReply, StartupDrift, Sequence, LeavingHome };
    Fault fault = None;
    std::atomic<int> sent{}, aborted{}, disconnected{}, pulses{}, checking{};
    std::atomic<int> flipAt{}, unknownAt{};
    double target = 0;
    // Extra hour angle at pole home and the views, as sidereal tracking
    // advances the driver's reading while waiting at home.
    double driftDeg = 0;
    // Choose local midnight so scripted tests work in daylight too.
    double longitude = std::remainder(-duration<double>(system_clock::now().time_since_epoch()).count()/240,360.);
    bool sequence() const { return fault == Sequence || fault == LeavingHome; }
    // A physical driver chosen in Guiding: live setup access only. A polar
    // (fork or wedge) mount reports no German pier side. Set before connect.
    bool live = false, polarMount = false, noHourAngle = false;
    // Sequence home and field geometry with a fault other than the two above.
    bool sequenceFields = false;
    // The driver cannot predict destination pier sides at all.
    bool noPrediction = false;
    // Driver reads fail while set.
    bool failReads = false;
    // Simulated serial ASCOM latency on each pre-dispatch pointing() read.
    milliseconds preflightReadDelay{0};
};

// Scripted COM substitute. Only the guide thread may read or mutate its
// local state. The test owns Script and outlives the guider.
class TestMount final : public Mount, public SetupMotion
{
public:
    explicit TestMount(Script& script) : script_(script) {}
    std::string name() const override { return "Test setup mount"; }
    void connect() override {}
    void disconnect() override { ++script_.disconnected; }
    void pulseGuide(GuideDirection,int) override { ++script_.pulses; }
    void stopTracking() override { throw std::runtime_error("Unexpected tracking change."); }
    SetupMotion* setupMotion() override
    {
        return script_.live || script_.fault == Script::NoAccess ? nullptr : this;
    }
    SetupMotion* liveMotion() override { return script_.live ? this : nullptr; }
    PierSide destinationSide(double,double) override
    {
        const int check = ++script_.checking;
        if (script_.noPrediction) return PierSide::Unknown;
        if (check == script_.flipAt) return PierSide::West;
        if (check == script_.unknownAt) return PierSide::Unknown;
        if (script_.fault == Script::SlowCheck) std::this_thread::sleep_for(300ms);
        if (script_.polarMount) return PierSide::NotApplicable;
        return script_.fault == Script::Flip ? PierSide::West : PierSide::East;
    }
    void slewAsync(double raDeg,double decDeg) override
    {
        if (std::abs(decDeg-(script_.sequence() || script_.sequenceFields ? 50 : 20)) > 1e-6)
            throw std::runtime_error("Unexpected declination.");
        script_.target = raDeg;
        ++script_.sent;
        if (script_.fault == Script::ThrowAfterSend) throw std::runtime_error("Command reply lost.");
        if (script_.fault == Script::LateReply) std::this_thread::sleep_for(3200ms);
    }
    void abortSlew() override
    {
        ++script_.aborted;
        if (script_.fault == Script::StuckAbort) throw std::runtime_error("Abort failed.");
    }
    MountState state() override
    {
        MountState s;
        s.connected = !(script_.fault == Script::Dropped && script_.sent);
        s.tracking = true;
        s.parked = script_.fault == Script::Parked;
        s.pierSide = script_.polarMount ? PierSide::Unknown : PierSide::East;
        s.nonGermanEquatorial = script_.polarMount;
        s.slewing = script_.sent && !script_.aborted && (script_.fault == Script::Moving ||
            script_.fault == Script::StuckAbort || script_.fault == Script::LeavingHome);
        return s;
    }
    std::optional<MountPointing> pointing() override
    {
        if (script_.failReads) throw std::runtime_error("Mount read failed.");
        if (!script_.sent && script_.preflightReadDelay.count() > 0)
            std::this_thread::sleep_for(script_.preflightReadDelay);
        auto p = origin();
        if (script_.sequence() || script_.sequenceFields)
        {
            p.latitude = 40;
            p.longitude = script_.longitude;
            // Pole home at hour angle -90, then each commanded field.
            const bool home = !script_.sent;
            p.raDeg = script_.sent ? script_.target : 5;
            p.decDeg = home ? 90 : 50;
            const double hourAngle = -90+std::remainder(5-p.raDeg,360.)+script_.driftDeg;
            if (!script_.noHourAngle) p.hourAngleDeg = hourAngle;
            const auto v = home ? SkyDirection{0,40} : trialField({0,80},40,hourAngle,0s);
            p.azimuth = v.azimuth;
            p.altitude = v.altitude;
            return p;
        }
        if (script_.fault == Script::StartupDrift && reads_++) p.raDeg += 0.3;
        if (script_.fault == Script::NoAsync) p.canSlewAsync = false;
        if (script_.sent)
        {
            p.raDeg = script_.fault == Script::Moving ? 2 : script_.target;
            if (script_.fault == Script::Slip) p.decDeg += 0.3;
            if (script_.fault == Script::Stale && !script_.aborted) p.utc -= 15s;
        }
        return p;
    }
private:
    Script& script_;
    int reads_ = 0;
};

} // namespace scripted
