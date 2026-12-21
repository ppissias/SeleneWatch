#include "session/polar_sequence.h"

#include "mounts/polar_turn.h"
#include "core/polar_timing.h"

#include <cmath>
#include <utility>

using namespace std::chrono;

namespace {
SkyDirection direction(const MountPointing& p)
{
    return {p.azimuth,p.altitude};
}
} // namespace

PolarDeparture checkedPolarDeparture(const PolarPlan& plan, const MountPointing& p, system_clock::time_point now,
    const MountPointing* verifiedHome)
{
    if (auto issue = pointingProblem(p,plan.latitude,plan.longitude,now); !issue.isEmpty()) return {issue};
    bool tracked = false;
    if (auto issue = homeProblem(p,verifiedHome,&tracked); !issue.isEmpty()) return {issue};
    const double distance = polarFieldDistance(poleHomeField(plan,0),direction(p));
    if (distance > 0.5)
        return {QString("Mount is %1° from pole home. Expected within 0.5°. Return the mount to pole home on the "
                        "controller, then press Check home again.").arg(distance,0,'f',3)};
    return polarDeparture(plan,*p.hourAngleDeg,now,tracked);
}

SetupPrediction polarPrediction(const PolarPlan& plan, const MountPointing& p, const PolarDeparture& departure)
{
    return {p.setupConnection,*p.hourAngleDeg+departure.westDeg,departure.decDeg,plan.step,int(plan.views())};
}

PolarSequence::PolarSequence(Guider& guider, PolarPlan plan, bool askEach, std::uint64_t liveConnection,
    std::optional<MountPointing> verifiedHome)
    : guider_(guider), plan_(std::move(plan)), askEach_(askEach || liveConnection),
      liveConnection_(liveConnection), verifiedHome_(std::move(verifiedHome)), connection_(liveConnection)
{
}

PolarSequence::~PolarSequence()
{
    if (move_.valid()) guider_.abortSetupTurn();
}

void PolarSequence::approve()
{
    if (state_ != State::Approval) return;
    if (samples_.empty()) started_ = steady_clock::now();
    read();
}

void PolarSequence::read()
{
    message_.clear();
    state_ = State::Checking;
    reading_ = guider_.requestPointing();
}

void PolarSequence::retry()
{
    if (state_ != State::Retry) return;
    retrying_ = true;
    read();
}

void PolarSequence::stop()
{
    if (state_ == State::Complete || state_ == State::Failed || state_ == State::Unknown) return;
    if (move_.valid())
    {
        state_ = State::Stopping;
        guider_.abortSetupTurn();
    }
    else state_ = State::Stopped;
}

void PolarSequence::fail(QString problem)
{
    message_ = std::move(problem);
    state_ = State::Failed;
}

void PolarSequence::poll()
{
    try
    {
        if (state_ == State::Checking && reading_.wait_for(0s) == std::future_status::ready)
            checked(reading_.get());
        else if (state_ == State::Moving || state_ == State::Stopping)
        {
            if (move_.wait_for(0s) == std::future_status::ready) return arrived(move_.get());
            if (state_ == State::Stopping) return;
            const auto status = guider_.status().guide;
            if (status.mountNotResponding || steady_clock::now()-started_ > 30min ||
                (status.setupPosition && !plan_.horizon.visibilityOnly && !plan_.horizon.opening(status.setupPosition->azimuth,
                    plan_.horizon.margin).obstruction(status.setupPosition->altitude).isEmpty()))
            {
                message_ = "Driver timeout, expired plan or blocked sight line.";
                stop();
            }
        }
    }
    catch (const std::exception& e)
    {
        if (state_ == State::Moving || state_ == State::Stopping)
        {
            guider_.abortSetupTurn();
            state_ = State::Unknown;
            message_ = "Motion unknown — stop at the mount.";
        }
        else fail(QString::fromUtf8(e.what()));
    }
}

void PolarSequence::checked(const MountPointing& p)
{
    const auto now = system_clock::now();
    if (const auto issue = pointingProblem(p,plan_.latitude,plan_.longitude,now); !issue.isEmpty())
        return fail(issue);
    if (!p.setupConnection || (connection_ && p.setupConnection != connection_))
        return fail("Mount connection changed. Approve a new plan.");
    connection_ = p.setupConnection;
    if (p.slewing || p.pier == PierSide::Unknown || !p.canSlewAsync ||
        steady_clock::now()-started_ > 30min)
        return fail("Check mount readiness, pier side and plan duration.");
    if (field_)
    {
        if (p.pier != field_->pier || p.equatorialSystem != field_->equatorialSystem ||
            std::abs(std::remainder(p.raDeg-field_->raDeg,360.)) > 0.02 ||
            std::abs(p.decDeg-field_->decDeg) > 0.02)
            return fail("The mount moved after settling. Start a new plan.");
        if (auto issue = checkPolarArc(plan_,direction(p),0,now,0s); !issue.isEmpty()) return fail(issue);
        if (retrying_)
        {
            retrying_ = false;
            field_ = p;
            return requestSolve();
        }
        if (pending_)
        {
            samples_.push_back(*pending_);
            pending_.reset();
            auto report = measurePolar(plan_,samples_);
            const auto elapsed = duration_cast<seconds>(now-samples_.back().utc +
                duration<double>(samples_.back().exposureSeconds/2));
            if (!report.problem.isEmpty() || polarFieldDistance(direction(p),
                trialField(report.field,plan_.latitude,0,elapsed)) > 8)
            {
                samples_.pop_back();
                return fail(report.problem.isEmpty() ? "Solved field differs from the reported position by more than 8°." : report.problem);
            }
            if (report.correction)
            {
                if (auto issue = checkPolarArc(plan_,direction(p),0,now,plan_.adjustment); !issue.isEmpty())
                    return fail(issue);
                report_ = report;
                state_ = State::Complete;
                return;
            }
            report_ = report;
            if (askEach_)
            {
                state_ = State::Approval;
                return;
            }
        }
    }

    // Compare mount arrival against where the mount itself was commanded,
    // not against the solved sky, so rough polar or home offsets do not trip arrival.
    destination_ = samples_.empty() ? plan_.first : trialField(direction(p),plan_.latitude,plan_.step,0s);
    if (samples_.empty())
    {
        const auto approach = checkedPolarDeparture(plan_,p,now,verifiedHome_ ? &*verifiedHome_ : nullptr);
        if (!approach.problem.isEmpty()) return fail(approach.problem);
        move_ = guider_.requestSetupDeparture(p,approach.westDeg,approach.decDeg,liveConnection_,verifiedHome_);
    }
    else
    {
        if (auto issue = checkPolarTarget(plan_,samples_,now); !issue.isEmpty()) return fail(issue);
        if (auto issue = checkPolarArc(plan_,direction(p),plan_.step,now,plan_.interval); !issue.isEmpty())
            return fail(issue);
        move_ = guider_.requestSetupTurn(p,plan_.step,liveConnection_);
    }
    approvedUtc_ = now;
    origin_ = p;
    state_ = State::Moving;
}

void PolarSequence::arrived(SetupResult result)
{
    using Result = SetupResult::State;
    if (result.state == Result::Unknown)
    {
        state_ = State::Unknown;
        message_ = QString::fromStdString(result.reason);
        return;
    }
    if (state_ == State::Stopping || result.state == Result::Stopped)
    {
        state_ = State::Stopped;
        if (message_.isEmpty()) message_ = QString::fromStdString(result.reason);
        return;
    }
    if (result.state != Result::Arrived || !result.position)
        return fail(QString::fromStdString(result.reason));
    const auto& p = *result.position;
    const auto now = system_clock::now();
    const auto elapsed = duration_cast<seconds>(now-approvedUtc_);
    if (auto issue = pointingProblem(p,plan_.latitude,plan_.longitude,now); !issue.isEmpty()) return fail(issue);
    if (p.setupConnection != connection_ || elapsed < 0s || elapsed > (samples_.empty() ? kPolarDepartureLimit : kPolarTurnLimit) ||
        p.slewing || p.pier != origin_->pier || p.equatorialSystem != origin_->equatorialSystem ||
        polarFieldDistance(direction(p),trialField(destination_,plan_.latitude,0,elapsed)) > 1)
        return fail("The settled field or arrival time differs from the approved plan.");
    if (auto issue = checkPolarArc(plan_,direction(p),0,now,0s); !issue.isEmpty()) return fail(issue);
    field_ = p;
    requestSolve();
}

void PolarSequence::requestSolve()
{
    // The setup thread has checked arrival. Recheck the actual field
    // through the longest supported solve exposure, including retries.
    if (const auto issue = checkPolarArc(plan_,direction(*field_),0,system_clock::now(),30s); !issue.isEmpty())
        return fail(issue);
    ++attempt_;
    exposureAfter_ = steady_clock::now();
    state_ = State::Solve;
}

void PolarSequence::solved(unsigned attempt, std::optional<PolarSample> sample)
{
    if (state_ != State::Solve || attempt != attempt_) return;
    if (!sample)
    {
        state_ = State::Retry;
        message_ = "Solve failed. Hold this field and retry with a new exposure.";
        return;
    }
    const auto age = steady_clock::now()-sample->steady;
    if (!(sample->exposureSeconds > 0 && sample->exposureSeconds <= 30) ||
        sample->steady-exposureAfter_ < duration<double>(sample->exposureSeconds) ||
        age < 0s || age > 90s || abs(system_clock::now()-sample->utc-age) > 500ms)
        return fail("A fresh exposure after settling is required.");
    pending_ = *sample;
    read();
}
