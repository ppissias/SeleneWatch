#include "ui/polar_alignment_dialog.h"
#include "core/polar_timing.h"
#include "ui/polar_projection.h"
#include "mounts/polar_turn.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QVBoxLayout>

#include <cmath>
#include <numbers>

namespace {
using namespace std::chrono;

QString coordinates(SkyDirection v)
{
    return QString("Az %1°   Alt %2°").arg(v.azimuth,0,'f',1).arg(v.altitude,0,'f',1);
}

QString minutesText(double value, double rms)
{
    const int unit = std::max(1,int(std::ceil(rms)));
    const int rounded = unit*qRound(value/unit);
    return QString(rounded > 0 ? "+" : "") + QString::number(rounded)+"′";
}

// Require two independent solves on the new side before reversing guidance.
QString axisText(double initial, double current, std::optional<double> previous, double& side,
    double rms, QString positive, QString negative)
{
    const double band = std::max(1.,2*rms);
    const auto text = [&](double value) { return minutesText(value,rms); };
    QString line = QString("Start %1").arg(text(initial));
    if (previous) line += QString("   Change %1").arg(text(current-*previous));
    line += "   ·   ";
    if (std::abs(current) <= band) return line+"Within model tolerance";
    const bool reversed = side*current < 0;
    if (reversed && (!previous || *previous*current <= 0 || std::abs(*previous) <= band))
        return line+"Possible overshoot. Wait for confirmation.";
    side = current;
    const auto instruction = (current > 0 ? positive : negative) + " " + text(std::abs(current)).mid(1);
    if (reversed) return line+"Overshot. Reverse → "+instruction;
    if (previous && std::abs(current-*previous) <= band) return line+"No clear change yet · "+instruction;
    if (previous && current*(*previous) > 0 && std::abs(current) > std::abs(*previous))
        return line+"Moving away. Check direction → "+instruction;
    return line+instruction;
}

QString stamp(const PolarSample& sample)
{
    return QDateTime::fromMSecsSinceEpoch(duration_cast<milliseconds>(sample.utc.time_since_epoch()).count(),
        QTimeZone::UTC).toString("HH:mm:ss 'UTC'");
}
} // namespace

PolarAlignmentDialog::PolarAlignmentDialog(PolarPlan plan, Input input, QWidget* parent)
    : QDialog(parent), plan_(std::move(plan)), input_(std::move(input))
{
    setWindowTitle("Manual polar alignment");
    setMinimumWidth(555);
    auto* layout = new QVBoxLayout(this);
    auto label = [&](QString text = {}) {
        auto* line = new QLabel(text);
        line->setTextFormat(Qt::PlainText);
        line->setWordWrap(true);
        layout->addWidget(line);
        return line;
    };
    label("Manual mode · You point the telescope. Use sidereal tracking. Check limits and cables. "
        "Avoid the Sun and meridian flips. No slew or Sync is sent.")->setObjectName("polarIntro");
    step_ = label();
    auto font = step_->font();
    font.setBold(true);
    step_->setFont(font);
    step_->setObjectName("polarStep");
    status_ = label();
    status_->setObjectName("polarStatus");
    status_->setFont(font);
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    target_ = label();
    history_ = label();
    history_->setObjectName("polarHistory");
    feedback_ = label();
    feedback_->setFont(font);
    feedback_->setObjectName("polarCorrection");
    age_ = label();
    age_->setObjectName("polarAge");
    projection_ = new PolarProjection(plan_,this);
    layout->addWidget(projection_);
    projection_->hide();
    details_ = label();
    details_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    details_->setObjectName("polarDetails");
    nearby_ = new QCheckBox("Search within 3° of the predicted centre");
    nearby_->setChecked(true);
    nearby_->setToolTip("Use the plan for view 1, then the previous live solve and elapsed time. "
        "For a wider blind search, clear this if the solver cannot match the field.");
    auto* hint = new QHBoxLayout;
    hint->addWidget(nearby_);
    hint->addWidget(makeHelpIcon(nearby_));
    hint->addStretch();
    tolerance_ = new QSpinBox;
    tolerance_->setRange(1,30);
    tolerance_->setValue(3);
    tolerance_->setPrefix("Goal ");
    tolerance_->setSuffix("′");
    tolerance_->setToolTip("Total error in arcminutes. Check three consecutive solves including the model allowance, "
        "then verify with a fresh run. The model cannot rule out flexure.");
    connect(tolerance_,&QSpinBox::valueChanged,this,[this] {
        settled_ = 0;
        if (initial_) feedback_->setText(feedback_->text().section('\n',0,4));
    });
    hint->addWidget(tolerance_);
    hint->addWidget(makeHelpIcon(tolerance_));
    layout->addLayout(hint);
    confirm_ = new QCheckBox("I checked the site, UTC, tracking and clear views. The mount has settled.");
    confirm_->setObjectName("polarConfirmed");
    layout->addWidget(confirm_);
    watch_ = new QPushButton("Watch my RA turn and solve…");
    watch_->setObjectName("watchPolarTurn");
    watch_->setAutoDefault(false);
    watch_->setToolTip("Before turning, ask SeleneWatch to follow your movement using the mount in Guiding. "
        "You move the mount. A fresh solve starts automatically after the planned turn settles.");
    connect(watch_, &QPushButton::clicked, this, &PolarAlignmentDialog::watchTurn);
    layout->addWidget(watch_);
    label("Starting clears the guide lock and calibration. Calibrate guiding again after alignment.");
    auto* actions = new QHBoxLayout;
    solve_ = new QPushButton;
    solve_->setObjectName("measurePolar");
    reset_ = new QPushButton("Start over");
    reset_->setObjectName("resetPolar");
    different_ = new QPushButton("Verify elsewhere…");
    different_->setObjectName("verifyElsewhere");
    different_->setToolTip("Look for different star fields to check for bias. You review the new plan and move the telescope.");
    connect(different_,&QPushButton::clicked,this,&PolarAlignmentDialog::verifyElsewhere);
    auto* close = new QPushButton("Back to plan");
    for (auto* button : {solve_,reset_,different_,close})
    {
        button->setAutoDefault(false);
        actions->addWidget(button);
    }
    layout->addLayout(actions);
    refresh_ = new QTimer(this);
    refresh_->setObjectName("polarRefresh");
    refresh_->setSingleShot(true);
    connect(refresh_,&QTimer::timeout,this,[this] { if (continuous_) measure(false); });
    connect(close, &QPushButton::clicked, this, &PolarAlignmentDialog::reject);
    connect(solve_, &QPushButton::clicked, this, [this] {
        if (!initial_) return measure(false);
        if (continuous_) pauseFeedback();
        else if (!busy_ && !restart_)
        {
            continuous_ = true;
            refresh_->start(0);
        }
        updateStep();
    });
    connect(reset_, &QPushButton::clicked, this, [this] {
        const auto report = measurePolar(plan_,samples_);
        if (report.correction && !stale_) previousError_ = report.correction->total;
        else previousError_.reset();
        reset();
    });
    connect(confirm_, &QCheckBox::toggled, this, &PolarAlignmentDialog::updateStep);
    installControlHelp(this);
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &PolarAlignmentDialog::updateStep);
    timer->start(1000);
    reset();
}

void PolarAlignmentDialog::beginAdjustment(const std::vector<PolarSample>& samples, const PolarCapture& last)
{
    const auto report = measurePolar(plan_,samples);
    if (samples.size() != plan_.views() || !report.correction) return;
    adjustmentOnly_ = true;
    setWindowTitle("Polar alignment · Adjust the mount base");
    findChild<QLabel*>("polarIntro")->setText("Measurement complete. No more slews. Sidereal tracking continues. "
        "Watch clearance. Return to the plan for a new approved measurement.");
    samples_ = samples;
    reset_->hide();
    showCorrection(*report.correction);
    projection_->setField(last,*report.correction);
    continuous_ = true;
    updateStep();
    if (continuous_) refresh_->start(2000);
}

void PolarAlignmentDialog::reject()
{
    pauseFeedback();
    if (busy_) closing_ = true;
    else QDialog::reject();
}

void PolarAlignmentDialog::pauseFeedback()
{
    continuous_ = false;
    refresh_->stop();
    settled_ = 0;
    last_.reset();
    if (initial_) stale_ = true;
    projection_->hide();
    feedback_->hide();
    if (busy_ && initial_) solve_->setEnabled(false);
}

void PolarAlignmentDialog::showCorrection(PolarCorrection error)
{
    if (!initial_) initial_ = error;
    const double rms = error.modelRms;
    const double azRms = rms/std::cos(plan_.latitude*std::numbers::pi/180);
    const auto up = axisText(initial_->raise,error.raise,last_ ? std::optional(last_->raise) : std::nullopt,
        altitudeSign_,rms,"Raise","Lower");
    const auto east = axisText(initial_->east,error.east,last_ ? std::optional(last_->east) : std::nullopt,
        azimuthSign_,azRms,"Turn east","Turn west");
    last_ = error;
    const auto total = [&](double value) {
        return value <= std::max(1.,2*rms) ? QString("Within model tolerance") : minutesText(value,rms).mid(1);
    };
    if (error.total + std::max(1.,2*rms) <= tolerance_->value()) ++settled_;
    else settled_ = 0;
    QString feedback = QString("Estimated polar error   %1   ·   Initial %2   ·   Improvement %3\n"
        "Altitude (+ up)      %4\nAzimuth (+ east)   %5\nModel RMS %6′ for 1″ centre scatter · Systematic errors unknown\n"
        "Geometric pole · %7")
        .arg(total(error.total),total(initial_->total),minutesText(initial_->total-error.total,rms),up,east)
        .arg(rms,0,'f',1)
        .arg(plan_.air.pressureHpa == 0 ? "Refraction off"
            : QString("%1 hPa, %2 °C").arg(plan_.air.pressureHpa).arg(plan_.air.temperatureC));
    if (previousError_) feedback += "\nBefore repeat   "+total(*previousError_);
    if (settled_ >= 3) feedback += "\nThree solves within goal. Repeat to verify.";
    feedback_->setText(feedback);
}

void PolarAlignmentDialog::verifyElsewhere()
{
    if (busy_ || stale_ || !last_) return;
    const auto now = input_.utc();
    const auto next = differentPolarFields(plan_,samples_,now);
    if (!next)
    {
        error_ = "No different fields found nearby. Return to the plan to try another turn.";
        updateStep();
        return;
    }
    refresh_->stop();
    QStringList fields;
    for (int i = 0; i < int(next->views()); ++i)
        fields << QString("View %1   ·   %2").arg(i+1).arg(coordinates(
            trialField(next->first,next->latitude,i*next->step,i*next->interval)));
    const auto answer = QMessageBox::question(this,"Verify on other fields",
        fields.join('\n')+QString("\n\nUse %1° turns %2 and start a new measurement? Check the entire route "
            "including travel to view 1. You control the mount.").arg(std::abs(next->step)).arg(next->step > 0 ? "west" : "east"),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel);
    updateStep();
    if (answer != QMessageBox::Yes || stale_ || !last_)
    {
        if (continuous_) refresh_->start(0);
        return;
    }
    previousError_ = last_->total;
    plan_ = *next;
    reset();
}

void PolarAlignmentDialog::reset()
{
    pauseFeedback();
    initial_.reset();
    altitudeSign_ = azimuthSign_ = 0;
    restart_ = false;
    samples_.clear();
    history_->clear();
    feedback_->clear();
    details_->clear();
    error_.clear();
    stale_ = false;
    confirm_->setChecked(false);
    updateStep();
    adjustSize();
}

void PolarAlignmentDialog::updateStep()
{
    if (initial_)
    {
        const auto secondsOld = duration_cast<seconds>(input_.steady()-samples_.back().steady).count();
        age_->setText(QString("Last accepted solve   %1   ·   %2 s ago").arg(stamp(samples_.back())).arg(secondsOld));
        if (secondsOld > 120) stale_ = true;
        if (stale_)
        {
            feedback_->hide();
            projection_->hide();
            if (busy_) step_->setText("Waiting for a reliable measurement. Do not adjust.");
        }
    }
    age_->setVisible(initial_.has_value());
    if (busy_) return;
    const auto now = input_.utc();
    const auto count = samples_.size();
    const bool adjusting = count >= plan_.views();
    const auto target = nextPolarField(plan_,samples_,now);
    QString reason = exposureUnknown_ ? "Exposure restoration unconfirmed. Stop and restart Preview." : input_.unavailable();
    if (reason.isEmpty()) reason = checkPolarTarget(plan_,samples_,now);
    if (count)
    {
        const auto& shot = samples_.back();
        const auto elapsed = input_.steady() - shot.steady;
        if (adjusting && elapsed > 120s)
        {
            last_.reset();
            settled_ = 0;
        }
        if (abs((now-shot.utc)-elapsed) > 500ms || now-samples_.front().utc > 30min)
            reason = "Timing changed or the run exceeded 30 minutes. Start over.";
        if (adjusting && !reason.isEmpty())
        {
            pauseFeedback();
            restart_ = true;
        }
    }
    const QString utc = QDateTime::fromMSecsSinceEpoch(duration_cast<milliseconds>(now.time_since_epoch()).count(),
        QTimeZone::UTC).toString("yyyy-MM-dd HH:mm:ss 'UTC'");
    target_->setText(QString("%1   ·   %2   ·   %3").arg(utc, adjusting ? "Tracking estimate" : "Planned", coordinates(target)));
    if (!count)
        step_->setText(QString("View 1 of %1   ·   Manually point the telescope at the planned azimuth and altitude. "
            "Focus, wait for the mount to settle, tick the box and click Solve view 1.").arg(plan_.views()));
    else if (!adjusting)
        step_->setText(QString("View %1 of %6   ·   %5Turn the RA axis %2° %3 from view %4. Keep declination, "
            "camera and pier side fixed. If already there, retry without another turn.")
            .arg(count+1).arg(std::abs(plan_.step)).arg(plan_.step > 0 ? "west" : "east").arg(count)
            .arg(input_.pointing && error_.isEmpty() ? "For an automatic solve, click Watch my RA turn before moving. " : "")
            .arg(plan_.views()));
    else
        step_->setText(restart_ ? "Stop adjusting. Repeat all views after checking the setup."
            : stale_ ? "Stale estimate · Waiting for a reliable measurement. Do not adjust."
            : "Keep tracking. Adjust one base knob at a time. Wait for each new solve and repeat all views to verify.");
    solve_->setText(adjusting ? (continuous_ ? "Pause feedback" : "Resume feedback") : QString("Solve view %1").arg(count+1));
    reset_->setText(adjusting && !stale_ ? "Repeat to verify" : "Start over");
    reset_->setEnabled(count != 0);
    different_->setVisible(!adjustmentOnly_ && adjusting && !stale_);
    different_->setEnabled(!busy_);
    confirm_->setVisible(!adjusting);
    solve_->setEnabled(reason.isEmpty() && (adjusting ? !restart_ : confirm_->isChecked()));
    watch_->setVisible(input_.pointing && count && !adjusting && error_.isEmpty());
    watch_->setEnabled(reason.isEmpty());
    if (!reason.isEmpty())
    {
        if (!adjusting) step_->setText(QString("View %1 of %2   ·   Wait before moving").arg(count+1).arg(plan_.views()));
        if (confirm_->isChecked())
        {
            const QSignalBlocker block(confirm_);
            confirm_->setChecked(false);
        }
    }
    confirm_->setEnabled(reason.isEmpty());
    status_->setText(reason.isEmpty() ? error_ : reason);
    feedback_->setEnabled(!stale_);
    for (auto* item : {history_,details_,status_}) item->setVisible(!item->text().isEmpty());
    feedback_->setVisible(!stale_ && !feedback_->text().isEmpty());
}

void PolarAlignmentDialog::watchTurn()
{
    updateStep();
    if (busy_ || !watch_->isEnabled() || watch_->isHidden()) return;
    busy_ = true;
    QDialog monitor(this);
    monitor.setWindowTitle("Watch my RA turn");
    monitor.setMinimumWidth(495);
    auto* layout = new QVBoxLayout(&monitor);
    auto* title = new QLabel(QString("%1   ·   View %2 of %3   ·   Sidereal tracking")
        .arg(input_.mountName).arg(samples_.size()+1).arg(plan_.views()));
    title->setTextFormat(Qt::PlainText);
    layout->addWidget(title);
    auto* instructions = new QLabel("You control the mount. Check the entire route, limits and cables. "
        "Keep the mount controller in reach. Cancelling here only stops the automatic solve.");
    instructions->setWordWrap(true);
    layout->addWidget(instructions);
    auto* state = new QLabel("Wait while the starting position is checked.");
    state->setObjectName("turnStatus");
    state->setWordWrap(true);
    layout->addWidget(state);
    auto* cancel = new QPushButton("Cancel automatic solve");
    cancel->setDefault(true);
    layout->addWidget(cancel);
    connect(cancel,&QPushButton::clicked,&monitor,&QDialog::reject);
    std::future<MountPointing> read;
    std::optional<PolarTurn> turn;
    auto sent = input_.steady();
    QTimer poll;
    connect(&poll,&QTimer::timeout,&monitor,[&] {
        const auto now = input_.steady();
        const auto utc = input_.utc();
        const auto& shot = samples_.back();
        auto stop = [&](QString message) {
            error_ = message + " Automatic solve cancelled. Check the mount at its controller.";
            monitor.reject();
        };
        if (const auto issue = input_.watchProblem(); !issue.isEmpty()) return stop(issue);
        if (now-sent > 3s || abs((utc-shot.utc)-(now-shot.steady)) > 500ms ||
            utc-samples_.front().utc > 30min) return stop("Position timed out or clock changed.");
        if (!read.valid())
        {
            sent = now;
            read = input_.pointing();
            return;
        }
        if (read.wait_for(0s) != std::future_status::ready) return;
        MountPointing p{};
        try { p = read.get(); }
        catch (const std::exception& e) { return stop(QString::fromUtf8(e.what())); }
        if (auto issue = pointingProblem(p,plan_.latitude,plan_.longitude,utc); !issue.isEmpty()) return stop(issue);
        const SkyDirection field{p.azimuth,p.altitude};
        if (!turn)
        {
            if (p.slewing || p.pier == PierSide::Unknown) return stop("Start stationary with a known pier side.");
            const auto previous = measurePolar(plan_,samples_).field;
            const auto expected = trialField(previous,plan_.latitude,0,duration_cast<seconds>(utc-shot.utc));
            if (std::abs(std::remainder(expected.azimuth-p.azimuth,360.)) > 1 || std::abs(expected.altitude-p.altitude) > 1)
                return stop("Mount and last solve disagree. If already at the next view, solve manually.");
            if (auto issue = checkPolarArc(plan_,expected,plan_.step,utc,kPolarTurnLimit); !issue.isEmpty()) return stop(issue);
            turn.emplace(p,plan_.step,now);
        }
        if (auto issue = checkPolarArc(plan_,field,0,utc,0s); !issue.isEmpty()) return stop(issue);
        if (auto issue = turn->observe(p,now); !issue.isEmpty()) return stop(issue);
        if (turn->progress() >= std::abs(plan_.step)-0.5)
            state->setText("At the planned angle. Stop the turn at the controller. A solve starts after three settled seconds.");
        else
            state->setText(QString("Use the controller for one %1° RA turn %2. Keep declination fixed. "
                "Measured %3° of %1°. Stop at the planned angle and wait for the automatic solve.")
                .arg(std::abs(plan_.step)).arg(plan_.step > 0 ? "west" : "east").arg(turn->progress(),0,'f',1));
        if (turn->settled()) monitor.accept();
    });
    poll.start(250);
    const auto accepted = monitor.exec() == QDialog::Accepted;
    poll.stop();
    busy_ = false;
    confirm_->setChecked(false);
    if (accepted && turn && turn->settled())
    {
        measure(true);
    }
    else
    {
        if (error_.isEmpty()) error_ = "Automatic solve cancelled. Check position before continuing manually.";
        updateStep();
    }
}

void PolarAlignmentDialog::measure(bool settledTurn)
{
    updateStep();
    if (busy_ || !(settledTurn ? watch_->isEnabled() : solve_->isEnabled())) return;
    if (initial_ && !continuous_) return;
    busy_ = true;
    const bool refresh = initial_.has_value();
    solve_->setEnabled(refresh);
    reset_->setEnabled(false);
    different_->setEnabled(false);
    nearby_->setEnabled(false);
    if (samples_.empty()) input_.discardCalibration();
    PolarCapture capture;
    capture.wantImage = samples_.size()+1 >= plan_.views();
    capture.unavailable = input_.unavailable;
    if (refresh) capture.progress = [this](const QString& progress) {
        status_->setText(continuous_ ? progress : "Pausing and restoring camera settings…");
        status_->show();
        return continuous_ && input_.unavailable().isEmpty();
    };
    const auto now = input_.utc();
    if (nearby_->isChecked()) capture.hint = polarHint(plan_, nextPolarField(plan_,samples_,now), now);
    input_.capture(capture);
    busy_ = false;
    nearby_->setEnabled(true);
    exposureUnknown_ = capture.restorationFailed;
    if (closing_ && !exposureUnknown_) return QDialog::reject();
    closing_ = false;
    if (refresh && !continuous_) capture.sample.reset();
    confirm_->setChecked(false);
    stale_ = true;
    details_->setText(capture.message);
    error_ = input_.unavailable();
    if (exposureUnknown_ || (refresh && !error_.isEmpty())) restart_ = true;
    if (!capture.sample && error_.isEmpty()) error_ = "No new measurement. Check the field and retry without turning again.";
    if (error_.isEmpty())
    {
        const auto& shot = *capture.sample;
        const auto age = input_.steady()-shot.steady;
        if (age < 0s || age > 120s || abs(input_.utc()-shot.utc-age) > 500ms
            || (!samples_.empty() && shot.steady <= samples_.back().steady))
            error_ = "Solve too old or clock changed. Take another exposure.";
        else
        {
            auto proposed = samples_;
            if (proposed.size() > plan_.views()) proposed.pop_back();
            proposed.push_back(shot);
            const auto report = measurePolar(plan_,proposed);
            error_ = report.problem;
            if (refresh && !error_.isEmpty()) restart_ = true;
            if (error_.isEmpty())
            {
                samples_ = std::move(proposed);
                stale_ = false;
                const auto row = QString("%1   ·   %2   ·   %3")
                    .arg(samples_.size() > plan_.views() ? "Refresh" : QString("View %1").arg(samples_.size()),
                        stamp(shot),coordinates(report.field));
                QStringList lines = history_->text().split('\n',Qt::SkipEmptyParts);
                if (lines.size() > int(plan_.views())) lines.removeLast();
                lines << row;
                history_->setText(lines.join('\n'));
                if (report.correction)
                {
                    showCorrection(*report.correction);
                    if (altitudeSign_*report.correction->raise < 0 || azimuthSign_*report.correction->east < 0)
                        projection_->hide();
                    else
                        projection_->setField(capture,*report.correction);
                    details_->clear();
                    continuous_ = true;
                    refresh_->start(2000);
                }
            }
        }
    }
    if (refresh && !error_.isEmpty())
    {
        if (!continuous_ && !restart_) error_ = "Feedback paused.";
        pauseFeedback();
    }
    updateStep();
    adjustSize();
    // adjustSize caps a window at two thirds of the available screen.
    // Reserve room for wrapped instructions above the projection as well.
    if (initial_) resize(width(),std::max(height(),layout()->totalHeightForWidth(width())));
}
