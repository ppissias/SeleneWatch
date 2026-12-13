#include "ui/polar_alignment_dialog.h"
#include "ui/polar_rehearsal_dialog.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include <cmath>
#include <numbers>

namespace {
using namespace std::chrono;

QString coordinates(SkyDirection v)
{
    return QString("Az %1°   Alt %2°").arg(v.azimuth,0,'f',1).arg(v.altitude,0,'f',1);
}

QString correctionText(PolarCorrection error, const PolarPlan& plan)
{
    auto instruction = [](double amount, double rms, QString positive, QString negative) {
        if (std::abs(amount) < std::max(1.,2*rms)) return QString("Within model tolerance");
        const int unit = std::max(1,int(std::ceil(rms)));
        return (amount > 0 ? positive : negative) + QString::number(unit*qRound(std::abs(amount)/unit))+"′";
    };
    const double azRms = error.modelRms/std::cos(plan.latitude*std::numbers::pi/180);
    return QString("Estimated polar error   %1\nAltitude    %2\nAzimuth   %3\n"
        "Model RMS %4′ for 1″ centre scatter · Systematic errors unknown\nGeometric pole · %5")
        .arg(instruction(error.total,error.modelRms,{},{}),
            instruction(error.raise,error.modelRms,"Raise the polar axis ","Lower the polar axis "),
            instruction(error.east,azRms,"Turn the base east ","Turn the base west "))
        .arg(error.modelRms,0,'f',1)
        .arg(plan.air.pressureHpa == 0 ? "Refraction off"
            : QString("%1 hPa, %2 °C").arg(plan.air.pressureHpa).arg(plan.air.temperatureC));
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
        "Avoid the Sun and meridian flips. No slew or Sync is sent.");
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
    auto* close = new QPushButton("Back to plan");
    for (auto* button : {solve_,reset_,close})
    {
        button->setAutoDefault(false);
        actions->addWidget(button);
    }
    layout->addLayout(actions);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(solve_, &QPushButton::clicked, this, [this] { measure(false); });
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

void PolarAlignmentDialog::reset()
{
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
    if (busy_) return;
    const auto now = input_.utc();
    const auto count = samples_.size();
    const bool adjusting = count >= 3;
    const auto target = nextPolarField(plan_,samples_,now);
    QString reason = input_.unavailable();
    if (reason.isEmpty()) reason = checkPolarTarget(plan_,samples_,now);
    if (count)
    {
        const auto& shot = samples_.back();
        const auto elapsed = input_.steady() - shot.steady;
        if (abs((now-shot.utc)-elapsed) > 500ms || now-samples_.front().utc > 30min)
            reason = "Timing changed or the run exceeded 30 minutes. Start over.";
        if (adjusting && (elapsed > 120s || !reason.isEmpty())) stale_ = true;
    }
    const QString utc = QDateTime::fromMSecsSinceEpoch(duration_cast<milliseconds>(now.time_since_epoch()).count(),
        QTimeZone::UTC).toString("yyyy-MM-dd HH:mm:ss 'UTC'");
    target_->setText(QString("%1   ·   %2   ·   %3").arg(utc, adjusting ? "Tracking estimate" : "Planned", coordinates(target)));
    if (!count)
        step_->setText("View 1 of 3   ·   Manually point the telescope at the planned azimuth and altitude. "
            "Focus, wait for the mount to settle, tick the box and click Solve view 1.");
    else if (!adjusting)
        step_->setText(QString("View %1 of 3   ·   %5Turn the RA axis %2° %3 from view %4. Keep declination, "
            "camera and pier side fixed. If already there, retry without another turn.")
            .arg(count+1).arg(std::abs(plan_.step)).arg(plan_.step > 0 ? "west" : "east").arg(count)
            .arg(input_.pointing && error_.isEmpty() ? "For an automatic solve, click Watch my RA turn before moving. " : ""));
    else
        step_->setText(stale_ ? "Stale estimate   ·   Do not adjust from this result. Refresh or repeat the three views."
            : "Adjust only the base altitude and azimuth. Keep tracking. Refresh after each change, then repeat all three views to verify.");
    solve_->setText(adjusting ? "Refresh estimate" : QString("Solve view %1").arg(count+1));
    reset_->setText(adjusting && !stale_ ? "Repeat to verify" : "Start over");
    reset_->setEnabled(count != 0);
    solve_->setEnabled(reason.isEmpty() && confirm_->isChecked());
    watch_->setVisible(input_.pointing && count && !adjusting && error_.isEmpty());
    watch_->setEnabled(reason.isEmpty());
    if (!reason.isEmpty())
    {
        if (!adjusting) step_->setText(QString("View %1 of 3   ·   Wait before moving").arg(count+1));
        if (confirm_->isChecked())
        {
            const QSignalBlocker block(confirm_);
            confirm_->setChecked(false);
        }
    }
    confirm_->setEnabled(reason.isEmpty());
    status_->setText(reason.isEmpty() ? error_ : reason);
    feedback_->setEnabled(!stale_);
    for (auto* item : {history_,feedback_,details_,status_}) item->setVisible(!item->text().isEmpty());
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
    auto* title = new QLabel(QString("%1   ·   View %2 of 3   ·   Sidereal tracking").arg(input_.mountName).arg(samples_.size()+1));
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
            if (auto issue = checkPolarArc(plan_,expected,plan_.step,utc,3min); !issue.isEmpty()) return stop(issue);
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
    busy_ = true;
    solve_->setEnabled(false);
    if (samples_.empty()) input_.discardCalibration();
    PolarCapture capture;
    capture.unavailable = input_.unavailable;
    const auto now = input_.utc();
    if (nearby_->isChecked()) capture.hint = polarHint(plan_, nextPolarField(plan_,samples_,now), now);
    input_.capture(capture);
    busy_ = false;
    confirm_->setChecked(false);
    stale_ = true;
    details_->setText(capture.message);
    error_ = input_.unavailable();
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
            if (proposed.size() == 4) proposed.pop_back();
            proposed.push_back(shot);
            const auto report = measurePolar(plan_,proposed);
            error_ = report.problem;
            if (error_.isEmpty())
            {
                samples_ = std::move(proposed);
                stale_ = false;
                const auto row = QString("%1   ·   %2   ·   %3")
                    .arg(samples_.size() == 4 ? "Refresh" : QString("View %1").arg(samples_.size()),
                        stamp(shot),coordinates(report.field));
                QStringList lines = history_->text().split('\n',Qt::SkipEmptyParts);
                if (lines.size() == 4) lines.removeLast();
                lines << row;
                history_->setText(lines.join('\n'));
                if (report.correction)
                {
                    QString feedback = correctionText(*report.correction,plan_);
                    if (previousError_)
                        feedback += QString("\nPrevious estimate before repeat   %1′").arg(qRound(*previousError_));
                    feedback_->setText(feedback);
                }
            }
        }
    }
    updateStep();
    adjustSize();
}
