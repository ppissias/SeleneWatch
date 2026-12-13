#include "ui/polar_rehearsal_dialog.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtCore/QTimer>
#include <QtWidgets/QLabel>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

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

PolarTurn::PolarTurn(MountPointing origin, double step, Time start)
    : origin_(origin), step_(step), start_(start), last_(start)
{
}

QString PolarTurn::observe(const MountPointing& current, Time now)
{
    if (now < last_ || now-last_ > 3s || now-start_ > 3min || abs((current.utc-origin_.utc)-(now-start_)) > 2s)
        return "Stale position, clock change or timeout. Check the mount.";
    last_ = now;
    if (origin_.pier == PierSide::Unknown || current.pier != origin_.pier || origin_.slewing ||
        current.equatorialSystem != origin_.equatorialSystem || !current.sidereal)
        return "Check tracking, pier side and coordinate system.";
    const double sign = step_ > 0 ? 1 : -1;
    const double amount = sign * std::remainder(origin_.raDeg-current.raDeg,360.);
    if (!(std::abs(current.decDeg-origin_.decDeg) <= 0.1 && amount >= progress_-0.2 &&
        amount <= std::abs(step_)+0.5 && amount >= -0.2))
        return "Unexpected RA direction, overshoot or declination change. Check the mount.";
    progress_ = std::max(amount,progress_);
    settled_ = false;
    if (current.slewing || std::abs(amount-std::abs(step_)) > 0.5) arrived_.reset();
    else if (!arrived_ || std::abs(amount-arrivalAngle_) > 0.02)
    {
        arrived_ = now;
        arrivalAngle_ = amount;
    }
    else settled_ = now-*arrived_ >= 3s;
    return {};
}

namespace {
QString stamp(system_clock::time_point time)
{
    return QDateTime::fromMSecsSinceEpoch(duration_cast<milliseconds>(time.time_since_epoch()).count(),
        QTimeZone::UTC).toString("yyyy-MM-dd HH:mm:ss 'UTC'");
}

// Ideal aligned mount. Camera up points towards the mean pole. The small
// change between J2000 north and north of date is constant to within the
// rotation tolerance over these short turns.
MountPointing simulated(const PolarPlan& plan, system_clock::time_point start, seconds elapsed,
    double angle, bool moving)
{
    const auto field = trialField(plan.first,plan.latitude,angle,elapsed);
    const auto position = polarHint(plan,field,start+elapsed);
    return {field.azimuth,field.altitude,plan.latitude,plan.longitude,start+elapsed,true,true,
        position.raDeg,position.decDeg,2,PierSide::East,moving};
}
} // namespace

PolarRehearsalDialog::PolarRehearsalDialog(PolarPlan plan, system_clock::time_point start, QWidget* parent)
    : QDialog(parent), plan_(std::move(plan)), start_(start)
{
    setWindowTitle("Polar alignment · Simulation only");
    setMinimumWidth(505);
    auto* layout = new QVBoxLayout(this);
    auto label = [&](QString text) {
        auto* line = new QLabel(text);
        line->setWordWrap(true);
        layout->addWidget(line);
        return line;
    };
    label("Simulated equatorial mount  ·  Sidereal tracking on\n"
          "Home means counterweights down, telescope facing the pole. Focus on stars before a real run. "
          "Time is accelerated. No camera or connected mount is used.");
    label(QString("%1   ·   Latitude %2°   Longitude %3°\n%6 turns of %4° %5   ·   Declination fixed")
        .arg(stamp(start)).arg(plan_.latitude).arg(plan_.longitude).arg(std::abs(plan_.step))
        .arg(plan_.step > 0 ? "west" : "east").arg(plan_.views()-1));
    const auto trial = visibilityTrial(plan_.latitude,plan_.longitude,start,plan_.first,plan_.step,
        plan_.interval,plan_.adjustment,plan_.extraChecks);
    for (size_t i = 0; i < plan_.views(); ++i)
        label(QString("View %1    +%2 min    Az %3°    Alt %4°").arg(i+1).arg(trial.times[i].count())
            .arg(trial.fields[i].azimuth,0,'f',1).arg(trial.fields[i].altitude,0,'f',1));
    label("Only ideal paths are checked. A driver can take another route. Check limits, tube and cable clearance.");
    home_ = new QCheckBox("Include the simulated minute from home to view 1");
    home_->setObjectName("simulateHome");
    home_->setChecked(true);
    layout->addWidget(home_);
    ask_ = new QCheckBox("Ask before each simulated slew");
    ask_->setObjectName("askEachSlew");
    ask_->setChecked(true);
    layout->addWidget(ask_);
    state_ = label({});
    state_->setObjectName("rehearsalState");
    log_ = new QPlainTextEdit;
    log_->setReadOnly(true);
    log_->setMaximumHeight(145);
    layout->addWidget(log_);
    auto* buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    approve_ = new QPushButton("Start simulated moves");
    approve_->setObjectName("startRehearsal");
    const auto check = [this] {
        auto issue = checkPolarRoute(plan_,start_);
        if (issue.isEmpty() && home_->isChecked()) issue = checkRehearsalHome(plan_,start_);
        state_->setText(issue.isEmpty() ? (home_->isChecked() ? "Ready at simulated home. Start approves travel to view 1."
            : "Starting at view 1. Travel from home is excluded.") : issue);
        approve_->setEnabled(issue.isEmpty());
    };
    connect(home_,&QCheckBox::toggled,this,check);
    check();
    stop_ = new QPushButton("STOP simulation");
    stop_->setObjectName("stopRehearsal");
    stop_->setMinimumHeight(38);
    stop_->setStyleSheet("QPushButton:enabled { color: white; background: #b32628; font-weight: bold; }");
    stop_->setEnabled(false);
    auto* cancel = new QPushButton("Back to plan");
    cancel->setDefault(true);
    for (auto* button : {approve_,stop_,cancel})
    {
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, &PolarRehearsalDialog::advance);
    connect(cancel, &QPushButton::clicked, this, &PolarRehearsalDialog::reject);
    connect(stop_, &QPushButton::clicked, this, &PolarRehearsalDialog::stop);
    connect(approve_, &QPushButton::clicked, this, [this] {
        approve_->setEnabled(false);
        if (waiting_)
        {
            waiting_ = false;
            record("Next simulated move approved.");
            startTurn();
            return;
        }
        home_->setEnabled(false);
        ask_->setEnabled(false);
        stop_->setEnabled(true);
        leavingHome_ = home_->isChecked();
        if (leavingHome_) elapsed_ = -60s;
        record(ask_->isChecked() ? "Simulation started. Ask before each move." : "All simulated moves approved.");
        record(leavingHome_ ? "Leaving simulated home for view 1." : "Solving view 1.");
        timer_->start(100);
        advance();
    });
}

void PolarRehearsalDialog::record(const QString& message)
{
    state_->setText(message);
    log_->appendPlainText(stamp(start_+elapsed_).mid(11)+"   "+message);
}

void PolarRehearsalDialog::stop()
{
    timer_->stop();
    waiting_ = false;
    approve_->setEnabled(false);
    turn_.reset();
    stop_->setEnabled(false);
    record("Simulation stopped. Slewing off. Tracking on. Return to the plan to restart.");
}

void PolarRehearsalDialog::reject()
{
    if (stop_->isEnabled()) stop();
    QDialog::reject();
}

void PolarRehearsalDialog::advance()
{
    if (!timer_->isActive()) return;
    if (leavingHome_)
    {
        ++tick_;
        elapsed_ = -60s+seconds(2*tick_);
        const auto v = rehearsalHomeField(plan_,std::min(1.,tick_/28.));
        state_->setText(QString("Simulation · %1 view 1   ·   Az %2°   Alt %3°")
            .arg(tick_ < 28 ? "Moving to" : "Settling at")
            .arg(v.azimuth,0,'f',1).arg(v.altitude,0,'f',1));
        if (tick_ < 30) return;
        leavingHome_ = false;
        record("Standstill at view 1. Tracking on. Taking a fresh simulated exposure.");
    }
    const int index = static_cast<int>(samples_.size());
    const auto fail = [&](QString message) {
        stop();
        record(message);
    };
    if (turn_)
    {
        ++tick_;
        const double fraction = std::min(1.,tick_/24.);
        const auto duration = duration_cast<seconds>(plan_.interval);
        // The last 51 simulated seconds are two seconds per motion
        // reading, then three settled readings a second apart.
        elapsed_ = index*duration - 51s + seconds(2*tick_);
        if (tick_ > 24) elapsed_ = index*duration - seconds(27-tick_);
        const auto mount = simulated(plan_,start_,elapsed_,(index-1+fraction)*plan_.step,tick_ < 24);
        const auto issue = turn_->observe(mount,steady_clock::time_point{}+elapsed_);
        if (!issue.isEmpty()) return fail(issue);
        state_->setText(QString("Simulation · %1 view %2   ·   Az %3°   Alt %4°")
            .arg(tick_ < 24 ? "Moving to" : "Settling at").arg(index+1)
            .arg(mount.azimuth,0,'f',1).arg(mount.altitude,0,'f',1));
        if (!turn_->settled()) return;
        record("Slew stopped. Tracking on. Taking a fresh simulated exposure.");
    }
    const auto mount = simulated(plan_,start_,elapsed_,index*plan_.step,false);
    samples_.push_back({{mount.raDeg,mount.decDeg,1,0,false},start_+elapsed_+1s,
        steady_clock::time_point{}+elapsed_+1s,2});
    const auto report = measurePolar(plan_,samples_);
    if (!report.problem.isEmpty()) return fail(report.problem);
    record(QString("Simulated solve %1 accepted.").arg(index+1));
    if (report.correction)
    {
        timer_->stop();
        stop_->setEnabled(false);
        record(QString("Rehearsal complete. %1 simulated solves. No real alignment measured.").arg(plan_.views()));
        return;
    }
    if (ask_->isChecked())
    {
        timer_->stop();
        waiting_ = true;
        approve_->setText(QString("Approve move to view %1").arg(index+2));
        approve_->setEnabled(true);
        record(QString("Simulation paused before view %1. Approve or STOP.").arg(index+2));
        return;
    }
    startTurn();
}

void PolarRehearsalDialog::startTurn()
{
    const int index = int(samples_.size())-1;
    const auto field = trialField(plan_.first,plan_.latitude,index*plan_.step,elapsed_);
    const auto issue = checkPolarArc(plan_,field,plan_.step,start_+elapsed_,plan_.interval);
    if (!issue.isEmpty())
    {
        stop();
        record(issue);
        return;
    }
    timer_->start(100);
    tick_ = 0;
    const auto departure = duration_cast<seconds>((index+1)*plan_.interval)-51s;
    turn_.emplace(simulated(plan_,start_,departure,index*plan_.step,false),plan_.step,steady_clock::time_point{}+departure);
    record(QString("Starting simulated RA turn %1 of %2.").arg(index+1).arg(plan_.views()-1));
}
