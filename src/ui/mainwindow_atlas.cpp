#include "ui/mainwindow.h"
#include "ui_mainwindow.h"

#include "display/local_lunar_solver.h"
#include "display/preview_image.h"
#include "ui/display_panel.h"
#include "ui/lunar_atlas_client.h"
#include "ui/lunar_atlas_panel.h"
#include "ui/preview_widget.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QMetaObject>
#include <QtCore/QPointer>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QMenu>
#include <QtWidgets/QPushButton>

#include <cmath>
#include <thread>

void MainWindow::setupLunarAtlasPanel()
{
    lunarAtlasPanel_ = new LunarAtlasPanel(this);
    lunarAtlasDock_ = new QDockWidget("Lunar Atlas", this);
    lunarAtlasDock_->setObjectName("lunarAtlasDock");
    lunarAtlasDock_->setWidget(lunarAtlasPanel_);
    addDockWidget(Qt::RightDockWidgetArea, lunarAtlasDock_);
    if (detectionDock_)
        tabifyDockWidget(detectionDock_, lunarAtlasDock_);
    if (viewMenu_)
        viewMenu_->addAction(lunarAtlasDock_->toggleViewAction());

    lunarAtlasClient_ = new LunarAtlasClient(this);
    lunarAtlasLocalSolver_ = std::make_shared<LocalLunarSolver>();

    connect(lunarAtlasPanel_, &LunarAtlasPanel::identifyRequested, this, [this] {
        onLunarAtlasIdentifyRequested(false);
    });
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
    connect(lunarAtlasPanel_, &LunarAtlasPanel::featureListSelected, this, [this](int index) {
        if (index < 0 || index >= static_cast<int>(lunarAtlasFeatures_.size()))
            return;
        lunarAtlasSelectedIndex_ = index;
        lunarAtlasPanel_->setSelectedFeature(lunarAtlasFeatures_[static_cast<size_t>(index)]);
        updateLunarAtlasOverlay(false);
    });
    connect(lunarAtlasClient_, &LunarAtlasClient::solveStatusChanged, this, [this](const QString& status) {
        if (lunarAtlasPanel_)
            lunarAtlasPanel_->setStatus("Solving…", status);
    });
    connect(lunarAtlasClient_, &LunarAtlasClient::solveFinished, this, &MainWindow::onLunarAtlasSolveFinished);
    connect(ui_->previewWidget, &PreviewWidget::cursorFrameMoved, this, &MainWindow::onLunarAtlasCursorMoved);
}

bool MainWindow::lunarAtlasCanIdentify() const
{
    if (lunarAtlasStacking_ || (lunarAtlasClient_ && lunarAtlasClient_->isBusy()))
        return false;
    if (!session_->isRunning() && !latestFrame_)
        return false;
    const AtlasTrackState st = lunarAtlasTracker_.state();
    return st == AtlasTrackState::ReadyToSolve || st == AtlasTrackState::Locked;
}

void MainWindow::clearLunarAtlas(bool keepOverlay)
{
    ++lunarAtlasSolveGen_;
    lunarAtlasStacking_ = false;
    lunarAtlasPendingRef_.reset();
    if (lunarAtlasClient_)
        lunarAtlasClient_->cancel();
    lunarAtlasTracker_.reset();
    lunarAtlasDriftDx_ = 0.0;
    lunarAtlasDriftDy_ = 0.0;
    lunarAtlasDimmed_ = false;
    lunarAtlasOverlayHidden_ = false;
    if (!keepOverlay)
    {
        lunarAtlasView_.reset();
        lunarAtlasFeatures_.clear();
        lunarAtlasHoveredIndex_ = -1;
        lunarAtlasSelectedIndex_ = -1;
        ui_->previewWidget->setLunarAtlasOverlay(std::nullopt);
        if (lunarAtlasPanel_)
        {
            lunarAtlasPanel_->setSolution(std::nullopt, savedSite().arcsecPerPixel());
            lunarAtlasPanel_->setVisibleFeatures({}, -1);
            lunarAtlasPanel_->setSelectedFeature(std::nullopt);
            lunarAtlasPanel_->setCursorReadout(std::nullopt, std::nullopt);
        }
    }
    if (lunarAtlasPanel_)
    {
        lunarAtlasPanel_->setSolving(false);
        lunarAtlasPanel_->setIdentifyAllowed(false);
    }
    updateControls();
}

void MainWindow::onLunarAtlasFrame(const FramePtr& frame)
{
    if (workspace_ != Workspace::LunarAtlas || !frame)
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
    const bool prevCanIdentify = (prevState == AtlasTrackState::ReadyToSolve || prevState == AtlasTrackState::Locked);
    const AtlasTrackUpdate upd = lunarAtlasTracker_.onFrame(frame, now);
    const bool wasHidden = lunarAtlasOverlayHidden_;
    const bool hasValidView = lunarAtlasView_ && lunarAtlasView_->valid;
    lunarAtlasDimmed_ = false;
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
        const double d = std::hypot(upd.driftDx - lunarAtlasDriftDx_, upd.driftDy - lunarAtlasDriftDy_);
        lunarAtlasDriftDx_ = upd.driftDx;
        lunarAtlasDriftDy_ = upd.driftDy;
        if (d >= 0.35 || wasHidden)
            updateLunarAtlasOverlay(false);
    }
    else if (wasHidden != lunarAtlasOverlayHidden_)
    {
        lunarAtlasHoveredIndex_ = -1;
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

void MainWindow::onLunarAtlasIdentifyRequested(bool automatic)
{
    if (!lunarAtlasCanIdentify())
        return;

    std::vector<FramePtr> burst = lunarAtlasTracker_.bufferedFrames();
    if (burst.empty() && latestFrame_)
        burst.push_back(latestFrame_);
    if (burst.empty())
    {
        showMessage("Wait for at least one lunar frame before identifying.", 4000);
        return;
    }

    const LunarAtlasSolverMode mode = lunarAtlasPanel_
        ? lunarAtlasPanel_->solverMode()
        : LunarAtlasSolverMode::LocalOffline;
    const bool tryLocal = (mode != LunarAtlasSolverMode::SkySolverOnline);
    const ObservingSite site = savedSite();

    FramePtr ref = burst.back();
    lunarAtlasPendingRef_ = ref;
    lunarAtlasStacking_ = true;
    const uint64_t gen = ++lunarAtlasSolveGen_;
    if (lunarAtlasPanel_)
    {
        lunarAtlasPanel_->setSolving(true);
        lunarAtlasPanel_->setStatus(
            automatic ? "Auto-identifying…" : (tryLocal ? "Solving locally (offline)…" : "Stacking recent frames…"),
            tryLocal
                ? QString("Aligning %1 frames & matching NASA LRO/LOLA maps").arg(burst.size())
                : QString("Aligning %1 frames before contacting SkySolver").arg(burst.size()));
    }
    updateControls();

    // Build aligned stack (and run offline solver when selected) off the GUI thread
    // so live preview never stutters.
    QPointer<MainWindow> self(this);
    QCoreApplication* app = QCoreApplication::instance();
    std::shared_ptr<LocalLunarSolver> localSolver = lunarAtlasLocalSolver_;
    std::thread([self, app, gen, mode, tryLocal, site, localSolver,
                 burst = std::move(burst), ref = std::move(ref)]() mutable {
        MoonSolveStack stack = buildMoonSolveStack(burst, *ref, /*includeGlareFlat=*/false, 30);
        std::optional<LunarView> localResult;
        if (tryLocal && localSolver)
        {
            LocalLunarSolveOptions opts;
            opts.utc = ref->timestamp;
            opts.timestampReliable = (ref->timestamp.time_since_epoch().count() != 0);
            opts.arcsecPerPixel = site.arcsecPerPixel();
            opts.observerLatDeg = site.latitudeDeg;
            opts.observerLonDeg = site.longitudeDeg;
            localResult = localSolver->solve(stack, opts);
        }
        if (!app)
            return;
        QMetaObject::invokeMethod(app, [self, gen, mode, site, stack = std::move(stack), localResult = std::move(localResult)]() {
            if (!self || gen != self->lunarAtlasSolveGen_)
                return;
            self->lunarAtlasStacking_ = false;
            if ((!self->session_->isRunning() && !self->latestFrame_) || self->workspace_ != Workspace::LunarAtlas)
            {
                if (self->lunarAtlasPanel_) self->lunarAtlasPanel_->setSolving(false);
                self->updateControls();
                return;
            }
            if (localResult)
            {
                const bool localOk = localResult->valid
                    && (localResult->solved
                        || (localResult->confidence >= 0.35
                            && localResult->confidence >= 2.0 * std::max(localResult->runnerUp, 0.001)));
                if (localOk || mode == LunarAtlasSolverMode::LocalOffline)
                {
                    self->onLunarAtlasSolveFinished(*localResult);
                    return;
                }
                if (self->lunarAtlasPanel_)
                {
                    self->lunarAtlasPanel_->setStatus("Falling back to SkySolver…",
                        "Local offline match unclear — querying skysolver.app");
                }
            }
            self->lunarAtlasClient_->solve(stack, site.arcsecPerPixel());
        }, Qt::QueuedConnection);
    }).detach();
}

void MainWindow::onLunarAtlasSolveFinished(const LunarView& view)
{
    if (lunarAtlasPanel_)
        lunarAtlasPanel_->setSolving(false);
    updateControls();

    if (workspace_ != Workspace::LunarAtlas)
        return;

    const std::optional<double> arcsecPerPx = savedSite().arcsecPerPixel();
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
    const bool acceptable = view.solved
        || (view.confidence >= 0.15 && view.confidence >= 2.2 * std::max(view.runnerUp, 0.001));
    if (!acceptable)
    {
        if (lunarAtlasPanel_)
        {
            lunarAtlasPanel_->setStatus("Low confidence match",
                QString("verdict %1 · conf %2 vs %3").arg(view.verdict).arg(view.confidence, 0, 'f', 3).arg(view.runnerUp, 0, 'f', 3));
            lunarAtlasPanel_->setSolution(view, arcsecPerPx);
        }
        return;
    }

    const AtlasAnchorMatch match = lunarAtlasPendingRef_
        ? lunarAtlasTracker_.anchorToSolvedFrame(lunarAtlasPendingRef_, latestFrame_)
        : AtlasAnchorMatch{true, 0.0, 0.0, 1.0};
    lunarAtlasPendingRef_.reset();

    if (!match.matched)
    {
        lunarAtlasOverlayHidden_ = true;
        lunarAtlasHoveredIndex_ = -1;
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
    lunarAtlasDimmed_ = false;
    lunarAtlasOverlayHidden_ = false;
    lunarAtlasHoveredIndex_ = -1;
    lunarAtlasSelectedIndex_ = -1;

    if (lunarAtlasPanel_)
    {
        lunarAtlasPanel_->setSolution(view, arcsecPerPx);
        lunarAtlasPanel_->setStatus(
            scaleOk ? "Locked (tracking live drift)" : "Solved · scale mismatch warning",
            QString("%1 (%2) · %3 km/px").arg(view.verdict, view.path).arg(view.scaleKmPerPx, 0, 'f', 3));
    }
    updateControls();
    updateLunarAtlasOverlay(true);
    if (!lunarAtlasFeatures_.empty())
    {
        lunarAtlasSelectedIndex_ = 0;
        if (lunarAtlasPanel_)
            lunarAtlasPanel_->setSelectedFeature(lunarAtlasFeatures_.front());
        updateLunarAtlasOverlay(false);
    }
    if (session_->recordingStatus().active && !lunarAtlasRecordingInvalidated_)
    {
        if (auto snap = currentLunarAtlasRecordingSnapshot())
            session_->setRecordingLunarAtlas(std::move(*snap));
    }
    showMessage(view.frameCenter
        ? QString("Lunar Atlas locked: center %1 (%2 km/px)").arg(formatSelenographicCoord(*view.frameCenter)).arg(view.scaleKmPerPx, 0, 'f', 2)
        : QString("Lunar Atlas locked (%1 km/px)").arg(view.scaleKmPerPx, 0, 'f', 2), 5000);
}

void MainWindow::updateLunarAtlasOverlay(bool rebuildFeatureList)
{
    if (workspace_ != Workspace::LunarAtlas || lunarAtlasOverlayHidden_
        || !lunarAtlasView_ || !lunarAtlasView_->valid || lastFrameWidth_ <= 0 || lastFrameHeight_ <= 0)
    {
        ui_->previewWidget->setLunarAtlasOverlay(std::nullopt);
        return;
    }
    const LunarAtlasFilter filter = lunarAtlasPanel_ ? lunarAtlasPanel_->filter() : LunarAtlasFilter{};
    lunarAtlasFeatures_ = projectVisibleLunarFeatures(
        *lunarAtlasView_, lastFrameWidth_, lastFrameHeight_, filter,
        lunarAtlasDriftDx_, lunarAtlasDriftDy_, 42);
    if (lunarAtlasHoveredIndex_ >= static_cast<int>(lunarAtlasFeatures_.size()))
        lunarAtlasHoveredIndex_ = -1;
    if (lunarAtlasSelectedIndex_ >= static_cast<int>(lunarAtlasFeatures_.size()))
        lunarAtlasSelectedIndex_ = -1;

    LunarAtlasOverlay overlay;
    overlay.view = *lunarAtlasView_;
    overlay.shiftDx = lunarAtlasDriftDx_;
    overlay.shiftDy = lunarAtlasDriftDy_;
    overlay.dimmed = lunarAtlasDimmed_;
    overlay.filter = filter;
    overlay.features = lunarAtlasFeatures_;
    overlay.hoveredIndex = lunarAtlasHoveredIndex_;
    overlay.selectedIndex = lunarAtlasSelectedIndex_;
    ui_->previewWidget->setLunarAtlasOverlay(std::move(overlay));

    if (rebuildFeatureList && lunarAtlasPanel_)
        lunarAtlasPanel_->setVisibleFeatures(lunarAtlasFeatures_, lunarAtlasSelectedIndex_);
}

void MainWindow::onLunarAtlasCursorMoved(std::optional<QPoint> framePos)
{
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
    const int hit = hitTestLunarFeature(lunarAtlasFeatures_, QPointF(framePos->x(), framePos->y()), 26.0);
    const QString nearName = (hit >= 0 && lunarAtlasFeatures_[static_cast<size_t>(hit)].feature)
        ? QString::fromUtf8(lunarAtlasFeatures_[static_cast<size_t>(hit)].feature->name)
        : QString{};
    lunarAtlasPanel_->setCursorReadout(coord, sunEl, nearName);

    if (hit != lunarAtlasHoveredIndex_)
    {
        lunarAtlasHoveredIndex_ = hit;
        if (hit >= 0)
            lunarAtlasPanel_->setSelectedFeature(lunarAtlasFeatures_[static_cast<size_t>(hit)]);
        else if (lunarAtlasSelectedIndex_ >= 0 && lunarAtlasSelectedIndex_ < static_cast<int>(lunarAtlasFeatures_.size()))
            lunarAtlasPanel_->setSelectedFeature(lunarAtlasFeatures_[static_cast<size_t>(lunarAtlasSelectedIndex_)]);
        updateLunarAtlasOverlay(false);
    }
}

bool MainWindow::onLunarAtlasPositionClicked(QPoint framePos)
{
    if (workspace_ != Workspace::LunarAtlas || lunarAtlasOverlayHidden_
        || !lunarAtlasView_ || !lunarAtlasView_->valid)
        return false;
    const int hit = hitTestLunarFeature(lunarAtlasFeatures_, QPointF(framePos.x(), framePos.y()), 30.0);
    if (hit >= 0)
    {
        lunarAtlasSelectedIndex_ = hit;
        if (lunarAtlasPanel_)
        {
            lunarAtlasPanel_->setSelectedFeature(lunarAtlasFeatures_[static_cast<size_t>(hit)]);
            lunarAtlasPanel_->setVisibleFeatures(lunarAtlasFeatures_, lunarAtlasSelectedIndex_);
        }
        updateLunarAtlasOverlay(false);
        return true;
    }
    return false;
}

std::optional<LunarAtlasRecordingSnapshot> MainWindow::currentLunarAtlasRecordingSnapshot() const
{
    if (workspace_ != Workspace::LunarAtlas || !lunarAtlasPanel_ || !lunarAtlasPanel_->saveWithRecording()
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
    snap.overlay.dimmed = false;
    snap.overlay.filter = filter;
    snap.overlay.features = projectVisibleLunarFeatures(
        *lunarAtlasView_, base.width(), base.height(), filter,
        lunarAtlasDriftDx_, lunarAtlasDriftDy_, 42);
    snap.arcsecPerPixel = savedSite().arcsecPerPixel();
    snap.capturedAt = std::chrono::system_clock::now();
    return snap;
}
