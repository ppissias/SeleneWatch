// Get ready (Feature-131): what the window knows about the preparations of a flash watch,
// and what the buttons of the list do. Each does what a control elsewhere does.

#include "ui/mainwindow.h"
#include "ui_mainwindow.h"

#include "recording/metadata_text.h"
#include "ui/cameras/camera_family_panel.h"
#include "ui/cameras/camera_settings_editor.h"
#include "ui/collab_dialog.h"
#include "ui/detection_panel.h"
#include "ui/flash_ready_dialog.h"

#include <QtCore/QSettings>
#include <QtCore/QTimer>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QToolButton>

#include <algorithm>
#include <cmath>

void MainWindow::setupFlashReady()
{
    connect(detectionPanel_, &DetectionPanel::getReadyRequested, this, &MainWindow::openFlashReady);
    auto* timer = new QTimer(this);
    timer->setInterval(500);
    connect(timer, &QTimer::timeout, this, &MainWindow::updateFlashReady);
    timer->start();
}

std::optional<MainWindow::CameraTuning> MainWindow::cameraTuning() const
{
    const CameraFamilyPanel* camera = activeCamera();
    const CameraSettingsEditor* controls = camera ? camera->controls() : nullptr;
    if (!controls) return std::nullopt;
    constexpr int kExposure = 0, kGain = 1; // The same in every camera family.
    return CameraTuning{controls->controlValue(kExposure).value_or(0), controls->controlValue(kGain).value_or(0)};
}

// The panel forgets a measurement when the camera changes or Monitoring starts. The list
// keeps it, and says when it no longer fits.
void MainWindow::keepNoiseLevel(const TuneWatchStatus& status)
{
    if (status.state == TuneWatchStatus::State::Finished && !status.noiseLevels.empty() && watch_ == Watch::MoonFlashes)
        readyNoise_ = ReadyNoise{status.noiseLevels, detectionPanel_->settings(), cameraTuning()};
}

FlashReadyFacts MainWindow::flashReadyFacts()
{
    FlashReadyFacts f;
    const DetectionSettings settings = detectionPanel_->settings();
    const ObservingSite site = resolvedObservingSite().site;
    f.site = site_.hasPosition();
    f.apertureMm = site.apertureMm;
    f.focalLengthMm = site.focalLengthMm;
    f.running = session_->isRunning() && latestFrame_;
    f.preview = f.running && session_->mode() == Session::Mode::Preview && !session_->modeChangePending() && !session_->sourceFinished();
    f.camera = activeCamera() != nullptr;
    f.mono = !latestFrame_ || ((latestFrame_->format == PixelFormat::Mono8 || latestFrame_->format == PixelFormat::Mono16)
        && latestFrame_->bayer == BayerPattern::None);

    const auto tuning = cameraTuning();
    const TuneAim aim = tuneAim(TuneWorkflow::MoonFlashes);
    f.groundLow = aim.low;
    f.groundHigh = aim.high;
    if (readyGround_ && measureArea_)
    {
        f.ground = readyGround_->median;
        f.groundBrightest = readyGround_->high;
        f.groundOld = readyGround_->tuning != tuning;
        if (readyMasked_.area != measureArea_ || readyMasked_.mask != settings.mask)
        {
            std::vector<uint8_t> masked(measureArea_->inside.size());
            settings.mask.fill(measureArea_->width, measureArea_->height, masked.data());
            size_t inside = 0, both = 0;
            for (size_t i = 0; i < masked.size(); ++i)
                if (measureArea_->inside[i]) { ++inside; both += masked[i] != 0; }
            readyMasked_ = {measureArea_, settings.mask, static_cast<double>(both) / std::max<size_t>(1, inside)};
        }
        f.groundMasked = readyMasked_.share;
    }
    f.stabilize = settings.stabilizeDetection;
    f.stabilization = latestDetection_.stabilizationState;

    const GuiderStatus guider = session_->guider().status();
    f.mount = guider.guide.mountConnected;
    f.calibrating = guider.guide.mode == GuideMode::Calibrating;
    f.calibrated = guider.guide.calibration.has_value();
    f.guiding = guider.guide.mode == GuideMode::Guiding;
    f.lockHolds = guider.lock.state == LockState::Locked;
    f.guidingError = std::hypot(guider.guide.raErrorPixels, guider.guide.decErrorPixels);

    const PointWidth width = currentPointWidth();
    f.pointWidth = width.known() ? width.fwhmPixels : 0;
    f.pointWidthMeasured = width.source != "typed";
    f.measuringPointWidth = limbRun_.has_value();

    f.ignoreAbove = settings.ignoreAboveShare;
    f.ignoreMargin = settings.ignoreMarginPixels;
    f.maskShapes = settings.mask.count();
    f.leftOutShown = detectionPanel_->overlay() == DetectionOverlay::Mask;

    f.sigma = settings.sigma;
    f.minPixels = settings.minPixels;
    const TuneWatchStatus tune = session_->autoTuneStatus();
    f.measuringNoise = tune.kind == TuneWatchRequest::Kind::Noise
        && (tune.state == TuneWatchStatus::State::Waiting || tune.state == TuneWatchStatus::State::Measuring);
    f.noiseProgress = tune.progress;
    if (readyNoise_)
    {
        DetectionSettings then = readyNoise_->settings;
        then.sigma = settings.sigma;
        then.minPixels = settings.minPixels;
        f.noiseMeasured = true;
        f.noiseOld = then != settings || readyNoise_->tuning != tuning;
        if (const auto level = suggestSigma(readyNoise_->levels, settings.minPixels)) f.noise = level->noiseSigma;
    }

    using Place = FlashReadyFacts::Place;
    f.place = flashesSolveAgain_ != SolveAgain::No || flashesSolveCollecting_ || flashesSolveRunning_ ? Place::Finding : flashesLockedSolve_ ? Place::Known
        : flashesSolveWasLost_ ? Place::Lost : Place::Unknown;
    f.placeProblem = flashesLastSolveNote_;
    f.checksPartners = collabDialog_ && collabDialog_->checksPartners();

    if (const std::string clock = session_->clockRecord(); !clock.empty() && !session_->clockCheckBusy())
        f.clockWarning = QString::fromStdString(clockWarning(clock));
    const ProcessingReading processing = session_->processing();
    if (session_->droppedFrames()) f.recentDrops = processing.recentDrops;
    f.behind = processing.behind;
    return f;
}

void MainWindow::updateFlashReady()
{
    if (watch_ != Watch::MoonFlashes || workspace_ != Workspace::Flashes)
    {
        if (readyDialog_ && readyDialog_->isVisible()) readyDialog_->close();
        return;
    }
    const FlashReadiness state = judgeFlashReadiness(flashReadyFacts());
    detectionPanel_->setReadiness(state.done(), FlashReadiness::Count);
    if (readyDialog_ && readyDialog_->isVisible()) readyDialog_->setState(state);
}

void MainWindow::openFlashReady()
{
    if (!readyDialog_)
    {
        readyDialog_ = new FlashReadyDialog(this);
        if (const QByteArray geometry = QSettings().value("ready/geometry").toByteArray(); !geometry.isEmpty())
            readyDialog_->restoreGeometry(geometry);
        connect(readyDialog_, &FlashReadyDialog::stepPressed, this, &MainWindow::onReadyStep);
        connect(readyDialog_, &QDialog::finished, this,
            [this] { QSettings().setValue("ready/geometry", readyDialog_->saveGeometry()); });
    }
    readyDialog_->show();
    readyDialog_->raise();
    readyDialog_->activateWindow();
    updateFlashReady();
}

void MainWindow::onReadyStep(FlashReadiness::Step step)
{
    const auto measure = [this](MeasurePanel::Tab tab) {
        measureButton_->setChecked(true);
        measurePanel_->openTab(tab);
        measureWindow_->raise();
        measureWindow_->activateWindow();
    };
    switch (step)
    {
    case FlashReadiness::Site: onSiteAndInstrument(); break;
    case FlashReadiness::Brightness:
        measure(MeasurePanel::Tab::Area);
        if (!measureArea_) chooseDrawing(Drawing::Area);
        break;
    case FlashReadiness::Stabilization: detectionPanel_->turnOnStabilization(); break;
    case FlashReadiness::Guiding:
        toolGuidingButton_->setChecked(true);
        guidingDock_->raise();
        break;
    case FlashReadiness::Seeing: measure(MeasurePanel::Tab::Seeing); break;
    case FlashReadiness::NotWatched: detectionPanel_->showLeftOut(detectionPanel_->overlay() != DetectionOverlay::Mask); break;
    case FlashReadiness::Noise: detectionPanel_->toggleNoiseMeasurement(); break;
    case FlashReadiness::Coordinates: onDetermineLunarCoordsClicked(); break;
    case FlashReadiness::Count: break;
    }
    updateFlashReady();
}
