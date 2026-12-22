#include "ui/mainwindow.h"
#include "recording/metadata_text.h"
#include "ui_mainwindow.h"

#include "display/local_lunar_solver.h"
#include "display/preview_image.h"
#include "timelapse/fits_io.h"
#include "ui/display_panel.h"
#include "ui/histogram_panel.h"
#include "ui/lunar_atlas_client.h"
#include "ui/lunar_atlas_panel.h"
#include "ui/preview_widget.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFileInfo>
#include <QtCore/QMetaObject>
#include <QtCore/QPointer>
#include <QtGui/QImageReader>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QMenu>
#include <QtWidgets/QPushButton>

#include <cmath>
#include <thread>

namespace
{

QDateTime explicitCaptureUtc(const QString& text)
{
    const QDateTime parsed = QDateTime::fromString(text.trimmed(), Qt::ISODateWithMs);
    return parsed.isValid() && parsed.timeSpec() != Qt::LocalTime ? parsed.toUTC() : QDateTime{};
}

} // namespace

void MainWindow::setupLunarAtlasPanel()
{
    lunarAtlasPanel_ = new LunarAtlasPanel(this);
    lunarAtlasPopup_ = new LunarFeaturePopup(ui_->previewWidget);
    lunarAtlasPopup_->hide();
    lunarAtlasDock_ = new QDockWidget("Lunar Atlas", this);
    lunarAtlasDock_->setObjectName("lunarAtlasDock");
    lunarAtlasDock_->setWidget(lunarAtlasPanel_);
    addDockWidget(Qt::RightDockWidgetArea, lunarAtlasDock_);
    if (detectionDock_)
        tabifyDockWidget(detectionDock_, lunarAtlasDock_);
    if (viewMenu_)
        viewMenu_->addAction(lunarAtlasDock_->toggleViewAction());

    lunarAtlasClient_ = new LunarAtlasClient(this);
    lunarAtlasClient_->setObjectName("lunarAtlasClient");
    lunarAtlasLocalSolver_ = std::make_shared<LocalLunarSolver>();
    if (session_)
        session_->setLocalLunarSolver(lunarAtlasLocalSolver_);

    connect(lunarAtlasPanel_, &LunarAtlasPanel::identifyRequested, this, [this] {
        onLunarAtlasIdentifyRequested(false);
    });
    connect(lunarAtlasPanel_, &LunarAtlasPanel::captureUtcRequested, this, &MainWindow::editLunarAtlasImageUtc);
    connect(lunarAtlasPanel_, &LunarAtlasPanel::clearOverlayRequested, this, [this] {
        clearLunarAtlas(false);
        lunarAtlasPanel_->setStatus("Overlay cleared", "Click Identify Moon when ready.");
    });
    connect(lunarAtlasPanel_, &LunarAtlasPanel::autoIdentifyToggled, this, [this](bool on) {
        const bool usesOnlineOnly = lunarAtlasPanel_
            && lunarAtlasPanel_->solverMode() == LunarAtlasSolverMode::SkySolverOnline;
        if (on && workspace_ == Workspace::LunarAtlas && session_->isRunning()
            && lunarAtlasTracker_.state() == AtlasTrackState::ReadyToSolve
            && (!usesOnlineOnly || !lunarAtlasClient_ || lunarAtlasClient_->rateLimitWaitSeconds() == 0))
        {
            lunarAtlasLastAutoSolve_ = std::chrono::steady_clock::now();
            lunarAtlasTracker_.markAutoSolveAttempted();
            onLunarAtlasIdentifyRequested(true);
        }
    });
    connect(lunarAtlasPanel_, &LunarAtlasPanel::filterChanged, this, [this](const LunarAtlasFilter&) {
        updateLunarAtlasOverlay(true);
        if (session_->recordingStatus().active && !lunarAtlasRecordingInvalidated_)
        {
            if (auto snap = currentLunarAtlasRecordingSnapshot())
                session_->setRecordingLunarAtlas(std::move(*snap));
        }
    });
    connect(lunarAtlasPanel_, &LunarAtlasPanel::showGuidingLockToggled, this, [this](bool) {
        syncLunarAtlasPreviewMode();
    });
    connect(lunarAtlasPanel_, &LunarAtlasPanel::featureListSelected, this, [this](const LunarFeature* feature) {
        const int index = findProjectedLunarFeatureIndex(lunarAtlasFeatures_, feature);
        if (index < 0)
        {
            lunarAtlasSelectedIndex_ = -1;
            if (lunarAtlasPopup_)
                lunarAtlasPopup_->hide();
            if (lunarAtlasPanel_)
            {
                lunarAtlasPanel_->setSelectedFeatureDetails(std::nullopt);
                lunarAtlasPanel_->setVisibleFeatures(lunarAtlasFeatures_, nullptr);
            }
            updateLunarAtlasOverlay(false);
            return;
        }
        lunarAtlasSelectedIndex_ = index;
        const LunarFeatureDetails details = buildLunarFeatureDetails(lunarAtlasFeatures_[static_cast<size_t>(index)]);
        lunarAtlasPanel_->setSelectedFeatureDetails(details);
        updateLunarAtlasOverlay(false);
        if (lunarAtlasPopup_ && lunarAtlasPopup_->isVisible())
        {
            lunarAtlasPopup_->setFeatureDetails(details);
            repositionLunarAtlasPopup();
        }
    });
    connect(lunarAtlasClient_, &LunarAtlasClient::solveStatusChanged, this, [this](const QString& status) {
        if (lunarAtlasPanel_)
            lunarAtlasPanel_->setStatus("Solving…", status);
    });
    connect(lunarAtlasClient_, &LunarAtlasClient::solveFinished, this, &MainWindow::onLunarAtlasSolveFinished);
    // Separate client for Flashes "Determine Lunar Coordinates" (created after
    // lunarAtlasClient_ so existing findChild<LunarAtlasClient*>() tests stay bound to Atlas).
    flashesLunarClient_ = new LunarAtlasClient(this);
    flashesLunarClient_->setObjectName("flashesLunarClient");
    connect(flashesLunarClient_, &LunarAtlasClient::solveStatusChanged, this, [this](const QString& status) {
        if (flashesSolveRunning_ && flashesPendingSkySolve_)
        {
            flashesSolveStatusText_ = status;
            updateFlashesLunarCoordsUi();
        }
    });
    connect(flashesLunarClient_, &LunarAtlasClient::solveFinished, this, &MainWindow::onFlashesSkySolverFinished);
    ui_->previewWidget->installEventFilter(this);
    connect(ui_->previewWidget, &PreviewWidget::cursorFrameMoved, this, &MainWindow::onLunarAtlasCursorMoved);
    connect(ui_->previewWidget, &PreviewWidget::atlasFeatureHovered, this, &MainWindow::onLunarAtlasFeatureHovered);
    connect(ui_->previewWidget, &PreviewWidget::atlasInspectClicked, this, &MainWindow::onLunarAtlasInspectClicked);
    connect(ui_->previewWidget, &PreviewWidget::viewChanged, this, [this](bool, double, QPointF) {
        repositionLunarAtlasPopup();
    });
    connect(ui_->previewWidget, &PreviewWidget::zoomChanged, this, [this](double, bool) {
        repositionLunarAtlasPopup();
    });
    syncLunarAtlasPreviewMode();
}

void MainWindow::setLunarMapDirectory(QString mapDir)
{
    if (lunarAtlasLocalSolver_)
        lunarAtlasLocalSolver_->setDefaultMapDirectory(std::move(mapDir));
}

void MainWindow::syncLunarAtlasPreviewMode()
{
    const bool atlasActive = (workspace_ == Workspace::LunarAtlas && target() != Target::Sky);
    if (!atlasActive && (lunarAtlasImage_ || lunarAtlasOpeningImage_))
    {
        if (lunarAtlasImage_)
            ui_->previewWidget->clear();
        lunarAtlasImage_.reset();
        clearLunarAtlas(false);
    }
    if (ui_ && ui_->previewWidget)
    {
        ui_->previewWidget->setAtlasInspectMode(atlasActive);
        ui_->previewWidget->setShowGuidingLock(atlasActive
            ? (!lunarAtlasImage_ && lunarAtlasPanel_ && lunarAtlasPanel_->showGuidingLock())
            : (!previewShowLockCheckBox_ || previewShowLockCheckBox_->isChecked()));
    }
    if (!atlasActive && lunarAtlasPopup_)
        lunarAtlasPopup_->hide();
}

bool MainWindow::canOpenLunarAtlasImage() const
{
    return workspace_ == Workspace::LunarAtlas && !session_->isRunning()
        && !session_->timeLapseFinalizing() && !startWhenRead_;
}

void MainWindow::chooseLunarAtlasImage()
{
    if (!canOpenLunarAtlasImage())
        return;
    const QString path = QFileDialog::getOpenFileName(this, "Open Moon image", {},
        "Moon images (*.png *.jpg *.jpeg *.tif *.tiff *.fit *.fits *.fts)");
    if (!path.isEmpty())
        openLunarAtlasImage(path);
}

void MainWindow::openLunarAtlasImage(QString path)
{
    if (!canOpenLunarAtlasImage())
        return;

    cancelLunarAtlasWork();
    const uint64_t gen = lunarAtlasSolveGen_.load(std::memory_order_acquire);
    lunarAtlasOpeningImage_ = true;
    const QString name = QFileInfo(path).fileName();
    lunarAtlasPanel_->setStatus("Opening image…", name);
    updateControls();

    queueLunarAtlasJob([this, gen, path = std::move(path), name] {
        LunarAtlasImage image;
        image.fileName = name;
        QString error;
        try
        {
            const QString suffix = QFileInfo(path).suffix().toLower();
            if (suffix == "fits" || suffix == "fit" || suffix == "fts")
            {
                FitsImage fits;
                std::optional<std::chrono::system_clock::time_point> capturedAt;
                if (readFitsStill(path, fits, capturedAt, error))
                {
                    image.pixels = prepareLunarAtlasFloatImage(fits.pixels, QSize(fits.width, fits.height),
                        fits.channels, image.preparedSolve.emplace());
                    if (capturedAt)
                        image.captureUtc = utcDateTime(*capturedAt);
                }
            }
            else if (suffix == "tif" || suffix == "tiff")
                image.pixels = readLunarAtlasTiff(path, error);
            else
            {
                QImageReader reader(path);
                reader.setDecideFormatFromContent(true);
                reader.setAutoTransform(true);
                if (!reader.canRead())
                    error = reader.errorString();
                else if (reader.format() != "png" && reader.format() != "jpeg")
                    error = QStringLiteral("Choose a PNG, JPEG, TIFF, or FITS image.");
                else
                {
                    image.pixels = reader.read();
                    if (image.pixels.isNull())
                        error = reader.errorString();
                    else
                        image.captureUtc = explicitCaptureUtc(image.pixels.text(QStringLiteral("DATE-OBS")));
                }
            }
            if (error.isEmpty() && (image.pixels.width() < 8 || image.pixels.height() < 8))
                error = QStringLiteral("The file must contain one usable image at least 8 pixels wide and high.");
        }
        catch (const std::exception& e)
        {
            error = QString::fromUtf8(e.what());
        }

        QMetaObject::invokeMethod(this, [this, gen, image = std::move(image), error]() mutable {
            if (gen != lunarAtlasSolveGen_.load(std::memory_order_acquire))
                return;
            lunarAtlasOpeningImage_ = false;
            if (!canOpenLunarAtlasImage())
            {
                updateControls();
                return;
            }
            if (!error.isEmpty())
            {
                lunarAtlasPanel_->setStatus("Could not open image", error);
                updateControls();
                return;
            }

            latestFrame_.reset();
            lunarAtlasImage_ = std::move(image);
            clearLunarAtlas(false);
            chooseDrawing(Drawing::None);
            ui_->previewWidget->clear();
            ui_->previewWidget->setAnchorBox(std::nullopt);
            ui_->previewWidget->setMask({});
            resetMeasurements();
            ui_->previewWidget->setFitToWindow();
            ui_->previewWidget->setImage(lunarAtlasImage_->pixels);
            histogramPanel_->clear();
            syncLunarAtlasPreviewMode();
            showLunarAtlasImageDetails();
        }, Qt::QueuedConnection);
    });
}

void MainWindow::editLunarAtlasImageUtc()
{
    if (!lunarAtlasImage_ || lunarAtlasOpeningImage_)
        return;
    const uint64_t gen = lunarAtlasSolveGen_.load(std::memory_order_acquire);
    bool accepted = false;
    const QString text = QInputDialog::getText(this, "Capture UTC",
        "Enter the capture time, for example 2026-01-15T20:30:00Z. Leave blank if unknown.",
        QLineEdit::Normal, lunarAtlasImage_->captureUtc.toString(Qt::ISODateWithMs), &accepted).trimmed();
    if (!accepted || !lunarAtlasImage_ || gen != lunarAtlasSolveGen_.load(std::memory_order_acquire))
        return;
    const QDateTime utc = explicitCaptureUtc(text);
    if (!text.isEmpty() && !utc.isValid())
    {
        showMessage("Enter an ISO date and time with Z or an explicit UTC offset.", 6000);
        return;
    }
    if (utc != lunarAtlasImage_->captureUtc)
    {
        lunarAtlasImage_->captureUtc = utc;
        clearLunarAtlas(false);
        showLunarAtlasImageDetails();
    }
}

void MainWindow::showLunarAtlasImageDetails()
{
    const auto& image = *lunarAtlasImage_;
    const QString time = image.captureUtc.isValid()
        ? image.captureUtc.toString(Qt::ISODateWithMs) : QStringLiteral("Unknown capture UTC");
    lunarAtlasPanel_->setStatus("Image ready", QString("%1 · %2 × %3 · %4")
        .arg(image.fileName).arg(image.pixels.width()).arg(image.pixels.height()).arg(time));
}

bool MainWindow::verifyBundledLunarSolver(QString* errorOut)
{
    const QString mapDir = defaultLunarMapDirectory(/*allowSourceFallback=*/false);
    if (mapDir.isEmpty())
    {
        if (errorOut)
            *errorOut = QStringLiteral("Packaged data/lunar_atlas maps not found beside executable.");
        return false;
    }
    LocalLunarSolver solver;
    if (!solver.loadMaps(mapDir, errorOut))
        return false;
    std::tm tm{};
    tm.tm_year = 2015 - 1900;
    tm.tm_mon = 12 - 1;
    tm.tm_mday = 21;
    tm.tm_hour = 16;
    tm.tm_min = 13;
    tm.tm_sec = 25;
#if defined(_WIN32)
    const auto utc = std::chrono::system_clock::from_time_t(_mkgmtime(&tm));
#else
    const auto utc = std::chrono::system_clock::from_time_t(timegm(&tm));
#endif
    const LunarEphemeris eph = computeLunarEphemeris(utc);
    MoonSolveStack stack;
    stack.width = stack.nativeWidth = 640;
    stack.height = stack.nativeHeight = 640;
    stack.stackedFrames = 1;
    stack.naturalJpegB64 = solver.renderSyntheticMoonJpeg(eph, 240.0, 640, 640, true, 18.0, 1);
    if (stack.naturalJpegB64.isEmpty())
    {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to render verification Moon image.");
        return false;
    }
    LocalLunarSolveOptions opts;
    opts.utc = utc;
    opts.timestampReliable = true;
    const LunarView view = solver.solve(stack, opts);
    if (!isAcceptableLunarSolution(view))
    {
        if (errorOut)
            *errorOut = QStringLiteral("Packaged local lunar solver verification failed: %1").arg(view.error);
        return false;
    }
    return true;
}

bool MainWindow::lunarAtlasCanIdentify() const
{
    if (workspace_ != Workspace::LunarAtlas || lunarAtlasOpeningImage_ || lunarAtlasStacking_
        || (lunarAtlasClient_ && lunarAtlasClient_->isBusy()))
        return false;
    if (lunarAtlasImage_)
        return true;
    if (!session_->isRunning() && !latestFrame_)
        return false;
    return lunarAtlasTracker_.canIdentify();
}

void MainWindow::cancelLunarAtlasWork()
{
    ++lunarAtlasSolveGen_;
    {
        std::lock_guard<std::mutex> lock(lunarAtlasWorkerMutex_);
        lunarAtlasPendingJob_ = nullptr;
    }
    lunarAtlasStacking_ = false;
    lunarAtlasOpeningImage_ = false;
    lunarAtlasPendingRef_.reset();
    if (lunarAtlasClient_)
        lunarAtlasClient_->cancel();
    if (lunarAtlasPanel_)
        lunarAtlasPanel_->setSolving(false);
}

void MainWindow::clearLunarAtlas(bool keepOverlay)
{
    cancelLunarAtlasWork();
    lunarAtlasTracker_.reset();
    lunarAtlasDriftDx_ = 0.0;
    lunarAtlasDriftDy_ = 0.0;
    lunarAtlasRenderedDriftDx_ = 0.0;
    lunarAtlasRenderedDriftDy_ = 0.0;
    lunarAtlasOverlayHidden_ = false;
    if (!keepOverlay)
    {
        lunarAtlasView_.reset();
        lunarAtlasFeatures_.clear();
        lunarAtlasHoveredIndex_ = -1;
        lunarAtlasSelectedIndex_ = -1;
        lunarAtlasLastCursorFramePos_.reset();
        if (lunarAtlasPopup_)
            lunarAtlasPopup_->hide();
        if (workspace_ == Workspace::LunarAtlas)
            ui_->previewWidget->setLunarAtlasOverlay(std::nullopt);
        if (lunarAtlasPanel_)
        {
            lunarAtlasPanel_->setStatus(lunarAtlasImage_ ? "Image ready" : "Open a Moon image or start preview.");
            lunarAtlasPanel_->setSolution(std::nullopt, resolvedObservingSite().arcsecPerPixel());
            lunarAtlasPanel_->setVisibleFeatures({}, nullptr);
            lunarAtlasPanel_->setSelectedFeatureDetails(std::nullopt);
            lunarAtlasPanel_->setTopographyNote({});
            lunarAtlasPanel_->setCursorReadout(std::nullopt, std::nullopt);
        }
    }
    updateControls();
}

void MainWindow::onLunarAtlasFrame(const FramePtr& frame)
{
    if (workspace_ != Workspace::LunarAtlas || lunarAtlasImage_ || !frame)
        return;

    const auto now = std::chrono::steady_clock::now();
    // Sample at most ~8 Hz so phase-correlation tracking uses <1% CPU.
    if (lunarAtlasLastSample_.time_since_epoch().count() != 0
        && std::chrono::duration<double>(now - lunarAtlasLastSample_).count() < 0.12)
    {
        return;
    }
    lunarAtlasLastSample_ = now;

    const AtlasTrackState prevState = lunarAtlasTracker_.state();
    const bool prevCanIdentify = lunarAtlasTracker_.canIdentify();
    const AtlasTrackUpdate upd = lunarAtlasTracker_.onFrame(frame, now);
    const bool wasHidden = lunarAtlasOverlayHidden_;
    const bool hasValidView = lunarAtlasView_ && lunarAtlasView_->valid;
    lunarAtlasOverlayHidden_ = hasValidView && !upd.overlayVisible;

    // Only keep Lunar Atlas recording annotations when the telescope stays settled/locked
    // throughout capture; panning or drifting off the locked field cancels the overlay export.
    if (session_->recordingStatus().active && !lunarAtlasRecordingInvalidated_)
    {
        if (upd.state == AtlasTrackState::Moving)
        {
            if (++lunarAtlasRecordingMovingSamples_ >= 2)
            {
                lunarAtlasRecordingInvalidated_ = true;
                session_->clearRecordingLunarAtlas("telescope moved during recording");
            }
        }
        else
        {
            lunarAtlasRecordingMovingSamples_ = 0;
            if (prevState == AtlasTrackState::Locked && upd.state != AtlasTrackState::Locked)
            {
                lunarAtlasRecordingInvalidated_ = true;
                session_->clearRecordingLunarAtlas("telescope drifted off locked field during recording");
            }
        }
    }

    if (upd.overlayVisible && hasValidView)
    {
        lunarAtlasDriftDx_ = upd.driftDx;
        lunarAtlasDriftDy_ = upd.driftDy;
        const double d = std::hypot(lunarAtlasDriftDx_ - lunarAtlasRenderedDriftDx_,
            lunarAtlasDriftDy_ - lunarAtlasRenderedDriftDy_);
        if (d >= 0.35 || wasHidden)
            updateLunarAtlasOverlay(false);
    }
    else if (wasHidden != lunarAtlasOverlayHidden_)
    {
        lunarAtlasHoveredIndex_ = -1;
        if (lunarAtlasPopup_)
            lunarAtlasPopup_->hide();
        ui_->previewWidget->setLunarAtlasOverlay(std::nullopt);
        if (lunarAtlasPanel_)
            lunarAtlasPanel_->setCursorReadout(std::nullopt, std::nullopt);
    }

    if (prevCanIdentify != upd.canIdentify)
        updateControls();

    const bool busy = lunarAtlasStacking_ || (lunarAtlasClient_ && lunarAtlasClient_->isBusy());
    if (!busy && lunarAtlasPanel_)
    {
        switch (upd.state)
        {
        case AtlasTrackState::Idle:
            lunarAtlasPanel_->setStatus("Idle", {});
            break;
        case AtlasTrackState::Moving:
            lunarAtlasPanel_->setStatus("Moving (slew detected)",
                QString("%1 px/s · waiting to settle").arg(upd.speedPxPerSec, 0, 'f', 1));
            break;
        case AtlasTrackState::Settling:
            lunarAtlasPanel_->setStatus(
                QString("Settling… (%1 / %2 s)")
                    .arg(upd.steadySeconds, 0, 'f', 1)
                    .arg(LunarAtlasTracker::kSettleDurationSec, 0, 'f', 1),
                QString("%1/%2 steady frames buffered")
                    .arg(upd.bufferedFrames)
                    .arg(LunarAtlasTracker::kMaxBufferedFrames));
            break;
        case AtlasTrackState::ReadyToSolve:
            lunarAtlasPanel_->setStatus("Settled · ready",
                QString("Steady %1 s · %2 steady frames buffered")
                    .arg(LunarAtlasTracker::kSettleDurationSec, 0, 'f', 1)
                    .arg(upd.bufferedFrames));
            break;
        case AtlasTrackState::Locked:
            lunarAtlasPanel_->setStatus("Locked (tracking live drift)",
                QString("Drift %1%2, %3%4 px · corr %5")
                    .arg(upd.driftDx >= 0 ? "+" : "").arg(upd.driftDx, 0, 'f', 1)
                    .arg(upd.driftDy >= 0 ? "+" : "").arg(upd.driftDy, 0, 'f', 1)
                    .arg(upd.correlation, 0, 'f', 2));
            break;
        }
    }

    // Automatic settle-triggered solve when enabled, attempting at most once per
    // settled view until the telescope moves again (and respecting SkySolver rate limits).
    if (upd.shouldAutoSolve && !busy && lunarAtlasPanel_ && lunarAtlasPanel_->autoIdentifyOnSettle())
    {
        const LunarAtlasSolverMode mode = lunarAtlasPanel_->solverMode();
        const bool onlineOnly = (mode == LunarAtlasSolverMode::SkySolverOnline);
        const int limitWait = (onlineOnly && lunarAtlasClient_) ? lunarAtlasClient_->rateLimitWaitSeconds() : 0;
        const double minCooldown = (mode == LunarAtlasSolverMode::LocalOffline) ? 2.0 : 7.0;
        const double sinceLast = lunarAtlasLastAutoSolve_.time_since_epoch().count() == 0
            ? 999.0
            : std::chrono::duration<double>(now - lunarAtlasLastAutoSolve_).count();
        if (limitWait > 0)
        {
            lunarAtlasPanel_->setStatus("Rate limit protection",
                QString("Waiting %1 s before next SkySolver request").arg(limitWait));
        }
        else if (sinceLast >= minCooldown)
        {
            lunarAtlasLastAutoSolve_ = now;
            lunarAtlasTracker_.markAutoSolveAttempted();
            onLunarAtlasIdentifyRequested(true);
        }
    }
}

void MainWindow::runLunarAtlasWorker()
{
    while (true)
    {
        std::function<void()> job;
        bool loadMapsOnly = false;
        std::shared_ptr<LocalLunarSolver> solver;
        {
            std::unique_lock<std::mutex> lock(lunarAtlasWorkerMutex_);
            lunarAtlasWorkerCv_.wait(lock, [this] {
                return lunarAtlasWorkerStop_
                    || static_cast<bool>(lunarAtlasPendingJob_)
                    || lunarAtlasMapLoadRequested_;
            });
            if (lunarAtlasWorkerStop_)
                return;
            if (lunarAtlasPendingJob_)
            {
                job = std::move(lunarAtlasPendingJob_);
                lunarAtlasPendingJob_ = nullptr;
            }
            else if (lunarAtlasMapLoadRequested_)
            {
                lunarAtlasMapLoadRequested_ = false;
                loadMapsOnly = true;
                solver = lunarAtlasLocalSolver_;
            }
        }
        if (job)
        {
            job();
        }
        else if (loadMapsOnly)
        {
            QString loadErr;
            const bool ok = solver ? solver->loadMaps({}, &loadErr) : false;
            {
                std::lock_guard<std::mutex> lock(lunarAtlasWorkerMutex_);
                lunarAtlasMapLoadInFlight_ = false;
            }
            QMetaObject::invokeMethod(this, [this, ok, loadErr] {
                onLunarMapsLoaded(ok, loadErr);
            }, Qt::QueuedConnection);
        }
    }
}

void MainWindow::queueLunarAtlasJob(std::function<void()> job)
{
    {
        std::lock_guard<std::mutex> lock(lunarAtlasWorkerMutex_);
        if (lunarAtlasWorkerStop_)
            return;
        lunarAtlasPendingJob_ = std::move(job);
        if (!lunarAtlasWorker_.joinable())
            lunarAtlasWorker_ = std::jthread([this] { runLunarAtlasWorker(); });
    }
    lunarAtlasWorkerCv_.notify_one();
}

void MainWindow::ensureLunarMapsLoadedAsync()
{
    if (!lunarAtlasLocalSolver_)
        return;
    if (lunarAtlasLocalSolver_->isReady())
    {
        if (lunarAtlasPanel_)
            lunarAtlasPanel_->setTopographyNote({});
        return;
    }
    {
        std::lock_guard<std::mutex> lock(lunarAtlasWorkerMutex_);
        if (lunarAtlasWorkerStop_ || lunarAtlasMapLoadInFlight_)
            return;
        lunarAtlasMapLoadInFlight_ = true;
        lunarAtlasMapLoadRequested_ = true;
        if (!lunarAtlasWorker_.joinable())
            lunarAtlasWorker_ = std::jthread([this] { runLunarAtlasWorker(); });
    }
    lunarAtlasWorkerCv_.notify_one();
}

void MainWindow::onLunarMapsLoaded(bool ok, const QString& error)
{
    if (workspace_ != Workspace::LunarAtlas || lunarAtlasOverlayHidden_
        || !lunarAtlasView_ || !lunarAtlasView_->valid)
    {
        return;
    }
    if (!ok)
    {
        if (lunarAtlasPanel_)
        {
            const QString reason = error.isEmpty()
                ? QStringLiteral("Bundled NASA LRO/LOLA maps could not be loaded.")
                : error;
            lunarAtlasPanel_->setTopographyNote(
                QStringLiteral("Topography unavailable: %1 Next solve will retry.").arg(reason));
        }
        return;
    }
    if (lunarAtlasPanel_)
        lunarAtlasPanel_->setTopographyNote({});
    if (lunarAtlasSelectedIndex_ >= 0
        && lunarAtlasSelectedIndex_ < static_cast<int>(lunarAtlasFeatures_.size()))
    {
        const LunarFeatureDetails details = buildLunarFeatureDetails(
            lunarAtlasFeatures_[static_cast<size_t>(lunarAtlasSelectedIndex_)]);
        if (lunarAtlasPanel_)
            lunarAtlasPanel_->setSelectedFeatureDetails(details);
        if (lunarAtlasPopup_ && lunarAtlasPopup_->isVisible())
        {
            lunarAtlasPopup_->setFeatureDetails(details);
            repositionLunarAtlasPopup();
        }
    }
    if (lunarAtlasLastCursorFramePos_)
        onLunarAtlasCursorMoved(lunarAtlasLastCursorFramePos_);
}

void MainWindow::onLunarAtlasIdentifyRequested(bool automatic)
{
    if (!lunarAtlasCanIdentify())
        return;

    const auto still = lunarAtlasImage_;
    std::vector<FramePtr> burst;
    if (!still)
    {
        burst = lunarAtlasTracker_.bufferedFrames();
        if (burst.empty() && latestFrame_)
            burst.push_back(latestFrame_);
        if (burst.empty())
        {
            showMessage("Wait for at least one lunar frame before identifying.", 4000);
            return;
        }
    }

    const LunarAtlasSolverMode mode = lunarAtlasPanel_
        ? lunarAtlasPanel_->solverMode()
        : LunarAtlasSolverMode::LocalOffline;
    const bool tryLocal = (mode != LunarAtlasSolverMode::SkySolverOnline);
    const ResolvedSite resolved = resolvedObservingSite(/*forStillImage=*/still.has_value());
    const ObservingSite site = resolved.site;
    // Still images pass the saved Site scale only as an optional local-solver
    // hint (blind multi-scale search still recovers if the photo has a different
    // scale), while omitting strict scale checks for online fallback/display.
    const std::optional<double> localScaleHint = resolved.arcsecPerPixel();
    const std::optional<double> scale = still ? std::nullopt : localScaleHint;

    FramePtr ref = still ? FramePtr{} : burst.back();
    lunarAtlasPendingRef_ = ref;
    lunarAtlasStacking_ = true;
    const uint64_t gen = ++lunarAtlasSolveGen_;
    if (lunarAtlasPanel_)
    {
        lunarAtlasPanel_->setSolving(true);
        if (still)
            lunarAtlasPanel_->setStatus(tryLocal ? "Solving locally (offline)…" : "Preparing image for SkySolver…",
                still->fileName);
        else
            lunarAtlasPanel_->setStatus(
                automatic ? "Auto-identifying…" : (tryLocal ? "Solving locally (offline)…" : "Stacking recent frames…"),
                tryLocal
                    ? QString("Aligning %1 frames & matching NASA LRO/LOLA maps").arg(burst.size())
                    : QString("Aligning %1 frames before contacting SkySolver").arg(burst.size()));
    }
    updateControls();

    // Queue the aligned stack (and offline solve when selected) on a single persistent
    // owned worker thread joined only in ~MainWindow(). Never join on the GUI thread
    // during Preview: incrementing lunarAtlasSolveGen_ cancels any active work and
    // overwriting lunarAtlasPendingJob_ supersedes any queued work immediately.
    std::shared_ptr<LocalLunarSolver> localSolver = lunarAtlasLocalSolver_;
    queueLunarAtlasJob([this, gen, mode, tryLocal, site, localScaleHint, scale, localSolver, still,
                         burst = std::move(burst), ref = std::move(ref)] {
        MoonSolveStack stack;
        std::optional<LunarView> localResult;
        QString workerError;
        try
        {
            if (still)
                stack = still->preparedSolve ? *still->preparedSolve : buildMoonSolveImage(still->pixels);
            else
                stack = buildMoonSolveStack(burst, *ref, /*includeGlareFlat=*/false, 30,
                    &lunarAtlasSolveGen_, gen);
            if (still && stack.naturalJpegB64.isEmpty() && stack.claheJpegB64.isEmpty())
                workerError = QStringLiteral("The image could not be prepared for solving.");
            else if (tryLocal && localSolver
                && lunarAtlasSolveGen_.load(std::memory_order_acquire) == gen)
            {
                LocalLunarSolveOptions opts;
                opts.arcsecPerPixel = localScaleHint;
                if (still)
                {
                    opts.timestampReliable = still->captureUtc.isValid();
                    if (opts.timestampReliable)
                        opts.utc = std::chrono::system_clock::time_point{
                            std::chrono::milliseconds{still->captureUtc.toMSecsSinceEpoch()}};
                }
                else
                {
                    opts.utc = ref->timestamp;
                    opts.timestampReliable = ref->timestampKnown && (ref->timestamp.time_since_epoch().count() != 0);
                    opts.observerLatDeg = site.latitudeDeg;
                    opts.observerLonDeg = site.longitudeDeg;
                }
                opts.activeGeneration = &lunarAtlasSolveGen_;
                opts.expectedGeneration = gen;
                localResult = localSolver->solve(stack, opts);
            }
        }
        catch (const std::exception& e)
        {
            workerError = QStringLiteral("Lunar solve error: %1").arg(QString::fromUtf8(e.what()));
        }
        catch (...)
        {
            workerError = QStringLiteral("Lunar solve failed with an unexpected error.");
        }

        if (lunarAtlasSolveGen_.load(std::memory_order_acquire) != gen)
            return;

        QMetaObject::invokeMethod(this, [this, gen, mode, scale, workerError,
                                         stack = std::move(stack),
                                         localResult = std::move(localResult)]() {
            if (gen != lunarAtlasSolveGen_.load(std::memory_order_acquire))
                return;
            lunarAtlasStacking_ = false;
            if (workspace_ != Workspace::LunarAtlas
                || (!session_->isRunning() && !latestFrame_ && !lunarAtlasImage_))
            {
                if (lunarAtlasPanel_) lunarAtlasPanel_->setSolving(false);
                updateControls();
                return;
            }
            if (!workerError.isEmpty())
            {
                LunarView errView;
                errView.error = workerError;
                onLunarAtlasSolveFinished(errView);
                return;
            }
            if (localResult)
            {
                if (isAcceptableLunarSolution(*localResult) || mode == LunarAtlasSolverMode::LocalOffline)
                {
                    onLunarAtlasSolveFinished(*localResult);
                    return;
                }
                if (lunarAtlasPanel_)
                {
                    lunarAtlasPanel_->setStatus("Falling back to SkySolver…",
                        "Local offline match unclear — querying skysolver.app");
                }
            }
            lunarAtlasClient_->solve(stack, scale);
        }, Qt::QueuedConnection);
    });
}

void MainWindow::onLunarAtlasSolveFinished(const LunarView& view)
{
    if (lunarAtlasPanel_)
        lunarAtlasPanel_->setSolving(false);
    updateControls();

    if (workspace_ != Workspace::LunarAtlas)
        return;

    const bool still = lunarAtlasImage_.has_value();
    const std::optional<double> arcsecPerPx = still ? std::nullopt : resolvedObservingSite().arcsecPerPixel();
    if (!view.valid)
    {
        if (lunarAtlasPanel_)
        {
            lunarAtlasPanel_->setStatus("Could not identify Moon",
                view.error.isEmpty() ? "No confident lunar match found." : view.error);
            lunarAtlasPanel_->setSolution(view, arcsecPerPx);
        }
        showMessage("Lunar Atlas: " + (view.error.isEmpty() ? QString("no Moon match found") : view.error), 5000);
        return;
    }

    const bool scaleOk = view.scaleConsistentWith(arcsecPerPx);
    if (!isAcceptableLunarSolution(view))
    {
        if (lunarAtlasPanel_)
        {
            lunarAtlasPanel_->setStatus("Low confidence match",
                QString("verdict %1 · conf %2 vs %3").arg(view.verdict).arg(view.confidence, 0, 'f', 3).arg(view.runnerUp, 0, 'f', 3));
            lunarAtlasPanel_->setSolution(view, arcsecPerPx);
        }
        return;
    }

    const FramePtr anchorRef = still ? nullptr : (lunarAtlasPendingRef_ ? lunarAtlasPendingRef_ : latestFrame_);
    const AtlasAnchorMatch match = anchorRef
        ? lunarAtlasTracker_.anchorToSolvedFrame(anchorRef, latestFrame_)
        : AtlasAnchorMatch{true, 0.0, 0.0, 1.0};
    lunarAtlasPendingRef_.reset();

    if (!match.matched)
    {
        lunarAtlasOverlayHidden_ = true;
        lunarAtlasHoveredIndex_ = -1;
        if (lunarAtlasPopup_)
            lunarAtlasPopup_->hide();
        if (workspace_ == Workspace::LunarAtlas)
            ui_->previewWidget->setLunarAtlasOverlay(std::nullopt);
        if (lunarAtlasPanel_)
        {
            lunarAtlasPanel_->setStatus("View changed while solving",
                QString("Waiting %1 s for a steady view before identifying again.")
                    .arg(LunarAtlasTracker::kSettleDurationSec, 0, 'f', 1));
            lunarAtlasPanel_->setCursorReadout(std::nullopt, std::nullopt);
        }
        updateControls();
        return;
    }

    lunarAtlasView_ = view;
    lunarAtlasDriftDx_ = match.driftDx;
    lunarAtlasDriftDy_ = match.driftDy;
    lunarAtlasOverlayHidden_ = false;
    lunarAtlasHoveredIndex_ = -1;
    lunarAtlasSelectedIndex_ = -1;
    if (lunarAtlasPopup_)
        lunarAtlasPopup_->hide();

    if (lunarAtlasPanel_)
    {
        lunarAtlasPanel_->setSolution(view, arcsecPerPx);
        lunarAtlasPanel_->setStatus(
            still ? "Image solved" : (scaleOk ? "Locked (tracking live drift)" : "Solved · scale mismatch warning"),
            QString("%1 (%2) · %3 km/px").arg(view.verdict, view.path).arg(view.scaleKmPerPx, 0, 'f', 3));
    }
    updateControls();
    updateLunarAtlasOverlay(false);
    if (!lunarAtlasFeatures_.empty())
    {
        lunarAtlasSelectedIndex_ = 0;
        if (lunarAtlasPanel_)
            lunarAtlasPanel_->setSelectedFeatureDetails(buildLunarFeatureDetails(lunarAtlasFeatures_.front()));
    }
    else if (lunarAtlasPanel_)
    {
        lunarAtlasPanel_->setSelectedFeatureDetails(std::nullopt);
    }
    updateLunarAtlasOverlay(true);
    // Online-only solves leave LocalLunarSolver's map snapshot unloaded on a fresh launch;
    // preload the bundled NASA LRO/LOLA maps off the GUI thread so topography populates too.
    ensureLunarMapsLoadedAsync();
    if (session_->recordingStatus().active && !lunarAtlasRecordingInvalidated_)
    {
        if (auto snap = currentLunarAtlasRecordingSnapshot())
            session_->setRecordingLunarAtlas(std::move(*snap));
    }
    const QString result = still ? QStringLiteral("Lunar Atlas image solved") : QStringLiteral("Lunar Atlas locked");
    showMessage(view.frameCenter
        ? QString("%1: center %2 (%3 km/px)").arg(result, formatSelenographicCoord(*view.frameCenter)).arg(view.scaleKmPerPx, 0, 'f', 2)
        : QString("%1 (%2 km/px)").arg(result).arg(view.scaleKmPerPx, 0, 'f', 2), 5000);
}

void MainWindow::updateLunarAtlasOverlay(bool rebuildFeatureList)
{
    if (workspace_ != Workspace::LunarAtlas)
        return;
    const QSize size = lunarAtlasImage_ ? lunarAtlasImage_->pixels.size() : QSize(lastFrameWidth_, lastFrameHeight_);
    if (lunarAtlasOverlayHidden_ || !lunarAtlasView_ || !lunarAtlasView_->valid || size.isEmpty())
    {
        if (lunarAtlasPopup_)
            lunarAtlasPopup_->hide();
        ui_->previewWidget->setLunarAtlasOverlay(std::nullopt);
        return;
    }
    const LunarFeature* prevSelectedFeature =
        (lunarAtlasSelectedIndex_ >= 0 && lunarAtlasSelectedIndex_ < static_cast<int>(lunarAtlasFeatures_.size()))
            ? lunarAtlasFeatures_[static_cast<size_t>(lunarAtlasSelectedIndex_)].feature
            : nullptr;
    const LunarFeature* prevHoveredFeature =
        (lunarAtlasHoveredIndex_ >= 0 && lunarAtlasHoveredIndex_ < static_cast<int>(lunarAtlasFeatures_.size()))
            ? lunarAtlasFeatures_[static_cast<size_t>(lunarAtlasHoveredIndex_)].feature
            : nullptr;
    std::vector<const LunarFeature*> prevOrder;
    prevOrder.reserve(lunarAtlasFeatures_.size());
    for (const auto& pf : lunarAtlasFeatures_)
        prevOrder.push_back(pf.feature);

    const LunarAtlasFilter filter = lunarAtlasPanel_ ? lunarAtlasPanel_->filter() : LunarAtlasFilter{};
    lunarAtlasFeatures_ = projectVisibleLunarFeatures(
        *lunarAtlasView_, size.width(), size.height(), filter,
        lunarAtlasDriftDx_, lunarAtlasDriftDy_, 42);

    lunarAtlasHoveredIndex_ = findProjectedLunarFeatureIndex(lunarAtlasFeatures_, prevHoveredFeature);
    lunarAtlasSelectedIndex_ = findProjectedLunarFeatureIndex(lunarAtlasFeatures_, prevSelectedFeature);
    const LunarFeature* activeSelectedFeature =
        (lunarAtlasSelectedIndex_ >= 0 && lunarAtlasSelectedIndex_ < static_cast<int>(lunarAtlasFeatures_.size()))
            ? lunarAtlasFeatures_[static_cast<size_t>(lunarAtlasSelectedIndex_)].feature
            : nullptr;

    if (prevSelectedFeature && !activeSelectedFeature)
    {
        if (lunarAtlasPopup_)
            lunarAtlasPopup_->hide();
        if (lunarAtlasPanel_)
            lunarAtlasPanel_->setSelectedFeatureDetails(std::nullopt);
    }

    bool listChanged = (prevOrder.size() != lunarAtlasFeatures_.size());
    if (!listChanged)
    {
        for (size_t i = 0; i < prevOrder.size(); ++i)
        {
            if (prevOrder[i] != lunarAtlasFeatures_[i].feature)
            {
                listChanged = true;
                break;
            }
        }
    }

    LunarAtlasOverlay overlay;
    overlay.view = *lunarAtlasView_;
    overlay.shiftDx = lunarAtlasDriftDx_;
    overlay.shiftDy = lunarAtlasDriftDy_;
    overlay.filter = filter;
    overlay.features = lunarAtlasFeatures_;
    overlay.hoveredIndex = lunarAtlasHoveredIndex_;
    overlay.selectedIndex = lunarAtlasSelectedIndex_;
    lunarAtlasRenderedDriftDx_ = lunarAtlasDriftDx_;
    lunarAtlasRenderedDriftDy_ = lunarAtlasDriftDy_;
    ui_->previewWidget->setLunarAtlasOverlay(std::move(overlay));

    if ((rebuildFeatureList || listChanged) && lunarAtlasPanel_)
        lunarAtlasPanel_->setVisibleFeatures(lunarAtlasFeatures_, activeSelectedFeature);
    repositionLunarAtlasPopup();
}

LunarFeatureDetails MainWindow::buildLunarFeatureDetails(const ProjectedLunarFeature& pf) const
{
    LunarFeatureDetails details;
    details.projected = pf;
    if (!pf.feature)
        return details;
    const LunarFeature& f = *pf.feature;
    if (lunarAtlasLocalSolver_ && lunarAtlasLocalSolver_->isReady())
    {
        details.surface = lunarAtlasLocalSolver_->inspectRegion(
            f.lonDeg, f.latDeg, f.diameterKm,
            lunarAtlasView_ ? &*lunarAtlasView_ : nullptr);
    }
    const double reliefOrDepth = (details.surface.valid && details.surface.reliefKm > 0.05)
        ? details.surface.reliefKm
        : f.depthKm;
    if (lunarAtlasView_)
        details.solar = computeLunarFeatureSolarInfo(*lunarAtlasView_, f.lonDeg, f.latDeg, reliefOrDepth);
    else
        details.solar = computeLunarFeatureSolarInfo(LunarView{}, f.lonDeg, f.latDeg, reliefOrDepth);
    details.nearby = nearestLunarFeatures(f.lonDeg, f.latDeg, &f, 3);
    return details;
}

void MainWindow::repositionLunarAtlasPopup()
{
    if (!lunarAtlasPopup_ || !lunarAtlasPopup_->isVisible() || !ui_ || !ui_->previewWidget)
        return;
    if (lunarAtlasSelectedIndex_ < 0 || lunarAtlasSelectedIndex_ >= static_cast<int>(lunarAtlasFeatures_.size()))
    {
        lunarAtlasPopup_->hide();
        return;
    }
    const QPointF fp = lunarAtlasFeatures_[static_cast<size_t>(lunarAtlasSelectedIndex_)].position;
    if (const auto anchor = ui_->previewWidget->frameToWidget(fp))
        lunarAtlasPopup_->positionNear(*anchor, ui_->previewWidget->rect());
}

void MainWindow::onLunarAtlasFeatureHovered(int featureIndex)
{
    if (workspace_ != Workspace::LunarAtlas || lunarAtlasOverlayHidden_
        || !lunarAtlasView_ || !lunarAtlasView_->valid)
        return;
    if (featureIndex < -1 || featureIndex >= static_cast<int>(lunarAtlasFeatures_.size()))
        featureIndex = -1;
    if (featureIndex != lunarAtlasHoveredIndex_)
    {
        lunarAtlasHoveredIndex_ = featureIndex;
        updateLunarAtlasOverlay(false);
    }
}

void MainWindow::onLunarAtlasCursorMoved(std::optional<QPoint> framePos)
{
    lunarAtlasLastCursorFramePos_ = framePos;
    if (workspace_ != Workspace::LunarAtlas || lunarAtlasOverlayHidden_
        || !lunarAtlasView_ || !lunarAtlasView_->valid || !lunarAtlasPanel_)
        return;
    if (!framePos)
    {
        lunarAtlasPanel_->setCursorReadout(std::nullopt, std::nullopt);
        if (lunarAtlasHoveredIndex_ != -1)
        {
            lunarAtlasHoveredIndex_ = -1;
            updateLunarAtlasOverlay(false);
        }
        return;
    }
    const auto coord = lunarAtlasView_->unproject(framePos->x(), framePos->y(), lunarAtlasDriftDx_, lunarAtlasDriftDy_);
    const auto sunEl = coord ? lunarAtlasView_->solarElevationDeg(coord->lonDeg, coord->latDeg) : std::nullopt;
    const auto elevKm = (coord && lunarAtlasLocalSolver_ && lunarAtlasLocalSolver_->isReady())
        ? lunarAtlasLocalSolver_->sampleElevationKm(coord->lonDeg, coord->latDeg)
        : std::nullopt;
    const int nearIdx = (lunarAtlasHoveredIndex_ >= 0
        && lunarAtlasHoveredIndex_ < static_cast<int>(lunarAtlasFeatures_.size()))
        ? lunarAtlasHoveredIndex_
        : -1;
    const QString nearName = (nearIdx >= 0 && lunarAtlasFeatures_[static_cast<size_t>(nearIdx)].feature)
        ? QString::fromUtf8(lunarAtlasFeatures_[static_cast<size_t>(nearIdx)].feature->name)
        : QString{};
    lunarAtlasPanel_->setCursorReadout(coord, sunEl, nearName, elevKm);
}

void MainWindow::onLunarAtlasInspectClicked(std::optional<QPoint> framePos, QPointF widgetPos, int featureIndex)
{
    if (workspace_ != Workspace::LunarAtlas || lunarAtlasOverlayHidden_
        || !lunarAtlasView_ || !lunarAtlasView_->valid)
    {
        if (lunarAtlasPopup_)
            lunarAtlasPopup_->hide();
        return;
    }
    if (featureIndex >= 0 && featureIndex < static_cast<int>(lunarAtlasFeatures_.size()))
    {
        lunarAtlasSelectedIndex_ = featureIndex;
        const LunarFeatureDetails details = buildLunarFeatureDetails(lunarAtlasFeatures_[static_cast<size_t>(featureIndex)]);
        if (lunarAtlasPanel_)
        {
            lunarAtlasPanel_->setSelectedFeatureDetails(details);
            lunarAtlasPanel_->setVisibleFeatures(lunarAtlasFeatures_,
                lunarAtlasFeatures_[static_cast<size_t>(featureIndex)].feature);
        }
        updateLunarAtlasOverlay(false);
        if (lunarAtlasPopup_)
        {
            lunarAtlasPopup_->setFeatureDetails(details);
            const auto anchor = ui_->previewWidget->frameToWidget(
                lunarAtlasFeatures_[static_cast<size_t>(featureIndex)].position);
            lunarAtlasPopup_->positionNear(anchor.value_or(widgetPos), ui_->previewWidget->rect());
            lunarAtlasPopup_->show();
            lunarAtlasPopup_->raise();
        }
        return;
    }
    if (lunarAtlasPopup_)
        lunarAtlasPopup_->hide();
    if (framePos)
        onLunarAtlasCursorMoved(framePos);
}

bool MainWindow::onLunarAtlasPositionClicked(QPoint framePos)
{
    if (workspace_ != Workspace::LunarAtlas || lunarAtlasOverlayHidden_
        || !lunarAtlasView_ || !lunarAtlasView_->valid)
        return false;
    const int hit = hitTestLunarFeature(lunarAtlasFeatures_, QPointF(framePos.x(), framePos.y()), 30.0);
    if (hit >= 0)
    {
        const QPointF wPos = ui_->previewWidget->frameToWidget(QPointF(framePos.x(), framePos.y())).value_or(QPointF());
        onLunarAtlasInspectClicked(framePos, wPos, hit);
        return true;
    }
    return false;
}

std::optional<LunarAtlasRecordingSnapshot> MainWindow::currentLunarAtlasRecordingSnapshot() const
{
    if (workspace_ != Workspace::LunarAtlas || lunarAtlasImage_
        || !lunarAtlasPanel_ || !lunarAtlasPanel_->saveWithRecording()
        || !lunarAtlasView_ || !lunarAtlasView_->valid || lunarAtlasRecordingInvalidated_
        || lunarAtlasTracker_.state() != AtlasTrackState::Locked)
    {
        return std::nullopt;
    }

    QImage base = ui_->previewWidget ? ui_->previewWidget->image() : QImage{};
    if (base.isNull() && latestFrame_)
    {
        const DisplaySettings ds = displayPanel_ ? displayPanel_->displaySettings() : DisplaySettings{};
        base = frameToPreviewImage(*latestFrame_, ds);
    }
    if (base.isNull())
        return std::nullopt;

    const LunarAtlasFilter filter = lunarAtlasPanel_->filter();
    LunarAtlasRecordingSnapshot snap;
    snap.baseImage = base.copy();
    snap.overlay.view = *lunarAtlasView_;
    snap.overlay.shiftDx = lunarAtlasDriftDx_;
    snap.overlay.shiftDy = lunarAtlasDriftDy_;
    snap.overlay.filter = filter;
    snap.overlay.features = projectVisibleLunarFeatures(
        *lunarAtlasView_, base.width(), base.height(), filter,
        lunarAtlasDriftDx_, lunarAtlasDriftDy_, 42);
    snap.arcsecPerPixel = resolvedObservingSite().arcsecPerPixel();
    if (latestFrame_ && latestFrame_->timestampKnown) snap.capturedAt = latestFrame_->timestamp;
    else if (latestFrame_) snap.relativeSeconds = sourceOffsetText(latestFrame_->timestamp);
    return snap;
}
