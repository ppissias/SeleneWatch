#include "ui/polar_sequence_dialog.h"

#include "mounts/polar_turn.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimer>
#include <QtGui/QPainter>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>

#include <algorithm>
#include <cmath>
#include <numbers>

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

// Side view of pole home for the live checklist: counterweights down and the
// tube parallel to the polar axis, raised by the site latitude toward the
// visible celestial pole. A drawing only. It reads no mount state.
class HomePicture final : public QWidget
{
public:
    explicit HomePicture(double latitude) : latitude_(latitude)
    {
        setObjectName("sequenceHomePicture");
        setFixedSize(170,130);
        setToolTip(QString("Pole home seen from the side. The polar axis rises %1° toward the %2 celestial pole. "
            "The counterweight bar hangs down and the telescope points along the polar axis.")
            .arg(std::abs(latitude_),0,'f',0).arg(latitude_ >= 0 ? "north" : "south"));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const auto ink = palette().color(QPalette::WindowText);
        const double angle = std::clamp(std::abs(latitude_),5.,85.)*std::numbers::pi/180;
        // Screen y points down. u runs up the polar axis toward the pole;
        // d is the perpendicular that hangs below it (the counterweight bar).
        const QPointF u(std::cos(angle),-std::sin(angle)), d(std::sin(angle),std::cos(angle));
        const double ground = height()-12;
        const QPointF pivot(60,ground-36);
        const auto head = pivot+u*20, saddle = head-d*12;
        painter.setPen(QPen(ink,1.5));
        painter.drawLine(QPointF(4,ground),QPointF(width()-4,ground));
        for (double foot : {38.,60.,82.}) painter.drawLine(pivot+QPointF(0,4),QPointF(foot,ground));
        painter.setPen(QPen(ink,7,Qt::SolidLine,Qt::RoundCap));
        painter.drawLine(pivot-u*8,head);
        painter.setPen(QPen(ink,2.5));
        painter.drawLine(saddle,head+d*30);
        painter.setBrush(palette().color(QPalette::Mid));
        painter.drawEllipse(head+d*30,7,7);
        const double reach = std::min((width()-12-saddle.x())/u.x(),(saddle.y()-12)/-u.y());
        const auto pole = saddle+u*reach;
        painter.setPen(QPen(ink,1,Qt::DashLine));
        painter.drawLine(saddle+u*40,pole);
        painter.save();
        painter.translate(saddle);
        painter.rotate(-angle*180/std::numbers::pi);
        painter.setPen(QPen(ink,1.5));
        painter.setBrush(palette().color(QPalette::Button));
        painter.drawRoundedRect(QRectF(-30,-7,70,14),3,3);
        painter.restore();
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#e6b422"));
        painter.drawEllipse(pole,4,4);
        painter.setPen(ink);
        const bool north = latitude_ >= 0;
        painter.drawText(QRectF(pole.x()-60,pole.y()-6,54,14),Qt::AlignRight|Qt::AlignVCenter,"Pole");
        painter.drawText(QRectF(width()-30,ground-16,26,14),Qt::AlignRight,north ? "N" : "S");
    }

private:
    double latitude_;
};
} // namespace

PolarSequenceDialog::PolarSequenceDialog(PolarPlan plan, Guider& guider, Guider::MountFactory simulator,
    std::function<QString()> unavailable, QWidget* parent, std::optional<PolarAlignmentDialog::Input> live)
    : QDialog(parent), plan_(std::move(plan)), guider_(guider), simulator_(std::move(simulator)),
      unavailable_(std::move(unavailable)), live_(std::move(live))
{
    setWindowTitle(live_ ? "Automatic polar alignment · Live ASCOM" : "Automatic polar alignment · EQMOD simulator");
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
    auto* title = line(live_ ? "The telescope will move  ·  Supervised field test" :
        "EQMOD simulator only  ·  Synthetic star fields","sequenceTitle");
    auto font = title->font();
    font.setBold(true);
    title->setFont(font);
    title->setToolTip(live_ ? "Experimental. The horizon checks predicted sight lines. It cannot certify the driver's "
        "actual path, mount limits, home position or stopping distance. Keep an independent stop within reach." :
        "Start with EQMOD Simulator at pole home. Check that site coordinates and UTC match. "
        "Only the simulator can move here. STOP cancels pending steps and checks standstill after a slew.");
    addHelpLink(title,title);
    line(live_ ? "Watch the tube, counterweights and cables throughout. Approve each slew separately. "
        "STOP requests an abort. If the driver or connection fails, stop at the mount immediately." :
        "This run moves the installed simulator through Guiding. It uses no camera or physical mount. "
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
        auto* move = new QLabel(i ? turn : "From home");
        if (!i) move->setObjectName("sequenceDeparture");
        grid->addWidget(move,i+1,1);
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
    confirm_ = new QCheckBox(live_ ? "I verified the site, UTC and full travel of both axes, including clearance to stop." :
        "I checked the site, UTC and route. The simulator is at pole home.");
    confirm_->setObjectName("sequenceConfirm");
    confirm_->setToolTip("Home means counterweights down and telescope pointing to the celestial pole. "
        "Check the simulator's independent limits. Sky checks cannot establish mechanical clearance.");
    layout->addWidget(confirm_);
    if (live_)
    {
        connection_ = guider_.status().guide.liveConnection;
        each_->hide();
        miss_->hide();
        title->setStyleSheet("color: #cf4536;");
        atFirst_ = new QCheckBox("Already settled at the planned first field · skip the home slew");
        atFirst_->setObjectName("sequenceAtFirst");
        atFirst_->setToolTip("For mounts without a compatible pole home or if home is obstructed, point at view 1 "
            "yourself and use Use mount position in the planner. The first step takes only an exposure.");
        options->addWidget(atFirst_);
        options->addWidget(makeHelpIcon(atFirst_));
        limits_ = new QCheckBox("I tested the independent stop and verified active mount limits. I will supervise.");
        limits_->setObjectName("sequenceLimits");
        const auto homeText = QString("My mount matches this picture and stars are in focus.");
        focus_ = new QCheckBox(homeText);
        focus_->setObjectName("sequenceFocus");
        layout->addWidget(limits_);
        // The owner confirms pole home by eye. Drivers differ in what they
        // report at home, and no reading proves the mechanical position.
        auto* home = new QWidget;
        home->setObjectName("sequenceHome");
        auto* homeRow = new QHBoxLayout(home);
        homeRow->setContentsMargins(0,0,0,0);
        homeRow->addWidget(new HomePicture(plan_.latitude));
        auto* homeColumn = new QVBoxLayout;
        auto* caption = new QLabel(QString("Start at pole home: counterweight bar hanging down, telescope "
            "parallel to the polar axis and pointing at the %1 celestial pole. Check it at the mount.")
            .arg(plan_.latitude >= 0 ? "north" : "south"));
        caption->setWordWrap(true);
        homeColumn->addStretch();
        homeColumn->addWidget(caption);
        homeColumn->addStretch();
        homeRow->addLayout(homeColumn,1);
        layout->addWidget(home);
        layout->addWidget(focus_);
        connect(atFirst_,&QCheckBox::toggled,this,[this,home,homeText](bool first) {
            findChild<QLabel*>("sequenceDeparture")->setText(first ? "Solve here" : "From home");
            home->setVisible(!first);
            focus_->setText(first ? "Stars are in focus and the telescope has settled at view 1." : homeText);
            for (auto* check : {confirm_,limits_,focus_}) check->setChecked(false);
            ready_ = false;
            nextRead_ = {};
            action_->setEnabled(false);
        });
        line("Use sidereal tracking. Start clears the guide lock and calibration. No Sync or automatic return.",
            "sequenceLiveSetup");
    }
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
    action_ = new QPushButton(live_ ? "Start polar alignment" : "Connect EQMOD simulator");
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
    if (!connection_ && !live_)
    {
        action_->setEnabled(false);
        status_->setText("Connecting to EQMOD_SIM.Telescope…");
        link_ = guider_.requestSimulatorLink(simulator_);
        return;
    }
    if (!run_)
    {
        if (!ready_ || !confirm_->isChecked() || reading_.valid()) return;
        if (live_)
        {
            if (!limits_->isChecked() || !focus_->isChecked() || !connection_ ||
                connection_ != guider_.status().guide.liveConnection || !live_->unavailable().isEmpty()) return;
            for (auto* check : {atFirst_,limits_,focus_}) check->setEnabled(false);
            live_->discardCalibration();
        }
        run_.emplace(guider_,plan_,each_->isChecked(),live_ ? connection_ : 0,live_ && atFirst_->isChecked());
        confirm_->setEnabled(false);
        each_->setEnabled(false);
        stop_->setEnabled(true);
        record(live_ && atFirst_->isChecked() ? "Approved solve at view 1." :
            each_->isChecked() ? "Approved departure from home." : "Approved all simulator moves.");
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
            const bool first = live_ && atFirst_->isChecked();
            if (issue.isEmpty() && (p.setupConnection != connection_ || p.slewing || p.pier == PierSide::Unknown))
                issue = "Check connection, standstill and reported pier side.";
            if (issue.isEmpty() && !p.canSlewAsync) issue = "This driver does not support asynchronous slews.";
            if (issue.isEmpty() && first)
            {
                if (polarFieldDistance(plan_.first,{p.azimuth,p.altitude}) > 1)
                    issue = "View 1 differs from the mount. Return to the plan and click Use mount position.";
                else issue = checkPolarRoute(plan_,system_clock::now());
            }
            else if (issue.isEmpty())
            {
                if (!p.hourAngleDeg || (p.equatorialSystem != 0 && p.equatorialSystem != 1) ||
                    std::abs(p.decDeg-std::copysign(90.,plan_.latitude)) > 0.1 ||
                    polarFieldDistance(rehearsalHomeField(plan_,0),{p.azimuth,p.altitude}) > 0.5)
                    issue = "Pole home unavailable. Check home or start at the planned first field.";
                else issue = polarDeparture(plan_,*p.hourAngleDeg,system_clock::now()).problem;
            }
            ready_ = issue.isEmpty();
            status_->setText(!ready_ ? issue : first ? "Start takes a live exposure here. Later moves need approval." :
                live_ ? "Start will slew the telescope from home to view 1." :
                "Ready at home. Start will move the simulator to view 1.");
        }
        catch (const std::exception& e) { status_->setText(QString::fromUtf8(e.what())); }
        nextRead_ = now+2s;
    }
    if (guide.mount.parked || guide.mount.slewing || !guide.mount.tracking || !guide.mount.connected ||
        guide.mountNotResponding || !guide.mountError.empty())
    {
        ready_ = false;
        status_->setText(guide.mountNotResponding ? "Mount not responding. Check the controller."
            : !guide.mountError.empty() ? QString::fromStdString(guide.mountError)
            : "Check the mount is unparked, tracking at sidereal rate and settled.");
    }
    else if (!reading_.valid() && now >= nextRead_)
        reading_ = guider_.requestPointing();
    confirm_->setEnabled(ready_);
    if (!ready_) confirm_->setChecked(false);
    action_->setEnabled(ready_ && confirm_->isChecked() && !reading_.valid() &&
        (!live_ || (limits_->isChecked() && focus_->isChecked())));
}

void PolarSequenceDialog::poll()
{
    const auto guide = guider_.status().guide;
    clock_->setText(QString("Latitude %1°    Longitude %2°    ·    %3    ·    %4").arg(plan_.latitude).arg(plan_.longitude)
        .arg(QDateTime::currentDateTimeUtc().toString("dd MMM yyyy"),utcText()));
    tracking_->setText(!guide.mountConnected ? "Mount disconnected" :
        QString("%1    ·    Tracking %2    ·    %3").arg(QString::fromStdString(guide.mountName),guide.mount.tracking ? "on" : "off",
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
    if (!issue.isEmpty() || (live_ ? (!connection_ || guide.liveConnection != connection_) :
        (connection_ && guide.setupConnection != connection_)))
    {
        const auto reason = issue.isEmpty() ? QString("Mount connection changed. Return to the plan.") : issue;
        if (!run_) return finish(reason);
        if (run_->state() != Phase::Stopping)
        {
            record(reason);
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
        status_->setText(view+"   ·   "+fieldText(nextPolarField(plan_,run_->samples(),system_clock::now()))+
            "   ·   Check clearance. Approve the slew or press STOP.");
        break;
    case Phase::Checking:
        state("Checking");
        action_->setText("Run in progress");
        status_->setText("Checking the mount position and plan…");
        break;
    case Phase::Moving:
        if (changed) record(view+"   ·   Checking and starting slew.");
        state(guide.mount.slewing ? "Slewing" : "Checking");
        status_->setText(view+(guide.mount.slewing ? "   ·   Moving to the field…" : "   ·   Checking position and standstill…"));
        break;
    case Phase::Solve:
        state("Solving");
        if (live_) return captureLive();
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
        status_->setText(failure_.isEmpty() ? run_->message() : failure_.left(140)+"  ·  Retry here or STOP.");
        break;
    case Phase::Stopping:
        state("Stopping");
        stop_->setEnabled(false);
        status_->setText(guide.mountNotResponding ? "Driver not responding. Motion unknown — stop at the mount."
            : "Abort requested. Waiting for fresh readings. If motion continues, stop at the mount now.");
        break;
    case Phase::Complete:
        if (live_)
        {
            done_ = true;
            timer_->stop();
            record("Measurement complete. No further slews.");
            return accept();
        }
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

bool PolarSequenceDialog::completed() const
{
    return live_ && run_ && run_->state() == Phase::Complete && capture_.sample.has_value();
}

void PolarSequenceDialog::captureLive()
{
    // The existing Preview solver runs a nested event loop while waiting
    // for the worker and camera readback. STOP must remain actionable, but
    // no second exposure or close can overtake restoration of the first.
    const auto& p = *run_->field();
    describe(p);
    record("Settled at "+fieldText({p.azimuth,p.altitude})+". Starting live exposure.");
    timer_->stop();
    capturing_ = true;
    capture_ = {};
    capture_.wantImage = run_->samples().size()+1 == plan_.views();
    capture_.hint = polarHint(plan_,{p.azimuth,p.altitude},system_clock::now());
    capture_.unavailable = live_->unavailable;
    capture_.progress = [this](const QString& progress) {
        status_->setText(cancelCapture_ ? "Cancelling solve and restoring exposure…" : progress);
        const auto guide = guider_.status().guide;
        return !cancelCapture_ && guide.liveConnection == connection_ && !guide.mount.slewing &&
            guide.mount.tracking && !guide.mountNotResponding && guide.mountError.empty();
    };
    live_->capture(capture_);
    capturing_ = false;
    timer_->start();
    if (capture_.restorationFailed)
    {
        closing_ = false;
        run_->stop();
        return finish("Exposure restoration unconfirmed. Stop and restart Preview.");
    }
    if (cancelCapture_ || capture_.cancelled || closing_) return stop();
    if (const auto issue = live_->unavailable(); !issue.isEmpty())
    {
        run_->stop();
        return finish(issue);
    }
    failure_ = capture_.sample ? QString{} : capture_.message;
    if (!failure_.isEmpty()) record(failure_);
    run_->solved(run_->attempt(),capture_.sample);
}

void PolarSequenceDialog::stop()
{
    if (!run_ || done_ || run_->state() == Phase::Stopping) return;
    if (capturing_)
    {
        cancelCapture_ = true;
        return;
    }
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
    if (live_ || !connection_) return QDialog::reject();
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
