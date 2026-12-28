#include "session/moon_slew.h"

#include "mounts/polar_turn.h"
#include "session/polar_sequence.h"

#include <utility>

using namespace std::chrono;

namespace {

const QString kNotMoved = "Stopped. The telescope did not move.";

StarPosition positionOf(const MountPointing& mount) { return {mount.raDeg, mount.decDeg}; }

bool samePlace(const MountPointing& a, const MountPointing& b)
{
    return mountDistance(a.raDeg, a.decDeg, b.raDeg, b.decDeg) <= 0.02;
}

} // namespace

bool MoonSlew::Plan::flips() const
{
    return !mayFlip() && mount.destination != mount.pier;
}

bool MoonSlew::Plan::mayFlip() const
{
    return !mount.destination || *mount.destination == PierSide::Unknown || mount.pier == PierSide::Unknown;
}

MoonSlew::MoonSlew(Guider& guider, MoonPlace place, std::uint64_t connection)
    : guider_(guider), place_(place), connection_(connection)
{
}

MoonSlew::~MoonSlew()
{
    if (move_.valid()) guider_.abortSetupTurn();
}

std::optional<StarPosition> MoonSlew::hint() const
{
    if (!before_) return std::nullopt;
    return mountInJ2000(positionOf(*before_), before_->equatorialSystem, before_->utc);
}

void MoonSlew::end(QString message)
{
    state_ = State::Idle;
    message_ = std::move(message);
}

void MoonSlew::read(Reading reading)
{
    reads_ = reading;
    state_ = State::Checking;
    reading_ = reading == Reading::Destination || reading == Reading::BeforeSlew
        ? guider_.requestPointing(SlewTarget{plan_->aim.target.raDeg, plan_->aim.target.decDeg}) : guider_.requestPointing();
}

void MoonSlew::look()
{
    if (state_ != State::Idle && state_ != State::Approval) return;
    arrived_ = false;
    before_.reset();
    solvedAt_.reset();
    plan_.reset();
    message_.clear();
    if (const QString problem = moonSlewProblem(place_, system_clock::now()); !problem.isEmpty()) return end(problem);
    read(Reading::BeforeSolve);
}

void MoonSlew::solved(std::optional<PolarSample> sample, const QString& problem)
{
    if (state_ != State::Solve) return;
    if (!sample) return end(problem);
    if (!freshExposure(*sample, exposureAfter_)) return end("The picture was too old, or a clock changed. Solve again.");
    solvedAt_ = {sample->solution.raDeg, sample->solution.decDeg};
    read(Reading::AfterSolve);
}

void MoonSlew::approve()
{
    if (state_ != State::Approval) return;
    read(Reading::BeforeSlew);
}

void MoonSlew::stop()
{
    if (move_.valid())
    {
        state_ = State::Stopping;
        guider_.abortSetupTurn();
    }
    else if (state_ == State::Unknown) guider_.abortSetupTurn();
    else if (state_ != State::Idle) end(kNotMoved);
}

void MoonSlew::poll()
{
    try
    {
        // A reading whose step was stopped meanwhile is thrown away with the next request.
        if (state_ == State::Checking && reading_.wait_for(0s) == std::future_status::ready) checked(reading_.get());
        else if (move_.valid())
        {
            if (move_.wait_for(0s) == std::future_status::ready) return finished(move_.get());
            if (state_ == State::Moving && guider_.status().guide.mountNotResponding) stop();
        }
    }
    catch (const std::exception& error)
    {
        if (state_ == State::Moving || state_ == State::Stopping)
        {
            guider_.abortSetupTurn();
            state_ = State::Unknown;
            message_ = "Motion unknown — stop at the mount.";
        }
        else end(QString::fromUtf8(error.what()));
    }
}

QString MoonSlew::mountProblem(const MountPointing& mount) const
{
    if (QString problem = pointingProblem(mount, place_.latitude, place_.longitude, system_clock::now()); !problem.isEmpty()) return problem;
    if (!mount.setupConnection || mount.setupConnection != connection_) return "The mount was connected anew. Close this window and open it again.";
    if (mount.slewing) return "The mount is moving. Wait until it stands still.";
    if (!mount.canSlewAsync) return "The driver of this mount cannot slew in a way that SeleneWatch can stop.";
    return {};
}

void MoonSlew::checked(const MountPointing& mount)
{
    if (const QString problem = mountProblem(mount); !problem.isEmpty()) return end(problem);
    if (reads_ == Reading::BeforeSolve)
    {
        before_ = mount;
        exposureAfter_ = steady_clock::now();
        state_ = State::Solve;
        return;
    }
    if (!samePlace(mount, *before_)) return end("The mount moved after the picture was taken. Solve again.");
    if (reads_ == Reading::AfterSolve)
    {
        plan_ = Plan{aimAtMoon(place_, *solvedAt_, positionOf(mount), mount.equatorialSystem, system_clock::now()), mount};
        if (!plan_->aim.problem.isEmpty()) return end(plan_->aim.problem);
        plan_->travel = mountDistance(mount.raDeg, mount.decDeg, plan_->aim.target.raDeg, plan_->aim.target.decDeg);
        return read(Reading::Destination);
    }
    if (reads_ == Reading::Destination)
    {
        plan_->mount = mount;
        state_ = State::Approval;
        return;
    }

    // Just before the slew: the Moon has moved a little, and the driver may have changed its mind.
    if (mount.destination != plan_->mount.destination || mount.pier != plan_->mount.pier)
    {
        plan_->mount = mount;
        state_ = State::Approval;
        message_ = "The side of the pier has changed. Look at the warning again.";
        return;
    }
    const MoonAim aim = aimAtMoon(place_, *solvedAt_, positionOf(mount), mount.equatorialSystem, system_clock::now());
    if (!aim.problem.isEmpty()) return end(aim.problem);
    message_.clear();
    move_ = guider_.requestSlew(mount, {aim.target.raDeg, aim.target.decDeg});
    plan_->aim = aim;
    state_ = State::Moving;
}

void MoonSlew::finished(const SetupResult& result)
{
    using Result = SetupResult::State;
    const QString reason = QString::fromStdString(result.reason);
    if (result.state == Result::Unknown)
    {
        state_ = State::Unknown;
        message_ = reason;
        return;
    }
    const bool stopped = state_ == State::Stopping;
    arrived_ = result.state == Result::Arrived;
    if (arrived_) return end({});
    if (result.state == Result::Refused) return end(stopped ? kNotMoved : reason);
    end("Stopped. " + reason);
}
