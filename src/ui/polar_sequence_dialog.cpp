#include "ui/polar_sequence_dialog.h"

#include "mounts/polar_turn.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>

#include <cmath>

using namespace std::chrono;
using Phase = PolarSequence::State;

namespace {
QString fieldText(SkyDirection field)
{
    return QString("Az %1°    Alt %2°").arg(field.azimuth,0,'f',1).arg(field.altitude,0,'f',1);
}

QString utcText()
{
    return QDateTime::currentDateTimeUtc().toString("HH:mm:ss 'UTC'");
}
} // namespace

PolarSequenceDialog::PolarSequenceDialog(PolarPlan plan, Guider& guider, Guider::MountFactory simulator,
    std::function<QString()> unavailable, QWidget* parent)
    : QDialog(parent), plan_(std::move(plan)), guider_(guider), simulator_(std::move(simulator)),
      unavailable_(std::move(unavailable))
{
    setWindowTitle("Automatic polar alignment · EQMOD simulator");
    setMinimumWidth(580);
    auto* layout = new QVBoxLayout(this);
    auto line = [&](const QString& text, const char* name) {
        auto* label = new QLabel(text);
        label->setObjectName(name);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        layout->addWidget(label);
        return label;
    };
    auto* title = line("EQMOD simulator only  ·  Synthetic star fields","sequenceTitle");
    auto font = title->font();
    font.setBold(true);
    title->setFont(font);
    title->setToolTip("Start with EQMOD Simulator at pole home. Check that site coordinates and UTC match. "
        "Only the simulator can move here. STOP cancels pending steps and checks standstill after a slew.");
    addHelpLink(title,title);
    line("This run moves the installed simulator through Guiding. It uses no camera or physical mount. "
         "For real measurements, focus until stars are distinct.","sequenceIntro");
    clock_ = line({},"sequenceClock");
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(22);
    grid->setVerticalSpacing(5);
    int column = 0;
    for (auto heading : {"Field","Move","Planned centre","Progress"})
    {
        auto* label = new QLabel(heading);
        label->setFont(font);
        grid->addWidget(label,0,column++);
    }
    layout->addLayout(grid);
    const auto trial = visibilityTrial(plan_.latitude,plan_.longitude,system_clock::now(),plan_.first,
        plan_.step,plan_.interval,plan_.adjustment,plan_.extraChecks);
    for (int i = 0; i < int(plan_.views()); ++i)
    {
        grid->addWidget(new QLabel(QString("View %1").arg(i+1)),i+1,0);
        const auto turn = QString("%1° %2").arg(std::abs(plan_.step)).arg(plan_.step > 0 ? "west" : "east");
        grid->addWidget(new QLabel(i ? turn : "From home"),i+1,1);
        grid->addWidget(new QLabel(fieldText(trial.fields[i])),i+1,2);
        auto* row = new QLabel("Planned");
        row->setObjectName(QString("sequenceView%1").arg(i+1));
        grid->addWidget(row,i+1,3);
        rows_.push_back(row);
    }
    grid->setColumnStretch(1,1);
    grid->setColumnStretch(2,2);
    grid->setColumnMinimumWidth(3,110);
    layout->addSpacing(4);
    tracking_ = line({},"sequenceTracking");
    position_ = line("Position unavailable until connected.","sequencePosition");
    each_ = new QCheckBox("Ask before each slew");
    each_->setObjectName("sequenceAsk");
    each_->setToolTip("Start approves the first move. Clear this box to approve all moves in this plan at once.");
    each_->setChecked(true);
    miss_ = new QCheckBox("Simulate a failed solve");
    miss_->setObjectName("sequenceMiss");
    miss_->setToolTip("Fail the next simulated solve once to practise retrying without another slew.");
    auto* options = new QHBoxLayout;
    options->addWidget(each_);
    options->addWidget(miss_);
    layout->addLayout(options);
    confirm_ = new QCheckBox("I checked the site, UTC and route. The simulator is at pole home.");
    confirm_->setObjectName("sequenceConfirm");
    confirm_->setToolTip("Home means counterweights down and telescope pointing to the celestial pole. "
        "Check the simulator's independent limits. Sky checks cannot establish mechanical clearance.");
    layout->addWidget(confirm_);
    status_ = line({},"sequenceStatus");
    status_->setFont(font);
    status_->setMinimumHeight(status_->fontMetrics().lineSpacing()*3);
    log_ = new QPlainTextEdit;
    log_->setObjectName("sequenceLog");
    log_->setReadOnly(true);
    log_->setMaximumHeight(110);
    log_->setMaximumBlockCount(120);
    layout->addWidget(log_);
    auto* buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    action_ = new QPushButton("Connect EQMOD simulator");
    action_->setObjectName("sequenceAction");
    stop_ = new QPushButton("STOP");
    stop_->setObjectName("sequenceStop");
    stop_->setStyleSheet("QPushButton:enabled { background: #b32628; color: white; font-weight: bold; }");
    stop_->setMinimumWidth(100);
    stop_->setEnabled(false);
    back_ = new QPushButton("Back to plan");
    for (auto* button : {action_,stop_,back_})
    {
        button->setMinimumHeight(38);
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    back_->setDefault(true);
    connect(action_,&QPushButton::clicked,this,&PolarSequenceDialog::advance);
    connect(stop_,&QPushButton::clicked,this,&PolarSequenceDialog::stop);
    connect(back_,&QPushButton::clicked,this,&PolarSequenceDialog::reject);
    timer_ = new QTimer(this);
    connect(timer_,&QTimer::timeout,this,&PolarSequenceDialog::poll);
    timer_->start(100);
    installControlHelp(this);
    poll();
}

void PolarSequenceDialog::record(const QString& text)
{
    log_->appendPlainText(utcText()+"   "+text);
}

void PolarSequenceDialog::describe(const MountPointing& p)
{
    position_->setText(QString("Current   %1    RA %2°    Dec %3°").arg(fieldText({p.azimuth,p.altitude}))
        .arg(p.raDeg,0,'f',2).arg(p.decDeg,0,'f',2));
}

void PolarSequenceDialog::advance()
{
    if (closing_ || done_ || link_.valid() || !unavailable_().isEmpty()) return;
    if (!connection_)
    {
        action_->setEnabled(false);
        status_->setText("Connecting to EQMOD_SIM.Telescope…");
        link_ = guider_.requestSimulatorLink(simulator_);
        return;
    }
    if (!run_)
    {
        if (!ready_ || !confirm_->isChecked() || reading_.valid()) return;
        run_.emplace(guider_,plan_,each_->isChecked());
        confirm_->setEnabled(false);
        each_->setEnabled(false);
        stop_->setEnabled(true);
        record(each_->isChecked() ? "Approved departure from home." : "Approved all simulator moves.");
    }
    else if (run_->state() == Phase::Approval)
        record(QString("Approved move to view %1.").arg(run_->samples().size()+1));
    action_->setEnabled(false);
    if (run_->state() == Phase::Retry)
    {
        record("Retrying here without moving.");
        run_->retry();
    }
    else run_->approve();
    poll();
}

void PolarSequenceDialog::preflight(const GuideStatus& guide)
{
    const auto now = steady_clock::now();
    if (reading_.valid() && reading_.wait_for(0s) == std::future_status::ready)
    {
        ready_ = false;
        try
        {
            const auto p = reading_.get();
            describe(p);
            auto issue = pointingProblem(p,plan_.latitude,plan_.longitude,system_clock::now());
            if (issue.isEmpty() && (p.setupConnection != connection_ || !p.hourAngleDeg || !p.canSlewAsync ||
                p.slewing || p.pier == PierSide::Unknown || std::abs(p.decDeg-std::copysign(90.,plan_.latitude)) > 0.1 ||
                polarFieldDistance(rehearsalHomeField(plan_,0),{p.azimuth,p.altitude}) > 0.5))
                issue = "Return the EQMOD simulator to pole home and check pier side and tracking.";
            if (issue.isEmpty()) issue = polarDeparture(plan_,*p.hourAngleDeg,system_clock::now()).problem;
            ready_ = issue.isEmpty();
            status_->setText(ready_ ? "Ready at home. Start will move the simulator to view 1." : issue);
        }
        catch (const std::exception& e) { status_->setText(QString::fromUtf8(e.what())); }
        nextRead_ = now+2s;
    }
    if (guide.mount.parked || guide.mount.slewing || !guide.mount.tracking || !guide.mount.connected ||
        guide.mountNotResponding || !guide.mountError.empty())
    {
        ready_ = false;
        status_->setText(guide.mountNotResponding ? "Simulator not responding. Check EQMOD."
            : !guide.mountError.empty() ? QString::fromStdString(guide.mountError)
            : "In EQMOD Simulator, unpark at pole home, select sidereal tracking and wait for standstill.");
    }
    else if (!reading_.valid() && now >= nextRead_)
        reading_ = guider_.requestPointing();
    confirm_->setEnabled(ready_);
    if (!ready_) confirm_->setChecked(false);
    action_->setEnabled(ready_ && confirm_->isChecked() && !reading_.valid());
}

void PolarSequenceDialog::poll()
{
    const auto guide = guider_.status().guide;
    clock_->setText(QString("Latitude %1°    Longitude %2°    ·    %3    ·    %4").arg(plan_.latitude).arg(plan_.longitude)
        .arg(QDateTime::currentDateTimeUtc().toString("dd MMM yyyy"),utcText()));
    tracking_->setText(!guide.setupConnection ? "Simulator disconnected" :
        QString("EQMOD Simulator    ·    Tracking %1    ·    %2").arg(guide.mount.tracking ? "on" : "off",
            guide.mount.slewing ? "Slewing" : "Slewing off"));
    if (link_.valid())
    {
        if (link_.wait_for(0s) != std::future_status::ready)
        {
            if (guide.mountNotResponding) status_->setText("Simulator not responding. Check EQMOD.");
            return;
        }
        const auto issue = link_.get();
        if (releasing_)
        {
            connection_ = 0;
            if (!issue.isEmpty())
            {
                releasing_ = closing_ = false;
                back_->setEnabled(true);
                return finish("Check simulator disconnection. "+issue,true);
            }
            return QDialog::reject();
        }
        if (!issue.isEmpty())
        {
            if (closing_) return QDialog::reject();
            return finish(issue);
        }
        connection_ = guider_.status().guide.setupConnection;
        if (!connection_) return finish("Simulator connection lost. Return to the plan.");
        if (closing_) return release();
        record("Simulator connected. Checking pole home and route.");
        action_->setText("Start polar alignment");
        status_->setText("Checking the simulator…");
        return;
    }
    if (done_) return;
    const auto issue = unavailable_();
    if (!issue.isEmpty() || (connection_ && guide.setupConnection != connection_))
    {
        if (!run_) return finish(issue.isEmpty() ? "Simulator disconnected. Return to the plan." : issue);
        if (run_->state() != Phase::Stopping)
        {
            record(issue.isEmpty() ? "Simulator connection changed." : issue);
            run_->stop();
        }
    }
    if (run_) return updateRun(guide);
    if (connection_) return preflight(guide);
    confirm_->setEnabled(false);
    action_->setEnabled(!guide.mountConnected && !guide.mountNotResponding);
    status_->setText(action_->isEnabled()
        ? "Connect the simulator at pole home. Use sidereal tracking. Start requires separate approval."
        : "Disconnect the existing mount in Guiding first. This tool cannot replace your connection.");
}

void PolarSequenceDialog::updateRun(const GuideStatus& guide)
{
    run_->poll();
    const auto phase = run_->state();
    const auto count = run_->samples().size();
    for (size_t i = 0; i < count; ++i)
        if (rows_[i]->text() != "Solved")
        {
            rows_[i]->setText("Solved");
            record(QString("View %1 accepted.").arg(i+1));
        }
    if (guide.setupPosition) describe(*guide.setupPosition);
    const bool changed = phase != last_;
    last_ = phase;
    const auto view = QString("View %1 of %2").arg(count+1).arg(plan_.views());
    const auto state = [&](QString text) {
        if (count < rows_.size()) rows_[count]->setText(text);
    };
    action_->setEnabled(phase == Phase::Approval || phase == Phase::Retry);
    switch (phase)
    {
    case Phase::Approval:
        state("Waiting");
        action_->setText(QString("Approve slew to view %1").arg(count+1));
        status_->setText(view+"   ·   Check the next destination. Approve the slew or press STOP.");
        break;
    case Phase::Checking:
        state("Checking");
        action_->setText("Run in progress");
        status_->setText("Checking the simulator position and plan…");
        break;
    case Phase::Moving:
        if (changed) record(view+"   ·   Checking and starting slew.");
        state(guide.mount.slewing ? "Slewing" : "Checking");
        status_->setText(view+(guide.mount.slewing ? "   ·   Moving to the field…" : "   ·   Checking position and standstill…"));
        break;
    case Phase::Solve:
        state("Solving");
        if (changed)
        {
            exposure_ = steady_clock::now();
            describe(*run_->field());
            record(view+"   ·   Settled. Starting a fresh simulated exposure.");
        }
        status_->setText(view+"   ·   Simulating an exposure and plate solve…");
        if (steady_clock::now()-exposure_ >= 1s)
        {
            if (miss_->isChecked())
            {
                miss_->setChecked(false);
                run_->solved(run_->attempt(),{});
                record("Simulated solve failed. No move requested.");
            }
            else
            {
                const auto& p = *run_->field();
                const auto utc = system_clock::now();
                const auto hint = polarHint(plan_,{p.azimuth,p.altitude},utc-500ms);
                run_->solved(run_->attempt(),PolarSample{{hint.raDeg,hint.decDeg,1,0,false},utc,steady_clock::now(),1});
            }
        }
        break;
    case Phase::Retry:
        state("Needs retry");
        action_->setText("Retry solve");
        status_->setText(run_->message());
        break;
    case Phase::Stopping:
        state("Stopping");
        stop_->setEnabled(false);
        status_->setText(guide.mountNotResponding ? "Simulator not responding. Motion unknown. Check EQMOD."
            : "Stopping the simulator. Waiting for fresh readings to confirm standstill…");
        break;
    case Phase::Complete:
        return finish(QString("Simulation complete. %1 synthetic solves. Modelled polar error %2′. "
            "No real alignment was measured. Do not adjust the mount.").arg(count)
            .arg(run_->report().correction->total,0,'f',2));
    case Phase::Unknown:
        state("Unknown");
        return finish(run_->message(),true);
    case Phase::Failed:
        state("Blocked");
        return finish(run_->message());
    case Phase::Stopped:
        state("Stopped");
        return finish("Sequence stopped. "+run_->message());
    }
}

void PolarSequenceDialog::stop()
{
    if (!run_ || done_ || run_->state() == Phase::Stopping) return;
    record("STOP requested.");
    run_->stop();
    updateRun(guider_.status().guide);
}

void PolarSequenceDialog::finish(QString text, bool unknown)
{
    done_ = true;
    action_->setEnabled(false);
    action_->hide();
    stop_->setEnabled(false);
    confirm_->setEnabled(false);
    miss_->setEnabled(false);
    each_->setEnabled(false);
    status_->setText(text);
    record(text);
    if (unknown)
    {
        closing_ = false;
        status_->setStyleSheet("color: #e74c3c;");
        back_->setText("Acknowledge and close");
    }
    if (closing_) release();
}

void PolarSequenceDialog::release()
{
    if (!connection_) return QDialog::reject();
    releasing_ = true;
    back_->setEnabled(false);
    status_->setText("Disconnecting the simulator…");
    link_ = guider_.requestSimulatorLink({},connection_);
}

void PolarSequenceDialog::reject()
{
    if (releasing_) return;
    closing_ = true;
    if (link_.valid()) return;
    if (!run_ || done_) return release();
    stop();
}
