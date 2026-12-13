#include "ui/polar_alignment_dialog.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include <cmath>

namespace {
using namespace std::chrono;

QString coordinates(SkyDirection v)
{
    return QString("Az %1°   Alt %2°").arg(v.azimuth,0,'f',1).arg(v.altitude,0,'f',1);
}

QString correctionText(PolarCorrection error)
{
    auto instruction = [](double amount, QString positive, QString negative) {
        const int minutes = qRound(std::abs(amount));
        return minutes ? QString("%1 %2′").arg(amount > 0 ? positive : negative).arg(minutes)
                       : QString("Under 0.5′");
    };
    return QString("Estimated polar error   %1\nAltitude    %2\nAzimuth   %3")
        .arg(error.total < 0.5 ? "Under 0.5′" : QString::number(qRound(error.total))+"′")
        .arg(instruction(error.raise, "Raise the polar axis", "Lower the polar axis"),
            instruction(error.east, "Turn the base east", "Turn the base west"));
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
    label("You control the mount. Use an equatorial mount with sidereal tracking. Check the site, clock, "
        "limits and cables. Avoid the Sun and meridian flips. No slew or Sync is sent.");
    step_ = label();
    auto font = step_->font();
    font.setBold(true);
    step_->setFont(font);
    step_->setObjectName("polarStep");
    target_ = label();
    history_ = label();
    history_->setObjectName("polarHistory");
    feedback_ = label();
    feedback_->setFont(font);
    feedback_->setObjectName("polarCorrection");
    details_ = label();
    details_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    details_->setObjectName("polarDetails");
    status_ = label();
    status_->setObjectName("polarStatus");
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
    connect(solve_, &QPushButton::clicked, this, &PolarAlignmentDialog::measure);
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
        const auto& last = samples_.back();
        const auto elapsed = input_.steady() - last.steady;
        if (abs((now-last.utc)-elapsed) > 500ms || now-samples_.front().utc > 30min)
            reason = "Timing changed or the run exceeded 30 minutes. Start over.";
        if (adjusting && (elapsed > 120s || !reason.isEmpty())) stale_ = true;
    }
    const QString utc = QDateTime::fromMSecsSinceEpoch(duration_cast<milliseconds>(now.time_since_epoch()).count(),
        QTimeZone::UTC).toString("yyyy-MM-dd HH:mm:ss 'UTC'");
    target_->setText(QString("%1   ·   %2   ·   %3").arg(utc, adjusting ? "Tracking estimate" : "Predicted", coordinates(target)));
    if (!reason.isEmpty() && !adjusting)
        step_->setText("Measurement unavailable. Check the message below before moving.");
    else if (!count)
        step_->setText("View 1 of 3   ·   Point the camera at the planned star field and focus.");
    else if (!adjusting)
        step_->setText(QString("View %1 of 3   ·   Turn the RA axis %2° %3 from view %4. Keep declination, "
            "camera and pier side fixed. If already there, retry without another turn.")
            .arg(count+1).arg(std::abs(plan_.step)).arg(plan_.step > 0 ? "west" : "east").arg(count));
    else
        step_->setText(stale_ ? "Stale estimate   ·   Do not adjust from this result. Refresh or repeat the three views."
            : "Adjust only the base altitude and azimuth. Keep tracking. Refresh after each change, then repeat all three views to verify.");
    solve_->setText(adjusting ? "Refresh estimate" : QString("Solve view %1").arg(count+1));
    reset_->setText(adjusting && !stale_ ? "Repeat to verify" : "Start over");
    reset_->setEnabled(count != 0);
    solve_->setEnabled(reason.isEmpty() && confirm_->isChecked());
    status_->setText(!reason.isEmpty() ? reason : error_);
    feedback_->setEnabled(!stale_);
    for (auto* item : {history_,feedback_,details_,status_}) item->setVisible(!item->text().isEmpty());
}

void PolarAlignmentDialog::measure()
{
    updateStep();
    if (!solve_->isEnabled() || busy_) return;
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
                    QString feedback = correctionText(*report.correction);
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
