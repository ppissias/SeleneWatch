#include "ui/plate_solve_dialog.h"
#include "settings/plate_solve_settings.h"
#include "display/preview_image.h"

#include <QtCore/QDateTime>
#include <QtCore/QEventLoop>
#include <QtCore/QTimeZone>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>

#include <cmath>

PlateSolveDialog::PlateSolveDialog(Input input, const PlateSolveSettings& settings, QWidget* parent)
    : QDialog(parent), input_(std::move(input))
{
    setWindowTitle("Test plate solving");
    setMinimumWidth(520);
    auto* layout = new QVBoxLayout(this);
    options_.solver = settings.useWatney ? StarSolver::Watney : StarSolver::Astap;
    options_.executable = settings.useWatney ? settings.watney : settings.astap;
    if (settings.fallback) options_.fallbackExecutable = settings.useWatney ? settings.astap : settings.watney;
    options_.timeoutMs = settings.timeoutSeconds * 1000;
    QString plan = settings.useWatney ? "Watney" : "ASTAP";
    if (settings.fallback) plan += settings.useWatney ? " → ASTAP" : " → Watney";
    auto* heading = new QLabel(plan + QString(" · %1 s per solver · No mount commands or uploads.").arg(settings.timeoutSeconds));
    heading->setWordWrap(true);
    layout->addWidget(heading);
    auto* info = new QLabel(input_.description);
    info->setWordWrap(true);
    layout->addWidget(info);
    auto* form = new QFormLayout;
    layout->addLayout(form);
    height_ = new QDoubleSpinBox;
    height_->setDecimals(4);
    height_->setRange(0, 179);
    height_->setSuffix("°");
    height_->setSpecialValueText("Unknown — blind search");
    height_->setValue(input_.heightDeg);
    height_->setToolTip("Height of this frame in degrees. Check the focal length and binned pixel size in Site and instrument.");
    form->addRow("Field height", height_);
    full_ = new QCheckBox("Use full resolution in ASTAP");
    full_->setObjectName("testFullResolution");
    full_->setToolTip("Prevent ASTAP from grouping pixels. Try this for a small field.");
    auto updateFull = [this, enabled = settings.fullResolutionForNarrow] {
        full_->setChecked(enabled && height_->value() > 0 && height_->value() < 0.2);
    };
    updateFull();
    connect(height_, &QDoubleSpinBox::valueChanged, this, updateFull);
    if (!settings.useWatney || settings.fallback) form->addRow(full_);
    else { full_->setParent(this); full_->hide(); }
    auto* advanced = new QToolButton;
    advanced->setText("Advanced");
    advanced->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    advanced->setArrowType(Qt::RightArrow);
    advanced->setCheckable(true);
    form->addRow(advanced);
    auto* manual = new QWidget;
    auto* fields = new QFormLayout(manual);
    fields->setContentsMargins(0, 0, 0, 0);
    nearby_ = new QCheckBox("Search within 3° of a J2000 position");
    ra_ = new QDoubleSpinBox;
    dec_ = new QDoubleSpinBox;
    auto* position = new QHBoxLayout;
    for (auto* box : {ra_, dec_})
    {
        box->setDecimals(4);
        box->setSuffix("°");
        box->setEnabled(false);
        connect(nearby_, &QCheckBox::toggled, box, &QWidget::setEnabled);
        position->addWidget(box);
    }
    ra_->setRange(0, 359.9999);
    ra_->setPrefix("RA ");
    dec_->setRange(-90, 90);
    dec_->setPrefix("Dec ");
    fields->addRow(nearby_);
    fields->addRow("Centre in degrees", position);
    form->addRow(manual);
    manual->hide();
    connect(advanced, &QToolButton::toggled, this, [=, this](bool open) {
        advanced->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
        manual->setVisible(open);
        if (!open) nearby_->setChecked(false);
        adjustSize();
    });
    automatic_ = new QCheckBox("Find exposure automatically");
    automatic_->setObjectName("findStarExposure");
    automatic_->setEnabled(input_.exposure.maximum > 0);
    automatic_->setToolTip("For a live camera only. Tries up to six exposure changes, then restores the original exposure. Gain and crop stay fixed.");
    limit_ = new QDoubleSpinBox;
    limit_->setRange(0.01, 30);
    limit_->setSuffix(" s");
    limit_->setValue(settings.longestSeconds);
    automatic_->setChecked(settings.automaticExposure && automatic_->isEnabled());
    limit_->setEnabled(automatic_->isChecked());
    connect(automatic_, &QCheckBox::toggled, limit_, &QWidget::setEnabled);
    form->addRow(automatic_);
    form->addRow("Longest trial", limit_);
    auto* exposureHelp = new QLabel(automatic_->isEnabled()
        ? "Automatic trials change only exposure. The original exposure is restored after the test."
        : "Automatic trials require a live camera with adjustable exposure and a readback up to 30 s.");
    exposureHelp->setWordWrap(true);
    form->addRow(exposureHelp);
    limit_->setToolTip("Longest trial exposure, subject to camera limits.");
    progress_ = new QLabel("Use a focused star field. If few stars are visible, try the full sensor.");
    result_ = new QLabel;
    result_->setObjectName("plateSolveResult");
    result_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    for (auto* label : {progress_, result_})
    {
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        layout->addWidget(label);
    }
    result_->setMinimumHeight(5 * fontMetrics().lineSpacing());
    auto* buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    buttons->addStretch();
    solve_ = new QPushButton("Test solve");
    solve_->setObjectName("testSolve");
    solve_->setDefault(true);
    auto* close = new QPushButton("Close");
    buttons->addWidget(solve_);
    buttons->addWidget(close);
    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, &PlateSolveDialog::poll);
    connect(close, &QPushButton::clicked, this, &PlateSolveDialog::reject);
    connect(solve_, &QPushButton::clicked, this, [this] {
        if (timer_->isActive()) reject();
        else start();
    });
    if (input_.polar)
    {
        setWindowTitle("Polar alignment · Solving a live frame");
        for (int i = 0; i < form->rowCount(); ++i) form->setRowVisible(i, false);
        close->hide();
        solve_->setDefault(false);
        solve_->setAutoDefault(false);
        solve_->setEnabled(false);
        QTimer::singleShot(0, this, [this] {
            start();
            if (timer_->isActive()) solve_->setEnabled(true);
            else
            {
                input_.polar->message = result_->text();
                QDialog::reject();
            }
        });
    }
}

PlateSolveDialog::~PlateSolveDialog()
{
    cancel_ = true;
}

void PlateSolveDialog::run()
{
    if (!input_.polar || !input_.polar->progress)
    {
        exec();
        return;
    }
    // Keep the parent modal and responsive to Pause while using the same
    // capture, cancellation and exposure restoration as a single solve.
    QEventLoop loop;
    connect(this,&QDialog::finished,&loop,&QEventLoop::quit);
    loop.exec();
}

void PlateSolveDialog::start()
{
    solved_ = false;
    lastTest_.reset();
    if (!input_.available())
    {
        result_->setText("Start idle Preview. Stop recording, guiding, schedules and auto-tune first.");
        return;
    }
    options_.heightDeg = height_->value();
    options_.fullResolution = full_->isChecked();
    options_.centre.reset();
    if (nearby_->isChecked()) options_.centre = StarPosition{ra_->value(), dec_->value()};
    if (input_.polar) options_.centre = input_.polar->hint;
    trial_ = input_.exposure;
    trial_.maximum = automatic_->isChecked() ? std::min(limit_->value(), trial_.maximum) : 0;
    if (automatic_->isChecked() && trial_.maximum < trial_.minimum)
    {
        result_->setText("Raise the maximum exposure to the camera minimum.");
        return;
    }
    cancel_ = false;
    requested_ = std::chrono::steady_clock::now();
    for (QWidget* w : std::initializer_list<QWidget*>{height_, automatic_, limit_, full_, nearby_, ra_, dec_})
        w->setEnabled(false);
    result_->clear();
    solve_->setText("Cancel");
    timer_->start(80);
    progress_->setText("Waiting for a fresh, settled frame…");
    deadline_ = QDeadlineTimer(10000 + int(4000 * trial_.seconds));
    if (trial_.maximum > 0 && trial_.seconds > trial_.maximum) request(trial_.maximum);
}

void PlateSolveDialog::reject()
{
    if (!timer_->isActive())
    {
        QDialog::reject();
        return;
    }
    if (restoring_) return;
    cancel_ = true;
    if (!work_.valid() && !waitingReadback_) finish("Cancelled.");
    else progress_->setText("Cancelling…");
}

void PlateSolveDialog::request(double seconds)
{
    expected_ = seconds;
    deadline_ = QDeadlineTimer(10000 + int(4000 * std::max(trial_.seconds, seconds)));
    progress_->setText(QString(restoring_ ? "Restoring %1 ms…" : "Trying %1 ms. Waiting for camera readback…")
        .arg(seconds * 1000, 0, 'g', 6));
    try
    {
        input_.requestExposure(seconds);
        changed_ = waitingReadback_ = true;
    }
    catch (const std::exception& e) { finish(QString::fromUtf8(e.what())); }
}

void PlateSolveDialog::readback(double seconds)
{
    if (!waitingReadback_)
    {
        // A live edit may have been queued just before the dialog opened.
        // Never restore a value from before that edit.
        if (!changed_) input_.exposure.seconds = seconds;
        if (timer_->isActive()) reject();
        return;
    }
    if (std::abs(seconds - expected_) > (restoring_ ? 0.0000005 : std::max(0.000001, expected_ * 0.01))) return;
    waitingReadback_ = false;
    requested_ = std::chrono::steady_clock::now();
    if (restoring_)
    {
        changed_ = false;
        ready();
        return;
    }
    trial_.direction = seconds > trial_.seconds ? 1 : -1;
    trial_.seconds = seconds;
    ++trial_.changes;
    if (cancel_) finish("Cancelled.");
    else progress_->setText(QString("Waiting for a settled frame at %1 ms…").arg(seconds * 1000));
}

void PlateSolveDialog::preview(const FramePtr& frame, bool settling)
{
    if (!timer_->isActive() || work_.valid() || waitingReadback_ || settling || !input_.available()) return;
    if (input_.polar)
    {
        using namespace std::chrono;
        if (input_.polar->unavailable)
        {
            const auto issue = input_.polar->unavailable();
            if (!issue.isEmpty()) { finish(issue); return; }
        }
        if (!frame->timestampKnown || frame->fallbackTiming || frame->testSource || frame->replayed || frame->blip
            || frame->steadyTimestamp == steady_clock::time_point{} || !(trial_.seconds > 0 && trial_.seconds <= 30))
        {
            finish("Use an unmodified live camera frame with UTC and a known exposure up to 30 seconds.");
            return;
        }
        // Skip the exposure already in progress when the observer confirmed
        // standstill or the camera acknowledged a trial setting.
        if (frame->steadyTimestamp <= requested_ + duration<double>(trial_.seconds)) return;
        if (abs(system_clock::now()-frame->timestamp) > 2s || abs(steady_clock::now()-frame->steadyTimestamp) > 2s)
        {
            finish("The frame is stale. Check Preview and the PC clock.");
            return;
        }
        sample_ = {{},frame->timestamp,frame->steadyTimestamp,trial_.seconds};
        if (input_.polar->wantImage)
        {
            input_.polar->native = QSize(frame->width,frame->height);
            input_.polar->preview = frameToPreviewImage(*frame,{DisplayMode::Auto})
                .scaled(800,600,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        }
    }
    frameText_ = QString("Frame %1").arg(frame->frameIndex);
    if (frame->timestampKnown)
    {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(frame->timestamp.time_since_epoch());
        frameText_ += QDateTime::fromMSecsSinceEpoch(ms.count(), QTimeZone::UTC).toString(" · yyyy-MM-dd HH:mm:ss.zzz 'UTC'");
    }
    if (trial_.seconds > 0) frameText_ += QString(" · %1 ms").arg(trial_.seconds * 1000);
    progress_->setText(frameText_ + "\nMeasuring stars and solving…");
    try { work_ = std::async(std::launch::async, solveStarField, frame, options_, trial_, std::cref(cancel_)); }
    catch (const std::exception& e) { finish(QString::fromUtf8(e.what())); }
}

void PlateSolveDialog::poll()
{
    if (input_.polar && input_.polar->progress && !input_.polar->progress(progress_->text()) && !cancel_)
    {
        reject();
        if (!timer_->isActive()) return;
    }
    if (!input_.available()) cancel_ = true;
    if (!work_.valid())
    {
        if (deadline_.hasExpired() || !input_.available())
            finish("Preview stopped or the camera did not confirm a settled exposure.");
        return;
    }
    if (work_.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) return;
    SolveResult attempt;
    try { attempt = work_.get(); }
    catch (const std::exception& e) { finish(QString::fromUtf8(e.what())); return; }
    if (cancel_) { finish("Cancelled."); return; }
    QString text = frameText_ + QString("\n%1 possible stars · background %2% · clipped %3%")
        .arg(attempt.field.peaks).arg(100*attempt.field.background, 0, 'f', 1).arg(100*attempt.field.clipped, 0, 'f', 2);
    if (attempt.nextSeconds)
    {
        result_->setText(text);
        request(*attempt.nextSeconds);
        return;
    }
    if (attempt.solution)
    {
        const auto& s = *attempt.solution;
        sample_.solution = s;
        if (input_.polar) input_.polar->stars = std::move(attempt.field.candidates);
        solved_ = true;
        text += QString("\nJ2000   RA %1°   Dec %2°\n%3″/pixel · image up %4° east of north · %5")
            .arg(s.raDeg, 0, 'f', 5).arg(s.decDeg, 0, 'f', 5).arg(s.arcsecPerPixel, 0, 'f', 3)
            .arg(s.upAngleDeg, 0, 'f', 2).arg(s.mirrored ? "mirrored" : "normal parity");
    }
    finish(text + "\n" + attempt.message);
}

void PlateSolveDialog::finish(QString text)
{
    if (!restoring_) result_->setText(text);
    if (changed_ && !restoring_ && input_.available())
    {
        restoring_ = true;
        request(input_.exposure.seconds);
        return;
    }
    ready();
}

void PlateSolveDialog::ready()
{
    timer_->stop();
    if (input_.polar)
    {
        auto& capture = *input_.polar;
        capture.restorationFailed = changed_;
        capture.cancelled = cancel_ && !changed_;
        capture.message = changed_ ? "Exposure restoration unconfirmed. Stop and restart Preview." : result_->text();
        if (solved_ && !changed_ && !cancel_ && input_.available()) capture.sample = sample_;
        done(capture.sample ? QDialog::Accepted : QDialog::Rejected);
        return;
    }
    lastTest_ = solved_ && !changed_ && !cancel_;
    progress_->setText(changed_ ? "Exposure restoration unconfirmed. Stop and restart Preview before observing."
        : restoring_ ? "Original exposure restored." : "Test finished.");
    solve_->setEnabled(!changed_);
    solve_->setText("Test solve");
    height_->setEnabled(true);
    full_->setEnabled(true);
    nearby_->setEnabled(true);
    ra_->setEnabled(nearby_->isChecked());
    dec_->setEnabled(nearby_->isChecked());
    automatic_->setEnabled(input_.exposure.maximum > 0);
    limit_->setEnabled(automatic_->isChecked());
    restoring_ = waitingReadback_ = false;
}
