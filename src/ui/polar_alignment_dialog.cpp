#include "ui/polar_alignment_dialog.h"
#include "ui/polar_projection.h"
#include "ui/polar_visuals.h"
#include "ui/widgets/collapsible_section.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QVBoxLayout>

#include <cmath>
#include <numbers>

namespace {
using namespace std::chrono;

// The rough step is done here. The knobs can do the rest, also if the tripod
// moves a little when it is put down.
constexpr double kRoughGoalDegrees = 2;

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

// One axis of the correction: the history line and what to do now.
struct AxisAdvice
{
    QString history, advice;
    bool within = false;
};

// Require two independent solves on the new side before reversing guidance.
AxisAdvice axisAdvice(double initial, double current, std::optional<double> previous, double& side,
    double rms, QString positive, QString negative)
{
    const double band = std::max(1.,2*rms);
    const auto text = [&](double value) { return minutesText(value,rms); };
    AxisAdvice result{QString("Start %1").arg(text(initial))};
    if (previous) result.history += QString("   Change %1").arg(text(current-*previous));
    if (std::abs(current) <= band)
    {
        result.within = true;
        result.advice = "Within model tolerance";
        return result;
    }
    const bool reversed = side*current < 0;
    if (reversed && (!previous || *previous*current <= 0 || std::abs(*previous) <= band))
    {
        result.advice = "Possible overshoot. Wait for confirmation.";
        return result;
    }
    side = current;
    const auto instruction = (current > 0 ? positive : negative) + " " + text(std::abs(current)).mid(1);
    result.advice = reversed ? "Overshot. Reverse → "+instruction
        : previous && std::abs(current-*previous) <= band ? "No clear change yet · "+instruction
        : previous && current*(*previous) > 0 && std::abs(current) > std::abs(*previous)
            ? "Moving away. Check direction → "+instruction
        : instruction;
    return result;
}

QString stamp(const PolarSample& sample)
{
    return QDateTime::fromMSecsSinceEpoch(duration_cast<milliseconds>(sample.utc.time_since_epoch()).count(),
        QTimeZone::UTC).toString("HH:mm:ss 'UTC'");
}
} // namespace

PolarAlignmentDialog::PolarAlignmentDialog(PolarPlan plan, Input input, std::vector<PolarSample> samples,
    const PolarCapture& lastCapture, QWidget* parent)
    : QDialog(parent), plan_(std::move(plan)), input_(std::move(input)), samples_(std::move(samples)),
      runViews_(samples_.size()), run_(measurePolar(plan_,samples_)), rough_(run_.correction && run_.correction->rough())
{
    setWindowTitle(QString(plan_.simulated ? "Polar alignment · Simulation · %1" : "Polar alignment · %1").arg(rough_ ? "Turn the tripod" : "Adjust the knobs"));
    setMinimumWidth(760); // For the picture and what its lines mean.
    auto* layout = new QVBoxLayout(this);
    auto* place = layout;
    auto label = [&](const char* name, QString text = {}) {
        auto* line = new QLabel(text);
        line->setObjectName(name);
        line->setTextFormat(Qt::PlainText);
        line->setWordWrap(true);
        place->addWidget(line);
        return line;
    };
    banner_ = makePolarBanner("polarBanner");
    layout->addWidget(banner_);
    steps_ = new QLabel(rough_ ? polarStepsText({"Step 1 · Rough: turn the tripod","Step 2 · Fine: turn the knobs"},0)
        : polarProgressText(int(plan_.views()),int(plan_.views())+1));
    steps_->setObjectName("polarSteps");
    steps_->setTextFormat(Qt::RichText);
    layout->addWidget(steps_);
    label("polarIntro",rough_ ? QString("The mount is more than %1° off, which is often more than the knobs can correct. So there are two steps. "
          "Step 1, now: turn the whole tripod and set the altitude until less than %2° is left, and keep the tripod level. "
          "Step 2: measure again, and the knobs do the rest. %3").arg(kPolarRoughDegrees).arg(kRoughGoalDegrees)
          .arg(plan_.simulated ? "Simulation · The simulated knobs below turn the tripod as well."
              : "Tracking continues, so watch the cables and that nothing touches.")
        : plan_.simulated ? QString("Simulation · The simulated mount was measured, no real one. Turn the simulated knobs below as asked.")
        : QString("Measurement complete. No more slews. Sidereal tracking continues. Watch clearance. "
          "Return to the plan for a new approved measurement."));
    total_ = label("polarTotal");
    auto big = total_->font();
    big.setPointSizeF(big.pointSizeF()*2.2);
    big.setBold(true);
    total_->setFont(big);
    total_->setTextFormat(Qt::RichText);
    knobs_ = label("polarKnobs");
    auto medium = knobs_->font();
    medium.setPointSizeF(medium.pointSizeF()*1.45);
    medium.setBold(true);
    knobs_->setFont(medium);
    summary_ = label("polarDone");
    summary_->setText(rough_ && plan_.simulated ? "Step 1 is done. Press Measure again for step 2, the fine alignment with the knobs."
        : rough_ ? "Step 1 is done. Next: return the mount to pole home on the controller, then press Measure again for step 2, "
          "the fine alignment with the knobs."
        : plan_.simulated ? "Done · The simulated mount is within your goal. No real mount was measured."
        : "Done · The alignment is within your goal. Next: return the mount to pole home on the "
          "controller before a new run, and calibrate guiding again.");
    summary_->setStyleSheet(QString("color:%1;").arg(polarStageColour(PolarStage::Adjust).name()));
    summary_->hide();
    step_ = label("polarStep");
    auto bold = step_->font();
    bold.setBold(true);
    step_->setFont(bold);
    status_ = label("polarStatus");
    status_->setFont(bold);
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* technical = new CollapsibleSection("Details");
    technical->setObjectName("polarTechnical");
    place = technical->contentLayout();
    target_ = label("polarTarget");
    history_ = label("polarHistory");
    feedback_ = label("polarCorrection");
    age_ = label("polarAge");
    details_ = label("polarDetails");
    details_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    place = layout;
    if (input_.simulation) layout->addWidget(makeKnobs());
    projection_ = new PolarProjection(plan_,this);
    layout->addWidget(projection_);
    projection_->hide();
    layout->addWidget(technical);
    connect(technical,&CollapsibleSection::toggled,this,&PolarAlignmentDialog::fitContents,Qt::QueuedConnection);
    // What comes and goes while the knobs are turned keeps its place, so that nothing moves.
    const auto keepPlace = [](QLabel* item, int lines) {
        item->setMinimumHeight(item->fontMetrics().lineSpacing()*lines);
        item->setAlignment(Qt::AlignTop);
        auto policy = item->sizePolicy();
        policy.setRetainSizeWhenHidden(true);
        item->setSizePolicy(policy);
    };
    keepPlace(total_,1);
    keepPlace(knobs_,2);
    keepPlace(status_,2);
    keepPlace(history_,int(runViews_)+1);
    keepPlace(feedback_,6);
    keepPlace(details_,1);
    auto* goal = new QWidget;
    auto* goalRow = new QHBoxLayout(goal);
    goalRow->setContentsMargins(0,0,0,0);
    if (input_.camera) goalRow->addWidget(camera_ = new PolarCameraBox(*input_.camera),1);
    else goalRow->addStretch();
    tolerance_ = new QSpinBox;
    tolerance_->setRange(1,30);
    tolerance_->setValue(3);
    tolerance_->setPrefix("Goal ");
    tolerance_->setSuffix("′");
    tolerance_->setToolTip("Total error in arcminutes. Check three consecutive solves including the model allowance, "
        "then verify with a fresh run. The model cannot rule out flexure.");
    connect(tolerance_,&QSpinBox::valueChanged,this,[this] {
        settled_ = 0;
        if (last_) showCorrection(*last_);
    });
    auto* goalHelp = makeHelpIcon(tolerance_);
    for (QWidget* item : std::initializer_list<QWidget*>{tolerance_,goalHelp})
    {
        goalRow->addWidget(item);
        item->setVisible(!rough_);
    }
    layout->addWidget(goal);
    goal->setVisible(!rough_ || camera_);
    if (!plan_.simulated) label("polarCalibration","Calibrate guiding again after alignment.");
    auto* actions = new QHBoxLayout;
    solve_ = new QPushButton;
    solve_->setObjectName("measurePolar");
    again_ = new QPushButton("Measure again");
    again_->setObjectName("measureAgain");
    again_->setToolTip(plan_.simulated ? "Close this window and open a new run with the same plan. Bring the simulator to pole home there."
        : "Close this window and open a new supervised live run with the same plan. "
          "Return the mount to pole home on the controller first.");
    auto* close = new QPushButton("Back to plan");
    for (auto* button : {solve_,again_,close})
    {
        button->setAutoDefault(false);
        button->setMinimumHeight(34);
        actions->addWidget(button);
    }
    layout->addLayout(actions);
    refresh_ = new QTimer(this);
    refresh_->setObjectName("polarRefresh");
    refresh_->setSingleShot(true);
    connect(refresh_,&QTimer::timeout,this,[this] { if (continuous_) refresh(); });
    connect(close, &QPushButton::clicked, this, &PolarAlignmentDialog::reject);
    connect(again_, &QPushButton::clicked, this, [this] {
        measureAgain_ = true;
        reject();
    });
    connect(solve_, &QPushButton::clicked, this, [this] {
        if (continuous_) pauseFeedback();
        else if (!busy_ && !restart_)
        {
            continuous_ = true;
            refresh_->start(0);
        }
        updateStep();
    });
    installControlHelp(this);
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &PolarAlignmentDialog::updateStep);
    timer->start(1000);
    if (!run_.correction)
    {
        updateStep();
        return;
    }
    QStringList lines;
    for (size_t i = 0; i < samples_.size(); ++i)
        lines << QString("View %1   ·   %2").arg(i+1).arg(stamp(samples_[i]));
    history_->setText(lines.join('\n'));
    showCorrection(*run_.correction);
    if (!rough_) projection_->setField(lastCapture,*run_.correction,true);
    continuous_ = true;
    updateStep();
    fitContents();
    if (continuous_) refresh_->start(2000);
}

// The knobs of a real base have no scale. These turn by a known amount, so that an
// error can be set right without trying.
QWidget* PolarAlignmentDialog::makeKnobs()
{
    auto* box = new QGroupBox("Simulated knobs");
    box->setObjectName("simulatedKnobs");
    auto* grid = new QGridLayout(box);
    const auto knob = [&](int row, const QString& name, const char* id, const QString& less, const QString& more, bool altitude) {
        grid->addWidget(new QLabel(name),row,0);
        int column = 1;
        for (const int minutes : {-60,-10,-1,1,10,60})
        {
            const int size = std::abs(minutes);
            auto* button = new QPushButton((minutes < 0 ? less : more)+(size == 60 ? QString(" 1°") : QString(" %1′").arg(size)));
            button->setObjectName(QString("%1%2").arg(id).arg(minutes));
            button->setAutoDefault(false);
            button->setAutoRepeat(true);
            button->setAutoRepeatInterval(150);
            connect(button,&QPushButton::clicked,this,[this,altitude,minutes] {
                knobTurned_ = steady_clock::now();
                input_.simulation->turnKnobs(altitude ? minutes : 0,altitude ? 0 : minutes);
            });
            grid->addWidget(button,row,column++);
        }
    };
    knob(0,"Altitude","knobAltitude","Lower","Raise",true);
    knob(1,"Azimuth","knobAzimuth","West","East",false);
    auto* hidden = new QCheckBox("Hide the stars,\nas clouds would");
    hidden->setObjectName("simulatedClouds");
    connect(hidden,&QCheckBox::toggled,this,[this](bool on) { input_.simulation->hideStars(on); });
    grid->addWidget(hidden,0,7,2,1);
    return box;
}

void PolarAlignmentDialog::reject()
{
    pauseFeedback();
    if (busy_) closing_ = true;
    else done(measureAgain_ ? kMeasureAgain : int(QDialog::Rejected));
}

void PolarAlignmentDialog::pauseFeedback()
{
    continuous_ = false;
    refresh_->stop();
    settled_ = 0;
    last_.reset();
    if (initial_) stale_ = true;
    projection_->hideDirections();
    feedback_->hide();
    if (busy_ && initial_) solve_->setEnabled(false);
}

// Tenths of a degree: that is what two views and one image angle can tell. Close to
// the pole the step ends, because the mount leaves for pole home then.
void PolarAlignmentDialog::showRough(PolarCorrection error)
{
    const auto degrees = [](double arcmin) { return QString("%1°").arg(arcmin/60,0,'f',1); };
    const double change = last_ ? error.total-last_->total : 0;
    last_ = error;
    roughDone_ = error.total <= 60*kRoughGoalDegrees;
    if (roughDone_) continuous_ = false;
    total_->setText(QString("Polar error %1<span style='font-size:small; font-weight:normal'>%2</span>").arg(degrees(error.total),
        change < -2*error.modelRms ? "  ↓ improving" : change > 2*error.modelRms ? "  ↑ getting worse" : ""));
    auto advice = polarAdvice(error);
    if (!advice.isEmpty()) advice[0] = advice[0].toUpper();
    knobs_->setText(roughDone_ ? "Close enough for the knobs" : advice);
    feedback_->setText(QString("Initial %1   ·   Improvement %2   ·   Typical uncertainty %3 for 1′ of scatter in the image angles · Systematic errors unknown")
        .arg(degrees(initial_->total),degrees(initial_->total-error.total),degrees(std::max(6.,error.modelRms))));
}

void PolarAlignmentDialog::showCorrection(PolarCorrection error)
{
    if (!initial_) initial_ = error;
    if (rough_) return showRough(error);
    const double rms = error.modelRms;
    const double band = std::max(1.,2*rms);
    const double azRms = rms/std::cos(plan_.latitude*std::numbers::pi/180);
    const auto previous = last_;
    const auto up = axisAdvice(initial_->raise,error.raise,previous ? std::optional(previous->raise) : std::nullopt,
        altitudeSign_,rms,"Raise","Lower");
    const auto east = axisAdvice(initial_->east,error.east,previous ? std::optional(previous->east) : std::nullopt,
        azimuthSign_,azRms,"Turn east","Turn west");
    last_ = error;
    const auto total = [&](double value) {
        return value <= band ? QString("Within model tolerance") : minutesText(value,rms).mid(1);
    };
    if (error.total + band <= tolerance_->value()) ++settled_;
    else settled_ = 0;
    QString feedback = QString("Estimated polar error   %1   ·   Initial %2   ·   Improvement %3\n"
        "Altitude (+ up)      %4   ·   %5\nAzimuth (+ east)   %6   ·   %7\n"
        "Model RMS %8′ for 1″ centre scatter · Systematic errors unknown\nGeometric pole · %9")
        .arg(total(error.total),total(initial_->total),minutesText(initial_->total-error.total,rms),
            up.history,up.advice,east.history,east.advice)
        .arg(rms,0,'f',1)
        .arg(plan_.air.pressureHpa == 0 ? "Refraction off"
            : QString("%1 hPa, %2 °C").arg(plan_.air.pressureHpa).arg(plan_.air.temperatureC));
    if (settled_ >= 3) feedback += "\nThree solves within goal. To verify, return to the plan and measure again.";
    feedback_->setText(feedback);
    // The large summary: total, trend against the previous solve, goal.
    QString trend;
    if (previous)
    {
        const double change = error.total-previous->total;
        trend = change < -band ? "  ↓ improving" : change > band ? "  ↑ getting worse" : "  → no clear change";
    }
    const bool goal = settled_ > 0;
    total_->setText(QString("Polar error %1<span style='font-size:small; font-weight:normal'>%2</span>%3")
        .arg(total(error.total).toHtmlEscaped(),trend.toHtmlEscaped(),
            goal ? QString("&nbsp;&nbsp;<span style='color:%1'>✓ Within goal</span>")
                .arg(polarStageColour(PolarStage::Adjust).name()) : QString{}));
    knobs_->setText(up.within && east.within ? "Both axes within model tolerance"
        : QString("%1\n%2").arg(up.within ? "Altitude ✓" : up.advice,east.within ? "Azimuth ✓" : east.advice));
}

void PolarAlignmentDialog::updateStep()
{
    if (!initial_)
    {
        showPolarStage(banner_,PolarStage::Attention,"Needs your attention: no correction from this run");
        step_->setText("Return to the plan and measure again.");
        solve_->setEnabled(false);
        solve_->setText("Resume feedback");
        summary_->hide();
        for (auto* item : {total_,knobs_,feedback_,history_,age_,target_,details_,status_}) item->hide();
        return;
    }
    if (roughDone_)
    {
        showPolarStage(banner_,PolarStage::Adjust,"✓ Step 1 done · Measure again for step 2");
        summary_->show();
        for (QWidget* item : std::initializer_list<QWidget*>{solve_,step_,status_,target_,age_,details_}) item->hide();
        for (auto* item : {total_,knobs_,feedback_}) item->show();
        if (camera_) camera_->hide(); // No more images.
        return;
    }
    const auto secondsOld = duration_cast<seconds>(input_.steady()-samples_.back().steady).count();
    age_->setText(QString("Last accepted solve   %1   ·   %2 s ago").arg(stamp(samples_.back())).arg(secondsOld));
    if (secondsOld > 120) stale_ = true;
    if (stale_)
    {
        feedback_->hide();
        projection_->hideDirections();
        if (busy_ && !rough_) step_->setText("Waiting for a reliable measurement. Do not adjust.");
    }
    for (auto* item : {total_,knobs_}) item->setVisible(!stale_);
    summary_->setVisible(settled_ >= 3 && !stale_ && !restart_);
    if (busy_) return;
    const auto now = input_.utc();
    QString reason = exposureUnknown_ ? "Exposure restoration unconfirmed. Stop and restart Preview." : input_.unavailable();
    // While the tripod turns, the next image itself tells whether the camera sees stars.
    if (reason.isEmpty() && !rough_) reason = checkPolarTarget(plan_,samples_,now);
    const auto& shot = samples_.back();
    const auto elapsed = input_.steady() - shot.steady;
    if (elapsed > 120s)
    {
        last_.reset();
        settled_ = 0;
    }
    if (abs((now-shot.utc)-elapsed) > 500ms || now-samples_.front().utc > 30min)
        reason = "Timing changed or the run exceeded 30 minutes. Return to the plan and start again.";
    if (!reason.isEmpty())
    {
        pauseFeedback();
        restart_ = true;
    }
    const QString utc = QDateTime::fromMSecsSinceEpoch(duration_cast<milliseconds>(now.time_since_epoch()).count(),
        QTimeZone::UTC).toString("yyyy-MM-dd HH:mm:ss 'UTC'");
    target_->setText(rough_ ? utc : QString("%1   ·   Tracking estimate   ·   %2").arg(utc,coordinates(nextPolarField(plan_,samples_,now))));
    step_->setText(restart_ ? "Stop adjusting. Return to the plan and measure again after checking the setup."
        : rough_ ? "Turn a part of the way, let go for a few seconds and wait for the new numbers. Each solved image updates them."
        : stale_ ? "Stale estimate · Waiting for a reliable measurement. Do not adjust."
        : "Keep tracking. Turn one base knob at a time and wait for each new solve.");
    solve_->setText(continuous_ ? "Pause feedback" : "Resume feedback");
    solve_->setEnabled(reason.isEmpty() && !restart_);
    status_->setText(reason.isEmpty() ? error_ : reason);
    if (restart_ || !reason.isEmpty())
        showPolarStage(banner_,PolarStage::Attention,"Needs your attention · Stop adjusting");
    else if (!continuous_)
        showPolarStage(banner_,PolarStage::Waiting,"Feedback paused · Do not adjust");
    else if (stale_)
        showPolarStage(banner_,PolarStage::Measuring,"Measuring · Wait for a fresh solve");
    else if (rough_)
        showPolarStage(banner_,PolarStage::Adjust,"Step 1 of 2 · Turn the whole tripod");
    else if (settled_ >= 3)
        showPolarStage(banner_,PolarStage::Adjust,"✓ Within goal · Three solves in a row");
    else
        showPolarStage(banner_,PolarStage::Adjust,settled_ ? "✓ Within goal · Waiting to confirm" : "Adjust your knobs");
    feedback_->setEnabled(!stale_);
    for (auto* item : {history_,details_,status_}) item->setVisible(!item->text().isEmpty());
    feedback_->setVisible(!stale_ && !feedback_->text().isEmpty());
}

void PolarAlignmentDialog::refresh()
{
    updateStep();
    if (busy_ || !continuous_ || !solve_->isEnabled()) return;
    if (camera_ && !camera_->settled())
    {
        refresh_->start(100);
        return;
    }
    busy_ = true;
    showPolarStage(banner_,PolarStage::Imaging,"Taking a fresh image · Keep adjusting");
    PolarCapture capture;
    capture.simulated = plan_.simulated;
    capture.wantImage = true;
    capture.unavailable = input_.unavailable;
    capture.progress = [this](const QString& progress) {
        status_->setText(continuous_ ? progress : "Pausing and restoring camera settings…");
        status_->show();
        if (continuous_)
            showPolarStage(banner_,progress.contains("solving") ? PolarStage::Solving : PolarStage::Imaging,
                progress.contains("solving") ? "Plate solving · Keep adjusting" : "Taking a fresh image · Keep adjusting");
        return continuous_ && input_.unavailable().isEmpty();
    };
    // The mount tracks, so the camera still looks at the last solved place, moved by
    // what the base was turned since.
    capture.hint = StarPosition{samples_.back().solution.raDeg,samples_.back().solution.decDeg};
    if (!rough_) capture.searchDeg = 8;
    const auto began = steady_clock::now();
    if (camera_) camera_->setSolving(true);
    input_.capture(capture);
    if (camera_) camera_->setSolving(false);
    busy_ = false;
    exposureUnknown_ = capture.restorationFailed;
    if (closing_ && !exposureUnknown_) return done(measureAgain_ ? kMeasureAgain : int(QDialog::Rejected));
    closing_ = false;
    if (!continuous_) capture.sample.reset();
    if (!rough_) stale_ = true;
    details_->setText(capture.message);
    error_ = input_.unavailable();
    if (exposureUnknown_ || !error_.isEmpty()) restart_ = true;
    // The stars of a new place take a moment to draw, and one can turn the simulated knobs
    // much faster than real ones. That is no failed solve. And while a whole tripod is
    // turned, some images have no sharp stars.
    if (!capture.sample && continuous_ && !restart_ && error_.isEmpty() && (rough_ || knobTurned_ > began-2s))
    {
        if (rough_) error_ = "No stars matched in the last image. Hold the tripod still. The next image follows by itself.";
        refresh_->start(1000);
        return updateStep();
    }
    if (!capture.sample && error_.isEmpty()) error_ = "No new measurement. Check the stars, then resume feedback.";
    if (error_.isEmpty())
    {
        const auto& shot = *capture.sample;
        const auto age = input_.steady()-shot.steady;
        if (age < 0s || age > 120s || abs(input_.utc()-shot.utc-age) > 500ms || shot.steady <= samples_.back().steady)
            error_ = "Solve too old or clock changed. Take another exposure.";
        else
        {
            std::vector proposed(samples_.begin(),samples_.begin()+runViews_);
            proposed.push_back(shot);
            const auto report = rough_ ? followPolar(plan_,std::span(proposed).first(runViews_),shot) : measurePolar(plan_,proposed);
            error_ = report.problem;
            if (!error_.isEmpty()) restart_ = true;
            else
            {
                samples_ = std::move(proposed);
                stale_ = false;
                QStringList lines = history_->text().split('\n',Qt::SkipEmptyParts);
                if (lines.size() > int(runViews_)) lines.removeLast();
                lines << QString("Refresh   ·   %1   ·   %2").arg(stamp(shot),coordinates(report.field));
                history_->setText(lines.join('\n'));
                showCorrection(*report.correction);
                if (!rough_)
                    projection_->setField(capture,*report.correction,
                        altitudeSign_*report.correction->raise >= 0 && azimuthSign_*report.correction->east >= 0);
                details_->clear();
                refresh_->start(2000);
            }
        }
    }
    if (!error_.isEmpty())
    {
        if (!continuous_ && !restart_) error_ = "Feedback paused.";
        pauseFeedback();
    }
    updateStep();
    fitContents();
}

void PolarAlignmentDialog::fitContents()
{
    // Only a window that is too small grows. The observer's own size stays, and so does the picture.
    const int needed = layout()->totalMinimumHeightForWidth(width());
    if (height() < needed) resize(width(),needed);
}
