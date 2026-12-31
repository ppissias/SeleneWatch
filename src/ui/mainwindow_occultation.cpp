// Asteroid occultations (Feature-144): what the window knows about the preparations, and what
// the buttons do. The run itself is OccultationWatch; it goes on while its window is closed.

#include "ui/mainwindow.h"
#include "ui_mainwindow.h"

#include "guiding/lock_tracker.h"
#include "settings/camera_delay_settings.h"
#include "settings/gaia_account.h"
#include "settings/site_settings.h"
#include "sky/plate_solve.h"
#include "sky/sky_schedule.h"
#include "sky/star_finder.h"
#include "sky/star_lookup.h"
#include "sky/target_aim.h"
#include "ui/cameras/camera_settings_editor.h"
#include "ui/cameras/simulated_camera_panel.h"
#include "ui/capture_storage_dialog.h"
#include "ui/guiding_panel.h"
#include "ui/occultation_dialog.h"
#include "ui/occultation_watch.h"
#include "ui/plate_solve_dialog.h"
#include "ui/star_lookup_client.h"

#include <QtCore/QFileInfo>
#include <QtCore/QScopeGuard>
#include <QtCore/QSettings>
#include <QtCore/QStorageInfo>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QToolButton>

#include <cmath>

using namespace std::chrono_literals;

namespace {

// The recording may not wait while stars are solved or the telescope moves. Closer to its
// start than this nothing of the kind begins.
constexpr auto kNoMoreMoves = 2min;
// In practice the star is gone for this long.
constexpr auto kPracticeOccultation = 5s;

std::optional<SavedCameraDelay> toSaved(const std::optional<CameraDelay>& d)
{
    return d ? std::optional(SavedCameraDelay{d->ms, d->uncertaintyMs, d->where, d->settings, d->measured}) : std::nullopt;
}

std::optional<CameraDelay> fromSaved(const std::optional<SavedCameraDelay>& d)
{
    return d ? std::optional(CameraDelay{d->ms, d->uncertaintyMs, d->where, d->settings, d->measured}) : std::nullopt;
}

} // namespace

void MainWindow::setupOccultation()
{
    occultation_ = new OccultationWatch(*session_, this);
    starLookup_ = new StarLookupClient(this);
    connect(starLookup_, &StarLookupClient::progress, this, [this](const QString& text) {
        starAsked_ = text;
        updateOccultation();
    });
    connect(starLookup_, &StarLookupClient::found, this, [this](const KnownStar& star, const QString& remark) {
        starAsked_.clear();
        starProblem_.clear();
        starRemark_ = remark;
        occultation_->setStar(star);
        updateOccultation();
    });
    connect(starLookup_, &StarLookupClient::failed, this, [this](const QString& reason) {
        starAsked_.clear();
        starProblem_ = reason;
        updateOccultation();
    });
    const auto tell = [this](const QString& text) {
        showMessage(text, 30000);
        openOccultation();
    };
    connect(occultation_, &OccultationWatch::message, this, tell);
    connect(occultation_, &OccultationWatch::finished, this, tell);
    auto* timer = new QTimer(this);
    timer->setInterval(500);
    connect(timer, &QTimer::timeout, this, &MainWindow::updateOccultation);
    timer->start();
}

bool MainWindow::guidingOffered() const { return target() != Target::Sky || guidingForStar_; }

void MainWindow::offerGuiding()
{
    if (!guidingPanel_ || !guidingDock_) return;
    const bool offered = guidingOffered();
    if (!offered) session_->guider().requestUnlock();
    guidingPanel_->setEnabled(offered);
    guidingDock_->setWindowTitle(offered ? "Guiding" : "Guiding (Moon only)");
    guidingDock_->toggleViewAction()->setVisible(offered);
    if (!offered) guidingDock_->hide();
}

// A box around another star. The guiding looks for it within LockTracker::kSearchRadius.
void MainWindow::takeGuideStar()
{
    guideStarProblem_.clear();
    const auto view = occultation_->stars();
    const auto place = view.place;
    if (!latestFrame_ || !place || latestFrame_->width != view.width || latestFrame_->height != view.height) return;
    const Frame& frame = *latestFrame_;
    const bool raw = frame.bayer != BayerPattern::None;
    const int box = raw ? 16 : 10;
    const auto star = guideStar(findStars(frame), *place, frame.width, frame.height, LockTracker::kSearchRadius + box);
    if (!star)
    {
        guideStarProblem_ = "No star fits: each is overexposed, too faint, or has another star or the edge of the picture close by. Without guiding, watch that the star stays in the "
            "picture. Or draw a box around a star yourself, with Draw lock box.";
        return;
    }
    // On raw colour frames the box starts with a red, green or blue pixel as the frame does.
    const auto corner = [&](double middle) { const int at = static_cast<int>(std::lround(middle - box / 2.0)); return raw ? at / 2 * 2 : at; };
    session_->guider().requestLock({corner(star->place.x()), corner(star->place.y()), box, box});
    showMessage("Locking on another star…", 3000);
}

void MainWindow::openOccultation()
{
    if (!occultationDialog_)
    {
        occultationDialog_ = new OccultationDialog(this);
        if (const QByteArray geometry = QSettings().value("occultation/geometry").toByteArray(); !geometry.isEmpty())
            occultationDialog_->restoreGeometry(geometry);
        connect(occultationDialog_, &QDialog::finished, this,
            [this] { QSettings().setValue("occultation/geometry", occultationDialog_->saveGeometry()); });
        connect(occultationDialog_, &OccultationDialog::lookUpRequested, this, [this](const QString& name) {
            starProblem_.clear();
            starRemark_.clear();
            occultation_->setStar({});
            starLookup_->setDatabase(QFileInfo(plateSolveSettings_.astap).path().toStdWString());
            starLookup_->setGaiaAccount(savedGaiaAccount());
            starLookup_->lookUp(name);
            updateOccultation();
        });
        connect(occultationDialog_, &OccultationDialog::stopLookUpRequested, this, [this] {
            starLookup_->cancel();
            starAsked_.clear();
            updateOccultation();
        });
        connect(occultationDialog_, &OccultationDialog::starEdited, this, [this] {
            if (starLookup_->busy()) starLookup_->cancel();
            starAsked_.clear();
            starProblem_.clear();
            starRemark_.clear();
            occultation_->setStar({});
            updateOccultation();
        });
        connect(occultationDialog_, &OccultationDialog::timeEdited, this, [this] {
            occultation_->setTime(occultationDialog_->predicted(), occultationDialog_->before(), occultationDialog_->after());
            updateOccultation();
        });
        connect(occultationDialog_, &OccultationDialog::goToRequested, this, [this] { openGoToStar(); });
        connect(occultationDialog_, &OccultationDialog::stepPressed, this, &MainWindow::onOccultationStep);
    }
    occultationDialog_->show();
    occultationDialog_->raise();
    occultationDialog_->activateWindow();
    updateOccultation();
}

// In one line, also to see later whether a measured delay belongs to other settings.
QString MainWindow::cameraSettingsLine(const Frame& frame) const
{
    const StreamInfo info = session_->streamInfo();
    QStringList parts{QString("%1 x %2 pixels").arg(frame.width).arg(frame.height), QString::fromLatin1(pixelFormatName(frame.format))};
    if (!info.binning.empty()) parts << "binning " + QString::fromStdString(info.binning);
    if (info.liveExposureSeconds > 0) parts << QString("exposure %1 ms").arg(1000 * info.liveExposureSeconds, 0, 'f', 3);
    if (const auto tuning = cameraTuning()) parts << QString("gain %1").arg(tuning->gain);
    if (!info.usbBandwidth.empty()) parts << "USB " + QString::fromStdString(info.usbBandwidth);
    if (!info.highSpeed.empty()) parts << "high speed " + QString::fromStdString(info.highSpeed);
    return parts.join(", ");
}

void MainWindow::showStarMark()
{
    const auto view = occultation_->stars();
    const bool wanted = view.place && latestFrame_ && latestFrame_->width == view.width && latestFrame_->height == view.height
        && (occultation_->locked() || (occultationDialog_ && occultationDialog_->isVisible()));
    if (!wanted || !occultation_->star()) ui_->previewWidget->setStarMark({});
    else ui_->previewWidget->setStarMark(PreviewWidget::StarMarkShown{*view.place, QString::fromStdString(occultation_->star()->name), view.mark->identified,
        currentUiTheme() == UiTheme::NightRed ? QColor("#ff8176") : QColor("#65e5ff")});
}

void MainWindow::giveFrameToOccultation(const FramePtr& frame, bool settling)
{
    const bool live = activeCamera() && frame->timestampKnown && !frame->replayed && !frame->fallbackTiming;
    const QString camera = live ? QString::fromStdString(session_->streamInfo().camera) : QString();
    if (camera != occultation_->camera().name) occultation_->setDelay(fromSaved(savedCameraDelay(camera)));
    occultation_->addFrame(frame, settling || plateSolve_, {camera, cameraSettingsLine(*frame), live});
    showStarMark();
}

QString MainWindow::occultationMoveProblem() const
{
    if (!occultation_->star()) return "Choose the star first.";
    if (starSolving_ || plateSolve_ || mountDialog_) return "Another window uses the camera.";
    const auto state = occultation_->state();
    if (state == OccultationWatch::State::Recording || state == OccultationWatch::State::Finishing) return "The recording runs.";
    if (state == OccultationWatch::State::Waiting && occultation_->from() - std::chrono::system_clock::now() < kNoMoreMoves)
        return "The recording starts soon.";
    if (!session_->isRunning() || !latestFrame_ || !occultation_->camera().live) return "Start Preview with your camera first.";
    if (session_->mode() != Session::Mode::Preview || session_->modeChangePending()) return "Stop the watch or the time-lapse first, and start Preview.";
    if (session_->guider().status().guide.mode != GuideMode::Idle) return "Stop guiding first.";
    if (session_->schedule() && state != OccultationWatch::State::Waiting) return "Another recording is scheduled. Clear it first.";
    return {};
}

OccultationFacts MainWindow::occultationFacts() const
{
    OccultationFacts f;
    f.star = occultation_->star();
    f.lookingUp = starLookup_->busy() ? (starAsked_.isEmpty() ? QString("Asking the star catalogues…") : starAsked_) : QString();
    f.starProblem = starProblem_;
    f.starRemark = starRemark_;
    f.now = std::chrono::system_clock::now();
    f.predicted = occultation_->predicted();
    f.from = occultation_->from();
    f.until = occultation_->until();
    if (f.predicted && site_.hasPosition())
    {
        if (f.star)
        {
            const auto place = targetPlace(occultationTarget(), {*site_.latitudeDeg, *site_.longitudeDeg, true}, *f.predicted);
            f.height = place.direction.altitude;
            f.azimuth = place.direction.azimuth;
        }
        f.sunHeight = sunAltitudeDegrees(*site_.latitudeDeg, *site_.longitudeDeg, *f.predicted);
    }
    const auto& camera = occultation_->camera();
    f.preview = session_->isRunning() && latestFrame_ && camera.live;
    f.simulated = f.preview && latestFrame_->testSource;
    f.solving = starSolving_;
    f.solveProblem = occultationMoveProblem();
    if (f.solveProblem.isEmpty() && plateSolveSettings_.astap.isEmpty() && plateSolveSettings_.watney.isEmpty())
        f.solveProblem = "Choose a solver in Settings → Configure plate solving.";
    f.goToProblem = !f.solveProblem.isEmpty() ? f.solveProblem
        : !kGoToEnabled && !polarPractice() ? QString("Go to… is switched off in this version.")
        : !site_.hasPosition() ? QString("Enter your place first, in Settings → Site and instrument….") : QString();
    f.stars = occultation_->stars();
    f.exposureSeconds = session_->streamInfo().liveExposureSeconds;
    f.framesPerSecond = occultation_->framesPerSecond();
    f.frameBytes = occultation_->frameBytes();
    f.freeBytes = occultationRoom_;
    const GuiderStatus guider = session_->guider().status();
    f.mount = guider.guide.mountConnected;
    f.calibrating = guider.guide.mode == GuideMode::Calibrating;
    f.calibrated = guider.guide.calibration.has_value();
    f.guiding = guider.guide.mode == GuideMode::Guiding;
    f.lockHolds = guider.lock.state == LockState::Locked;
    f.lock = guider.lock.state == LockState::Locked || guider.lock.state == LockState::Searching;
    f.guideStarProblem = guideStarProblem_;
    f.guidingError = std::hypot(guider.guide.raErrorPixels, guider.guide.decErrorPixels);
    f.comparing = occultation_->comparingClock();
    f.clock = occultation_->clock();
    f.clockAge = occultation_->clockAge();
    f.camera = camera.name;
    f.settings = camera.settings;
    f.delay = occultation_->delay();
    f.state = occultation_->state();
    f.recordProblem = occultation_->recordProblem();
    f.result = occultation_->result();
    f.recordedFrames = session_->recordingStatus().frames;
    return f;
}

// With the star's own motion until the event.
GotoTarget MainWindow::occultationTarget() const
{
    const KnownStar star = occultation_->star().value_or(KnownStar{});
    return {QString::fromStdString(star.name), placeOf(star, occultation_->predicted().value_or(std::chrono::system_clock::now()))};
}

void MainWindow::updateOccultation()
{
    // Also when the comparison at each start of a watch is off, or its field was emptied.
    const QString server = savedClockCheckSettings().ntpServer;
    occultation_->setClockServer(server.isEmpty() ? ClockCheckSettings{}.ntpServer : server);
    occultation_->tick();
    // For practice the drawn star is gone for a while.
    std::optional<SimulatedSky::Occultation> drawn;
    if (const auto predicted = occultation_->predicted(); predicted && occultation_->star())
        drawn = SimulatedSky::Occultation{vectorTo(occultationTarget().place), *predicted - kPracticeOccultation / 2, *predicted - kPracticeOccultation / 2 + kPracticeOccultation};
    simulatedCamera_->sky().occult(drawn);
    const bool open = occultationDialog_ && occultationDialog_->isVisible();
    if (const bool wanted = open || occultation_->locked(); wanted != guidingForStar_)
    {
        guidingForStar_ = wanted;
        guideStarProblem_.clear();
        if (target() == Target::Sky) offerGuiding();
        updateViewportDrawButtons();
        syncToolButtons();
    }
    // In Preview nothing is searched for evidence, so a pulse may move the picture faster.
    session_->guider().allowFastPulses(guidingForStar_ && session_->mode() == Session::Mode::Preview);
    if (!occultationDialog_ || !occultationDialog_->isVisible())
    {
        if (!occultation_->locked()) showStarMark();
        return;
    }
    // The room on the disk, now and then.
    if (!occultationRoomAge_.isValid() || occultationRoomAge_.elapsed() > 10000)
    {
        occultationRoomAge_.start();
        const QStorageInfo drive(session_->outputRoot());
        const uint64_t reserve = captureStorageDialog_ ? captureStorageDialog_->captureSettings().diskReserveBytes : 0;
        const auto free = drive.bytesAvailable();
        occultationRoom_ = drive.isValid() && free >= 0 ? std::optional(static_cast<uint64_t>(free) > reserve ? static_cast<uint64_t>(free) - reserve : 0) : std::nullopt;
    }
    const OccultationFacts facts = occultationFacts();
    occultationDialog_->setState(judgeOccultation(facts), occultation_->locked(), !facts.lookingUp.isEmpty(), facts.goToProblem);
}

void MainWindow::markOccultationStar(const FramePtr& frame, const PolarSample& sample)
{
    occultation_->mark({frame, sample.solution, sample.utc, sample.exposureSeconds}, QFileInfo(plateSolveSettings_.astap).path().toStdWString());
}

void MainWindow::openGoToStar()
{
    if (!occultationMoveProblem().isEmpty()) return;
    const bool waited = occultation_->pause();
    const auto again = qScopeGuard([&] { if (waited) occultation_->resume(); updateOccultation(); });
    openGoTo(true);
}

void MainWindow::findOccultationStar()
{
    if (!occultationMoveProblem().isEmpty()) return;
    const bool waited = occultation_->pause();
    starSolving_ = true;
    updateOccultation();
    PolarCapture capture;
    capture.hint = occultationTarget().place;
    capture.simulated = latestFrame_->testSource;
    capture.progress = [this](const QString&) { return session_->isRunning(); };
    solvePreview(plateSolveSettings_, occultationDialog_ ? static_cast<QWidget*>(occultationDialog_) : this, &capture);
    starSolving_ = false;
    if (waited) occultation_->resume();
    if (capture.sample && capture.frame) markOccultationStar(capture.frame, *capture.sample);
    else
    {
        QString text = "The stars of this picture could not be solved. " + capture.message;
        if (capture.restorationFailed) text += " The exposure could not be set back: check it in the camera's panel.";
        QMessageBox::information(occultationDialog_ ? static_cast<QWidget*>(occultationDialog_) : this, "Find the star", text.trimmed());
    }
    updateOccultation();
}

void MainWindow::onOccultationStep(OccultationSteps::Step step)
{
    using Step = OccultationSteps;
    using State = OccultationWatch::State;
    if (step == Step::Find) findOccultationStar();
    else if (step == Step::Guiding)
    {
        const GuiderStatus guider = session_->guider().status();
        if (guider.guide.mountConnected && guider.lock.state != LockState::Locked && guider.lock.state != LockState::Searching) takeGuideStar();
        toolGuidingButton_->setChecked(true);
        guidingDock_->raise();
    }
    else if (step == Step::Clock) occultation_->compareClock();
    else if (step == Step::Delay)
    {
        const auto camera = occultation_->camera();
        if (const auto typed = askCameraDelay(occultationDialog_, camera.name, camera.settings, occultation_->delay()))
        {
            saveCameraDelay(camera.name, toSaved(typed->delay));
            occultation_->setDelay(typed->delay);
        }
    }
    else if (step == Step::Record)
    {
        if (occultation_->state() == State::Done) QDesktopServices::openUrl(QUrl::fromLocalFile(occultation_->folder()));
        else if (occultation_->locked()) occultation_->cancel();
        else if (const QString problem = occultation_->record(); !problem.isEmpty()) showMessage(problem, 8000);
        updateStatusLabel();
    }
    updateOccultation();
}
