#include "session/goto_run.h"

#include "mounts/polar_turn.h"
#include "session/polar_sequence.h"

#include <utility>

using namespace std::chrono;

namespace {

// Off by less than this, the mount already knows where it is.
constexpr double kSyncWorthDegrees = 0.1;
// Off by more than this, the observer is warned: some drivers refuse such a Sync.
constexpr double kFarOffDegrees = 10;

StarPosition positionOf(const MountPointing& mount) { return {mount.raDeg, mount.decDeg}; }

bool samePlace(const MountPointing& a, const MountPointing& b)
{
    return mountDistance(a.raDeg, a.decDeg, b.raDeg, b.decDeg) <= 0.02;
}

} // namespace

bool GotoRun::Plan::flips() const
{
    return !mayFlip() && mount.destination != mount.pier;
}

bool GotoRun::Plan::mayFlip() const
{
    return !mount.destination || *mount.destination == PierSide::Unknown || mount.pier == PierSide::Unknown;
}

bool GotoRun::Plan::farOff() const
{
    return aim.mountOff > kFarOffDegrees;
}

GotoRun::GotoRun(Guider& guider, TargetSite site, std::uint64_t connection)
    : guider_(guider), site_(site), connection_(connection)
{
}

GotoRun::~GotoRun()
{
    if (move_.valid()) guider_.abortSetupTurn();
}

std::optional<StarPosition> GotoRun::hint() const
{
    if (!before_) return std::nullopt;
    return mountInJ2000(positionOf(*before_), before_->equatorialSystem, before_->utc);
}

void GotoRun::end(QString message, Outcome outcome)
{
    state_ = State::Idle;
    outcome_ = outcome;
    message_ = std::move(message);
}

void GotoRun::ask(QString message)
{
    state_ = State::Approval;
    message_ = std::move(message);
}

QString GotoRun::stoodStill() const
{
    return slews_ ? "Stopped. The telescope stands still." : "Stopped. The telescope did not move.";
}

void GotoRun::read(Reading reading)
{
    reads_ = reading;
    state_ = State::Checking;
    reading_ = reading == Reading::Destination || reading == Reading::Approved
        ? guider_.requestPointing(SlewTarget{plan_->aim.slewTo.raDeg, plan_->aim.slewTo.decDeg}) : guider_.requestPointing();
}

void GotoRun::look(const GotoTarget& target)
{
    if (state_ != State::Idle && state_ != State::Approval) return;
    target_ = target;
    outcome_ = Outcome::None;
    slews_ = 0;
    synced_ = false;
    before_.reset();
    solvedAt_.reset();
    plan_.reset();
    message_.clear();
    if (const QString problem = targetProblem(target_, site_, system_clock::now()); !problem.isEmpty()) return end(problem);
    read(Reading::BeforeSolve);
}

void GotoRun::solved(std::optional<PolarSample> sample, const QString& problem, double nearEnoughDeg)
{
    if (state_ != State::Solve) return;
    if (!sample) return end(problem, soFar());
    if (!freshExposure(*sample, exposureAfter_)) return end("The picture was too old, or a clock changed. Solve again.", soFar());
    solvedAt_ = {sample->solution.raDeg, sample->solution.decDeg};
    nearEnough_ = nearEnoughDeg;
    read(Reading::AfterSolve);
}

void GotoRun::approve()
{
    if (state_ != State::Approval) return;
    message_.clear();
    read(Reading::Approved);
}

void GotoRun::stop()
{
    if (move_.valid())
    {
        state_ = State::Stopping;
        guider_.abortSetupTurn();
    }
    else if (state_ == State::Unknown) guider_.abortSetupTurn();
    else if (state_ != State::Idle) end(stoodStill(), soFar());
}

void GotoRun::poll()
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
        if ((state_ == State::Moving || state_ == State::Stopping) && !syncing_)
        {
            guider_.abortSetupTurn();
            state_ = State::Unknown;
            message_ = "Motion unknown — stop at the mount.";
        }
        else end(QString::fromUtf8(error.what()));
    }
}

QString GotoRun::mountProblem(const MountPointing& mount) const
{
    if (QString problem = pointingProblem(mount, site_.latitude, site_.longitude, system_clock::now()); !problem.isEmpty()) return problem;
    if (!mount.setupConnection || mount.setupConnection != connection_) return "The mount was connected anew. Close this window and open it again.";
    if (mount.slewing) return "The mount is moving. Wait until it stands still.";
    if (!mount.canSlewAsync) return "The driver of this mount cannot slew in a way that SeleneWatch can stop.";
    return {};
}

TargetAim GotoRun::aimFrom(const MountPointing& mount) const
{
    return aimAt(target_, site_, *solvedAt_, positionOf(mount), mount.equatorialSystem, system_clock::now());
}

void GotoRun::checked(const MountPointing& mount)
{
    if (const QString problem = mountProblem(mount); !problem.isEmpty()) return end(problem, soFar());
    if (reads_ == Reading::BeforeSolve)
    {
        before_ = mount;
        exposureAfter_ = steady_clock::now();
        state_ = State::Solve;
        return;
    }
    if (!samePlace(mount, *before_)) return end("The mount moved after the picture was taken. Solve again.", soFar());
    if (reads_ == Reading::AfterSolve)
    {
        plan_ = Plan{aimFrom(mount), mount};
        plan_->correction = slews_ > 0;
        plan_->synced = synced_;
        if (!plan_->aim.problem.isEmpty()) return end(plan_->aim.problem, soFar());
        if (plan_->aim.fromCamera <= nearEnough_) return end({}, Outcome::Near);
        plan_->travel = mountDistance(mount.raDeg, mount.decDeg, plan_->aim.slewTo.raDeg, plan_->aim.slewTo.decDeg);
        return read(Reading::Destination);
    }
    if (reads_ == Reading::Destination)
    {
        plan_->mount = mount;
        plan_->sync = mount.canSync && !synced_ && !plan_->aim.nearPole && plan_->aim.mountOff > kSyncWorthDegrees;
        if (!slews_) return ask({});
        // The first approval holds for short corrections on the same side of the pier.
        if (slews_ > kCorrections)
            return end(QString("The target is still not in the middle after %1 corrections. Solve again to go on.").arg(kCorrections), Outcome::Slewed);
        if (plan_->farOff()) return ask("The mount is far off here. Look at the warning, then approve this slew.");
        if (plan_->travel > kShortWayDegrees) return ask("The way that is left is long. Look at it, then approve this slew.");
        if (plan_->flips() || plan_->mayFlip()) return ask("This correction may change the side of the pier. Look at the warning, then approve it.");
        return read(Reading::Approved);
    }

    // Just before the Sync or the slew: the target has moved a little, and the driver may have changed its mind.
    if (mount.destination != plan_->mount.destination || mount.pier != plan_->mount.pier)
    {
        plan_->mount = mount;
        return ask("The side of the pier has changed. Look at the warning again.");
    }
    const TargetAim aim = aimFrom(mount);
    if (!aim.problem.isEmpty()) return end(aim.problem, soFar());
    message_.clear();
    if (plan_->sync)
    {
        const StarPosition here = mountFromJ2000(*solvedAt_, mount.equatorialSystem, system_clock::now());
        move_ = guider_.requestSync(mount, {here.raDeg, here.decDeg});
        syncing_ = true;
        state_ = State::Syncing;
        return;
    }
    move_ = guider_.requestSlew(mount, {aim.slewTo.raDeg, aim.slewTo.decDeg});
    plan_->aim = aim;
    state_ = State::Moving;
}

void GotoRun::finished(const SetupResult& result)
{
    using Result = SetupResult::State;
    const QString reason = QString::fromStdString(result.reason);
    const bool stopped = state_ == State::Stopping, arrived = result.state == Result::Arrived;
    if (std::exchange(syncing_, false))
    {
        if (stopped) return end(stoodStill() + (arrived ? " The mount had taken the Sync." : ""), soFar());
        if (!arrived)
            return end(reason + QString(" It is %1° off, and without the Sync nothing is moved.").arg(plan_->aim.mountOff, 0, 'f', 1)
                + (plan_->farOff() ? " Switch the mount off, move the tube by hand to about its home position, switch the mount on and solve again." : ""), soFar());
        synced_ = plan_->synced = true;
        plan_->sync = false;
        before_ = result.position;
        const double off = plan_->aim.mountOff; // What the observer was shown.
        plan_->aim = aimFrom(*before_);
        plan_->aim.mountOff = off;
        return read(Reading::Approved);
    }
    if (result.state == Result::Unknown)
    {
        state_ = State::Unknown;
        message_ = reason;
        return;
    }
    if (arrived)
    {
        ++slews_;
        if (stopped) return end("Stopped. The slew had just finished.", Outcome::Slewed);
        // On the Moon itself there are no stars to solve.
        if (target_.kind == SkyTarget::Moon && !plan_->aim.beside) return end({}, Outcome::Slewed);
        return read(Reading::BeforeSolve);
    }
    if (result.state == Result::Refused) return end(stopped ? stoodStill() : reason, soFar());
    end("Stopped. " + reason);
}
