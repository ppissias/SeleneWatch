#include "ui/mainwindow.h"
#include "ui/focus_run.h"
#include "ui/gaia_account_dialog.h"
#include "ui/occultation_dialog.h"
#include "ui/occultation_watch.h"
#include "ui_mainwindow.h"
#include "ui/measure_panel.h"
#include "ui/capture_storage_dialog.h"
#include "ui/batch_scan_dialog.h"
#include "ui/detection_panel.h"
#include "ui/display_panel.h"
#include "ui/widgets/elided_label.h"
#include "ui/widgets/flow_layout.h"
#include "ui/widgets/control_help.h"
#include "ui/widgets/timelapse_stack_strip.h"
#include "ui/histogram_panel.h"
#include "ui/live_agent.h"
#include "ui/guiding_panel.h"
#include "ui/lunar_atlas_client.h"
#include "ui/lunar_atlas_panel.h"
#include "ui/timelapse_panel.h"
#include "ui/resharpen_dialog.h"
#include "ui/manual_dialog.h"
#include "ui/tips_dialog.h"
#include "ui/tool_marks.h"
#include "ui/acknowledgements_dialog.h"
#include "ui/collab_dialog.h"
#include "ui/release_checker.h"
#include "ui/widgets/wheel_guard.h"
#include "ui/cameras/camera_panel.h"
#include "ui/cameras/camera_support_dialog.h"
#include "ui/cameras/playerone_camera_panel.h"
#include "ui/cameras/simulated_camera_panel.h"
#include "ui/cameras/qhy_camera_panel.h"
#include "ui/cameras/touptek_camera_panel.h"

#include "mounts/ascom_mount.h"
#include "mounts/simulated_mount.h"
#include "display/preview_image.h"
#include "recording/metadata_text.h"
#include "recording/nightly_report.h"
#include "recording/output_paths.h"
#include "ui/cameras/camera_settings_editor.h"
#include "selenewatch_version.h"
#include "ui/site_dialog.h"
#include "ui/horizon_dialog.h"
#include "sky/horizon.h"
#include "ui/polar_alignment_dialog.h"
#include "ui/polar_sequence_dialog.h"
#include "mounts/polar_turn.h"
#include "ui/planet_exposure_dialog.h"
#include "ui/plate_solve_dialog.h"
#include "ui/plate_solve_settings_dialog.h"
#include "detection/target_defaults.h"
#include "settings/site_settings.h"
#include "settings/watch_settings.h"
#include "sources/recording_source.h"
#include "sources/synthetic_frame_source.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMimeData>
#include <QtCore/QTimer>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryFile>
#include <QtCore/QTimeZone>
#include <QtCore/QUrl>
#include <QtGui/QAction>
#include <QtGui/QActionGroup>
#include <QtGui/QCloseEvent>
#include <QtGui/QDesktopServices>
#include <QtGui/QDropEvent>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeySequence>
#include <QtGui/QPainter>
#include <QtGui/QPixmap>
#include <QtGui/QResizeEvent>
#include <QtGui/QScreen>
#include <QtGui/QShowEvent>
#include <QtWidgets/QButtonGroup>
#include <QtWidgets/QDateTimeEdit>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QProgressDialog>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QTextBrowser>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWhatsThis>

#include <filesystem>
#include <algorithm>
#include <utility>

namespace {

// Fast playback entry in the form's speed box.
constexpr int kFastEntry = 1;
// Loop transition modes in loopModeComboBox (Feature-53).
constexpr int kLoopPingPongEntry = 1;
constexpr int kLoopWrapEntry = 2;

constexpr int kSyntheticWidth = 640;
constexpr int kSyntheticHeight = 480;

constexpr uint64_t kGiB = uint64_t{1024} * 1024 * 1024;

// Most sessions are closed sooner than this, and then no window appears for it.
constexpr int kClosingShownAfterMs = 700;

constexpr const char* kRecordTip = "In Preview or Monitoring, writes every frame to one SER file in recordings/ "
                                   "until stopped (or the optional frame limit is reached).";

// The mask's shapes for the preview.
std::vector<QPolygon> maskRects(const DetectionMask& mask)
{
    std::vector<QPolygon> shapes;
    for (const MaskShape& shape : mask.shapes())
    {
        QPolygon polygon;
        for (const MaskPoint& point : shape) polygon << QPoint(point.x, point.y);
        shapes.push_back(polygon);
    }
    return shapes;
}

// Feature-33: the Record button's mark, a red dot to start and a white square to stop.
QIcon recordMark(bool stop)
{
    QPixmap pixmap(64, 64);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(stop ? QColor(Qt::white) : QColor(0xd0, 0x30, 0x30));
    if (stop) painter.drawRect(12, 12, 40, 40);
    else painter.drawEllipse(8, 8, 48, 48);
    return QIcon(pixmap);
}

// A recording's length on the Stop button: m:ss, or h:mm:ss from an hour on.
QString recordingLength(double seconds)
{
    const auto total = static_cast<long long>(std::max(0.0, seconds));
    const long long hours = total / 3600;
    const long long minutes = (total / 60) % 60;
    const long long secs = total % 60;
    if (hours > 0)
        return QString("%1:%2:%3").arg(hours).arg(minutes, 2, 10, QChar('0')).arg(secs, 2, 10, QChar('0'));
    return QString("%1:%2").arg(minutes).arg(secs, 2, 10, QChar('0'));
}

} // namespace

MainWindow::MainWindow(QWidget *parent, QString outputRoot,std::shared_ptr<ZwoApi> cameraApi,std::shared_ptr<QhyApi> qhyApi,
    std::shared_ptr<PlayerOneApi> playerOneApi, std::shared_ptr<ToupTekApi> toupTekApi)
    : QMainWindow(parent)
    , ui_(std::make_unique<Ui::MainWindowClass>())
{
    ui_->setupUi(this);
    ui_->verticalLayout->setContentsMargins(6, 4, 6, 4);
    ui_->verticalLayout->setSpacing(4);
    setWindowTitle(QString("SeleneWatch %1 — Sky, Moon & Planetary Monitor").arg(SELENEWATCH_RELEASE));
    site_ = savedObservingSite();
    plateSolveSettings_ = savedPlateSolveSettings();

    // Prevent accidental mouse-wheel changes on spin boxes, sliders, and closed combo boxes.
    wheelGuard_ = new WheelGuard(this);
    if (QCoreApplication* app = QCoreApplication::instance())
        app->installEventFilter(wheelGuard_);
    // Wrap all long plain-text tooltips across the window, docks, and dialogs into multi-line bubbles.
    toolTipWrapFilter_ = installToolTipWrapping(this);

    // Remembered output root across restarts and upgrades, or isolated root in tests.
    customOutputRoot_ = !outputRoot.isEmpty();
    if (!customOutputRoot_)
    {
        const QString savedFolder = savedOutputFolder();
        if (savedFolder.isEmpty())
        {
            outputRoot = defaultOutputFolder();
            QDir().mkpath(outputRoot);
        }
        else
        {
            outputRoot = QDir::cleanPath(savedFolder);
        }
    }
    else
    {
        // Tests may pass an uncreated subdirectory under a temporary folder.
        QDir().mkpath(outputRoot);
    }

    Session::Notifications notifications;
    notifications.previewReady = [this] { showLatestFrame(); };
    notifications.candidateStarted = [this] { onCandidateStarted(); };
    notifications.candidatesDetected = [this](std::vector<DetectionSummary> detected, FlashMoment moment) {
        onFlashCandidatesDetected(detected, moment);
    };
    notifications.patchesFollowed = [this](const std::vector<uint32_t>& tracks, uint64_t frameIndex) {
        onPatchesFollowed(tracks, frameIndex);
    };
    notifications.faintFlashFound = [this](const ClipTrigger& found, FlashMoment moment, std::chrono::milliseconds ago) {
        onFaintFlashFound(found, moment, ago);
    };
    notifications.watchWarning = [this](const QString& text) { showMessage(text); };
    notifications.flashSolveFinished = [this](const FlashSolveOutcome& outcome) {
        onFlashSolveFinished(outcome);
    };
    notifications.collabCheckFinished = [this](const CollabRecoveryOutcome& outcome) {
        if (collabDialog_) collabDialog_->onRecoveryCheckFinished(outcome);
    };
    notifications.groupClipFinished = [this](const ClipWriteResult& result) {
        if (collabDialog_)
            collabDialog_->notifyLocalClipFinished(result.folder, collabCaptureUtc(result.captureUtc), 0, result.collabEventId);
    };
    notifications.modeChanged = [this] {
        updateControls();
        updateStatusLabel();
        updateCollabRecoveryReadiness();
    };
    notifications.cameraSettingsChanged = [this] {
        cameraAnswer_ = {};
        if (session_->mode()!=Session::Mode::Preview) return;
        CameraFamilyPanel* camera=activeCamera();
        if (!camera) return;
        camera->showSourceReadback(true);
        liveAgent_->onCameraReadBack();
        syncEffectiveSite();
        detectionPanel_->setNoiseMeasurement({}); // It belonged to the old camera settings.
        if (plateSolve_) plateSolve_->readback(session_->streamInfo().liveExposureSeconds);
        if (planetExposure_) planetExposure_->readback(session_->streamInfo().liveExposureSeconds);
        focusRun_->cameraReadBack(session_->streamInfo().liveExposureSeconds);
        // It sets the exposure itself, and the tab says so.
        if (!focusRun_->active()) showMessage("Camera controls read back. Preview is settling and relearning.",4000);
    };
    notifications.autoTuneChanged = [this] {
        const TuneWatchStatus status = session_->autoTuneStatus();
        if (status.kind != TuneWatchRequest::Kind::Noise) return;
        detectionPanel_->setNoiseMeasurement(status);
        keepNoiseLevel(status);
    };
    notifications.manualSaveHandled = [this](bool saved) {
        if (saved) { ++manualCaptures_; updateCandidateReadout(); }
        updateControls();
        showMessage(saved ? "Manual capture marked; collecting following frames." : "Manual capture unavailable: no frames acquired.",5000);
    };
    notifications.reportReady = [this](QString path, QString error) {
        if (!error.isEmpty()) { showMessage(error); return; }
        // A trial of the observer's agent has a report as well, for the agent.
        if (path.startsWith(liveAgent_->folder())) return;
        reportOffer_->setProperty("reportPath", path);
        reportOffer_->show();
        // Feature-32: why a session ended by itself stays in view.
        showMessage((endNote_.isEmpty() ? QString("Monitoring finished.") : endNote_) + " Your nightly report is ready.");
    };
    notifications.clipWritten = [this](const ClipWriteResult& result) { onClipWritten(result); };
    notifications.ended = [this] { onPlaybackEnded(); };
    notifications.failed = [this](const QString& message) { onSourceFailed(message); };
    notifications.lockChanged = [this] { onLockChanged(); };
    notifications.recordingChanged = [this] { onRecordingChanged(); };
    notifications.watchTimelapseEnded = [this](const SkyTimelapse::Status& status) {
        // Feature-36: where the time-lapse is, and what it holds.
        if (status.frames == 0) showMessage("The time-lapse kept no frames. " + status.problem, 10000);
        else showMessage(QString("Time-lapse finished: %1 frames%2 in %3. %4").arg(status.frames)
            .arg(status.videoPath.isEmpty() ? QString() : " and timelapse.mp4")
            .arg(QDir::toNativeSeparators(status.folder), status.problem), 10000);
        updateStatusLabel();
    };
    notifications.timeLapseChanged = [this](const TimelapseStatus& status) {
        if (timelapsePanel_) timelapsePanel_->updateStatus(status);
        liveAgent_->onTimelapseChanged(status);
        if (detectionPanel_ && session_->mode() == Session::Mode::TimeLapse)
        {
            const bool transits = timelapsePanel_ && timelapsePanel_->settings().watchTransits;
            QString detail;
            switch (status.transitWatch)
            {
            case TransitWatchState::Watching: detail = "watching between bursts"; break;
            case TransitWatchState::Saving: detail = "saving transit clip"; break;
            case TransitWatchState::Capturing: detail = "paused during burst capture"; break;
            case TransitWatchState::Stacking: detail = "paused during stacking"; break;
            case TransitWatchState::Off:
            case TransitWatchState::Finished: break;
            }
            detectionPanel_->setTimeLapseState(true, transits, detail);
        }
    };
    notifications.timeLapseFinished = [this](const TimelapseFinishResult& result) {
        onTimeLapseFinished(result);
    };
    session_ = std::make_unique<Session>(this, outputRoot, std::move(notifications));

    setupStatusBar();
    finishingTimer_ = new QTimer(this);
    finishingTimer_->setInterval(150);
    connect(finishingTimer_, &QTimer::timeout, this, [this] { updateControls(); updateStatusLabel(); });
    setupPreviewZoomBar();
    setupBlipControls();
    setupDetectionPanel();
    setupDisplayPanel();
    setupHistogramPanel();
    setupGuidingPanel();
    setupTimelapsePanel();
    setupLunarAtlasPanel();
    if (detectionDock_) detectionDock_->raise();
    setupSessionMenu();
    setupRemoteStatus();
    setupHelpMenu();
    applyTarget();
    // Only builds with an adapter, and tests supplying a test camera, get a
    // camera family's Source entry and dock. No family touches its SDK yet.
    if (auto api=cameraApi?std::move(cameraApi):makeZwoApi())
        addCameraFamily(new CameraPanel(std::move(api),this),"Camera","cameraDock");
    if (auto api=qhyApi?std::move(qhyApi):makeQhyApi())
        addCameraFamily(new QhyCameraPanel(std::move(api),this),"QHY camera","qhyCameraDock");
    if (auto api=playerOneApi?std::move(playerOneApi):makePlayerOneApi())
        addCameraFamily(new PlayerOneCameraPanel(std::move(api),this),"Player One camera","playerOneCameraDock");
    if (auto api=toupTekApi?std::move(toupTekApi):makeToupTekApi())
        addCameraFamily(new ToupTekCameraPanel(std::move(api),this),"ToupTek camera","toupTekCameraDock");
    setupSimulatedCamera();
    setupViewMenuExtras();
    setupSourceChoice();
    arrangeTopControls();
    updateMountTools();
    workspace_ = watch_ == Watch::MoonShadows ? Workspace::Shadows
        : (watch_ == Watch::Sky || watch_ == Watch::SkySlow) ? Workspace::Sky
        : Workspace::Flashes;
    if (watch_ == Watch::Sky || watch_ == Watch::SkySlow) lastSkyWatch_ = watch_;
    else lastLunarWatch_ = watch_;
    syncWorkspaceButtons();
    applyDefaultDockLayout();
    restoreWindowLayout();
    applyTarget();
    loadSessionEnd();

    connect(ui_->startButton, &QPushButton::clicked, this, &MainWindow::onStartClicked);
    connect(ui_->stopButton, &QPushButton::clicked, this, &MainWindow::onStopClicked);
    connect(ui_->monitoringButton, &QPushButton::clicked, this, &MainWindow::onMonitoringClicked);
    connect(ui_->saveNowButton, &QPushButton::clicked, this, &MainWindow::onSaveNowClicked);
    connect(ui_->openFileButton, &QPushButton::clicked, this, &MainWindow::onOpenFileClicked);
    connect(ui_->injectFlashButton, &QPushButton::clicked, this, &MainWindow::onInjectFlashClicked);
    connect(ui_->injectBlipButton, &QPushButton::clicked, this, &MainWindow::onInjectBlipClicked);
    connect(ui_->previewWidget, &PreviewWidget::positionSelected, this, [this](QPoint position) {
        if (!drawingArea_ && onLunarAtlasPositionClicked(position))
            return;
        // The active drawing tool owns the unfinished polygon.
        if ((drawingArea_ || detectionPanel_->drawingMask()) && static_cast<int>(pendingShape_.size()) < DetectionMask::kMaxCorners
            && (pendingShape_.empty() || pendingShape_.back() != MaskPoint{position.x(), position.y()}))
        {
            pendingShape_.push_back({position.x(), position.y()});
            std::vector<QPoint> corners;
            for (const MaskPoint& point : pendingShape_) corners.emplace_back(point.x, point.y);
            ui_->previewWidget->setPendingShape(std::move(corners));
        }
        updateDetectionDisplay();
        updateBlipReadout();
        updateControls();
    });
    connect(ui_->previewWidget, &PreviewWidget::shapeClosed, this, &MainWindow::closePreviewShape);
    connect(ui_->previewWidget, &PreviewWidget::regionSelected, this, [this](QRect region) {
        if (CameraFamilyPanel* camera = selectedCamera();
            camera && camera->controls() && camera->controls()->drawingRoi())
        {
            chooseDrawing(Drawing::None);
            if (!session_->cameraSettingsEditable() || activeCamera() != camera)
                return;
            const AlignedRoi aligned = camera->controls()->setDrawnRoi(region);
            const QString note = aligned.adjusted
                ? QString("Camera ROI set to %1 × %2 at (%3, %4) (rounded for %5).")
                      .arg(aligned.width).arg(aligned.height).arg(aligned.x).arg(aligned.y)
                      .arg(camera->controls()->alignmentHint())
                : QString("Camera ROI set to %1 × %2 at (%3, %4).")
                      .arg(aligned.width).arg(aligned.height).arg(aligned.x).arg(aligned.y);
            applyCameraRoiChange(note);
            return;
        }
        // Feature-79: the box the limb is measured in.
        if (drawingLimbBox_)
        {
            chooseDrawing(Drawing::None);
            const QSize frameSize = latestFrame_ ? QSize(latestFrame_->width, latestFrame_->height) : QSize();
            if (const QString issue = limbBoxProblem(region, frameSize); !issue.isEmpty())
            {
                showMessage(issue, 6000);
                return;
            }
            limbBox_ = region;
            saveLimbBox(region);
            limbPlaces_.clear();
            updateLimbMarks();
            updateFlashWidth();
            showMessage("Limb box set: Measure on the limb measures only there.", 4000);
            return;
        }
        if (drawingArea_)
        {
            setMeasureShape(DetectionMask::rectangle(region.x(), region.y(), region.width(), region.height()));
            return;
        }
        if (timelapsePanel_ && timelapsePanel_->selectingAnchor())
        {
            timelapsePanel_->setLunarAnchor(region);
            chooseDrawing(Drawing::None);
            ui_->previewWidget->setAnchorBox(region);
            showMessage("Lunar time-lapse anchor region set.", 4000);
            return;
        }
        // Feature-11 and Feature-72: with Draw mask on, a drag draws a mask rectangle.
        if (detectionPanel_->drawingMask())
        {
            pendingShape_.clear();
            ui_->previewWidget->setPendingShape({});
            if (!detectionPanel_->addMaskRect(region))
                showMessage(QString("The mask is full: %1 shapes. Clear it to start again.").arg(DetectionMask::kMaxShapes), 5000);
            return;
        }
        // Feature-28: a drag locks only after Draw lock box, one box per press.
        if (guidingPanel_ && guidingPanel_->drawingLock())
        {
            chooseDrawing(Drawing::None);
            if (!guidingOffered() || !session_->isRunning()) return;
            invalidateFlashesLunarSolve(QStringLiteral("new lock box selected"), flashesLockedSolve_.has_value());
            session_->guider().requestLock({region.x(), region.y(), region.width(), region.height()});
            showMessage("Locking on the selected region…", 3000);
            return;
        }
    });
    connect(ui_->blipAmplitudeSpinBox, &QDoubleSpinBox::valueChanged, this, &MainWindow::updateBlipReadout);
    connect(ui_->sourceComboBox, &QComboBox::currentIndexChanged, this, &MainWindow::onSourceKindChanged);
    connect(ui_->speedComboBox, &QComboBox::currentIndexChanged, this, &MainWindow::onSpeedChanged);
    connect(ui_->loopCheckBox, &QCheckBox::toggled, this, &MainWindow::updateControls);
    connect(ui_->targetFpsSpinBox, &QSpinBox::valueChanged, this, &MainWindow::onTargetFpsChanged);

    bufferReadoutTimer_ = new QTimer(this);
    bufferReadoutTimer_->setInterval(1000);
    connect(bufferReadoutTimer_, &QTimer::timeout, this, &MainWindow::updateStreamReadout);
    prepareTimer_ = new QTimer(this);
    prepareTimer_->setInterval(50);
    connect(prepareTimer_, &QTimer::timeout, this, [this] { takePreparedRecording(std::chrono::milliseconds{0}); });

    // No source is chosen at start, unless a camera family is to connect at
    // startup: choosing it finds its camera, ready for Start.
    if (const int index = ui_->sourceComboBox->findData(startupCamera_); !startupCamera_.isEmpty() && index > 0)
        ui_->sourceComboBox->setCurrentIndex(index);

    applyTheme(loadUiTheme(), false);
    updateControls();
    updateStatusLabel();
    updateBlipReadout();
    // Feature-24: every control's tool tip is also its What's This help, and
    // the label naming it gets a clickable ⓘ.
    installControlHelp(this);
    QTimer::singleShot(0, this, &MainWindow::checkLegacyEventsNotice);
}

// Feature-23: the controls above the preview wrap onto another line when
// the window is narrow, instead of being squeezed until their text is cut
// off. Controls that belong together stay together on one line.
void MainWindow::arrangeTopControls()
{
    const auto together = [](QWidget* parent, std::initializer_list<QWidget*> widgets) {
        auto* box = new QWidget(parent);
        auto* row = new QHBoxLayout(box);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(4);
        for (QWidget* widget : widgets) row->addWidget(widget);
        return box;
    };

    // A long recording name is shortened with "…" rather than widening the bar.
    auto* file = new ElidedLabel(ui_->fileLabel->text(), Qt::ElideMiddle, this);
    file->setObjectName("fileLabel");
    file->setMinimumWidth(0);
    file->setMaximumWidth(220);
    file->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    delete ui_->fileLabel;
    ui_->fileLabel = file;

    // Remove the legacy stacked rows from centralWidget and replace them with
    // one full-width top command toolbar + a slim playback bar (hidden for cameras).
    ui_->verticalLayout->removeItem(ui_->sourceLayout);
    delete ui_->sourceLayout;
    ui_->sourceLayout = nullptr;
    delete ui_->line;
    delete ui_->line2;
    ui_->line = ui_->line2 = nullptr;
    ui_->verticalLayout->removeItem(ui_->controlsLayout);
    delete ui_->controlsLayout;
    ui_->controlsLayout = nullptr;

    // Feature-51 Phase 1: top observation-workspace bar above the command bar.
    workspaceToolBar_ = new QToolBar("Workspaces", this);
    workspaceToolBar_->setObjectName("workspaceToolBar");
    workspaceToolBar_->setMovable(false);
    workspaceToolBar_->setFloatable(false);
    workspaceToolBar_->toggleViewAction()->setVisible(false);

    commandToolBar_ = new QToolBar("Controls", this);
    commandToolBar_->setObjectName("commandToolBar");
    commandToolBar_->setMovable(false);
    commandToolBar_->setFloatable(false);
    commandToolBar_->toggleViewAction()->setVisible(false);
    // Keep full-width bars expanded inside QToolBar without ever collapsing
    // them into QToolBar's ">>" overflow popup.
    class CommandBarWidget final : public QWidget
    {
    public:
        using QWidget::QWidget;
        [[nodiscard]] QSize sizeHint() const override { return {1, QWidget::sizeHint().height()}; }
        [[nodiscard]] QSize minimumSizeHint() const override { return {1, QWidget::minimumSizeHint().height()}; }
    };

    auto* wsBar = new CommandBarWidget(workspaceToolBar_);
    workspaceBarWidget_ = wsBar;
    wsBar->setObjectName("workspaceBar");
    wsBar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    wsBar->installEventFilter(this);
    auto* wsRow = new QHBoxLayout(wsBar);
    wsRow->setContentsMargins(8, 4, 8, 4);
    wsRow->setSpacing(6);
    auto* wsLabel = new QLabel("Mode:", wsBar);
    wsRow->addWidget(wsLabel);
    workspaceButtons_ = new QButtonGroup(this);
    workspaceButtons_->setExclusive(true);
    auto makeWorkspaceBtn = [&](const QString& text, const QString& objName, const QString& tip, Workspace ws) {
        auto* btn = new QToolButton(wsBar);
        btn->setObjectName(objName);
        btn->setText(text);
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btn->setIconSize(QSize(18, 18));
        btn->setCheckable(true);
        btn->setToolTip(tip);
        workspaceButtons_->addButton(btn, static_cast<int>(ws));
        wsRow->addWidget(btn);
        connect(btn, &QToolButton::clicked, this, [this, ws] { selectWorkspace(ws); });
        return btn;
    };
    workspaceFlashesButton_ = makeWorkspaceBtn("Flashes", "workspaceFlashesButton",
        "Flashes (Moon, earthlit side): watch the unlit Moon for brief lunar impact flashes.",
        Workspace::Flashes);
    workspaceShadowsButton_ = makeWorkspaceBtn("Shadows / crossings", "workspaceShadowsButton",
        "Shadows / crossings (Moon, Sun, planets): watch a bright disk for dark silhouettes such as aircraft, birds or the ISS (experimental on planets).",
        Workspace::Shadows);
    workspaceSkyButton_ = makeWorkspaceBtn("Sky", "workspaceSkyButton",
        "Sky monitoring: watch the night sky for fast events (meteors, lightning) or slow, faint light (aurora, airglow).",
        Workspace::Sky);
    workspaceTimelapseButton_ = makeWorkspaceBtn("Time-lapse", "workspaceTimelapseButton",
        "Capture periodic bursts and save FITS stacks for later processing.",
        Workspace::TimeLapse);
    workspaceAtlasButton_ = makeWorkspaceBtn("Lunar Atlas", "workspaceAtlasButton",
        "Lunar Atlas: identify lunar craters, maria, and landing sites offline from bundled NASA LRO/LOLA maps (or online via SkySolver), track live drift, and inspect topography.",
        Workspace::LunarAtlas);

    wsRow->addSpacing(14);
    auto* wsSep = new QFrame(wsBar);
    wsSep->setFrameShape(QFrame::VLine);
    wsSep->setFrameShadow(QFrame::Sunken);
    wsRow->addWidget(wsSep);
    wsRow->addSpacing(10);

    // Floating instrument tool windows grouped right after Mode: toward the center
    // and highlighted so the observer spots Camera, Guiding, and Display immediately.
    auto* toolsLabel = new QLabel("Tools:", wsBar);
    wsRow->addWidget(toolsLabel);
    auto makeToolBtn = [&](const QString& text, const QString& objName, const QString& tip) {
        auto* btn = new QToolButton(wsBar);
        btn->setObjectName(objName);
        btn->setProperty("toolWindowButton", true);
        btn->setText(text);
        btn->setCheckable(true);
        btn->setToolTip(tip);
        wsRow->addWidget(btn);
        return btn;
    };
    toolCameraButton_ = makeToolBtn("Camera settings", "toolCameraButton",
        "Open or hide the floating Camera settings window for the selected camera (can also be docked by dragging).");
    toolGuidingButton_ = makeToolBtn("Guiding", "toolGuidingButton",
        "Open or hide the floating Feature lock & Guiding instrument window (Moon & planets; can also be docked by dragging).");
    toolPolarButton_ = makeToolBtn("Polar alignment", "toolPolarButton", {}); // See updateMountTools.
    toolPolarButton_->setCheckable(false);
    connect(toolPolarButton_,&QToolButton::clicked,this,&MainWindow::openPolarAlignment);
    toolGoToButton_ = makeToolBtn("Go to…", "toolGoToButton", {});
    toolGoToButton_->setCheckable(false);
    connect(toolGoToButton_, &QToolButton::clicked, this, [this] { openGoTo(); });
    toolOccultationButton_ = makeToolBtn("Occultation", "toolOccultationButton",
        "Asteroid occultation: choose the star that an asteroid will hide, go there, and record it at the predicted time.");
    toolOccultationButton_->setCheckable(false);
    connect(toolOccultationButton_, &QToolButton::clicked, this, &MainWindow::openOccultation);
    toolDisplayButton_ = makeToolBtn("Display", "toolDisplayButton",
        "Open or hide the floating live Display stretch window (screen only; raw recordings and detection are unchanged).");
    toolCameraButton_->hide();
    setupAgent(wsRow);
    wsRow->addStretch(1);
    topModeBadge_ = new ModeHeaderBadge(ModeHeaderBadge::Variant::TopBarCompact, workspace_, wsBar);
    topModeBadge_->setObjectName("workspaceActiveBadge");
    topModeBadge_->setToolTip("Active observing mode.");
    wsRow->addWidget(topModeBadge_);
    connect(toolCameraButton_, &QToolButton::toggled, this, [this](bool on) {
        CameraFamilyPanel* selected = selectedCamera();
        for (const auto& family : cameraFamilies_)
            if (family.panel == selected) toggleFloatingToolDock(family.dock, on, QSize(390, 520));
    });
    connect(toolGuidingButton_, &QToolButton::toggled, this, [this](bool on) {
        if (guidingDock_ && guidingOffered())
            toggleFloatingToolDock(guidingDock_, on, QSize(400, 620));
    });
    connect(toolDisplayButton_, &QToolButton::toggled, this, [this](bool on) {
        if (displayDock_)
            toggleFloatingToolDock(displayDock_, on, QSize(340, 260));
    });

    workspaceToolBar_->addWidget(wsBar);
    wsBar->show();
    addToolBar(Qt::TopToolBarArea, workspaceToolBar_);
    addToolBarBreak(Qt::TopToolBarArea);

    auto* bar = new CommandBarWidget(commandToolBar_);
    bar->setObjectName("commandBar");
    bar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* barRow = new QHBoxLayout(bar);
    barRow->setContentsMargins(6, 2, 6, 2);
    barRow->setSpacing(6);

    barRow->addWidget(ui_->sourceLabel);
    barRow->addWidget(ui_->sourceComboBox);
    barRow->addWidget(connectAtStartup_);
    recordingFileGroup_ = together(bar, {ui_->openFileButton, file});
    barRow->addWidget(recordingFileGroup_);
    barRow->addWidget(testingBadge_);

    auto* sep1 = new QFrame(bar);
    sep1->setFrameShape(QFrame::VLine);
    sep1->setFrameShadow(QFrame::Sunken);
    barRow->addWidget(sep1);

    ui_->stopButton->setText("Stop");
    toolbarTimelapseButton_ = new QPushButton("Start time-lapse", bar);
    toolbarTimelapseButton_->setObjectName("toolbarTimelapseButton");
    toolbarTimelapseButton_->setToolTip("Start a time-lapse from Preview or stop the current capture.");
    toolbarTimelapseButton_->hide();
    connect(toolbarTimelapseButton_, &QPushButton::clicked, this, [this] {
        if (session_->mode() == Session::Mode::TimeLapse) onStopTimeLapse();
        else onStartTimeLapse();
    });
    toolbarAtlasIdentifyButton_ = new QPushButton("Identify Moon", bar);
    toolbarAtlasIdentifyButton_->setObjectName("toolbarAtlasIdentifyButton");
    toolbarAtlasIdentifyButton_->setToolTip("Identify lunar features using the solver selected in Lunar Atlas.");
    toolbarAtlasIdentifyButton_->hide();
    connect(toolbarAtlasIdentifyButton_, &QPushButton::clicked, this, [this] {
        onLunarAtlasIdentifyRequested(false);
    });
    toolbarAtlasOpenImageButton_ = new QPushButton("Open image…", bar);
    toolbarAtlasOpenImageButton_->setObjectName("toolbarAtlasOpenImageButton");
    toolbarAtlasOpenImageButton_->setToolTip("Open a single lunar PNG, JPEG, TIFF, or FITS image.");
    toolbarAtlasOpenImageButton_->hide();
    connect(toolbarAtlasOpenImageButton_, &QPushButton::clicked, this, &MainWindow::chooseLunarAtlasImage);
    barRow->addWidget(ui_->startButton);
    barRow->addWidget(ui_->stopButton);
    barRow->addWidget(ui_->monitoringButton);
    barRow->addWidget(toolbarTimelapseButton_);
    barRow->addWidget(toolbarAtlasOpenImageButton_);
    barRow->addWidget(toolbarAtlasIdentifyButton_);
    barRow->addWidget(ui_->saveNowButton);
    barRow->addWidget(recordButton_);
    barRow->addWidget(recordFramesSpinBox_);
    barRow->addWidget(ui_->injectFlashButton);

    auto* sep2 = new QFrame(bar);
    sep2->setFrameShape(QFrame::VLine);
    sep2->setFrameShadow(QFrame::Sunken);
    barRow->addWidget(sep2);

    QWidget* ends = makeSessionEndRow(bar);
    barRow->addWidget(ends);
    barRow->addStretch(1);
    barRow->addWidget(modeLabel_);

    commandToolBar_->addWidget(bar);
    bar->show();
    addToolBar(Qt::TopToolBarArea, commandToolBar_);

    // Recording / Synthetic playback controls live on a slim bar that hides completely for live cameras.
    playbackBar_ = new QWidget(ui_->centralWidget);
    playbackBar_->setObjectName("playbackControls");
    auto* pbRow = new QHBoxLayout(playbackBar_);
    pbRow->setContentsMargins(0, 0, 0, 0);
    pbRow->setSpacing(10);
    fpsGroup_ = together(playbackBar_, {ui_->fpsLabel, ui_->targetFpsSpinBox});
    recordingPlaybackGroup_ = together(playbackBar_, {ui_->speedLabel, ui_->speedComboBox, ui_->loopCheckBox, ui_->loopSecondsSpinBox, ui_->loopModeComboBox});
    pbRow->addWidget(fpsGroup_);
    pbRow->addWidget(recordingPlaybackGroup_);
    pbRow->addStretch(1);
    ui_->verticalLayout->insertWidget(0, playbackBar_);

    // Labels name their controls, so each gets the control's ⓘ help (Feature-24).
    ui_->sourceLabel->setBuddy(ui_->sourceComboBox);
    ui_->fpsLabel->setBuddy(ui_->targetFpsSpinBox);
    ui_->speedLabel->setBuddy(ui_->speedComboBox);
    ui_->blipKindLabel->setBuddy(ui_->blipKindComboBox);
    ui_->blipFwhmLabel->setBuddy(ui_->blipFwhmSpinBox);
    ui_->blipAmplitudeLabel->setBuddy(ui_->blipAmplitudeSpinBox);
    ui_->blipFramesLabel->setBuddy(ui_->blipFramesSpinBox);

    // The test flash controls wrap the same way; its two readouts wrap their text.
    QGroupBox* blip = ui_->blipGroupBox;
    delete blip->layout();
    ui_->blipLayout = nullptr;
    auto* blipControls = new QWidget(blip);
    auto* blipFlow = new FlowLayout(blipControls, 16, 4);
    blipFlow->addWidget(together(blipControls, {ui_->blipKindLabel, ui_->blipKindComboBox}));
    blipFlow->addWidget(together(blipControls, {ui_->blipFwhmLabel, ui_->blipFwhmSpinBox}));
    blipFlow->addWidget(together(blipControls, {ui_->blipAmplitudeLabel, ui_->blipAmplitudeSpinBox}));
    blipFlow->addWidget(together(blipControls, {ui_->blipFramesLabel, ui_->blipFramesSpinBox}));
    blipFlow->addWidget(ui_->injectBlipButton);
    ui_->blipPositionLabel->setWordWrap(true);
    ui_->blipStatusLabel->setWordWrap(true);
    auto* readouts = new QHBoxLayout;
    readouts->addWidget(ui_->blipPositionLabel, 1);
    readouts->addWidget(ui_->blipStatusLabel, 2);
    auto* column = new QVBoxLayout(blip);
    column->addWidget(blipControls);
    column->addLayout(readouts);
}

void MainWindow::setupViewMenuExtras()
{
    viewMenu_->addSeparator();
    focusViewAction_ = viewMenu_->addAction("Focus view (hide panels)");
    focusViewAction_->setObjectName("focusViewAction");
    focusViewAction_->setCheckable(true);
    focusViewAction_->setShortcut(QKeySequence(Qt::Key_F11));
    focusViewAction_->setToolTip("Hide all side panels to maximize the live camera view (F11). Trigger again to restore.");
    connect(focusViewAction_, &QAction::toggled, this, &MainWindow::setFocusView);
    if (focusViewButton_)
        connect(focusViewButton_, &QToolButton::toggled, this, &MainWindow::setFocusView);

    QMenu* themeMenu = viewMenu_->addMenu("Theme");
    themeMenu->setObjectName("themeMenu");
    themeActions_ = new QActionGroup(this);
    themeActions_->setExclusive(true);
    auto addThemeAction = [&](const QString& text, const QString& objName, UiTheme theme) {
        QAction* act = themeMenu->addAction(text);
        act->setObjectName(objName);
        act->setCheckable(true);
        themeActions_->addAction(act);
        connect(act, &QAction::triggered, this, [this, theme] { applyTheme(theme, true); });
        return act;
    };
    themeSystemAction_ = addThemeAction("System (light)", "themeSystemAction", UiTheme::System);
    themeDarkAction_ = addThemeAction("Dark", "themeDarkAction", UiTheme::Dark);
    themeNightRedAction_ = addThemeAction("Red night vision", "themeNightRedAction", UiTheme::NightRed);

    resetLayoutAction_ = viewMenu_->addAction("Reset window layout");
    resetLayoutAction_->setObjectName("resetLayoutAction");
    resetLayoutAction_->setToolTip("Restore all panels to the default single right-hand sidebar layout.");
    connect(resetLayoutAction_, &QAction::triggered, this, &MainWindow::resetWindowLayout);
    viewMenu_->addSeparator();
}

void MainWindow::applyDefaultDockLayout()
{
    setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);
    setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
    setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);

    const bool histWasVisible = histogramDock_ && !histogramDock_->isHidden();
    for (const auto& family : cameraFamilies_)
    {
        family.dock->setFloating(false);
        removeDockWidget(family.dock);
    }
    for (QDockWidget* dock : {detectionDock_, displayDock_, guidingDock_, timelapseDock_, lunarAtlasDock_, histogramDock_})
    {
        if (!dock) continue;
        dock->setFloating(false);
        removeDockWidget(dock);
    }

    // Right sidebar holds ONLY the active mode's panel (Detection OR Time-lapse)
    // plus the optional compact Histogram below it. Camera, Guiding, and Display
    // are floating tool windows toggled from the top Tools bar (still dockable if dragged).
    for (const auto& family : cameraFamilies_)
    {
        addDockWidget(Qt::RightDockWidgetArea, family.dock);
        family.dock->setFloating(true);
        family.dock->setProperty("placed", false);
        family.dock->hide();
    }
    for (QDockWidget* toolDock : {displayDock_, guidingDock_})
    {
        if (!toolDock) continue;
        addDockWidget(Qt::RightDockWidgetArea, toolDock);
        toolDock->setFloating(true);
        toolDock->setProperty("placed", false);
        toolDock->hide();
    }

    if (detectionDock_) addDockWidget(Qt::RightDockWidgetArea, detectionDock_);
    if (timelapseDock_) addDockWidget(Qt::RightDockWidgetArea, timelapseDock_);
    if (lunarAtlasDock_) addDockWidget(Qt::RightDockWidgetArea, lunarAtlasDock_);
    if (detectionDock_ && timelapseDock_) tabifyDockWidget(detectionDock_, timelapseDock_);
    if (detectionDock_ && lunarAtlasDock_) tabifyDockWidget(detectionDock_, lunarAtlasDock_);
    if (histogramDock_) addDockWidget(Qt::RightDockWidgetArea, histogramDock_);

    showActiveModeDock();
    if (histogramDock_) histogramDock_->setVisible(histWasVisible);

    if (QDockWidget* active = activeModeDock()) resizeDocks({active}, {360}, Qt::Horizontal);
    applyHistogramHeight(workspace_, false);
    syncToolButtons();
}

void MainWindow::saveWindowLayout()
{
    // Never persist the temporary Focus-view hidden state as the observer's permanent dock layout.
    const bool wasFocus = focusView_;
    if (wasFocus) setFocusView(false);
    recordHistogramHeight(workspace_);
    saveHistogramHeights();
    QSettings saved;
    saved.setValue("ui/windowGeometry", saveGeometry());
    saved.setValue("ui/windowState", saveState(4));
    saved.sync();
    if (wasFocus) setFocusView(true);
}

void MainWindow::restoreWindowLayout()
{
    QSettings saved;
    const QByteArray geom = saved.value("ui/windowGeometry").toByteArray();
    const QByteArray state = saved.value("ui/windowState").toByteArray();
    if (!geom.isEmpty())
    {
        restoreGeometry(geom);
        const QRect frame = frameGeometry();
        bool onScreen = false;
        for (const QScreen* screen : QGuiApplication::screens())
            if (screen && screen->availableGeometry().intersects(frame)) { onScreen = true; break; }
        if (!onScreen)
        {
            if (const QScreen* primary = QGuiApplication::primaryScreen())
            {
                const QRect avail = primary->availableGeometry();
                resize(std::min(1280, avail.width()), std::min(760, avail.height()));
                move(avail.topLeft() + QPoint(40, 40));
            }
        }
    }
    else
    {
        int w = 1280, h = 760;
        if (const QScreen* primary = QGuiApplication::primaryScreen())
        {
            const QRect avail = primary->availableGeometry();
            w = std::min(w, std::max(900, avail.width() - 60));
            h = std::min(h, std::max(660, avail.height() - 60));
        }
        resize(w, h);
    }
    if (!state.isEmpty())
    {
        if (restoreState(state, 4))
        {
            for (const auto& family : cameraFamilies_)
                if (family.dock->isFloating()) family.dock->setProperty("placed", true);
            for (QDockWidget* toolDock : {displayDock_, guidingDock_})
                if (toolDock && toolDock->isFloating()) toolDock->setProperty("placed", true);
        }
    }
    if (workspaceToolBar_) workspaceToolBar_->show();
    if (commandToolBar_) commandToolBar_->show();

    CameraFamilyPanel* selected = selectedCamera();
    for (const auto& family : cameraFamilies_)
    {
        const bool isSelected = family.panel == selected;
        if (!isSelected) family.dock->hide();
        family.dock->toggleViewAction()->setVisible(isSelected);
    }
    if (histogramToggleButton_ && histogramDock_)
    {
        const QSignalBlocker blocked(histogramToggleButton_);
        histogramToggleButton_->setChecked(!histogramDock_->isHidden());
    }
    if (histogramDock_ && !histogramDock_->isHidden())
        applyHistogramHeight(workspace_, true);
    syncToolButtons();
}

void MainWindow::resetWindowLayout()
{
    if (focusView_) setFocusView(false);
    histogramHeights_.fill(0);
    QSettings saved;
    saved.remove("ui/windowGeometry");
    saved.remove("ui/windowState");
    saved.remove("histogram/height");
    saved.sync();
    applyDefaultDockLayout();
    if (histogramDock_) histogramDock_->hide();
    CameraFamilyPanel* selected = selectedCamera();
    for (const auto& family : cameraFamilies_)
    {
        const bool isSelected = family.panel == selected;
        family.dock->hide();
        family.dock->toggleViewAction()->setVisible(isSelected);
    }
    syncToolButtons();
    showMessage("Window layout reset to default.", 4000);
}

void MainWindow::setFocusView(bool on)
{
    if (focusView_ == on) return;
    if (on) recordHistogramHeight(workspace_);
    focusView_ = on;
    if (focusViewAction_) { const QSignalBlocker b(focusViewAction_); focusViewAction_->setChecked(on); }
    if (focusViewButton_) { const QSignalBlocker b(focusViewButton_); focusViewButton_->setChecked(on); }
    if (on)
    {
        focusSavedDocks_.clear();
        auto hideIfOpen = [this](QDockWidget* dock) {
            if (dock && !dock->isHidden())
            {
                focusSavedDocks_.push_back(dock);
                dock->hide();
            }
        };
        for (const auto& family : cameraFamilies_) hideIfOpen(family.dock);
        for (QDockWidget* dock : {detectionDock_, displayDock_, guidingDock_, timelapseDock_, lunarAtlasDock_, histogramDock_})
            hideIfOpen(dock);
    }
    else
    {
        CameraFamilyPanel* selected = selectedCamera();
        for (QDockWidget* dock : focusSavedDocks_)
        {
            if (!dock) continue;
            bool isCameraDock = false, isSelectedCameraDock = false;
            for (const auto& family : cameraFamilies_)
            {
                if (family.dock == dock)
                {
                    isCameraDock = true;
                    isSelectedCameraDock = (family.panel == selected);
                    break;
                }
            }
            if (dock == guidingDock_ ? !guidingOffered() : target() == Target::Sky && (dock == timelapseDock_ || dock == lunarAtlasDock_)) continue;
            if (!isCameraDock || isSelectedCameraDock) dock->show();
        }
        focusSavedDocks_.clear();
        applyHistogramHeight(workspace_, true);
    }
    updateTimelapseWorkspaceUi();
    syncToolButtons();
}

void MainWindow::applyTheme(UiTheme theme, bool persist)
{
    applyUiTheme(theme);
    if (persist) saveUiTheme(theme);
    if (themeSystemAction_) { const QSignalBlocker b(themeSystemAction_); themeSystemAction_->setChecked(theme == UiTheme::System); }
    if (themeDarkAction_) { const QSignalBlocker b(themeDarkAction_); themeDarkAction_->setChecked(theme == UiTheme::Dark); }
    if (themeNightRedAction_) { const QSignalBlocker b(themeNightRedAction_); themeNightRedAction_->setChecked(theme == UiTheme::NightRed); }

    ui_->startButton->setStyleSheet(primaryActionStyle(theme));
    ui_->stopButton->setStyleSheet(stopActionStyle(theme));
    if (toolbarTimelapseButton_)
    {
        if (session_->timeLapseFinalizing()) toolbarTimelapseButton_->setStyleSheet({});
        else if (session_->mode() == Session::Mode::TimeLapse) toolbarTimelapseButton_->setStyleSheet(stopActionStyle(theme));
        else toolbarTimelapseButton_->setStyleSheet(primaryActionStyle(theme));
    }
    if (testingBadge_)
    {
        testingBadge_->setStyleSheet(theme == UiTheme::NightRed
            ? "background:#6b1414; color:#ff9999; font-weight:bold; padding:2px 6px; border-radius:3px;"
            : "background:#8a5a00; color:white; font-weight:bold; padding:2px 6px; border-radius:3px;");
    }
    if (previewHintLabel_)
    {
        previewHintLabel_->setStyleSheet(theme == UiTheme::NightRed ? "color: #9e2d2d;" : "color: #888888;");
    }
    if (detectionPanel_) detectionPanel_->refreshTheme();
    if (timelapsePanel_) timelapsePanel_->refreshTheme();
    if (lunarAtlasPanel_) lunarAtlasPanel_->refreshTheme();
    if (collabDialog_) collabDialog_->refreshTheme(theme);
    refreshWorkspaceVisuals();
    for (const auto& family : cameraFamilies_)
        if (CameraSettingsEditor* c = family.panel->controls()) c->refreshTheme();
    updateStatusLabel();
    if (histogramPanel_) histogramPanel_->update();
    ui_->previewWidget->update();
}

void MainWindow::setupSourceChoice()
{
    startupCamera_ = QSettings().value("startup/camera").toString();
    connectAtStartup_ = new QCheckBox("Connect at startup", this);
    connectAtStartup_->setObjectName("connectAtStartup");
    connectAtStartup_->setToolTip("Choose this camera family when SeleneWatch starts and find its camera, ready for Start. "
        "Without it, SeleneWatch starts with no source chosen.");
    ui_->sourceLayout->insertWidget(ui_->sourceLayout->indexOf(ui_->sourceComboBox) + 1, connectAtStartup_);
    connect(connectAtStartup_, &QCheckBox::toggled, this, [this](bool on) {
        const CameraFamilyPanel* camera = selectedCamera();
        if (!camera) return;
        if (on) startupCamera_ = camera->sourceKey();
        else if (startupCamera_ == camera->sourceKey()) startupCamera_.clear();
        QSettings saved;
        if (startupCamera_.isEmpty()) saved.remove("startup/camera");
        else saved.setValue("startup/camera", startupCamera_);
    });

    testingBadge_ = new QLabel("TESTING TOOLS ON", this);
    testingBadge_->setObjectName("testingToolsBadge");
    testingBadge_->setStyleSheet("background:#8a5a00; color:white; font-weight:bold; padding:1px 6px;");
    testingBadge_->setToolTip("The simulated camera, the synthetic source and the test flash are available (View → Testing tools). "
        "Injected frames are marked as test data, and session_start lines record testing_tools=\"on\".");
    ui_->sourceLayout->addWidget(testingBadge_);
    testingAction_ = viewMenu_->addAction("Testing tools");
    testingAction_->setObjectName("testingToolsAction");
    testingAction_->setCheckable(true);
    testingAction_->setToolTip("Show the simulated camera, the synthetic source and the test flash");
    connect(testingAction_, &QAction::toggled, this, &MainWindow::setTestingTools);
    applyTestingTools(QSettings().value("testing/tools", false).toBool());
}

void MainWindow::setTestingTools(bool on)
{
    if (session_->isRunning() || session_->timeLapseFinalizing())
    {
        const QSignalBlocker blocked(testingAction_);
        testingAction_->setChecked(testingTools_);
        showMessage("Stop the stream to change the testing tools.", 4000);
        return;
    }
    QSettings().setValue("testing/tools", on);
    applyTestingTools(on);
    showMessage(on ? "Testing tools on: the simulated camera, the synthetic source and the test flash are available."
                   : "Testing tools off.", 4000);
}

void MainWindow::applyTestingTools(bool on)
{
    testingTools_ = on;
    {
        const QSignalBlocker blocked(testingAction_);
        testingAction_->setChecked(on);
    }
    ui_->blipGroupBox->setVisible(on);
    ui_->injectFlashButton->setVisible(on);
    testingBadge_->setVisible(on);
    ui_->previewWidget->setTestingToolsHint(on);
    if (captureStorageDialog_) captureStorageDialog_->setTestingTools(on);
    session_->setTestingTools(on);
    rebuildSourceList();
    updateMountTools();
    updateControls();
}

void MainWindow::rebuildSourceList()
{
    const QString current = ui_->sourceComboBox->currentData().toString();
    {
        const QSignalBlocker blocked(ui_->sourceComboBox);
        ui_->sourceComboBox->clear();
        ui_->sourceComboBox->addItem("Choose a source…", QString());
        if (testingTools_) ui_->sourceComboBox->addItem("Synthetic (testing)", "synthetic");
        ui_->sourceComboBox->addItem("Recording file", "recording");
        for (const auto& family : cameraFamilies_)
            if (family.panel != simulatedCamera_ || testingTools_)
                ui_->sourceComboBox->addItem(family.panel->sourceName(), family.panel->sourceKey());
        ui_->sourceComboBox->setCurrentIndex(std::max(0, ui_->sourceComboBox->findData(current)));
    }
    // The synthetic source went away with the testing tools: nothing is chosen.
    if (ui_->sourceComboBox->currentData().toString() != current) onSourceKindChanged();
}

MainWindow::~MainWindow()
{
    // An agent that waits for an answer is told, and a trial ends, while all it needs is there.
    liveAgent_->close("SeleneWatch is closing.");
    // No waiting below for a lunar solve that nobody will see.
    ++flashesSolveGen_;
    ++lunarAtlasSolveGen_;
    // It asks this window and the session for the last clips, so it goes first.
    delete std::exchange(collabDialog_, nullptr);
    if (wheelGuard_)
    {
        if (QCoreApplication* app = QCoreApplication::instance())
            app->removeEventFilter(wheelGuard_);
    }
    if (toolTipWrapFilter_)
    {
        if (QCoreApplication* app = QCoreApplication::instance())
            app->removeEventFilter(toolTipWrapFilter_);
    }
    // QMainWindow may hide its docks while its base destructor runs, after
    // this derived window and its members have ceased to exist.
    if (detectionDock_) disconnect(detectionDock_, nullptr, this, nullptr);
    if (detectionPanel_) disconnect(detectionPanel_, nullptr, this, nullptr);
    if (displayDock_) disconnect(displayDock_, nullptr, this, nullptr);
    if (displayPanel_) disconnect(displayPanel_, nullptr, this, nullptr);
    if (histogramDock_)
    {
        histogramDock_->removeEventFilter(this);
        disconnect(histogramDock_, nullptr, this, nullptr);
    }
    if (workspaceBarWidget_) workspaceBarWidget_->removeEventFilter(this);
    if (histogramPanel_) disconnect(histogramPanel_, nullptr, this, nullptr);
    if (guidingDock_) disconnect(guidingDock_, nullptr, this, nullptr);
    if (guidingPanel_) disconnect(guidingPanel_, nullptr, this, nullptr);
    if (timelapseDock_) disconnect(timelapseDock_, nullptr, this, nullptr);
    if (timelapsePanel_) disconnect(timelapsePanel_, nullptr, this, nullptr);
    if (lunarAtlasDock_) disconnect(lunarAtlasDock_, nullptr, this, nullptr);
    if (lunarAtlasPanel_) disconnect(lunarAtlasPanel_, nullptr, this, nullptr);
    if (lunarAtlasClient_)
    {
        disconnect(lunarAtlasClient_, nullptr, this, nullptr);
        lunarAtlasClient_->cancel();
    }
    {
        std::lock_guard<std::mutex> lock(lunarAtlasWorkerMutex_);
        lunarAtlasWorkerStop_ = true;
        lunarAtlasPendingJob_ = nullptr;
        lunarAtlasMapLoadRequested_ = false;
        lunarAtlasMapLoadInFlight_ = false;
    }
    lunarAtlasWorkerCv_.notify_all();
    if (lunarAtlasWorker_.joinable())
        lunarAtlasWorker_.join();
    if (guidingTimer_) guidingTimer_->stop();
    if (timelapseLoopTimer_) timelapseLoopTimer_->stop();
    if (prepareTimer_) prepareTimer_->stop();
    // A recording being read is let finish; its result is dropped.
    if (preparing_.valid()) preparing_.wait();
    saveGuidingSettings();
    saveDetectionPanel();
    saveDisplaySettings();
    if (bufferReadoutTimer_)
    {
        bufferReadoutTimer_->stop();
    }
    // The session stops its source and writes what is queued.
    session_.reset();
}

void MainWindow::setupDetectionPanel()
{
    detectionPanel_ = new DetectionPanel(this);
    detectionDock_ = new QDockWidget("Detection", this);
    detectionDock_->setObjectName("detectionDock");
    detectionDock_->setWidget(detectionPanel_);
    addDockWidget(Qt::RightDockWidgetArea, detectionDock_);
    viewMenu_ = menuBar()->addMenu("View");
    viewMenu_->addAction(detectionDock_->toggleViewAction());
    watch_ = savedWatch();
    detectionPanel_->setWatch(watch_);
    detectionPanel_->setSettings(savedDetectionSettings(watch_));
    session_->setDetectionSettings(detectionPanel_->settings());
    connect(detectionPanel_, &DetectionPanel::settingsChanged, this, [this] {
        session_->setDetectionSettings(detectionPanel_->settings());
        ui_->previewWidget->setMask(maskRects(detectionPanel_->settings().mask));
        updateFlashWidth();
        updateStabilizeReadout(latestDetection_);
        if (timelapsePanel_ && watch_ == Watch::MoonShadows)
            timelapsePanel_->setTransitOptions(target() == Target::Moon,
                hasSavedDetectionSettings(Watch::MoonShadows),
                !session_->isRunning() || session_->canChangePreviewWatch(),
                detectionPanel_->settings().stabilizeDetection);
    });
    // Feature-109: the noise level, for K and the minimum patch.
    connect(detectionPanel_, &DetectionPanel::noiseMeasurementRequested, this, [this] {
        if (session_->exposureBorrowed())
        {
            showMessage("Close Measure → Focus first: it has set another exposure.", 6000);
            return;
        }
        TuneWatchRequest request;
        request.kind = TuneWatchRequest::Kind::Noise;
        request.seconds = 20;
        request.settings = detectionPanel_->settings();
        (void)session_->startAutoTune(std::move(request));
    });
    connect(detectionPanel_, &DetectionPanel::noiseMeasurementCancelled, this,
        [this] { session_->cancelAutoTune("The measurement was stopped."); });
    connect(detectionPanel_, &DetectionPanel::noiseSettingsUsed, this, [this](const NoiseSuggestion& used) {
        session_->logAutoTune(QString("%1 noise_level used_k=%2 min_pixels=%3 noise_k=%4\n").arg(utcText(std::chrono::system_clock::now()))
            .arg(used.sigma, 0, 'f', 1).arg(used.minPixels).arg(used.noiseSigma, 0, 'f', 2));
    });
    connect(detectionPanel_, &DetectionPanel::watchRequested, this, &MainWindow::onWatchRequested);
    connect(detectionPanel_, &DetectionPanel::watchTogetherRequested, this, &MainWindow::openCollabDialog);
    connect(detectionPanel_, &DetectionPanel::determineLunarCoordsRequested, this, &MainWindow::onDetermineLunarCoordsClicked);
    connect(detectionPanel_, &DetectionPanel::showLunarCoordsOverlayChanged, this, [this](bool) {
        updateFlashesLunarOverlay(true);
    });
    flashesEpisodeTimer_ = new QTimer(this);
    flashesEpisodeTimer_->setSingleShot(true);
    connect(flashesEpisodeTimer_, &QTimer::timeout, this, &MainWindow::flushImmediateCollabEpisode);

    // Feature-15: the exposure follower.
    showSkyExtras();
    // Feature-36: the slow sky's time-lapse.
    detectionPanel_->setWatchTimelapse(savedWatchTimelapse());
    connect(detectionPanel_, &DetectionPanel::watchTimelapseChanged, this, [this] {
        saveWatchTimelapse(detectionPanel_->watchTimelapse());
        applyWatchTimelapse();
    });
    applyWatchTimelapse();
    // Feature-100: the faint search of the flashes watch.
    detectionPanel_->setFaintSearch(savedFaintSearch());
    const auto applyFaintSearch = [this] { session_->setFaintSearch(detectionPanel_->faintSearch()); };
    applyFaintSearch();
    connect(detectionPanel_, &DetectionPanel::faintSearchChanged, this, [this, applyFaintSearch] {
        saveFaintSearch(detectionPanel_->faintSearch());
        applyFaintSearch();
    });
    // Feature-148: the search for faint meteors of the fast sky watch.
    detectionPanel_->setFaintMeteors(savedFaintMeteors());
    session_->setFaintMeteors(savedFaintMeteors());
    connect(detectionPanel_, &DetectionPanel::faintMeteorsChanged, this, [this] {
        saveFaintMeteors(detectionPanel_->faintMeteors());
        session_->setFaintMeteors(detectionPanel_->faintMeteors());
    });
    connect(detectionPanel_, &DetectionPanel::meteorOnlyChanged, this,
        [this](bool on) { session_->setMeteorOnly(on); });
    connect(detectionPanel_, &DetectionPanel::skyExtrasChanged, this, [this] {
        saveSkyExtrasPanel();
        skyExposureState_ = {};
    });
    skyTimer_ = new QTimer(this);
    skyTimer_->setInterval(5000);
    connect(skyTimer_, &QTimer::timeout, this, [this] { checkSkyExposure(std::chrono::steady_clock::now()); });
    skyTimer_->start();
    connect(detectionPanel_, &DetectionPanel::maskDrawingChanged, this, [this](bool drawing) {
        chooseDrawing(drawing ? Drawing::Mask : Drawing::None);
        if (drawing) showMessage("Drag a rectangle, or click the corners of a shape and double-click to close it.", 6000);
    });
    connect(detectionPanel_, &DetectionPanel::displayChanged, this, &MainWindow::updateDetectionDisplay);
    connect(detectionDock_, &QDockWidget::visibilityChanged, this, &MainWindow::updateDetectionDisplay);
    updateDetectionDisplay();
    setupMeasure();
    setupFlashReady();
    setupOccultation();
    resize(1340, 820);
}

void MainWindow::saveDetectionPanel()
{
    if (detectionPanel_) saveDetectionSettings(detectionPanel_->watch(), detectionPanel_->settings());
}

void MainWindow::saveCapturePanel()
{
    if (captureStorageDialog_) saveCaptureSettings(watch_, captureStorageDialog_->captureSettings());
}

void MainWindow::onWatchRequested(Watch watch)
{
    const bool running = session_->isRunning();
    if (session_->timeLapseFinalizing() || (running && !session_->canChangePreviewWatch()) || watch == watch_)
    {
        detectionPanel_->setWatch(watch_);
        return;
    }
    // Keep the old watch's settings before the panels take the new ones. The
    // capture settings change with their key: both Moon watches share them.
    saveDetectionPanel();
    const bool captureChanges = !sameCaptureSettings(watch, watch_);
    if (captureChanges) saveCapturePanel();
    saveSkyExtrasPanel();
    const auto detection = savedDetectionSettings(watch);
    const auto capture = captureChanges ? savedCaptureSettings(watch) : captureStorageDialog_->captureSettings();
    if (running && !session_->requestPreviewWatch(watch, detection, capture))
    {
        detectionPanel_->setWatch(watch_);
        return;
    }
    watch_ = watch;
    // A click in the next watch belongs to its preview, even between two Moon watches.
    if (measurePanel_ && measurePanel_->tab() == MeasurePanel::Tab::Telescope)
        measurePanel_->openTab(MeasurePanel::Tab::Area);
    flashesSolveAgain_ = SolveAgain::No;
    invalidateFlashesLunarSolve(QStringLiteral("watch changed"), false);
    if (watch_ == Watch::Sky || watch_ == Watch::SkySlow) lastSkyWatch_ = watch_;
    else lastLunarWatch_ = watch_;
    if (!switchingWorkspace_)
    {
        const Workspace nextWorkspace = watch_ == Watch::MoonShadows ? Workspace::Shadows
            : (watch_ == Watch::Sky || watch_ == Watch::SkySlow) ? Workspace::Sky
            : Workspace::Flashes;
        if (nextWorkspace != workspace_) recordHistogramHeight(workspace_);
        workspace_ = nextWorkspace;
        syncWorkspaceButtons();
    }
    saveWatch(watch_);
    detectionPanel_->setWatch(watch_);
    detectionPanel_->setSettings(detection);
    detectionPanel_->setNoiseMeasurement({});
    if (captureChanges) captureStorageDialog_->setCaptureSettings(capture);
    if (!running)
    {
        if (captureChanges) session_->setCaptureSettings(captureStorageDialog_->captureSettings());
        session_->setWatch(watch_);
        session_->setDetectionSettings(detectionPanel_->settings());
    }
    latestDetection_ = {};
    detectionPanel_->setView({});
    chooseDrawing(Drawing::None);
    showSkyExtras();
    applyWatchTimelapse();
    skyExposureState_ = {};
    applyTarget();
    renderPreview();
    updateControls();
    updateStatusLabel();
    showMessage(watch_ == Watch::Sky ? "Watching Fast sky events (meteors, lightning): settings loaded. Guiding is off."
        : watch_ == Watch::SkySlow ? "Watching Slow & faint sky (long exposures): settings loaded. Guiding is off."
        : watch_ == Watch::MoonShadows ? "Watching Shadows / crossings (Moon, Sun, planets): settings loaded."
        : "Watching Flashes (Moon, earthlit side): settings loaded.", 6000);
}

void MainWindow::applyWatchTimelapse()
{
    const WatchTimelapse timelapse = detectionPanel_->watchTimelapse();
    session_->setWatchTimelapse(watch_ == Watch::SkySlow && timelapse.on ? timelapse.intervalSeconds : 0);
}

QString MainWindow::watchTimelapseReadout() const
{
    const SkyTimelapse::Status status = session_->watchTimelapseStatus();
    if (!status.active) return {};
    QString text = QString("Time-lapse: %1 frame%2 kept, one every %3 s.").arg(status.frames)
        .arg(status.frames == 1 ? "" : "s").arg(status.intervalSeconds, 0, 'g', 6);
    if (!status.problem.isEmpty()) text += " " + status.problem;
    return text;
}

QString MainWindow::faintSearchReadout() const
{
    const FaintFlashWatch::Status status = session_->faintSearchStatus();
    if (!status.active) return {};
    if (!status.searched && !status.problem.isEmpty()) return status.problem; // A colour camera.
    QString text = QString("Faint search: %1 possible").arg(status.possible);
    if (status.clips) text += QString(", %1 with a clip").arg(status.clips);
    if (status.skipped) text += QString(", %1 frames skipped").arg(status.skipped);
    for (const QString& note : {status.problem, status.advice})
        if (!note.isEmpty()) text += ". " + note;
    return text;
}

// Feature-15, Feature-35: each sky watch's exposure follower.
void MainWindow::showSkyExtras()
{
    detectionPanel_->setSkyExtras(savedSkyExtras(watch_));
}

void MainWindow::saveSkyExtrasPanel()
{
    if (target() == Target::Sky) saveSkyExtras(watch_, detectionPanel_->skyExtras());
}

void MainWindow::checkSkyExposure(std::chrono::steady_clock::time_point now)
{
    const SkyExtras extras = detectionPanel_->skyExtras();
    if (target() != Target::Sky || !extras.follow)
    {
        detectionPanel_->showFollow({});
        return;
    }
    CameraSettingsEditor* controls = activeCamera() ? activeCamera()->controls() : nullptr;
    if (!controls || !session_->isRunning() || !latestFrame_ || session_->modeChangePending())
    {
        detectionPanel_->showFollow("Follows the sky while a camera runs.");
        return;
    }
    if (session_->recordingStartPending() || session_->recordingStatus().active
        || (session_->mode() != Session::Mode::Monitoring && !session_->cameraSettingsEditable()))
    {
        skyExposureState_ = {};
        detectionPanel_->showFollow("Paused while the camera settings are locked.");
        return;
    }
    if (plateSolve_ || mountDialog_ || occultation_->locked() || (occultationDialog_ && occultationDialog_->isVisible()))
    {
        skyExposureState_ = {};
        detectionPanel_->showFollow(plateSolve_ || mountDialog_ ? "Paused during star-field setup." : "Paused for the occultation.");
        return;
    }
    if (lensFocusOpen() || session_->exposureBorrowed())
    {
        skyExposureState_ = {};
        detectionPanel_->showFollow("Paused while Measure → Focus is open.");
        return;
    }
    // Every camera family numbers Exposure 0 and Gain 1, in microseconds and their own units.
    constexpr int kExposure = 0, kGain = 1;
    const auto exposure = controls->controlValue(kExposure);
    if (!exposure) return;
    const auto gain = controls->controlValue(kGain);
    const auto gainRange = controls->controlRange(kGain);
    SkyExposureRule rule;
    rule.minExposureUs = extras.minExposureMs * 1000;
    rule.maxExposureUs = std::max(rule.minExposureUs, extras.maxExposureMs * 1000);
    rule.minGain = gainRange ? gainRange->first : 0;
    rule.maxGain = gainRange ? std::min(gainRange->second, std::max(rule.minGain, extras.maxGain)) : 0;
    rule.gainStep = gain ? extras.gainStep : 0;
    const auto measured = skyLevel(*latestFrame_, detectionPanel_->settings().mask);
    if (!measured)
    {
        // A fully masked sky has no level; reading it as black would keep
        // lengthening the exposure.
        skyExposureState_ = {};
        detectionPanel_->showFollow("The mask covers the whole frame: there is no sky to follow.");
        return;
    }
    const double level = *measured;
    detectionPanel_->showFollow(QString("Sky at %1% of full scale. Exposure %2 ms, gain %3.")
        .arg(100 * level, 0, 'f', 1).arg(*exposure / 1000, 0, 'g', 4).arg(gain.value_or(0), 0, 'f', 0));
    const auto change = decideSkyExposure(level, *exposure, gain.value_or(0), now, skyExposureState_, rule);
    if (!change) return;
    controls->setControlValue(kExposure, change->exposureUs);
    if (gain) controls->setControlValue(kGain, change->gain);
    showMessage(QString("The exposure follows the sky: %1 ms, gain %2 (%3).")
        .arg(change->exposureUs / 1000, 0, 'g', 4).arg(change->gain, 0, 'f', 0).arg(QString::fromStdString(change->reason)), 8000);
    if (session_->mode() == Session::Mode::Monitoring)
    {
        session_->logRecord(QString("%1 exposure_change exposure_ms=%2 to %3 gain=%4 to %5 reason=\"%6\"\n")
            .arg(utcText(std::chrono::system_clock::now())).arg(*exposure / 1000, 0, 'g', 6).arg(change->exposureUs / 1000, 0, 'g', 6)
            .arg(gain.value_or(0), 0, 'g', 6).arg(change->gain, 0, 'g', 6).arg(QString::fromStdString(change->reason)));
        // A camera's settings are fixed while Monitoring: the clip in hand is
        // written and Monitoring starts again, with the new settings read back.
        bufferReadoutTimer_->stop();
        session_->stop("the exposure follows the sky", true);
        startStream(Session::Mode::Monitoring);
        session_->finishInterruptedWatch();
    }
    else onApplyLiveCamera();
}

void MainWindow::closePreviewShape()
{
    if (!drawingArea_ && !detectionPanel_->drawingMask()) return;
    MaskShape shape = pendingShape_;
    pendingShape_.clear();
    ui_->previewWidget->setPendingShape({});
    if (shape.size() < 3)
    {
        showMessage("A shape needs at least three corners.", 4000);
        return;
    }
    if (drawingArea_) return setMeasureShape(std::move(shape));
    if (!detectionPanel_->addMaskShape(shape))
        showMessage(QString("The mask is full: %1 shapes. Clear it to start again.").arg(DetectionMask::kMaxShapes), 5000);
}

// Feature-28: one drawing on the preview at a time, each with its own colour.
// Choosing one turns the others off; Drawing::None returns left-drag to panning.
void MainWindow::chooseDrawing(Drawing drawing)
{
    pendingShape_.clear();
    ui_->previewWidget->setPendingShape({});
    drawingArea_ = drawing == Drawing::Area;
    if (measurePanel_) measurePanel_->setDrawing(drawingArea_);
    if (drawing != Drawing::LimbBox && drawingLimbBox_)
    {
        drawingLimbBox_ = false;
        updateFlashWidth();
    }
    if (drawing != Drawing::LockBox && guidingPanel_) guidingPanel_->setDrawingLock(false);
    if (drawing != Drawing::Anchor && timelapsePanel_ && timelapsePanel_->selectingAnchor()) timelapsePanel_->cancelAnchorSelection();
    if (drawing != Drawing::Mask && detectionPanel_ && detectionPanel_->drawingMask()) detectionPanel_->setDrawingMask(false);
    if (drawing != Drawing::CameraRoi)
    {
        for (const auto& family : cameraFamilies_)
            if (CameraSettingsEditor* controls = family.panel->controls(); controls && controls->drawingRoi())
                controls->setDrawingRoi(false);
    }
    ui_->previewWidget->setDragMode(drawing == Drawing::None ? PreviewWidget::DragMode::Pan : PreviewWidget::DragMode::Region);
    switch (drawing)
    {
    case Drawing::None: break;
    case Drawing::LockBox: ui_->previewWidget->setDragColour(QColor(PreviewWidget::kLockColour)); break;
    case Drawing::Area: ui_->previewWidget->setDragColour(QColor(PreviewWidget::kMeasureColour)); break;
    case Drawing::Anchor: ui_->previewWidget->setDragColour(QColor("#ff99dd")); break;
    case Drawing::Mask: ui_->previewWidget->setDragColour(QColor(220, 70, 70)); break;
    case Drawing::CameraRoi: ui_->previewWidget->setDragColour(QColor(PreviewWidget::kCameraRoiColour)); break;
    case Drawing::LimbBox: ui_->previewWidget->setDragColour(QColor(PreviewWidget::kLimbColour)); break;
    }
    updatePreviewHint(drawing);
    auto syncDrawBtn = [](QToolButton* btn, bool checked) {
        if (!btn) return;
        const QSignalBlocker blocked(btn);
        btn->setChecked(checked);
    };
    syncDrawBtn(previewDrawLockButton_, drawing == Drawing::LockBox);
    syncDrawBtn(previewDrawAnchorButton_, drawing == Drawing::Anchor);
    syncDrawBtn(previewDrawMaskButton_, drawing == Drawing::Mask);
    syncDrawBtn(previewDrawRoiButton_, drawing == Drawing::CameraRoi);
}

void MainWindow::updateViewportDrawButtons()
{
    const bool sky = target() == Target::Sky;
    const bool running = session_->isRunning();
    const bool previewing = running && session_->mode() == Session::Mode::Preview;
    CameraFamilyPanel* selected = selectedCamera();
    const bool hasCameraRoi = selected && selected->controls() != nullptr;
    const bool roiReady = hasCameraRoi && previewing && activeCamera() == selected && session_->cameraSettingsEditable();

    if (previewDrawLockButton_)
    {
        const bool showLock = guidingOffered() && workspace_ != Workspace::LunarAtlas;
        previewDrawLockButton_->setVisible(showLock);
        previewDrawLockButton_->setEnabled(showLock && running);
        if (previewClearLockButton_)
        {
            previewClearLockButton_->setVisible(showLock && hasGuidingLock_);
            previewClearLockButton_->setEnabled(showLock && running && hasGuidingLock_);
        }
        if (previewShowLockCheckBox_)
            previewShowLockCheckBox_->setVisible(showLock);
    }
    if (previewDrawAnchorButton_)
    {
        const bool showAnchor = !sky && workspace_ == Workspace::TimeLapse
            && timelapsePanel_ && timelapsePanel_->settings().preset == TimelapsePreset::Moon;
        previewDrawAnchorButton_->setVisible(showAnchor);
        previewDrawAnchorButton_->setEnabled(showAnchor && previewing);
    }
    if (previewDrawMaskButton_)
    {
        // Feature-72: every watch has a mask; Time-lapse and Lunar Atlas do not.
        const bool showMask = sky || workspace_ == Workspace::Flashes || workspace_ == Workspace::Shadows;
        previewDrawMaskButton_->setVisible(showMask);
        previewDrawMaskButton_->setEnabled(showMask);
        if (!showMask && detectionPanel_ && detectionPanel_->drawingMask()) chooseDrawing(Drawing::None);
    }
    if (previewDrawRoiButton_)
    {
        previewDrawRoiButton_->setVisible(hasCameraRoi);
        previewDrawRoiButton_->setEnabled(roiReady);
    }
}

void MainWindow::updatePreviewHint(Drawing drawing)
{
    if (!previewHintLabel_) return;
    switch (drawing)
    {
    case Drawing::None:
        previewHintLabel_->setText("Mouse wheel: zoom · Drag: pan");
        break;
    case Drawing::LockBox:
        previewHintLabel_->setText("Drag: draw guiding lock box · Right/middle-drag: pan");
        break;
    case Drawing::Area:
        previewHintLabel_->setText("Drag a rectangle or click corners · Double-click to finish");
        break;
    case Drawing::Anchor:
        previewHintLabel_->setText("Drag: draw lunar anchor · Right/middle-drag: pan");
        break;
    case Drawing::Mask:
        previewHintLabel_->setText("Drag or click corners: draw mask · Right/middle-drag: pan");
        break;
    case Drawing::CameraRoi:
        previewHintLabel_->setText("Drag: draw camera ROI · Right/middle-drag: pan");
        break;
    case Drawing::LimbBox:
        previewHintLabel_->setText("Drag: draw a box over the limb · Right/middle-drag: pan");
        break;
    }
}

void MainWindow::syncWorkspaceButtons()
{
    if (workspaceButtons_)
    {
        const QSignalBlocker blocked(workspaceButtons_);
        if (auto* btn = workspaceButtons_->button(static_cast<int>(workspace_)))
            btn->setChecked(true);
    }
    refreshWorkspaceVisuals();
}

void MainWindow::refreshWorkspaceVisuals()
{
    const UiTheme theme = currentUiTheme();
    const std::pair<QToolButton*, Workspace> buttons[] = {
        {workspaceFlashesButton_, Workspace::Flashes},
        {workspaceShadowsButton_, Workspace::Shadows},
        {workspaceSkyButton_, Workspace::Sky},
        {workspaceTimelapseButton_, Workspace::TimeLapse},
        {workspaceAtlasButton_, Workspace::LunarAtlas},
    };
    for (const auto& [btn, ws] : buttons)
    {
        if (!btn) continue;
        btn->setStyleSheet(workspaceButtonStyle(ws, theme));
        btn->setIcon(workspaceModeIcon(ws, 18, ws == workspace_, theme));
    }
    if (workspaceToolBar_)
        workspaceToolBar_->setStyleSheet(workspaceToolBarStyle(workspace_, theme));
    if (toolPolarButton_) toolPolarButton_->setIcon(polarMark());
    if (toolGoToButton_) toolGoToButton_->setIcon(goToMark());
    if (toolOccultationButton_) toolOccultationButton_->setIcon(occultationMark());
    if (topModeBadge_)
    {
        topModeBadge_->setMode(workspace_);
        topModeBadge_->refreshTheme(theme);
    }
    if (detectionDock_)
    {
        const Workspace detMode = watch_ == Watch::MoonShadows ? Workspace::Shadows
            : (target() == Target::Sky ? Workspace::Sky : Workspace::Flashes);
        detectionDock_->setWindowTitle(workspaceVisuals(detMode, theme).dockTitle);
    }
    fitWorkspaceBar();
}

// The tools that have a mark of their own show their names when there is room for them. Without
// the names their tips still say what they are. The badge of the mode takes what is left.
void MainWindow::fitWorkspaceBar()
{
    if (!workspaceBarWidget_ || !topModeBadge_) return;
    const auto* layout = qobject_cast<QHBoxLayout*>(workspaceBarWidget_->layout());
    if (!layout) return;

    const int barW = workspaceBarWidget_->width();
    if (barW <= 0) return;

    // What is left beside everything but the badge.
    const auto room = [&] {
        const QMargins m = layout->contentsMargins();
        int used = m.left() + m.right();
        int visibleItems = 0;
        for (int i = 0; i < layout->count(); ++i)
        {
            QLayoutItem* item = layout->itemAt(i);
            if (!item) continue;
            if (QWidget* w = item->widget())
            {
                if (w == topModeBadge_ || w->isHidden()) continue;
                used += w->sizeHint().width();
                ++visibleItems;
            }
            else if (QSpacerItem* sp = item->spacerItem())
            {
                if (sp->expandingDirections() == Qt::Orientations())
                {
                    used += sp->sizeHint().width();
                    ++visibleItems;
                }
            }
        }
        if (visibleItems > 0) used += layout->spacing() * visibleItems;
        return barW - used - 8;
    };
    int remaining = 0;
    for (const auto style : {Qt::ToolButtonTextBesideIcon, Qt::ToolButtonIconOnly})
    {
        for (QToolButton* tool : {toolPolarButton_, toolGoToButton_, toolOccultationButton_}) tool->setToolButtonStyle(style);
        remaining = room();
        if (remaining >= 0) break;
    }

    const bool showBadge = remaining >= 150;
    if (topModeBadge_->isVisible() != showBadge)
        topModeBadge_->setVisible(showBadge);
    if (showBadge)
    {
        const int targetMax = std::clamp(remaining, 150, topModeBadge_->sizeHint().width());
        if (topModeBadge_->maximumWidth() != targetMax)
            topModeBadge_->setMaximumWidth(targetMax);
    }
}

QDockWidget* MainWindow::activeModeDock() const
{
    const bool sky = target() == Target::Sky;
    if (workspace_ == Workspace::LunarAtlas && !sky) return lunarAtlasDock_;
    if (workspace_ == Workspace::TimeLapse && !sky) return timelapseDock_;
    return detectionDock_;
}

void MainWindow::showActiveModeDock()
{
    if (focusView_) return;
    QDockWidget* active = activeModeDock();
    // Show and raise the incoming dock BEFORE hiding the outgoing ones so the
    // top right-dock slot never empties and lets the histogram expand upwards.
    if (active)
    {
        active->setVisible(true);
        active->raise();
    }
    for (QDockWidget* dock : {detectionDock_, timelapseDock_, lunarAtlasDock_})
    {
        if (dock && dock != active) dock->setVisible(false);
    }
}

void MainWindow::loadHistogramHeights()
{
    const QSettings saved;
    for (int i = 0; i < kWorkspaceModeCount; ++i)
    {
        const auto ws = static_cast<Workspace>(i);
        const int h = saved.value(QString("histogram/height/%1").arg(workspaceModeKey(ws)), 0).toInt();
        histogramHeights_[static_cast<size_t>(i)] = h >= 110 ? h : 0;
    }
}

void MainWindow::saveHistogramHeights() const
{
    QSettings saved;
    for (int i = 0; i < kWorkspaceModeCount; ++i)
    {
        const auto ws = static_cast<Workspace>(i);
        const QString key = QString("histogram/height/%1").arg(workspaceModeKey(ws));
        const int h = histogramHeights_[static_cast<size_t>(i)];
        if (h >= 110) saved.setValue(key, h);
        else saved.remove(key);
    }
}

void MainWindow::recordHistogramHeight(Workspace workspace)
{
    if (histogramApplyDepth_ > 0 || focusView_ || !histogramDock_
        || !histogramDock_->isVisible() || histogramDock_->isFloating())
        return;
    QDockWidget* active = activeModeDock();
    if (!active || !active->isVisible() || active->isFloating()) return;
    if (dockWidgetArea(histogramDock_) != Qt::RightDockWidgetArea
        || dockWidgetArea(active) != Qt::RightDockWidgetArea)
        return;
    const int histH = histogramDock_->height();
    if (histH < 110 || active->height() < 120) return;
    histogramHeights_[static_cast<size_t>(workspace)] = histH;
}

void MainWindow::applyHistogramHeight(Workspace workspace, bool deferReapply)
{
    if (focusView_ || !histogramDock_ || histogramDock_->isHidden() || histogramDock_->isFloating()) return;
    QDockWidget* active = activeModeDock();
    if (!active || active->isHidden() || active->isFloating()) return;
    if (dockWidgetArea(histogramDock_) != Qt::RightDockWidgetArea
        || dockWidgetArea(active) != Qt::RightDockWidgetArea)
        return;

    constexpr int kDefaultHistogramHeight = 140;
    constexpr int kMinHistogramHeight = 110;
    const int savedH = histogramHeights_[static_cast<size_t>(workspace)];
    const int desired = savedH >= kMinHistogramHeight ? savedH : kDefaultHistogramHeight;
    const int dockAreaH = std::max(360,
        centralWidget() && centralWidget()->height() > 200 ? centralWidget()->height() : height() - 160);
    const int maxHist = std::max(kMinHistogramHeight, dockAreaH - 220);
    const int targetHist = std::clamp(desired, kMinHistogramHeight, maxHist);
    const int targetTop = std::max(220, dockAreaH - targetHist);

    ++histogramApplyDepth_;
    resizeDocks({active, histogramDock_}, {targetTop, targetHist}, Qt::Vertical);
    if (deferReapply)
    {
        const Workspace targetWs = workspace;
        QTimer::singleShot(0, this, [this, targetWs] {
            if (workspace_ == targetWs) applyHistogramHeight(targetWs, false);
            --histogramApplyDepth_;
        });
    }
    else
    {
        --histogramApplyDepth_;
    }
}

void MainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    if (!initialHistogramApplied_)
    {
        initialHistogramApplied_ = true;
        fitWorkspaceBar();
        applyHistogramHeight(workspace_, true);
    }
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == ui_->previewWidget && (event->type() == QEvent::DragEnter
        || event->type() == QEvent::DragMove || event->type() == QEvent::Drop))
    {
        auto* drop = static_cast<QDropEvent*>(event);
        const auto urls = drop->mimeData()->urls();
        if (canOpenLunarAtlasImage() && urls.size() == 1 && urls.front().isLocalFile()
            && (drop->possibleActions() & Qt::CopyAction))
        {
            drop->setDropAction(Qt::CopyAction);
            drop->accept();
            if (event->type() == QEvent::Drop)
                openLunarAtlasImage(urls.front().toLocalFile());
        }
        else
            drop->ignore();
        return true;
    }
    if (watched == workspaceBarWidget_ && event->type() == QEvent::Resize)
    {
        fitWorkspaceBar();
    }
    else if (watched == histogramDock_ && event->type() == QEvent::Resize)
    {
        if (initialHistogramApplied_ && histogramApplyDepth_ == 0 && !switchingWorkspace_ && !focusView_)
            recordHistogramHeight(workspace_);
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::selectWorkspace(Workspace workspace)
{
    const bool busy = session_->isRunning() || session_->timeLapseFinalizing();
    const bool watchEditable = !busy || (!session_->timeLapseFinalizing() && session_->canChangePreviewWatch());
    if (!watchEditable)
    {
        syncWorkspaceButtons();
        return;
    }

    const Workspace previousWorkspace = workspace_;
    if (workspace != previousWorkspace)
        recordHistogramHeight(previousWorkspace);

    if (workspace == Workspace::LunarAtlas && workspace_ != workspace
        && guidingPanel_ && guidingPanel_->drawingLock())
        chooseDrawing(Drawing::None);

    switchingWorkspace_ = true;
    workspace_ = workspace;
    switch (workspace)
    {
    case Workspace::Flashes:
        lastLunarWatch_ = Watch::MoonFlashes;
        if (watch_ != Watch::MoonFlashes) onWatchRequested(Watch::MoonFlashes);
        break;
    case Workspace::Shadows:
        lastLunarWatch_ = Watch::MoonShadows;
        if (watch_ != Watch::MoonShadows) onWatchRequested(Watch::MoonShadows);
        break;
    case Workspace::Sky:
        if (target() != Target::Sky) onWatchRequested(lastSkyWatch_);
        break;
    case Workspace::TimeLapse:
        if (target() == Target::Sky) onWatchRequested(lastLunarWatch_);
        break;
    case Workspace::LunarAtlas:
        if (target() == Target::Sky) onWatchRequested(lastLunarWatch_);
        break;
    }
    switchingWorkspace_ = false;
    const bool tlActive = workspace_ == Workspace::TimeLapse && target() != Target::Sky;
    const bool atlasActive = workspace_ == Workspace::LunarAtlas && target() != Target::Sky;
    showActiveModeDock();
    applyHistogramHeight(workspace_, true);
    if (!tlActive && tlViewMode_ != TimelapseViewMode::Live)
        setTimelapseViewMode(TimelapseViewMode::Live);
    if (!atlasActive)
        updateFlashesLunarOverlay(true);
    else
        updateLunarAtlasOverlay(true);
    syncLunarAtlasPreviewMode();
    updateTimelapseWorkspaceUi();
    syncWorkspaceButtons();
    syncToolButtons();
    updateMeasure();
    updateControls();
}

void MainWindow::toggleFloatingToolDock(QDockWidget* dock, bool on, QSize defaultSize)
{
    if (!dock) return;
    if (!on)
    {
        dock->hide();
        syncToolButtons();
        return;
    }
    if (dock->isFloating() && !dock->property("placed").toBool())
    {
        dock->resize(defaultSize);
        QRect avail(0, 0, 1280, 720);
        if (QScreen* s = screen() ? screen() : QGuiApplication::primaryScreen())
            avail = s->availableGeometry();
        const QRect win = frameGeometry();
        const int x = std::clamp(win.right() - defaultSize.width() - 380, avail.left() + 16,
            std::max(avail.left() + 16, avail.right() - defaultSize.width() - 16));
        const int y = std::clamp(win.top() + 110, avail.top() + 16,
            std::max(avail.top() + 16, avail.bottom() - defaultSize.height() - 16));
        dock->move(x, y);
        dock->setProperty("placed", true);
    }
    dock->show();
    dock->raise();
    syncToolButtons();
}

void MainWindow::syncToolButtons()
{
    if (toolCameraButton_)
    {
        CameraFamilyPanel* selected = selectedCamera();
        QDockWidget* selectedDock = nullptr;
        for (const auto& family : cameraFamilies_)
            if (family.panel == selected) { selectedDock = family.dock; break; }
        toolCameraButton_->setVisible(selected != nullptr);
        toolCameraButton_->setEnabled(selected != nullptr);
        const QSignalBlocker blocked(toolCameraButton_);
        toolCameraButton_->setChecked(selectedDock && !selectedDock->isHidden());
    }
    if (toolGuidingButton_)
    {
        const bool offered = guidingOffered();
        toolGuidingButton_->setVisible(offered);
        toolGuidingButton_->setEnabled(offered);
        const QSignalBlocker blocked(toolGuidingButton_);
        toolGuidingButton_->setChecked(offered && guidingDock_ && !guidingDock_->isHidden());
    }
    if (toolDisplayButton_)
    {
        const QSignalBlocker blocked(toolDisplayButton_);
        toolDisplayButton_->setChecked(displayDock_ && !displayDock_->isHidden());
    }
    fitWorkspaceBar();
}

void MainWindow::applyTarget()
{
    const bool sky = target() == Target::Sky;
    ui_->previewWidget->setMask(maskRects(detectionPanel_->settings().mask));
    offerGuiding();
    if (timelapseDock_)
    {
        timelapseDock_->toggleViewAction()->setVisible(!sky);
    }
    if (lunarAtlasDock_)
    {
        lunarAtlasDock_->toggleViewAction()->setVisible(!sky);
    }
    if (timelapsePanel_)
    {
        if (sky)
        {
            timelapsePanel_->cancelAnchorSelection();
            ui_->previewWidget->setAnchorBox(std::nullopt);
        }
        else
        {
            ui_->previewWidget->setAnchorBox(timelapsePanel_->settings().lunarAnchor);
        }
    }
    if (sky && (workspace_ == Workspace::TimeLapse || workspace_ == Workspace::LunarAtlas))
    {
        if (!switchingWorkspace_) recordHistogramHeight(workspace_);
        workspace_ = Workspace::Sky;
        syncWorkspaceButtons();
    }
    if (!switchingWorkspace_)
    {
        showActiveModeDock();
        applyHistogramHeight(workspace_, true);
        refreshWorkspaceVisuals();
    }
    if (workspace_ != Workspace::LunarAtlas)
        updateFlashesLunarOverlay(true);
    syncLunarAtlasPreviewMode();
    updateTimelapseWorkspaceUi();
    syncToolButtons();
    updateMeasure();
    // Feature-39: match each camera panel's Exposure preset range to the active watch.
    const ExposureRange exposureRange = watch_ == Watch::MoonShadows ? ExposureRange::Planetary
        : watch_ == Watch::SkySlow ? ExposureRange::Sky : ExposureRange::Fast;
    for (const auto& family : cameraFamilies_)
        if (CameraSettingsEditor* controls = family.panel->controls())
            controls->setExposureRange(exposureRange);
}

void MainWindow::setupDisplayPanel()
{
    displayPanel_ = new DisplayPanel(this);
    displayDock_ = new QDockWidget("Display", this);
    displayDock_->setObjectName("displayDock");
    displayDock_->setWidget(displayPanel_);
    addDockWidget(Qt::RightDockWidgetArea, displayDock_);
    viewMenu_->addAction(displayDock_->toggleViewAction());
    connect(displayDock_, &QDockWidget::visibilityChanged, this, [this](bool) { syncToolButtons(); });

    captureStorageDialog_ = new CaptureStorageDialog(this);
    connect(captureStorageDialog_, &CaptureStorageDialog::settingsChanged, this, [this] {
        saveCapturePanel();
        if (!session_->isRunning()) session_->setCaptureSettings(captureStorageDialog_->captureSettings());
    });

    QSettings saved;
    DisplaySettings display;
    const int mode = saved.value("display/mode", 0).toInt();
    display.mode = mode >= 0 && mode <= 2 ? static_cast<DisplayMode>(mode) : DisplayMode::Linear;
    display.black = saved.value("display/black", 0).toDouble(); display.white = saved.value("display/white", 1).toDouble();
    display.invert = saved.value("display/invert", false).toBool(); display.debayer = saved.value("display/debayer", true).toBool();
    displayPanel_->setDisplaySettings(display.valid() ? display : DisplaySettings{});
    captureStorageDialog_->setCaptureSettings(savedCaptureSettings(watch_));
    session_->setCaptureSettings(captureStorageDialog_->captureSettings());
    session_->setWatch(watch_);
    connect(displayPanel_, &DisplayPanel::displayChanged, this, &MainWindow::renderPreview);
    updateBufferReadout();
}

void MainWindow::onCaptureStorage()
{
    if (!captureStorageDialog_) return;
    updateBufferReadout();
    captureStorageDialog_->show();
    captureStorageDialog_->raise();
    captureStorageDialog_->activateWindow();
}

void MainWindow::saveDisplaySettings()
{
    if (!displayPanel_) return;
    const auto display = displayPanel_->displaySettings();
    QSettings saved;
    saved.setValue("display/mode", static_cast<int>(display.mode));
    saved.setValue("display/black", display.black); saved.setValue("display/white", display.white);
    saved.setValue("display/invert", display.invert); saved.setValue("display/debayer", display.debayer);
    saved.setValue("histogram/visible", !histogramDock_->isHidden());
    saved.setValue("histogram/fitRange", histogramPanel_->fitRange());
    saved.setValue("histogram/logCounts", histogramPanel_->logCounts());
    recordHistogramHeight(workspace_);
    saveHistogramHeights();
    saved.sync();
    saveCapturePanel();
}

void MainWindow::setupHistogramPanel()
{
    histogramPanel_ = new HistogramPanel(this);
    histogramDock_ = new QDockWidget("Histogram", this);
    histogramDock_->setObjectName("histogramDock");
    histogramDock_->setWidget(histogramPanel_);
    histogramDock_->installEventFilter(this);
    addDockWidget(Qt::RightDockWidgetArea, histogramDock_);
    viewMenu_->addAction(histogramDock_->toggleViewAction());
    loadHistogramHeights();

    const QSettings saved;
    histogramPanel_->setOptions(saved.value("histogram/fitRange", false).toBool(),
        saved.value("histogram/logCounts", true).toBool());
    histogramDock_->setVisible(saved.value("histogram/visible", false).toBool());
    connect(histogramDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (histogramToggleButton_)
        {
            const QSignalBlocker blocked(histogramToggleButton_);
            histogramToggleButton_->setChecked(visible);
        }
        if (visible)
        {
            updateHistogram(true);
            if (!switchingWorkspace_ && !focusView_)
                applyHistogramHeight(workspace_, true);
        }
    });
    if (histogramToggleButton_)
    {
        const QSignalBlocker blocked(histogramToggleButton_);
        histogramToggleButton_->setChecked(!histogramDock_->isHidden());
        connect(histogramToggleButton_, &QToolButton::toggled, this, [this](bool on) {
            if (!histogramDock_) return;
            if (!on) recordHistogramHeight(workspace_);
            histogramDock_->setVisible(on);
        });
    }
    connect(histogramPanel_, &HistogramPanel::rangeChanged, this, [this] { updateHistogram(true); });
}

// Sample the latest preview frame at GUI cadence, with an immediate refresh on visibility or range changes.
void MainWindow::updateHistogram(bool force)
{
    if (!latestFrame_ || !histogramDock_->isVisible()) return;
    const auto now = std::chrono::steady_clock::now();
    if (!force && now - lastHistogramTime_ < std::chrono::milliseconds{200}) return;
    histogramPanel_->setFrame(*latestFrame_);
    lastHistogramTime_ = now;
}

void MainWindow::setupGuidingPanel()
{
    guidingPanel_ = new GuidingPanel(this);
    guidingDock_ = new QDockWidget("Guiding", this);
    guidingDock_->setObjectName("guidingDock");
    guidingDock_->setWidget(guidingPanel_);
    addDockWidget(Qt::RightDockWidgetArea, guidingDock_);
    viewMenu_->addAction(guidingDock_->toggleViewAction());
    connect(guidingDock_, &QDockWidget::visibilityChanged, this, [this](bool) { syncToolButtons(); });

    simulatedPointing_ = std::make_shared<SimulatedPointing>(SimulatedPointing::Settings{});
    const QSettings saved;
    ascomDriver_ = saved.value("guiding/ascomDriver").toString();
    guidingPanel_->setAscomAvailable(ascomAvailable());
    guidingPanel_->setAscomDriver(ascomDriver_);
    guidingPanel_->setMountKind(saved.value("guiding/mountKind", 0).toInt() == 1 && ascomAvailable()
            ? GuidingPanel::MountKind::Ascom : GuidingPanel::MountKind::Simulated);
    guidingPanel_->setTolerancePercent(std::clamp(saved.value("guiding/tolerancePercent", 3.0).toDouble(), 0.5, 20.0));
    guidingPanel_->setGiveUpPercent(std::clamp(saved.value("guiding/giveUpPercent", 15.0).toDouble(), 5.0, 45.0));
    guidingPanel_->setAggressivenessPercent(std::clamp(saved.value("guiding/aggressivenessPercent",
        static_cast<int>(std::lround(GuideController::Settings{}.gain * 100.0))).toInt(), 30, 100));
    guidingPanel_->setMaxPulseMs(std::clamp(saved.value("guiding/maxPulseMs",
        GuideController::Settings{}.maxPulseMs).toInt(), 500, 5000));
    // Feature-32: how long a lost lock is searched for before guiding, and the session, end.
    guidingPanel_->setLostAfterSeconds(std::clamp(saved.value("guiding/lostAfterSeconds", LockTracker::kDefaultSearchSeconds)
        .toDouble(), LockTracker::kMinSearchSeconds, LockTracker::kMaxSearchSeconds));

    Guider& guider = session_->guider();
    guider.setLostAfter(guidingPanel_->lostAfterSeconds());
    guider.setCorrectionTuning(guidingPanel_->aggressivenessPercent() / 100.0, guidingPanel_->maxPulseMs());
    connect(guidingPanel_, &GuidingPanel::autoSelectRequested, this, &MainWindow::autoSelectLock);
    connect(guidingPanel_, &GuidingPanel::drawLockToggled, this, [this](bool on) {
        chooseDrawing(on ? Drawing::LockBox : Drawing::None);
        if (on) showMessage("Drag a box on the preview around a crater or other detail to lock guiding on it.", 6000);
    });
    connect(guidingPanel_, &GuidingPanel::unlockRequested, this, [this, &guider] {
        if (!guider.status().lock.automatic)
            invalidateFlashesLunarSolve(QStringLiteral("lock cleared"), flashesLockedSolve_.has_value());
        guider.requestUnlock();
    });
    connect(guidingPanel_, &GuidingPanel::chooseDriverRequested, this, &MainWindow::onChooseMountDriver);
    connect(guidingPanel_, &GuidingPanel::connectRequested, this, &MainWindow::onConnectMount);
    connect(guidingPanel_, &GuidingPanel::disconnectRequested, this, [this, &guider] {
        liveAgent_->onObserverGuides();
        guider.requestDisconnect();
    });
    connect(guidingPanel_, &GuidingPanel::calibrateRequested, this, [this, &guider] {
        liveAgent_->onObserverGuides();
        if (!mountStartBlocked() && session_->finishingWork().isEmpty()) guider.requestCalibration();
    });
    connect(guidingPanel_, &GuidingPanel::guidingRequested, this, [this, &guider](bool on) {
        liveAgent_->onObserverGuides();
        if (!on || (!mountStartBlocked() && session_->finishingWork().isEmpty())) guider.requestGuiding(on);
    });
    connect(guidingPanel_, &GuidingPanel::toleranceChanged, this, [this] { sendTolerance(); saveGuidingSettings(); });
    connect(guidingPanel_, &GuidingPanel::correctionTuningChanged, this, [this, &guider] {
        guider.setCorrectionTuning(guidingPanel_->aggressivenessPercent() / 100.0, guidingPanel_->maxPulseMs());
        saveGuidingSettings();
    });
    connect(guidingPanel_, &GuidingPanel::lostAfterChanged, this, [this, &guider] {
        guider.setLostAfter(guidingPanel_->lostAfterSeconds());
        saveGuidingSettings();
    });
    connect(guidingPanel_, &GuidingPanel::mountKindChanged, this, &MainWindow::saveGuidingSettings);

    // A hung driver call publishes nothing, so the panel also asks once a second.
    guidingTimer_ = new QTimer(this);
    guidingTimer_->setInterval(1000);
    connect(guidingTimer_, &QTimer::timeout, this, &MainWindow::onLockChanged);
    guidingTimer_->start();
}

void MainWindow::setupTimelapsePanel()
{
    timelapsePanel_ = new TimelapsePanel(this);
    timelapseDock_ = new QDockWidget("Time-lapse", this);
    timelapseDock_->setObjectName("timelapseDock");
    timelapseDock_->setWidget(timelapsePanel_);
    addDockWidget(Qt::RightDockWidgetArea, timelapseDock_);
    tabifyDockWidget(detectionDock_, timelapseDock_);
    viewMenu_->addAction(timelapseDock_->toggleViewAction());
    connect(timelapsePanel_, &TimelapsePanel::startRequested, this, &MainWindow::onStartTimeLapse);
    connect(timelapsePanel_, &TimelapsePanel::stopRequested, this, &MainWindow::onStopTimeLapse);
    connect(timelapsePanel_, &TimelapsePanel::processRequested, this, &MainWindow::onProcessTimeLapse);
    connect(timelapsePanel_, &TimelapsePanel::findExposuresRequested, this, &MainWindow::findTheTwoExposures);
    connect(timelapsePanel_, &TimelapsePanel::configureTransitsRequested, this, [this] {
        selectWorkspace(Workspace::Shadows);
    });
    connect(timelapsePanel_, &TimelapsePanel::anchorSelectionChanged, this, [this](bool active) {
        chooseDrawing(active ? Drawing::Anchor : Drawing::None);
        if (active) showMessage("Drag a steady sunlit lunar region on the preview to set the time-lapse anchor.", 6000);
    });
    connect(timelapsePanel_, &TimelapsePanel::anchorChanged, this, [this](const std::optional<QRect>& rect) {
        ui_->previewWidget->setAnchorBox(rect);
        updateViewportDrawButtons();
    });
    connect(timelapsePanel_, &TimelapsePanel::stackCompleted, this,
        [this](int stackNumber, const QImage& image, const QString& summary) {
            if (!timelapseStackStrip_) return;
            timelapseStackStrip_->addStack(stackNumber, image, summary);
            if (tlViewMode_ == TimelapseViewMode::LatestStack)
            {
                renderTimelapseViewport();
            }
            else if (tlViewMode_ == TimelapseViewMode::SequenceLoop)
            {
                if (timelapseStackStrip_->stackCount() == 1) renderTimelapseViewport();
                else if (timelapseLoopTimer_ && !timelapseLoopTimer_->isActive()) timelapseLoopTimer_->start();
            }
        });
    connect(timelapsePanel_, &TimelapsePanel::runVisualsCleared, this, [this] {
        if (timelapseLoopTimer_) timelapseLoopTimer_->stop();
        if (timelapseStackStrip_) timelapseStackStrip_->clear();
        inspectedStackNumber_ = -1;
        timelapseLoopIndex_ = 0;
        if (tlViewMode_ != TimelapseViewMode::Live) setTimelapseViewMode(TimelapseViewMode::Live);
    });

    timelapseLoopTimer_ = new QTimer(this);
    timelapseLoopTimer_->setInterval(250);
    connect(timelapseLoopTimer_, &QTimer::timeout, this, [this] {
        if (tlViewMode_ != TimelapseViewMode::SequenceLoop || !timelapseStackStrip_ || timelapseStackStrip_->stackCount() == 0)
            return;
        timelapseLoopIndex_ %= timelapseStackStrip_->stackCount();
        renderTimelapseViewport();
        ++timelapseLoopIndex_;
    });
}

void MainWindow::setTimelapseViewMode(TimelapseViewMode mode)
{
    tlViewMode_ = mode;
    updateMeasure();
    if (timelapseLoopTimer_) timelapseLoopTimer_->stop();
    if (tlViewLiveButton_ && tlViewLatestButton_ && tlViewLoopButton_)
    {
        const QSignalBlocker b1(tlViewLiveButton_), b2(tlViewLatestButton_), b3(tlViewLoopButton_);
        tlViewLiveButton_->setChecked(mode == TimelapseViewMode::Live);
        tlViewLatestButton_->setChecked(mode == TimelapseViewMode::LatestStack);
        tlViewLoopButton_->setChecked(mode == TimelapseViewMode::SequenceLoop);
    }
    if (mode == TimelapseViewMode::Live)
    {
        inspectedStackNumber_ = -1;
        if (timelapseStackStrip_) timelapseStackStrip_->setHighlightedStack(-1);
        ui_->previewWidget->setEmptyText("Choose a source and press Start");
        updatePreviewHint(Drawing::None);
        updateStabilizeReadout(latestDetection_);
        if (latestFrame_) renderPreview();
        else ui_->previewWidget->clear();
        onLockChanged();
        if (timelapsePanel_) ui_->previewWidget->setAnchorBox(timelapsePanel_->settings().lunarAnchor);
        return;
    }
    if (mode == TimelapseViewMode::SequenceLoop)
    {
        timelapseLoopIndex_ = 0;
        if (timelapseStackStrip_ && timelapseStackStrip_->stackCount() > 1 && timelapseLoopTimer_)
            timelapseLoopTimer_->start();
    }
    renderTimelapseViewport();
}

void MainWindow::inspectTimelapseStack(int stackNumber)
{
    if (!timelapseStackStrip_ || timelapseStackStrip_->stackImage(stackNumber).isNull()) return;
    inspectedStackNumber_ = stackNumber;
    setTimelapseViewMode(TimelapseViewMode::InspectStack);
}

void MainWindow::renderTimelapseViewport()
{
    if (tlViewMode_ == TimelapseViewMode::Live || !ui_ || !ui_->previewWidget) return;
    // Clear live-stream overlays while displaying a completed stack so the image is unobstructed.
    ui_->previewWidget->setDisplayShift(QPointF(0.0, 0.0));
    ui_->previewWidget->setDetectionOverlay({}, {});
    ui_->previewWidget->setLockBoxes({}, {}, false);
    ui_->previewWidget->setAutoStabilizeBox(std::nullopt);
    ui_->previewWidget->setStabilizedBorderShift(QPointF(0.0, 0.0));
    ui_->previewWidget->setStabilizationLegend(false);
    ui_->previewWidget->setAnchorBox(std::nullopt);

    if (!timelapseStackStrip_ || timelapseStackStrip_->stackCount() == 0)
    {
        ui_->previewWidget->clear();
        ui_->previewWidget->setEmptyText("No stack completed yet — start a time-lapse to inspect stacks here.");
        if (previewHintLabel_) previewHintLabel_->setText("Waiting for the first completed stack…");
        if (timelapseStackStrip_) timelapseStackStrip_->setHighlightedStack(-1);
        return;
    }

    int shownNum = 0;
    QImage img;
    if (tlViewMode_ == TimelapseViewMode::LatestStack)
    {
        shownNum = timelapseStackStrip_->latestStackNumber();
        img = timelapseStackStrip_->stackImage(shownNum);
        if (previewHintLabel_)
            previewHintLabel_->setText(QString("Latest stack #%1 (%2 total) · Mouse wheel: zoom · Drag: pan")
                .arg(shownNum).arg(timelapseStackStrip_->stackCount()));
    }
    else if (tlViewMode_ == TimelapseViewMode::SequenceLoop)
    {
        const int count = timelapseStackStrip_->stackCount();
        const int idx = timelapseLoopIndex_ % count;
        shownNum = timelapseStackStrip_->stackNumberAtIndex(idx);
        img = timelapseStackStrip_->stackImageAtIndex(idx);
        if (previewHintLabel_)
            previewHintLabel_->setText(QString("Sequence loop: stack #%1 (%2 / %3) · Click Live camera to return")
                .arg(shownNum).arg(idx + 1).arg(count));
    }
    else if (tlViewMode_ == TimelapseViewMode::InspectStack)
    {
        shownNum = inspectedStackNumber_;
        img = timelapseStackStrip_->stackImage(shownNum);
        if (previewHintLabel_)
            previewHintLabel_->setText(QString("Inspecting stack #%1 (%2 total) · Click Live camera to return")
                .arg(shownNum).arg(timelapseStackStrip_->stackCount()));
    }

    timelapseStackStrip_->setHighlightedStack(shownNum);
    if (!img.isNull()) ui_->previewWidget->setImage(std::move(img));
}

void MainWindow::updateTimelapseWorkspaceUi()
{
    const bool tl = workspace_ == Workspace::TimeLapse && target() != Target::Sky;
    if (tlViewGroup_) tlViewGroup_->setVisible(tl);
    if (timelapseStackStrip_) timelapseStackStrip_->setVisible(tl && !focusView_);
}

void MainWindow::onStartTimeLapse()
{
    if (mountStartBlocked() || !session_->finishingWork().isEmpty() || session_->recordingStartPending()) return;
    if (session_->timeLapseFinalizing())
    {
        showMessage("Wait for the previous time-lapse capture to finish.", 4000);
        return;
    }
    if (!ensureOutputFolderReady("time-lapse")) return;
    if (!session_->isRunning() || session_->mode() != Session::Mode::Preview)
    {
        showMessage(session_->mode() == Session::Mode::Monitoring
            ? "Stop Monitoring before starting a time-lapse."
            : "Start Preview first before starting a time-lapse.", 4000);
        return;
    }
    if (session_->recordingStatus().active)
    {
        showMessage("Stop the active recording before starting a time-lapse.", 4000);
        return;
    }
    const TimelapseSettings tlSettings = timelapsePanel_->settings();
    if (!tlSettings.valid())
    {
        showMessage("Check time-lapse settings (capture window must be <= interval).", 5000);
        return;
    }
    // Feature-32: the first start with a mount asks what it does at the end.
    if (!askMountAtEnd()) return;
    timelapsePanel_->clearRunVisuals();
    QString error;
    const auto transitDetection = !tlSettings.watchTransits ? std::optional<DetectionSettings>{}
        : watch_ == Watch::MoonShadows ? detectionPanel_->settings() : savedDetectionSettings(Watch::MoonShadows);
    if (!session_->startTimeLapse(tlSettings, error, {}, {}, transitDetection))
    {
        showMessage(QString("Cannot start time-lapse: %1").arg(error), 5000);
        return;
    }
    beginSessionRun(true);
    if (workspace_ != Workspace::TimeLapse) recordHistogramHeight(workspace_);
    workspace_ = Workspace::TimeLapse;
    showActiveModeDock();
    applyHistogramHeight(workspace_, true);
    updateTimelapseWorkspaceUi();
    syncWorkspaceButtons();
    QString started = tlSettings.watchTransits ? "Time-lapse started with transit watching between stacks." : "Time-lapse started.";
    // Without an anchor a Moon time-lapse fits rotation over the whole frame,
    // where a passing cloud can rotate a stack wrongly.
    const bool unanchoredMoon = tlSettings.preset == TimelapsePreset::Moon
        && !(tlSettings.lunarAnchor && tlSettings.lunarAnchor->isValid());
    if (unanchoredMoon)
        started += " No lunar anchor: alignment uses the whole frame, so a passing cloud can rotate a stack wrongly. "
            "Select one before the next time-lapse.";
    showMessage(started, unanchoredMoon ? 15000 : 4000);
    updateControls();
    updateStatusLabel();
}

void MainWindow::onStopTimeLapse()
{
    sessionRun_.reset();
    session_->stopTimeLapse("stopped by the observer");
    showMessage("Stopping time-lapse capture…", 4000);
    updateControls();
    updateStatusLabel();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (plateSolve_)
    {
        event->ignore();
        plateSolve_->reject();
        return;
    }
    if (planetExposure_)
    {
        event->ignore();
        planetExposure_->reject();
        return;
    }
    if (mountDialog_)
    {
        event->ignore();
        mountDialog_->reject();
        return;
    }
    if (occultation_->locked() && qEnvironmentVariable("QT_QPA_PLATFORM") != "offscreen")
    {
        QMessageBox box(this);
        box.setObjectName("closeDuringOccultation");
        box.setIcon(QMessageBox::Question);
        box.setWindowTitle("Asteroid occultation");
        box.setText(occultation_->state() == OccultationWatch::State::Waiting ? "The recording of an occultation is switched on and waits for its time." : "An occultation is being recorded.");
        box.setInformativeText("When SeleneWatch closes, it is not recorded.");
        QPushButton* closeAnyway = box.addButton("Close anyway", QMessageBox::AcceptRole);
        box.setDefaultButton(box.addButton(QMessageBox::Cancel));
        box.exec();
        if (box.clickedButton() != closeAnyway)
        {
            event->ignore();
            return;
        }
    }
    const bool finalizing = session_->timeLapseFinalizing();
    const bool timeLapsing = session_->mode() == Session::Mode::TimeLapse && !finalizing;
    if (!finalizing && !timeLapsing)
    {
        // Feature-95: a group watch is finished first, so that its last flash
        // and its report are saved and the partners are told.
        if (collabDialog_ && collabDialog_->endWatches())
        {
            event->ignore();
            showCollabClosingProgress();
            return;
        }
        if (collabDialog_ && !collabDialog_->settleUnsavedReports())
        {
            event->ignore();
            return;
        }
        saveWindowLayout();
        // Close owned modeless dialogs and floating docks so Qt's event loop
        // exits promptly for this instance without leaving a headless process.
        for (QWidget* w : std::initializer_list<QWidget*>{
                 measureWindow_, occultationDialog_, manualDialog_, tipsDialog_, acknowledgementsDialog_,
                 aboutDialog_, captureStorageDialog_, remoteDialog_, collabDialog_, closingProgress_,
                 collabClosingProgress_, partnerCheckProgress_, closingSession_})
        {
            if (w) w->close();
        }
        if (collabDialog_) collabDialog_->shutdownAll();
        for (QDockWidget* dock : findChildren<QDockWidget*>())
        {
            if (dock && dock->isFloating()) dock->close();
        }
        stopRemoteStatus();
        QMainWindow::closeEvent(event);
        emit windowClosing();
        return;
    }
    event->ignore();
    if (closeAfterTimeLapse_)
    {
        showClosingProgress(); // Already waiting: bring the dialog back
        return;
    }
    if (timeLapsing && qEnvironmentVariable("QT_QPA_PLATFORM") != "offscreen")
    {
        QMessageBox box(this);
        box.setObjectName("closeDuringTimelapse");
        box.setIcon(QMessageBox::Question);
        box.setWindowTitle("Time-lapse running");
        box.setText("A time-lapse is running.");
        box.setInformativeText("SeleneWatch will finish saving the captured stacks and then close.");
        QPushButton* stopAndClose = box.addButton("Stop and close", QMessageBox::AcceptRole);
        box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() != stopAndClose) return;
    }
    sessionRun_.reset();
    if (timeLapsing) session_->stopTimeLapse("the program closed");
    closeAfterTimeLapse_ = true;
    showClosingProgress();
    updateControls();
    updateStatusLabel();
}

void MainWindow::showClosingProgress()
{
    if (!closingProgress_)
    {
        closingProgress_ = new QProgressDialog(this);
        closingProgress_->setObjectName("closingTimelapseProgress");
        closingProgress_->setWindowTitle("Finishing time-lapse");
        closingProgress_->setWindowModality(Qt::WindowModal);
        closingProgress_->setAutoClose(false);
        closingProgress_->setAutoReset(false);
        closingProgress_->setMinimumDuration(0);
        closingProgress_->setCancelButton(nullptr);
        closingProgress_->setRange(0, 0);
        closingProgress_->setLabelText("Finishing the time-lapse capture before SeleneWatch closes…");
    }
    closingProgress_->show();
    closingProgress_->raise();
}

// Feature-137. The main window stays free, so that a mount can be stopped at any time.
void MainWindow::showClosingSession(const QString& work)
{
    if (work.isEmpty())
    {
        closingSince_.invalidate();
        if (closingSession_) closingSession_->hide();
        return;
    }
    if (!closingSince_.isValid())
    {
        closingSince_.start();
        closingSessionShown_ = false;
    }
    if (!closingSession_)
    {
        closingSession_ = new QDialog(this);
        closingSession_->setObjectName("closingSession");
        closingSession_->setWindowTitle("Closing the session");
        closingSession_->setAttribute(Qt::WA_ShowWithoutActivating);
        closingSessionText_ = new QLabel(closingSession_);
        closingSessionText_->setMinimumWidth(360);
        auto* bar = new QProgressBar(closingSession_);
        bar->setRange(0, 0);
        bar->setTextVisible(false);
        auto* rows = new QVBoxLayout(closingSession_);
        rows->addWidget(closingSessionText_);
        rows->addWidget(bar);
    }
    closingSessionText_->setText("Still closing. You can start again when this is done.\n" + work + "…");
    if (closingSessionShown_ || !closingSince_.hasExpired(kClosingShownAfterMs)) return;
    closingSessionShown_ = true; // The observer may have closed it.
    closingSession_->show();
}

void MainWindow::showCollabClosingProgress()
{
    if (!collabClosingProgress_)
    {
        collabClosingProgress_ = new QProgressDialog("Finishing the watch…", "Finish now", 0, 0, this);
        collabClosingProgress_->setObjectName("closingCollabProgress");
        collabClosingProgress_->setWindowTitle("Finishing the group watch");
        collabClosingProgress_->setWindowModality(Qt::WindowModal);
        collabClosingProgress_->setAutoClose(false);
        collabClosingProgress_->setAutoReset(false);
        collabClosingProgress_->setMinimumDuration(0);
        connect(collabClosingProgress_, &QProgressDialog::canceled, collabDialog_, &CollabDialog::finishWatchesNow);
    }
    collabClosingProgress_->show();
    collabClosingProgress_->raise();
}

void MainWindow::closeAfterCollabWatch()
{
    if (collabClosingProgress_) collabClosingProgress_->hide();
    QTimer::singleShot(0, this, [this] { close(); });
}

void MainWindow::onTimeLapseFinished(const TimelapseFinishResult& result)
{
    if (timelapsePanel_) timelapsePanel_->onSessionFinished(result);
    liveAgent_->onTimelapseFinished(result);
    // Feature-32: timelapse.txt is written; what the mount did is added to it.
    writeTimeLapseMountLine(result.sessionDir);
    if (closeAfterTimeLapse_)
    {
        if (closingProgress_) closingProgress_->hide();
        // Close after this notification has been handled; closeEvent then finds
        // no time-lapse and lets the window go.
        QTimer::singleShot(0, this, [this] {
            closeAfterTimeLapse_ = false;
            close();
        });
        return;
    }
    if (sessionRun_ && sessionRun_->timeLapse && sessionRun_->folder == result.sessionDir)
    {
        endSession(result.stopReason.isEmpty() ? QStringLiteral("the time-lapse stopped")
            : QStringLiteral("the time-lapse stopped: ") + result.stopReason);
        if (!result.error.isEmpty()) showMessage(endNote_ + " " + result.error);
    }
    else if (result.error.isEmpty())
    {
        showMessage(QString("Time-lapse complete: %1 stacks (%2 skipped) saved to %3.")
            .arg(result.stacksCompleted).arg(result.periodsSkipped)
            .arg(QDir::toNativeSeparators(result.sessionDir)), 8000);
    }
    else
    {
        showMessage(QString("Time-lapse capture warning: %1").arg(result.error), 8000);
    }
    updateControls();
    updateStatusLabel();
}

void MainWindow::onProcessTimeLapse(const QString& sessionDir)
{
    if (session_->mode() == Session::Mode::TimeLapse || session_->timeLapseFinalizing())
    {
        showMessage("Finish capturing the time-lapse before processing it.");
        return;
    }
    ResharpenDialog dialog(session_->timelapsesFolder(), sessionDir, this);
    dialog.exec();
}

void MainWindow::saveGuidingSettings()
{
    if (!guidingPanel_) return;
    QSettings saved;
    saved.setValue("guiding/ascomDriver", ascomDriver_);
    saved.setValue("guiding/mountKind", guidingPanel_->mountKind() == GuidingPanel::MountKind::Ascom ? 1 : 0);
    saved.setValue("guiding/tolerancePercent", guidingPanel_->tolerancePercent());
    saved.setValue("guiding/giveUpPercent", guidingPanel_->giveUpPercent());
    saved.setValue("guiding/aggressivenessPercent", guidingPanel_->aggressivenessPercent());
    saved.setValue("guiding/maxPulseMs", guidingPanel_->maxPulseMs());
    saved.setValue("guiding/lostAfterSeconds", guidingPanel_->lostAfterSeconds());
}

void MainWindow::setupSessionMenu()
{
    auto* sessionMenu = new QMenu("Session", menuBar());
    sessionMenu->setObjectName("sessionMenu");
    auto* resultsMenu = new QMenu("Results", menuBar());
    resultsMenu->setObjectName("resultsMenu");
    auto* settingsMenu = new QMenu("Settings", menuBar());
    settingsMenu->setObjectName("settingsMenu");
    if (viewMenu_)
    {
        menuBar()->insertMenu(viewMenu_->menuAction(), sessionMenu);
        menuBar()->insertMenu(viewMenu_->menuAction(), resultsMenu);
        menuBar()->addMenu(settingsMenu);
    }
    else
    {
        menuBar()->addMenu(sessionMenu);
        menuBar()->addMenu(resultsMenu);
        menuBar()->addMenu(settingsMenu);
    }

    // During a session
    sessionMenu->setToolTipsVisible(true);
    auto* schedule = sessionMenu->addAction("Schedule a recording…");
    schedule->setObjectName("scheduleAction");
    connect(schedule, &QAction::triggered, this, &MainWindow::onScheduleRecording);
    auto* phone = sessionMenu->addAction("Status on your phone…");
    phone->setObjectName("remoteStatusAction");
    phone->setToolTip("Show what SeleneWatch is doing on a read-only page for your phone's browser, on the local network");
    connect(phone, &QAction::triggered, this, &MainWindow::openRemoteStatus);
    auto* collab = sessionMenu->addAction("Watch lunar flashes together (experimental)…");
    collab->setObjectName("collabAction");
    collab->setToolTip("Experimental: host or join a collaborative lunar flash watch group, view confirmed multi-site hits on a live lunar map, or run local test nodes.");
    connect(collab, &QAction::triggered, this, &MainWindow::openCollabDialog);
    sessionMenu->addSeparator();
    auto* exitAction = sessionMenu->addAction("Exit");
    exitAction->setObjectName("exitAction");
    exitAction->setShortcut(QKeySequence::Quit);
    connect(exitAction, &QAction::triggered, this, &QWidget::close);

    // Review & post-processing
    auto* lastReport = resultsMenu->addAction("Open last nightly report");
    lastReport->setObjectName("lastReportAction");
    lastReport->setToolTip("Open the most recently finished monitoring report in your browser.");
    connect(lastReport, &QAction::triggered, this, [this] {
        QFileInfo newest;
        for (Target target : {Target::Moon, Target::Sky})
        {
            const QDir parent(eventsFolder(session_->outputRoot(), target));
            for (const auto& watch : parent.entryList({"session-*"}, QDir::Dirs, QDir::Name | QDir::Reversed))
            {
                const QFileInfo file(parent.filePath(watch + "/report.html"));
                if (!file.isFile()) continue;
                if (!newest.exists() || file.lastModified() > newest.lastModified()) newest = file;
                break;
            }
        }
        const QDir lapses(session_->timelapsesFolder());
        for (const auto& lapse : lapses.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        {
            const QFileInfo file(lapses.filePath(lapse + "/transits/report.html"));
            if (file.isFile() && (!newest.exists() || file.lastModified() > newest.lastModified())) newest = file;
        }
        if (!newest.exists() || !QDesktopServices::openUrl(QUrl::fromLocalFile(newest.absoluteFilePath())))
            showMessage("No nightly report could be opened in the selected output folder.");
    });
    auto* events = resultsMenu->addAction("Open output folder");
    events->setObjectName("openEventsAction");
    events->setToolTip("Events (moon, sky), recordings, and time-lapses");
    connect(events, &QAction::triggered, this, [this] {
        QDir().mkpath(session_->outputRoot());
        QDesktopServices::openUrl(QUrl::fromLocalFile(session_->outputRoot()));
    });
    resultsMenu->addSeparator();
    auto* processTimeLapse = resultsMenu->addAction("Process time-lapse…");
    processTimeLapse->setObjectName("processTimeLapseAction");
    connect(processTimeLapse, &QAction::triggered, this, [this] { onProcessTimeLapse(); });
    auto* batchScan = resultsMenu->addAction("Batch scan recordings…");
    batchScan->setObjectName("batchScanAction");
    batchScan->setToolTip("Scan a folder of saved SER or AVI recordings for flashes or shadows and write one report.");
    connect(batchScan, &QAction::triggered, this, [this] {
        auto* dialog = findChild<BatchScanDialog*>("batchScanDialog");
        if (!dialog)
        {
            dialog = new BatchScanDialog(session_->outputRoot(), this);
            dialog->setAttribute(Qt::WA_DeleteOnClose);
        }
        dialog->show();
        dialog->raise();
        dialog->activateWindow();
    });

    // Persistent configuration
    auto* site = settingsMenu->addAction("Site and instrument…");
    site->setObjectName("siteAction");
    connect(site, &QAction::triggered, this, &MainWindow::onSiteAndInstrument);
    auto* solve = settingsMenu->addAction("Configure plate solving…");
    solve->setObjectName("plateSolveAction");
    connect(solve, &QAction::triggered, this, [this] { configurePlateSolving(this); });
    auto* gaia = settingsMenu->addAction("Gaia account…");
    gaia->setObjectName("gaiaAccountAction");
    connect(gaia, &QAction::triggered, this, [this] { GaiaAccountDialog(this).exec(); });
    auto* folder = settingsMenu->addAction("Output folder…");
    folder->setObjectName("outputFolderAction");
    connect(folder, &QAction::triggered, this, &MainWindow::onOutputFolder);
    auto* captureStorage = settingsMenu->addAction("Capture && storage…");
    captureStorage->setObjectName("captureStorageAction");
    captureStorage->setToolTip("Configure pre-event clip timing, RAM ceiling, and disk reserve (applied at the next Start).");
    connect(captureStorage, &QAction::triggered, this, &MainWindow::onCaptureStorage);
    auto* cameras = settingsMenu->addAction("Camera support…");
    cameras->setObjectName("cameraSupportAction");
    cameras->setToolTip("Which camera families this version supports, their SDK libraries and versions, and the connected cameras");
    connect(cameras, &QAction::triggered, this, &MainWindow::onCameraSupport);

    reportOffer_ = new QWidget(this);
    auto* reportRow = new QHBoxLayout(reportOffer_);
    reportRow->setContentsMargins(0, 0, 0, 0);
    auto* openReport = new QPushButton("Open nightly report", reportOffer_);
    auto* later = new QPushButton("Later", reportOffer_);
    openReport->setObjectName("openNightlyReport");
    later->setObjectName("deferNightlyReport");
    openReport->setToolTip("Open the finished monitoring report in your browser.");
    later->setToolTip("Dismiss this offer. The report remains in the Results menu.");
    reportRow->addWidget(openReport);
    reportRow->addWidget(later);
    messageRow_->addWidget(reportOffer_);
    reportOffer_->hide();
    connect(openReport, &QPushButton::clicked, this, [this] {
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(reportOffer_->property("reportPath").toString())))
            showMessage("The nightly report could not be opened in the browser.");
    });
    connect(openReport, &QPushButton::clicked, reportOffer_, &QWidget::hide);
    connect(later, &QPushButton::clicked, reportOffer_, &QWidget::hide);

    // Feature-95: the same offer for the reports of a group watch. A host who
    // also observes gets two.
    collabReportOffer_ = new QWidget(this);
    auto* collabRow = new QHBoxLayout(collabReportOffer_);
    collabRow->setContentsMargins(0, 0, 0, 0);
    const auto addReportButton = [&](const QString& text, const QString& name, const QString& toolTip) {
        auto* button = new QPushButton(text, collabReportOffer_);
        button->setObjectName(name);
        button->setToolTip(toolTip);
        button->hide();
        collabRow->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, button] {
            if (!QDesktopServices::openUrl(QUrl::fromLocalFile(button->property("reportPath").toString())))
                showMessage("The watch report could not be opened in the browser.");
            button->hide();
            collabReportOffer_->setVisible(!openCollabReport_->isHidden() || !openGroupReport_->isHidden());
        });
        return button;
    };
    openCollabReport_ = addReportButton("Open watch report", "openCollabReport",
        "Open your report of the group watch that has ended.");
    openGroupReport_ = addReportButton("Open group report", "openGroupReport",
        "Open the group report of the watch you hosted.");
    auto* collabLater = new QPushButton("Later", collabReportOffer_);
    collabLater->setObjectName("deferCollabReport");
    collabLater->setToolTip("Dismiss this offer. Open Report in Watch Lunar Flashes Together opens the same report.");
    collabRow->addWidget(collabLater);
    connect(collabLater, &QPushButton::clicked, this, [this] {
        openCollabReport_->hide();
        openGroupReport_->hide();
        collabReportOffer_->hide();
    });
    messageRow_->addWidget(collabReportOffer_);
    collabReportOffer_->hide();

    // Record, beside Save now: every frame until pressed again or frame limit reached (Feature-14 / Feature-17).
    // While recording it is a red Stop button showing the recording's length (Feature-33).
    recordButton_ = new QPushButton("Record", this);
    recordButton_->setObjectName("recordButton");
    recordButton_->setIcon(recordMark(false));
    recordButton_->setToolTip(kRecordTip);
    // Wide enough for "Stop 0:00:00", so the row does not move as the time grows.
    recordButton_->setMinimumWidth(recordButton_->fontMetrics().horizontalAdvance("Stop 0:00:00")
        + recordButton_->iconSize().width() + 40);
    recordFramesSpinBox_ = new QSpinBox(this);
    recordFramesSpinBox_->setObjectName("recordFramesSpinBox");
    recordFramesSpinBox_->setRange(0, 10000000);
    recordFramesSpinBox_->setValue(0);
    recordFramesSpinBox_->setSpecialValueText("Unlimited");
    recordFramesSpinBox_->setSuffix(" frames");
    recordFramesSpinBox_->setToolTip("Optional frame count limit for manual recording (Unlimited = record until stopped).");
    const int saveIdx = ui_->controlsLayout->indexOf(ui_->saveNowButton);
    ui_->controlsLayout->insertWidget(saveIdx + 1, recordButton_);
    ui_->controlsLayout->insertWidget(saveIdx + 2, recordFramesSpinBox_);
    connect(recordButton_, &QPushButton::clicked, this, &MainWindow::onRecordClicked);

    syncEffectiveSite();
    const ClockCheckSettings clockCheck = savedClockCheckSettings();
    session_->setClockCheck(true, clockCheck.ntpEnabled && !clockCheck.ntpServer.isEmpty()
        ? clockCheck.ntpServer.toStdString() : std::string());
}

void MainWindow::setupHelpMenu()
{
    releaseChecker_ = new ReleaseChecker(SELENEWATCH_RELEASE, this);
    auto* updateNotice = new QToolButton(menuBar());
    updateNotice->setObjectName("updateNoticeButton");
    updateNotice->setCursor(Qt::PointingHandCursor);
    updateNotice->setToolTip("A newer SeleneWatch release is available. Open GitHub releases to download it.");
    updateNotice->setStyleSheet("QToolButton { background: palette(highlight); color: palette(highlighted-text); "
        "border: none; border-radius: 7px; padding: 4px 10px; font-weight: bold; }");
    menuBar()->setCornerWidget(updateNotice, Qt::TopRightCorner);
    updateNotice->hide();
    connect(releaseChecker_, &ReleaseChecker::newerReleaseAvailable, this, [updateNotice](const QString& tag) {
        updateNotice->setText(QString("New version %1 available").arg(tag));
        updateNotice->show();
    });
    connect(updateNotice, &QToolButton::clicked, this, [] {
        QDesktopServices::openUrl(ReleaseChecker::releasesUrl());
    });

    auto* menu = menuBar()->addMenu("Help");
    auto* manual = menu->addAction("User Manual");
    manual->setObjectName("userManualAction");
    manual->setShortcut(QKeySequence::HelpContents);
    manual->setToolTip("Open the packaged SeleneWatch User Manual.");
    connect(manual, &QAction::triggered, this, [this] { showManual(); });

    auto* whatsThis = QWhatsThis::createAction(this);
    whatsThis->setObjectName("whatsThisAction");
    whatsThis->setText("What's This? (click a control)");
    whatsThis->setToolTip("Then click any control to read what it does. The ⓘ beside a control's name shows the same text.");
    menu->addAction(whatsThis);
    auto* tips = menu->addAction("Tips");
    tips->setObjectName("tipsAction");
    tips->setToolTip("Short tips on features and workflows you may not have tried yet.");
    connect(tips, &QAction::triggered, this, &MainWindow::showTips);

    menu->addSeparator();
    auto* acknowledgements = menu->addAction("Acknowledgements");
    acknowledgements->setObjectName("acknowledgementsAction");
    connect(acknowledgements, &QAction::triggered, this, &MainWindow::showAcknowledgements);
    auto* about = menu->addAction("About SeleneWatch");
    about->setObjectName("aboutAction");
    connect(about, &QAction::triggered, this, &MainWindow::showAbout);
    auto* aboutQt = menu->addAction("About Qt");
    aboutQt->setObjectName("aboutQtAction");
    connect(aboutQt, &QAction::triggered, this, [this] { QMessageBox::aboutQt(this); });
}

void MainWindow::showManual(const QString& section)
{
    if (!manualDialog_) manualDialog_ = new ManualDialog(this);
    manualDialog_->openSection(section);
}

void MainWindow::showTips()
{
    if (!tipsDialog_)
    {
        tipsDialog_ = new TipsDialog(this, [this](const QString& section) {
            showManual(section);
        });
    }
    tipsDialog_->open();
}

void MainWindow::maybeShowStartupTips()
{
    if (TipsDialog::wantedAtStartup()) showTips();
}

void MainWindow::checkForUpdates()
{
    releaseChecker_->check();
}

void MainWindow::showAcknowledgements()
{
    if (!acknowledgementsDialog_) acknowledgementsDialog_ = new AcknowledgementsDialog(this);
    acknowledgementsDialog_->show();
    acknowledgementsDialog_->raise();
    acknowledgementsDialog_->activateWindow();
}

void MainWindow::showAbout()
{
    if (!aboutDialog_)
    {
        aboutDialog_ = new AboutDialog(this, SELENEWATCH_RELEASE, SELENEWATCH_REVISION,
            [this] { showAcknowledgements(); },
            [this] { QMessageBox::aboutQt(this); });
    }
    aboutDialog_->show();
    aboutDialog_->raise();
    aboutDialog_->activateWindow();
}

QString MainWindow::aboutText()
{
    return QString("<p><b>SeleneWatch %1</b><br>Source revision %2</p>"
        "<p>Watches the sky for meteors, aircraft, satellites and lightning, makes lunar and planetary time-lapses, "
        "watches the Moon for shadows and impact flashes, and keeps the evidence of each candidate.</p>"
        "<p>Copyright &copy; 2026, Petros Pissias. BSD 2-Clause License.<br>"
        "<a href=\"https://github.com/ppissias/SeleneWatch\">github.com/ppissias/SeleneWatch</a></p>"
        "<p>Built with Qt %3 under the GNU LGPL version 3 (Help &rarr; About Qt). The license texts of Qt and of "
        "the other components are in the <i>licenses</i> folder beside SeleneWatch.exe, and THIRD_PARTY_LICENSES.md "
        "says where their source code is. Help &rarr; Acknowledgements credits the methods and tools it builds on.</p>")
        .arg(SELENEWATCH_RELEASE, SELENEWATCH_REVISION, qVersion());
}

ObservingSite MainWindow::savedSite()
{
    return savedObservingSite();
}

void MainWindow::saveSite(const ObservingSite& site, bool ntp, const QString& server)
{
    saveObservingSite(site);
    saveClockCheckSettings({ntp, server});
}

MainWindow::ResolvedSite MainWindow::resolvedObservingSite(bool forStillImage) const
{
    ResolvedSite resolved;
    resolved.site = site_;
    if (forStillImage) return resolved;
    // Option B (trust the camera SDK): live active camera while running;
    // selected camera only while stopped. Never borrow a camera for replay.
    const CameraFamilyPanel* camera = session_->isRunning() ? activeCamera() : selectedCamera();
    if (camera && camera->pixelSizeUm() > 0)
    {
        resolved.site.pixelSizeUm = camera->pixelSizeUm();
        resolved.pixelFromCamera = true;
    }
    // Feature-118: the scale of what is seen, and no real telescope's name on it.
    if (camera && camera == simulatedCamera_)
    {
        const SimulatedSkySettings sky = simulatedCamera_->skySettings();
        resolved.site.telescope = "simulated";
        resolved.site.apertureMm = sky.apertureMm;
        resolved.site.focalLengthMm = sky.focalLengthMm;
    }
    return resolved;
}

ObservingSite MainWindow::effectiveObservingSite(bool forStillImage) const
{
    return resolvedObservingSite(forStillImage).site;
}

void MainWindow::syncEffectiveSite()
{
    const auto resolved = resolvedObservingSite();
    if (session_) session_->setSite(resolved.site);
    if (lastMeasureScale_ != resolved.arcsecPerPixel())
    {
        lastMeasureScale_ = resolved.arcsecPerPixel();
        resetLimbMeasurement();
    }
    updateFlashWidth();
}

void MainWindow::configurePlateSolving(QWidget* parent)
{
    PlateSolveSettingsDialog dialog(parent);
    connect(&dialog, &PlateSolveSettingsDialog::testRequested, this,
        [this, &dialog](const PlateSolveSettings& draft) { solvePreview(draft, &dialog); });
    dialog.exec();
    plateSolveSettings_ = savedPlateSolveSettings();
}

void MainWindow::openPolarAlignment()
{
    bool reopen;
    do
    {
        reopen = false;
        const bool practice = polarPractice();
        if (!kPolarAlignmentEnabled && !practice) return;
        HorizonDialog dialog(site_, QString::fromStdString(session_->clockRecord()), this, &session_->guider(), practice);
        auto solver = [&] {
            std::optional<bool> result;
            if (testedSettings_ && *testedSettings_ == plateSolveSettings_ &&
                testedRun_ == session_->runId() && session_->isRunning()) result = testPassed_;
            dialog.updateSolver(result);
        };
        bool connecting = false;
        auto equipment = [&] {
            const auto g = session_->guider().status().guide;
            const bool connected = g.mountConnected && g.mount.connected && !g.mountNotResponding && g.mountError.empty();
            QString mount;
            bool ready = false;
            if (connected || !g.mountError.empty()) connecting = false;
            const bool canConnect = !connecting && !g.mountConnected && !g.mountNotResponding &&
                guidingPanel_->mountKind() == GuidingPanel::MountKind::Ascom && !ascomDriver_.isEmpty() &&
                !session_->schedule() && !mountStartBlocked() && session_->finishingWork().isEmpty() &&
                (session_->mode() == Session::Mode::Stopped || session_->cameraSettingsEditable());
            if (!connected) mount = g.mountNotResponding || !g.mountError.empty() ? "Check connection in Guiding"
                : connecting ? "Connecting to "+ascomDriver_+"…"
                : canConnect ? "Not connected · "+ascomDriver_ : "Not connected · Choose ASCOM in Guiding";
            else
            {
                mount = "Connected · "+QString::fromStdString(g.mountName);
                if (g.mode != GuideMode::Idle) mount += " · Stop guiding";
                else if (g.mount.altAzimuth) mount += " · Equatorial mount needed";
                else if (g.mount.parked) mount += " · Parked";
                else if (g.mount.slewing) mount += " · Slewing";
                else if (!g.mount.tracking) mount += " · Tracking off";
                else if (!g.liveConnection) mount += " · No slew access";
                else if (practice && !g.mountIsSimulator) mount += " · Not a simulator";
                else
                {
                    mount += " · Tracking";
                    ready = true;
                }
            }
            const bool live = activeCamera() && session_->cameraSettingsEditable() && latestFrame_ &&
                latestFrame_->testSource == practice && !latestFrame_->replayed && latestFrame_->timestampKnown &&
                !latestFrame_->fallbackTiming && !session_->schedule();
            dialog.setPrepareProblem(simulatorHomeProblem());
            dialog.setEquipment(mount,connected,ready,live,canConnect ? ascomDriver_ : QString{});
        };
        QTimer refresh;
        connect(&refresh,&QTimer::timeout,&dialog,equipment);
        refresh.start(1000);
        equipment();
        solver();
        connect(&dialog,&HorizonDialog::connectMountRequested,this,[&] {
            if (connecting || session_->guider().status().guide.mountConnected || mountStartBlocked() ||
                session_->schedule() || !session_->finishingWork().isEmpty() ||
                (session_->mode() != Session::Mode::Stopped && !session_->cameraSettingsEditable()) ||
                guidingPanel_->mountKind() != GuidingPanel::MountKind::Ascom || ascomDriver_.isEmpty()) return;
            connecting = true;
            onConnectMount();
            equipment();
        });
        connect(&dialog,&HorizonDialog::prepareSimulatorRequested,this,&MainWindow::simulatorToPoleHome);
        connect(&dialog,&HorizonDialog::configureSolverRequested,this,[&] {
            configurePlateSolving(&dialog);
            solver();
        });
        connect(&dialog,&HorizonDialog::siteRequested,this,[&] {
            onSiteAndInstrument();
            reopen = true;
            dialog.reject();
        });
        connect(&dialog,&HorizonDialog::siteFromMountRequested,this,[&](double latitude,double longitude) {
            ObservingSite updated = site_;
            updated.latitudeDeg = latitude;
            updated.longitudeDeg = longitude;
            QString error;
            if (const auto map = loadHorizon(site_, error); map && !saveHorizon(updated, *map))
                showMessage("Could not copy the saved horizon map to the updated site coordinates.", 6000);
            const auto clock = savedClockCheckSettings();
            applySite(updated,clock.ntpEnabled,clock.ntpServer);
            reopen = true;
            dialog.reject();
        });
        connect(&dialog, &HorizonDialog::startRequested, this, [&](const PolarPlan& plan, std::optional<MountPointing> verifiedHome) {
            runPolarAlignment(plan,&dialog,std::move(verifiedHome));
            solver();
        });
        dialog.exec();
    } while (reopen);
}

void MainWindow::runPolarAlignment(const PolarPlan& plan, QWidget* parent, std::optional<MountPointing> verifiedHome)
{
    if (mountDialog_ || plateSolve_) return;
    const MountRun run = mountRun(plan.simulated, kPolarAlignmentEnabled);
    auto input = mountRunInput(run);
    // The plan holds for one place and one side of the pier.
    const auto changed = [this,side = run.guide.mount.pierSide,&plan]() -> QString {
        if (site_.latitudeDeg != plan.latitude || site_.longitudeDeg != plan.longitude)
            return "Your place changed. Close the planner and start again.";
        return session_->guider().status().guide.mount.pierSide == side ? QString{}
            : "The side of the pier changed. Close the planner and start again.";
    };
    const auto both = [changed](std::function<QString()> check) {
        return [changed,check = std::move(check)] {
            const auto issue = check();
            return issue.isEmpty() ? changed() : issue;
        };
    };
    input.unavailable = both(input.unavailable);
    const auto unavailable = both(mountRunWatch(run));
    const auto clearSky = qScopeGuard([&] { if (plan.simulated) simulatedCamera_->sky().hideStars(false); });
    for (;;)
    {
        PolarSequenceDialog sequence(plan,session_->guider(),unavailable,input,verifiedHome,parent);
        verifiedHome.reset(); // Measure again requires a fresh pole-home check after returning manually.
        mountDialog_ = &sequence;
        const int result = sequence.exec();
        mountDialog_ = nullptr;
        if (result != QDialog::Accepted || !sequence.completed()) return;
        PolarAlignmentDialog adjustment(plan,input,sequence.samples(),sequence.lastCapture(),parent);
        mountDialog_ = &adjustment;
        adjustment.exec();
        mountDialog_ = nullptr;
        if (adjustment.result() != PolarAlignmentDialog::kMeasureAgain) return;
    }
}

void MainWindow::solvePreview(const PlateSolveSettings& settings, QWidget* parent, PolarCapture* capture)
{
    if (plateSolve_) return;
    PlateSolveDialog::Input input;
    input.polar = capture;
    auto* camera = activeCamera();
    const auto run = session_->runId();
    input.available = [this, camera, run] {
        return session_->runId() == run && session_->cameraSettingsEditable()
            && !session_->schedule() && !session_->exposureBorrowed()
            && session_->guider().status().guide.mode == GuideMode::Idle
            && activeCamera() == camera && (!camera || !camera->controls()->liveEditPending());
    };
    const auto resolved = resolvedObservingSite();
    if (latestFrame_ && input.available())
    {
        const auto& frame = *latestFrame_;
        input.heightDeg = resolved.arcsecPerPixel().value_or(0) * frame.height / 3600;
        input.description = QString("%1 × %2 pixels · %3").arg(frame.width).arg(frame.height)
            .arg(camera ? "Live camera" : "Playback or test source");
        if (camera)
        {
            const auto range = camera->controls()->controlRange(0);
            const double seconds = session_->observersExposure();
            input.exposure.seconds = seconds;
            if (range && camera->controls()->canChange(0) && seconds > 0 && seconds <= 30)
            {
                input.exposure.minimum = std::max(0.000001, range->first / 1e6);
                input.exposure.maximum = range->second / 1e6;
                input.requestExposure = [camera](double s) { camera->requestExposure(s * 1e6); };
            }
        }
    }
    else
    {
        input.description = session_->exposureBorrowed() ? "Close Measure → Focus first: it has set another exposure."
            : "Start idle Preview before testing a star field.";
        input.available = [] { return false; };
    }
    PlateSolveDialog dialog(std::move(input), settings, parent);
    plateSolve_ = &dialog;
    dialog.run();
    plateSolve_ = nullptr;
    // Cancelling a feedback exposure does not invalidate the last solver test.
    if (capture && capture->progress && capture->cancelled) return;
    const auto test = capture ? std::optional<bool>(capture->sample.has_value()) : dialog.lastTest();
    if (test && run == session_->runId())
    {
        testedSettings_ = settings;
        testedRun_ = run;
        testPassed_ = *test;
    }
}

void MainWindow::onSiteAndInstrument()
{
    SiteDialog dialog(this);
    dialog.setSite(site_);
    const ClockCheckSettings clockCheck = savedClockCheckSettings();
    dialog.setClockCheck(clockCheck.ntpEnabled, clockCheck.ntpServer);
    if (dialog.exec() != QDialog::Accepted) return;
    applySite(dialog.site(), dialog.ntpCheck(), dialog.ntpServer());
}

void MainWindow::applySite(const ObservingSite& site, bool ntp, const QString& server)
{
    saveSite(site, ntp, server);
    site_ = site;
    syncEffectiveSite();
    if (collabDialog_) collabDialog_->syncObservingSite(site_);
    session_->setClockCheck(true, ntp && !server.isEmpty() ? server.toStdString() : std::string());
    showMessage("Site and instrument saved; they are recorded from the next clip on.", 4000);
    // Feature-32: dawn and the Moon's altitude follow the site's position.
    updateSessionEndRow(std::chrono::system_clock::now());
}

CollabFieldAnswer MainWindow::collabFieldOf(const QString& eventUtc, double lonDeg, double latDeg) const
{
    const QDateTime time = QDateTime::fromString(eventUtc.trimmed(), Qt::ISODateWithMs);
    if (!flashesLockedSolve_ || !flashesLockedSolve_->view.valid || !time.isValid()) return {};
    // Where the image was at the time of the flash, not where it is now.
    const auto shift = flashesTrack_.at(flashesSolveStabGen_, time.toMSecsSinceEpoch());
    if (!shift) return {};
    const auto pixel = flashesLockedSolve_->view.project(lonDeg, latDeg,
        shift->x() - flashesLockedSolve_->baseSensorDx, shift->y() - flashesLockedSolve_->baseSensorDy);
    const bool inside = pixel && pixel->x() >= 0.0 && pixel->x() < lastFrameWidth_
        && pixel->y() >= 0.0 && pixel->y() < lastFrameHeight_;
    return {true, inside, inside ? pixel : std::nullopt};
}

void MainWindow::offerCollabReport(const QString& path, bool hostReport)
{
    QPushButton* open = hostReport ? openGroupReport_ : openCollabReport_;
    open->setProperty("reportPath", path);
    open->show();
    collabReportOffer_->show();
}

void MainWindow::openCollabDialog()
{
    // In a group, or with the window open, the observer has read the warning
    // already, and a partner's flash may be waiting.
    if (collabDialog_ && (collabDialog_->isVisible() || collabDialog_->isActiveSession()))
    {
        showCollabDialog();
        return;
    }
    auto* warning = new QMessageBox(QMessageBox::Warning, "Watch together is experimental",
        "Watch together is experimental.", QMessageBox::Cancel, this);
    warning->setObjectName("watchTogetherExperimental");
    warning->setAttribute(Qt::WA_DeleteOnClose);
    warning->setInformativeText("So far it has only been validated in simulations, "
                                "not in a real field test with many observers.");
    warning->setDefaultButton(warning->addButton("Continue", QMessageBox::AcceptRole));
    connect(warning, &QDialog::accepted, this, &MainWindow::showCollabDialog);
    warning->open();
}

void MainWindow::showCollabDialog()
{
    if (!collabDialog_)
    {
        collabDialog_ = new CollabDialog(lunarAtlasLocalSolver_, effectiveObservingSite(), this, session_->outputRoot());
        collabDialog_->setLocalContextProvider([this]() {
            CollabLocalContext ctx;
            ctx.watchFolder = session_->activeWatchFolder();
            ctx.sourceName = ui_->sourceComboBox ? ui_->sourceComboBox->currentText() : QString{};
            if (recordingSelected() && !recordingPath_.isEmpty())
            {
                const QString fn = QFileInfo(recordingPath_).fileName();
                ctx.sourceName = ctx.sourceName.isEmpty() ? fn : (ctx.sourceName + QStringLiteral(" — ") + fn);
            }
            CameraFamilyPanel* cam = activeCamera();
            ctx.isPlaybackOrTestSource = !cam || (latestFrame_ && (latestFrame_->replayed || latestFrame_->testSource));
            ctx.cameraSummary = cam
                ? QStringLiteral("%1 (%2×%3)").arg(cam->sourceName()).arg(lastFrameWidth_).arg(lastFrameHeight_)
                : QStringLiteral("%1×%2").arg(lastFrameWidth_).arg(lastFrameHeight_);
            ctx.clockOffsetNote = QString::fromStdString(session_->clockRecord()).trimmed();
            const auto rs = session_->recordingStatus();
            if (rs.active && !rs.parentFolder.isEmpty() && !rs.name.isEmpty())
                ctx.activeContinuousSerPath = QDir(QDir(rs.parentFolder).filePath(rs.name)).filePath(QStringLiteral("recording.ser"));
            if (flashesLockedSolve_ && flashesLockedSolve_->view.valid)
            {
                ctx.lunarCoordsLocked = true;
                ctx.lunarSolverName = flashesLockedSolve_->view.solverShortName();
                const QString centerStr = flashesLockedSolve_->view.frameCenter
                    ? formatSelenographicCoord(*flashesLockedSolve_->view.frameCenter) : QStringLiteral("locked");
                ctx.lunarCoordsSummary = QStringLiteral("%1 · %2 · %3 km/px")
                    .arg(ctx.lunarSolverName, centerStr)
                    .arg(flashesLockedSolve_->view.scaleKmPerPx, 0, 'f', 2);
            }
            return ctx;
        });
        collabDialog_->setFieldProvider([this](const QString& eventUtc, double lonDeg, double latDeg) {
            return collabFieldOf(eventUtc, lonDeg, latDeg);
        });
        CollabRecoveryBridge bridge;
        bridge.configure = [this](bool enabled, uint64_t cacheBudgetBytes) {
            session_->configureCollabRecovery(enabled, cacheBudgetBytes);
        };
        bridge.requestNoticeHold = [this](const QString& ownerKey,
            std::chrono::system_clock::time_point captureUtc,
            std::chrono::system_clock::time_point expiresAt, double spanSec) {
            return session_->requestCollabNoticeHold(ownerKey, captureUtc, expiresAt, spanSec);
        };
        bridge.cancelNoticeHold = [this](const QString& ownerKey) {
            session_->cancelCollabNoticeHold(ownerKey);
        };
        bridge.keepUntilWatchEnds = [this](const QString& ownerKey) {
            return session_->keepCollabFramesUntilWatchEnds(ownerKey);
        };
        bridge.requestRecoveryCheck = [this](CollabRecoveryRequest req) {
            return session_->requestCollabRecoveryCheck(std::move(req));
        };
        bridge.promoteClip = [this](EventClip clip, std::optional<LockedLunarSolve> lockedSolve) {
            return session_->promoteCollabRecoveryClip(std::move(clip), std::move(lockedSolve));
        };
        bridge.holdStatus = [this]() {
            return session_->collabHoldStatus();
        };
        bridge.sendPendingFlash = [this] {
            if (flashesEpisodeTimer_) flashesEpisodeTimer_->stop();
            flushImmediateCollabEpisode();
        };
        bridge.clipsBegun = [this] { return session_->clipsBegun(); };
        bridge.pendingClip = [this](uint64_t lastClip) { return session_->pendingClip(lastClip); };
        bridge.faintSearchDelay = [this] {
            const double frames = static_cast<double>(session_->faintSearchLookBack());
            return std::chrono::milliseconds(static_cast<qint64>(1000 * frames / std::max(1.0, measuredFps_)));
        };
        collabDialog_->setRecoveryBridge(std::move(bridge));
        updateCollabRecoveryReadiness();
        connect(collabDialog_, &CollabDialog::statusBadgeChanged, this, [this](const QString& text, bool active) {
            if (detectionPanel_) detectionPanel_->setCollabStatus(text, active);
        });
        connect(collabDialog_, &CollabDialog::watchCollabSummaryUpdated, this, [this](const QString& watchFolder) {
            // A run that is still monitoring gets the section when it ends.
            const QString active = session_->activeWatchFolder();
            if (active.isEmpty() || QDir::cleanPath(watchFolder) != QDir::cleanPath(active))
                session_->rewriteReport(watchFolder);
        });
        connect(collabDialog_, &CollabDialog::watchReportReady, this, &MainWindow::offerCollabReport);
        connect(collabDialog_, &CollabDialog::finishingChanged, this, [this](const QString& text) {
            if (collabClosingProgress_) collabClosingProgress_->setLabelText(text);
        });
        connect(collabDialog_, &CollabDialog::watchesEnded, this, &MainWindow::closeAfterCollabWatch);
        connect(collabDialog_, &CollabDialog::checksFinished, this, [this] {
            if (partnerCheckProgress_)
            {
                partnerCheckProgress_->reset(); // Or its own timer shows it again.
                partnerCheckProgress_->hide();
            }
            const auto stop = std::exchange(stopAfterPartnerChecks_, {});
            if (stop && session_->mode() == Session::Mode::Monitoring) stop();
        });
    }
    collabDialog_->refreshTheme(currentUiTheme());
    collabDialog_->show();
    collabDialog_->raise();
    collabDialog_->activateWindow();
}

void MainWindow::onCameraSupport()
{
    std::vector<CameraFamilyPanel*> panels;
    for (const auto& family : cameraFamilies_)
        if (family.panel != simulatedCamera_) panels.push_back(family.panel);
    CameraSupportDialog dialog(panels, session_->isRunning(), this);
    // Checked once the window shows, so it does not appear late.
    QTimer::singleShot(0, &dialog, &CameraSupportDialog::checkAll);
    dialog.exec();
    updateControls();
}

void MainWindow::onScheduleRecording()
{
    if (occultation_->locked())
    {
        showMessage("The recording of an occultation is switched on. Cancel it there first.", 6000);
        openOccultation();
        return;
    }
    const bool undated = recordingSelected() && preparedReader_ && !preparedReader_->hasAbsoluteTime();
    QDialog dialog(this);
    dialog.setWindowTitle("Schedule a recording");
    auto* form = new QFormLayout(&dialog);
    auto* start = new QDateTimeEdit(&dialog);
    start->setObjectName("scheduleStart");
    start->setTimeZone(QTimeZone::UTC);
    start->setDisplayFormat("yyyy-MM-dd HH:mm:ss 'UTC'");
    auto* seconds = new QDoubleSpinBox(&dialog);
    seconds->setObjectName("scheduleSeconds");
    seconds->setRange(1, 36000);
    seconds->setDecimals(1);
    seconds->setSuffix(" s");
    const auto current = session_->schedule();
    const auto toQt = [](std::chrono::system_clock::time_point time) {
        return QDateTime::fromMSecsSinceEpoch(std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count(),
            QTimeZone::UTC);
    };
    start->setDateTime(toQt(current ? current->start : std::chrono::system_clock::now() + std::chrono::minutes{1}));
    seconds->setValue(current ? std::chrono::duration<double>(current->end - current->start).count() : 30);
    form->addRow("From", start);
    form->addRow("For", seconds);
    auto* note = new QLabel("It runs while Monitoring, by the frames' times. For a predicted transit or "
        "occultation, start a little before the prediction.", &dialog);
    if (undated) note->setText("A UTC schedule needs a source with known capture UTC. You can clear the existing schedule.");
    note->setWordWrap(true);
    form->addRow(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(!undated);
    auto* clear = buttons->addButton("Clear the schedule", QDialogButtonBox::ResetRole);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(clear, &QPushButton::clicked, &dialog, [this, &dialog] {
        session_->cancelSchedule();
        showMessage("The scheduled recording is cleared.", 4000);
        dialog.reject();
    });
    if (dialog.exec() == QDialog::Accepted)
    {
        const auto from = std::chrono::system_clock::time_point{} + std::chrono::milliseconds{start->dateTime().toMSecsSinceEpoch()};
        session_->scheduleRecording({from, from + std::chrono::duration_cast<std::chrono::system_clock::duration>(
            std::chrono::duration<double>(seconds->value()))});
        showMessage("Recording scheduled. It runs while Monitoring.", 4000);
    }
    updateStatusLabel();
}

void MainWindow::onOutputFolder()
{
    if (session_->isRunning() || session_->timeLapseFinalizing())
    {
        showMessage("Stop the stream before changing the output folder.", 4000);
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle("Output folder");
    auto* layout = new QVBoxLayout(&dialog);
    auto* note = new QLabel(
        "Everything SeleneWatch saves goes into subfolders of this single folder:\n"
        "events/moon/, events/sky/, recordings/, and timelapses/.\n"
        "Changing the folder affects new output only; existing files are not moved.",
        &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* row = new QHBoxLayout;
    auto* path = new QLineEdit(QDir::toNativeSeparators(session_->outputRoot()), &dialog);
    path->setObjectName("outputFolderPath");
    path->setMinimumWidth(380);
    auto* choose = new QPushButton("Choose…", &dialog);
    auto* standard = new QPushButton("Default", &dialog);
    standard->setToolTip(QDir::toNativeSeparators(defaultOutputFolder()));
    row->addWidget(path, 1);
    row->addWidget(choose);
    row->addWidget(standard);
    layout->addLayout(row);
    auto* infoLabel = new QLabel(&dialog);
    infoLabel->setObjectName("outputFolderInfo");
    infoLabel->setWordWrap(true);
    layout->addWidget(infoLabel);
    const auto refreshInfo = [&] {
        const QString candidate = path->text().trimmed().isEmpty()
            ? defaultOutputFolder()
            : QDir::cleanPath(QDir::fromNativeSeparators(path->text().trimmed()));
        const auto free = freeBytesAt(candidate);
        QString msg = free
            ? QString("Free disk space: %1 GiB").arg(static_cast<double>(*free) / kGiB, 0, 'f', 1)
            : QString("Free disk space: unknown (drive/location not found)");
        if (isCloudSyncedPath(candidate))
        {
            msg += "\nWarning: this folder appears to be inside a cloud-synced folder (OneDrive/Dropbox/Drive). "
                   "High-rate FITS/SER capture can saturate uploads or lock files.";
        }
        infoLabel->setText(msg);
    };
    refreshInfo();
    connect(path, &QLineEdit::textChanged, &dialog, refreshInfo);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(choose, &QPushButton::clicked, &dialog, [&dialog, path] {
        const QString chosen = QFileDialog::getExistingDirectory(&dialog, "Output folder", path->text());
        if (!chosen.isEmpty()) path->setText(QDir::toNativeSeparators(chosen));
    });
    connect(standard, &QPushButton::clicked, &dialog, [path] {
        path->setText(QDir::toNativeSeparators(defaultOutputFolder()));
    });
    if (dialog.exec() != QDialog::Accepted) return;
    QString error;
    if (!applyOutputFolder(QDir::fromNativeSeparators(path->text().trimmed()), error))
        QMessageBox::warning(this, "Output folder", error);
}

bool MainWindow::applyOutputFolder(const QString& folder, QString& error)
{
    if (session_->isRunning() || session_->timeLapseFinalizing())
    {
        error = "Stop the stream before changing the output folder.";
        return false;
    }
    const QString def = QDir::cleanPath(defaultOutputFolder());
    const QString target = folder.trimmed().isEmpty() ? def : QDir::cleanPath(QDir(folder.trimmed()).absolutePath());
    const OutputFolderCheck check = checkOutputFolder(target, 0, true);
    if (!check.ok)
    {
        error = QString("%1 The output folder is unchanged.").arg(check.error);
        return false;
    }
    if (!customOutputRoot_)
    {
        const QString stored = target.compare(def, Qt::CaseInsensitive) == 0 ? QString() : target;
        saveOutputFolder(stored);
    }
    session_->setOutputRoot(target);
    if (collabDialog_) collabDialog_->setOutputRoot(target);
    QString msg = QString("Output folder set to %1 (for new output).").arg(QDir::toNativeSeparators(target));
    if (isCloudSyncedPath(target))
        msg += " Warning: cloud-synced folders can interfere with high-rate capture.";
    showMessage(msg, 6000);
    return true;
}

bool MainWindow::recreateOutputFolder(QString& error)
{
    const uint64_t reserve = captureStorageDialog_ ? captureStorageDialog_->captureSettings().diskReserveBytes : 0;
    const QString root = session_->outputRoot();
    const OutputFolderCheck recreated = checkOutputFolder(root, reserve, true);
    if (!recreated.ok)
    {
        error = recreated.error;
        showMessage(error, 8000);
        return false;
    }
    if (recreated.belowReserve && recreated.freeBytes)
    {
        showMessage(QString("Recreated %1. Warning: %2 GiB free, below the disk reserve of %3 GiB.")
            .arg(QDir::toNativeSeparators(root))
            .arg(static_cast<double>(*recreated.freeBytes) / kGiB, 0, 'f', 1)
            .arg(static_cast<double>(reserve) / kGiB, 0, 'f', 0), 8000);
    }
    else
    {
        showMessage(QString("Recreated output folder %1.").arg(QDir::toNativeSeparators(root)), 6000);
    }
    return true;
}

bool MainWindow::ensureOutputFolderReady(const QString& actionName)
{
    const uint64_t reserve = captureStorageDialog_ ? captureStorageDialog_->captureSettings().diskReserveBytes : 0;
    const OutputFolderCheck check = checkOutputFolder(session_->outputRoot(), reserve, false);
    if (check.ok)
    {
        if (check.belowReserve && check.freeBytes)
        {
            showMessage(QString("Warning: %1 GiB free on %2, below the disk reserve of %3 GiB.")
                .arg(static_cast<double>(*check.freeBytes) / kGiB, 0, 'f', 1)
                .arg(QDir::toNativeSeparators(session_->outputRoot()))
                .arg(static_cast<double>(reserve) / kGiB, 0, 'f', 0), 8000);
        }
        return true;
    }
    showMessage(check.error, 8000);
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen")
    {
        return false;
    }
    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle("Output folder unavailable");
    box.setText(QString("Cannot start %1: %2").arg(actionName, check.error));
    if (session_->isRunning())
        box.setInformativeText("You can recreate the current folder in place, or stop the stream first to choose a different folder.");
    QPushButton* recreateBtn = nullptr;
    if (check.folderMissing && !check.mountMissing)
        recreateBtn = box.addButton("Recreate folder", QMessageBox::AcceptRole);
    QPushButton* chooseBtn = box.addButton("Choose folder…", QMessageBox::ActionRole);
    if (session_->isRunning())
    {
        chooseBtn->setEnabled(false);
        chooseBtn->setToolTip("Stop the stream first to choose a different output folder.");
    }
    box.addButton(QMessageBox::Cancel);
    box.exec();
    if (recreateBtn && box.clickedButton() == recreateBtn)
    {
        QString error;
        if (!recreateOutputFolder(error))
        {
            QMessageBox::warning(this, "Output folder", error);
            return false;
        }
        return true;
    }
    if (box.clickedButton() == chooseBtn)
    {
        onOutputFolder();
        return checkOutputFolder(session_->outputRoot(), reserve, false).ok;
    }
    return false;
}

void MainWindow::checkLegacyEventsNotice()
{
    if (customOutputRoot_ || qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen"
        || qEnvironmentVariableIsSet("SELENEWATCH_SETTINGS_NAME"))
    {
        return;
    }
    if (legacyOutputNoticeShown()) return;
    const QString legacyEvents = QDir::cleanPath(QDir(QCoreApplication::applicationDirPath()).filePath("events"));
    const QDir legacyDir(legacyEvents);
    const bool hasLegacyEvents = legacyDir.exists()
        && !legacyDir.entryList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot).isEmpty()
        && legacyEvents.compare(QDir::cleanPath(session_->outputRoot()), Qt::CaseInsensitive) != 0;
    const QString legacyRec = savedLegacyRecordingFolder();
    if (!hasLegacyEvents && legacyRec.isEmpty())
    {
        markLegacyOutputNoticeShown();
        return;
    }
    markLegacyOutputNoticeShown();
    QString text = QString("New SeleneWatch output is now saved in %1.")
        .arg(QDir::toNativeSeparators(session_->outputRoot()));
    if (hasLegacyEvents)
        text += QString("\n\nExisting files in %1 were left where they are.").arg(QDir::toNativeSeparators(legacyEvents));
    if (!legacyRec.isEmpty())
        text += QString("\n\nPrevious recordings in %1 were left where they are.").arg(QDir::toNativeSeparators(legacyRec));
    QMessageBox box(this);
    box.setIcon(QMessageBox::Information);
    box.setWindowTitle("Output folder location");
    box.setText(text);
    QPushButton* openBtn = hasLegacyEvents ? box.addButton("Open old folder", QMessageBox::ActionRole) : nullptr;
    box.addButton(QMessageBox::Ok);
    box.exec();
    if (openBtn && box.clickedButton() == openBtn)
        QDesktopServices::openUrl(QUrl::fromLocalFile(legacyEvents));
}

void MainWindow::onRecordClicked()
{
    const bool recording = session_->recordingStatus().active;
    if (!recording && (session_->recordingStartPending() || !session_->finishingWork().isEmpty())) return;
    if (!recording && !ensureOutputFolderReady("recording"))
    {
        updateControls();
        return;
    }
    const uint64_t maxFrames = (!recording && recordFramesSpinBox_)
        ? static_cast<uint64_t>(recordFramesSpinBox_->value())
        : 0;
    std::optional<LunarAtlasRecordingSnapshot> atlasSnapshot;
    std::string atlasSkipReason;
    if (!recording)
    {
        lunarAtlasRecordingMovingSamples_ = 0;
        lunarAtlasRecordingInvalidated_ = false;
        if (workspace_ == Workspace::LunarAtlas && lunarAtlasPanel_ && lunarAtlasPanel_->saveWithRecording())
        {
            if (lunarAtlasTracker_.state() == AtlasTrackState::Moving)
            {
                lunarAtlasRecordingInvalidated_ = true;
                atlasSkipReason = "telescope was moving when recording started";
            }
            else
            {
                atlasSnapshot = currentLunarAtlasRecordingSnapshot();
            }
        }
    }
    if (!session_->requestRecording(!recording, maxFrames, std::move(atlasSnapshot), std::move(atlasSkipReason)))
        showMessage("Start Preview or Monitoring before recording.", 4000);
    updateControls();
}

void MainWindow::onRecordingChanged()
{
    const auto status = session_->recordingStatus();
    continuousRecordingProblem_ = status.failed ? QString::fromStdString(status.endReason) : QString();
    if (!status.active && !status.endReason.empty())
    {
        lunarAtlasRecordingMovingSamples_ = 0;
        lunarAtlasRecordingInvalidated_ = false;
        QString atlasNote;
        if (status.lunarAtlasSaved)
            atlasNote = QStringLiteral(" (+ Lunar Atlas overlay & feature list)");
        else if (!status.lunarAtlasSkipReason.empty())
            atlasNote = QStringLiteral(" (Lunar Atlas overlay skipped: %1)").arg(QString::fromStdString(status.lunarAtlasSkipReason));
        showMessage(QString("Recording %1 ended: %2. %3 frames%4.")
            .arg(status.name, QString::fromStdString(status.endReason)).arg(status.frames).arg(atlasNote));
    }
    else if (status.active)
        showMessage(QString("Recording %1to %2.")
            .arg(status.frameLimit > 0 ? QString("up to %1 frames ").arg(status.frameLimit) : QString("every frame "))
            .arg(QDir::toNativeSeparators(status.parentFolder)));
    updateControls();
    updateStatusLabel();
}

// Feature-33: Record turns into a red Stop button that shows the recording's
// length; the length is stream time, as in the RECORDING line.
void MainWindow::updateRecordButton()
{
    const auto status = session_->recordingStatus();
    recordButton_->setText(status.active ? "Stop " + recordingLength(status.streamSeconds)
        : session_->recordingStartPending() ? QString("Starting recording…") : QString("Record"));
    recordButton_->setToolTip(status.active ? "Stops the recording. The time is the recording's length."
        : recordReserved() ? "The recording of an occultation waits for its time. To record something else, cancel it under Occultation in the Tools bar." : kRecordTip);
    if (status.active == recordButtonStops_) return;
    recordButtonStops_ = status.active;
    recordButton_->setIcon(recordMark(status.active));
    recordButton_->setStyleSheet(status.active
        ? "QPushButton { background:#b3261e; color:white; font-weight:bold; border:1px solid #7a1912;"
          " border-radius:4px; padding:3px 10px; }"
          " QPushButton:hover { background:#c8352c; } QPushButton:pressed { background:#8f1e17; }"
        : QString());
}

// Feature-27: clips of events and a continuous recording are saved
// independently, so the badge's help always names both.
QString MainWindow::savingText(bool eventClips) const
{
    return QString("Automatic event clips %1 · Continuous recording %2.")
        .arg(eventClips ? "on" : "off", session_->recordingStatus().active ? "on" : "off");
}

QString MainWindow::recordingReadout() const
{
    const auto status = session_->recordingStatus();
    if (status.active)
    {
        if (status.frameLimit > 0)
        {
            return QString("● RECORDING %1/%2 frames (%3 s, %4 GB at %5 MB/s).")
                .arg(status.frames).arg(status.frameLimit).arg(status.streamSeconds, 0, 'f', 0)
                .arg(static_cast<double>(status.bytes) / 1e9, 0, 'f', 2).arg(status.megabytesPerSecond, 0, 'f', 0);
        }
        return QString("● RECORDING %1 s, %2 frames, %3 GB written at %4 MB/s.")
            .arg(status.streamSeconds, 0, 'f', 0).arg(status.frames)
            .arg(static_cast<double>(status.bytes) / 1e9, 0, 'f', 2).arg(status.megabytesPerSecond, 0, 'f', 0);
    }
    if (const auto schedule = session_->schedule())
    {
        if (recordingSelected() && preparedReader_ && !preparedReader_->hasAbsoluteTime())
            return QStringLiteral("Schedule waiting for a source with known capture UTC.");
        return QString("Recording scheduled from %1 UTC for %2 s; it runs %3.")
            .arg(utcText(schedule->start).replace('T', ' ').chopped(1))
            .arg(std::chrono::duration<double>(schedule->end - schedule->start).count(), 0, 'f', 1)
            .arg(schedule->inPreview ? "in Preview" : "while Monitoring");
    }
    return {};
}

// The tolerance is chosen as a share of the field and sent in frame pixels.
void MainWindow::sendTolerance()
{
    if (frameShortSide_ <= 0) return;
    session_->guider().setTolerance(guidingPanel_->tolerancePercent() / 100.0 * frameShortSide_);
    session_->guider().setGiveUpTolerance(guidingPanel_->giveUpPercent() / 100.0 * frameShortSide_);
}

void MainWindow::onChooseMountDriver()
{
    std::string error;
    const auto chosen = chooseAscomTelescope(ascomDriver_.toStdString(), error);
    if (!chosen)
    {
        showMessage(QString("ASCOM chooser: %1").arg(QString::fromStdString(error)), 8000);
        return;
    }
    if (chosen->empty()) return;
    ascomDriver_ = QString::fromStdString(*chosen);
    guidingPanel_->setAscomDriver(ascomDriver_);
    saveGuidingSettings();
}

void MainWindow::onConnectMount()
{
    Guider& guider = session_->guider();
    if (guidingPanel_->mountKind() == GuidingPanel::MountKind::Simulated)
    {
        guider.requestConnect([pointing = simulatedPointing_] { return std::make_unique<SimulatedMount>(pointing); });
        showMessage("Simulated mount: it moves the Moon of the simulated camera and of the Synthetic source, and nothing else.", 6000);
        return;
    }
    if (ascomDriver_.isEmpty())
    {
        showMessage("Choose an ASCOM telescope driver first.", 5000);
        return;
    }
    guider.requestConnect([progId = ascomDriver_.toStdString()] { return std::make_unique<AscomMount>(progId); });
    showMessage(QString("Connecting to %1…").arg(ascomDriver_), 5000);
}

// The stabilization follows the whole picture by itself. Solved coordinates are
// lost only when it leaves a box of the observer's for that.
void MainWindow::autoSelectLock()
{
    if (!session_->isRunning()) return;
    if (guidingPanel_->drawingLock()) chooseDrawing(Drawing::None);
    Guider& guider = session_->guider();
    if (const LockStatus lock = guider.status().lock; lock.state != LockState::Off && !lock.automatic)
        invalidateFlashesLunarSolve(QStringLiteral("lock box released"), flashesLockedSolve_.has_value());
    guider.requestAutomaticLock();
    showMessage("Locking on the automatic box…", 3000);
}

// The guider's status reaches the panel, the preview boxes, and the status bar.
void MainWindow::onLockChanged()
{
    const GuiderStatus all = session_->guider().status();
    guidingPanel_->setStatus(all);
    // Feature-32: guiding that stopped by itself ends a guided session.
    if (sessionRun_ && all.guide.unplannedStops > sessionRun_->guideStops)
    {
        sessionRun_->guideStops = all.guide.unplannedStops;
        endSession("guiding stopped: " + QString::fromStdString(all.guide.message));
    }
    checkTrackingStop(all.guide);
    updateSessionEndRow(std::chrono::system_clock::now());
    const LockStatus& status = all.lock;
    const bool lockedNow = status.state != LockState::Off;
    if (hasGuidingLock_ != lockedNow)
    {
        hasGuidingLock_ = lockedNow;
        updateViewportDrawButtons();
    }
    const QString guiding = all.guide.mode == GuideMode::Idle ? QString() : QString(" | %1").arg(guideModeName(all.guide.mode));
    if (status.state == LockState::Off)
    {
        ui_->previewWidget->setLockBoxes({}, {}, false);
        lockLabel_->setText("Lock: off" + guiding);
        return;
    }
    // The found box appears with the first search; green while the lock holds.
    const QRect locked(status.region.x, status.region.y, status.region.width, status.region.height);
    std::optional<QRectF> found;
    if (status.lastMatch) found = QRectF(locked).translated(status.foundDx, status.foundDy);
    const bool valid = status.lastMatch && status.lastMatch->valid && status.state == LockState::Locked;
    if (tlViewMode_ == TimelapseViewMode::Live)
        ui_->previewWidget->setLockBoxes(locked, found, valid);
    const QString methodTag = status.method == LockMethod::DiskCentroid ? "Disk centroid" : "Feature Lock";
    if (status.state != LockState::Locked)
        lockLabel_->setText(QString("Lock: %1").arg(lockStateName(status.state)) + guiding);
    else if (status.estimateValid)
        lockLabel_->setText(QString("Lock: %1, dx %2, dy %3 px").arg(methodTag).arg(status.estimateDx, 0, 'f', 1).arg(status.estimateDy, 0, 'f', 1) + guiding);
    else
        lockLabel_->setText(QString("Lock: %1 (measuring)").arg(methodTag) + guiding);
}

void MainWindow::renderPreview()
{
    if (!latestFrame_ || lunarAtlasImage_ || tlViewMode_ != TimelapseViewMode::Live) return;
    try
    {
        DisplayLevels levels;
        QImage image = frameToPreviewImage(*latestFrame_, displayPanel_->displaySettings(), &levels);
        if (planetExposure_) planetExposure_->setPicture(image);
        ui_->previewWidget->setImage(std::move(image));
        displayPanel_->showLevels(levels);
    }
    catch (const MemoryLimitError&) { showMessage("Preview skipped: RAM ceiling reached"); }
}

void MainWindow::updateDetectionDisplay()
{
    const auto position = ui_->previewWidget->selectedPosition();
    const DetectionOverlay overlay = detectionDock_->isVisible() ? detectionPanel_->overlay() : DetectionOverlay::None;
    session_->setDetectionDisplay(overlay, position ? position->x() : -1, position ? position->y() : -1);
    ui_->previewWidget->setDetectionOverlay({}, {});
}

void MainWindow::setupStatusBar()
{
    modeLabel_ = new ElidedLabel("STOPPED", Qt::ElideRight, this);
    modeLabel_->setObjectName("captureModeLabel");
    QFont badgeFont = modeLabel_->font();
    badgeFont.setBold(true);
    const int minBadgeWidth = std::max(112, QFontMetrics(badgeFont).horizontalAdvance("MONITORING") + 28);
    modeLabel_->setMinimumWidth(minBadgeWidth);
    modeLabel_->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    modeLabel_->setAlignment(Qt::AlignCenter);
    // Messages carry folder paths and error reasons, so they get the whole
    // width; a path that still does not fit keeps both of its ends.
    messageLabel_ = new ElidedLabel({}, Qt::ElideMiddle);
    messageLabel_->setObjectName("statusMessage");
    messageLabel_->setMinimumHeight(messageLabel_->fontMetrics().height());  // no jump when a message appears
    messageTimer_ = new QTimer(this);
    messageTimer_->setSingleShot(true);
    connect(messageTimer_, &QTimer::timeout, this, [this] { messageLabel_->clear(); });

    statusLabel_ = new ElidedLabel("Status: Idle");
    fpsLabel_ = new ElidedLabel("FPS: --");
    framesLabel_ = new ElidedLabel("Frames: 0");
    framesLabel_->setObjectName("framesReadout");
    candidatesLabel_ = new ElidedLabel;
    bufferLabel_ = new ElidedLabel;
    bufferLabel_->setObjectName("bufferReadout");
    frameLabel_ = new ElidedLabel("No frame yet");
    lockLabel_ = new ElidedLabel("Lock: off");
    lockLabel_->setObjectName("lockReadout");
    stabilizeSeparator_ = new QFrame;
    stabilizeSeparator_->setFrameShape(QFrame::VLine);
    stabilizeSeparator_->setFrameShadow(QFrame::Sunken);
    stabilizeSeparator_->hide();
    stabilizeLabel_ = new ElidedLabel;
    stabilizeLabel_->setObjectName("stabilizeReadout");
    stabilizeLabel_->hide();

    // Room for the usual values, so the readouts do not shift as numbers
    // change. A longer text widens its readout while the window has room.
    statusLabel_->setMinimumWidth(150);
    fpsLabel_->setMinimumWidth(80);
    framesLabel_->setMinimumWidth(100);
    candidatesLabel_->setMinimumWidth(110);
    bufferLabel_->setMinimumWidth(210);
    frameLabel_->setMinimumWidth(160);

    auto* readouts = new QHBoxLayout;
    readouts->setContentsMargins(0, 0, 0, 0);
    readouts->setSpacing(8);
    const QList<QLabel*> labels{statusLabel_, fpsLabel_, framesLabel_, candidatesLabel_, bufferLabel_, frameLabel_, lockLabel_};
    for (QLabel* label : labels)
    {
        if (label != labels.front())
        {
            auto* separator = new QFrame;
            separator->setFrameShape(QFrame::VLine);
            separator->setFrameShadow(QFrame::Sunken);
            readouts->addWidget(separator);
        }
        readouts->addWidget(label);
    }
    readouts->addWidget(stabilizeSeparator_);
    readouts->addWidget(stabilizeLabel_);
    readouts->addStretch(1);

    auto* area = new QWidget(this);
    auto* rows = new QVBoxLayout(area);
    rows->setContentsMargins(4, 0, 0, 0);
    rows->setSpacing(1);
    messageRow_ = new QHBoxLayout;
    messageRow_->setSpacing(14);
    processingLabel_ = new QLabel;
    processingLabel_->setObjectName("processingReadout");
    processingLabel_->hide();
    processingWarning_ = new ElidedLabel;
    processingWarning_->setObjectName("processingWarning");
    processingWarning_->hide();
    messageRow_->addWidget(processingLabel_);
    messageRow_->addWidget(processingWarning_);
    messageRow_->addWidget(messageLabel_, 1);
    rows->addLayout(messageRow_);
    rows->addLayout(readouts);
    statusBar()->setStyleSheet("QStatusBar::item { border: none; }");
    statusBar()->addPermanentWidget(area, 1);

    updateBufferReadout();
    updateCandidateReadout();
}

void MainWindow::setupPreviewZoomBar()
{
    // Preview toolbar that keeps zoom/draw controls on the left and view toggles
    // flush right on one row at normal widths, wrapping the hint and right toggles
    // onto a second row whenever space gets tight so no control is ever clipped.
    class PreviewBarWidget final : public QWidget
    {
    public:
        explicit PreviewBarWidget(QWidget* parent) : QWidget(parent)
        {
            auto* vbox = new QVBoxLayout(this);
            vbox->setContentsMargins(0, 0, 0, 0);
            vbox->setSpacing(3);
            row1_ = new QHBoxLayout();
            row1_->setContentsMargins(0, 0, 0, 0);
            row1_->setSpacing(4);
            row2Widget_ = new QWidget(this);
            row2_ = new QHBoxLayout(row2Widget_);
            row2_->setContentsMargins(0, 0, 0, 0);
            row2_->setSpacing(4);
            row2Widget_->hide();
            vbox->addLayout(row1_);
            vbox->addWidget(row2Widget_);
        }
        void setupGroups(QWidget* left, QWidget* hint, QWidget* right)
        {
            left_ = left; hint_ = hint; right_ = right;
            left_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            right_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            row1_->addWidget(left_);
            row1_->addWidget(hint_, 1);
            row1_->addWidget(right_);
        }
        [[nodiscard]] QSize minimumSizeHint() const override
        {
            const int lw = left_ ? left_->sizeHint().width() : 0;
            const int rw = (right_ ? right_->sizeHint().width() : 0)
                + (hint_ ? hint_->minimumSizeHint().width() : 0) + row2_->spacing();
            return {std::max(lw, rw), QWidget::minimumSizeHint().height()};
        }
    protected:
        bool event(QEvent* event) override
        {
            if (event->type() == QEvent::LayoutRequest || event->type() == QEvent::Show)
                updateWrap(width());
            return QWidget::event(event);
        }
        void resizeEvent(QResizeEvent* event) override
        {
            updateWrap(event->size().width());
            QWidget::resizeEvent(event);
        }
    private:
        void updateWrap(int availW)
        {
            if (updatingWrap_ || !left_ || !hint_ || !right_ || availW <= 0) return;
            const int hintMin = std::max(hint_->minimumSizeHint().width(), 64);
            const int need = left_->sizeHint().width() + hintMin + right_->sizeHint().width()
                + 2 * row1_->spacing() + 4;
            const bool shouldWrap = availW < need;
            if (shouldWrap == wrapped_) return;
            updatingWrap_ = true;
            wrapped_ = shouldWrap;
            if (wrapped_)
            {
                row1_->removeWidget(hint_);
                row1_->removeWidget(right_);
                row1Spacer_ = new QSpacerItem(0, 0, QSizePolicy::Expanding, QSizePolicy::Minimum);
                row1_->addItem(row1Spacer_);
                hint_->setParent(row2Widget_);
                right_->setParent(row2Widget_);
                row2_->addWidget(hint_, 1);
                row2_->addWidget(right_);
                hint_->show();
                right_->show();
                row2Widget_->show();
            }
            else
            {
                row2Widget_->hide();
                row2_->removeWidget(hint_);
                row2_->removeWidget(right_);
                if (row1Spacer_)
                {
                    row1_->removeItem(row1Spacer_);
                    delete row1Spacer_;
                    row1Spacer_ = nullptr;
                }
                hint_->setParent(this);
                right_->setParent(this);
                row1_->addWidget(hint_, 1);
                row1_->addWidget(right_);
                hint_->show();
                right_->show();
            }
            updatingWrap_ = false;
        }
        QHBoxLayout* row1_{nullptr};
        QWidget* row2Widget_{nullptr};
        QHBoxLayout* row2_{nullptr};
        QSpacerItem* row1Spacer_{nullptr};
        QWidget* left_{nullptr};
        QWidget* hint_{nullptr};
        QWidget* right_{nullptr};
        bool wrapped_{false};
        bool updatingWrap_{false};
    };

    auto* zoomBar = new PreviewBarWidget(ui_->centralWidget);
    zoomBar->setObjectName("previewZoomBar");
    auto* leftGroup = new QWidget(zoomBar);
    auto* leftRow = new QHBoxLayout(leftGroup);
    leftRow->setContentsMargins(0, 0, 0, 0);
    leftRow->setSpacing(4);
    auto* rightGroup = new QWidget(zoomBar);
    auto* rightRow = new QHBoxLayout(rightGroup);
    rightRow->setContentsMargins(0, 0, 0, 0);
    rightRow->setSpacing(4);

    leftRow->addWidget(new QLabel("View:", leftGroup));

    zoomFitButton_ = new QToolButton(leftGroup);
    zoomFitButton_->setObjectName("previewZoomFit");
    zoomFitButton_->setText("Fit");
    zoomFitButton_->setCheckable(true);
    zoomFitButton_->setChecked(true);
    zoomFitButton_->setToolTip("Fit the live frame to the preview window.");

    zoom100Button_ = new QToolButton(leftGroup);
    zoom100Button_->setObjectName("previewZoom100");
    zoom100Button_->setText("100%");
    zoom100Button_->setCheckable(true);
    zoom100Button_->setToolTip("Show actual sensor pixels (1:1).");

    zoom200Button_ = new QToolButton(leftGroup);
    zoom200Button_->setObjectName("previewZoom200");
    zoom200Button_->setText("200%");
    zoom200Button_->setCheckable(true);
    zoom200Button_->setToolTip("Zoom to 200% of actual pixels.");

    zoomReadoutLabel_ = new QLabel("Fit", leftGroup);
    zoomReadoutLabel_->setObjectName("previewZoomLabel");

    // Feature-51 Phase 2: context-sensitive quick drawing tools right on the
    // preview bar, synced with the panel tools via chooseDrawing().
    auto makeDrawBtn = [&](const QString& text, const QString& objName, const QString& tip) {
        auto* btn = new QToolButton(leftGroup);
        btn->setObjectName(objName);
        btn->setText(text);
        btn->setCheckable(true);
        btn->setToolTip(tip);
        return btn;
    };
    previewDrawLockButton_ = makeDrawBtn("Lock box", "previewDrawLock",
        "Draw a guiding / stabilization lock box directly on the preview (drag around a crater or planet).");
    previewClearLockButton_ = new QToolButton(leftGroup);
    previewClearLockButton_->setObjectName("previewClearLock");
    previewClearLockButton_->setText("Clear lock");
    previewClearLockButton_->setToolTip("Release the current guiding lock box. When Stabilize detection is enabled, "
        "stabilization automatically picks a feature lock on the next frame.");
    previewClearLockButton_->hide();
    previewShowLockCheckBox_ = new QCheckBox("Show guiding / stabilization lock", leftGroup);
    previewShowLockCheckBox_->setObjectName("previewShowLock");
    previewShowLockCheckBox_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    previewShowLockCheckBox_->setChecked(QSettings().value("preview/showLockOverlay", true).toBool());
    previewShowLockCheckBox_->setToolTip("Show or hide the guiding lock box, automatic stabilization lock box, "
        "stabilized edge exclusion strips, and preview legend. Display only — tracking and stabilization keep running.");
    previewDrawAnchorButton_ = makeDrawBtn("Anchor", "previewDrawAnchor",
        "Draw a sunlit lunar anchor box on the preview for Time-lapse shift & rotation alignment.");
    measureButton_ = makeDrawBtn("Measure", "previewMeasure",
        "Measure brightness in a rectangle or polygon, or estimate sharpness on the Moon’s limb.");
    QPixmap bars(32, 32);
    bars.fill(Qt::transparent);
    {
        QPainter painter(&bars);
        painter.setPen(QPen(measureButton_->palette().buttonText(), 3));
        int x = 4;
        for (const int height : {7, 16, 24, 12, 19, 5})
        {
            painter.drawLine(x, 28, x, 28 - height);
            x += 5;
        }
    }
    measureButton_->setIcon(QIcon(bars));
    measureButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    previewDrawMaskButton_ = makeDrawBtn("Mask", "previewDrawMask",
        "Draw a mask on the preview to leave camera pixels out of detection: roofs, trees or streetlights in the "
        "sky, sensor defects on the Moon.");
    previewDrawRoiButton_ = makeDrawBtn("ROI", "previewDrawRoi",
        "Drag a hardware camera ROI directly on the live preview (Preview mode only).");
    previewDrawAnchorButton_->hide();
    previewDrawMaskButton_->hide();
    previewDrawRoiButton_->hide();

    // Feature-51 Phase 4: dedicated Time-lapse viewport mode switcher bar (visible only in Time-lapse mode).
    tlViewGroup_ = new QWidget(ui_->centralWidget);
    tlViewGroup_->setObjectName("timelapseViewSwitcher");
    auto* tlRow = new QHBoxLayout(tlViewGroup_);
    tlRow->setContentsMargins(0, 0, 0, 0);
    tlRow->setSpacing(4);
    tlRow->addWidget(new QLabel("Time-lapse view:", tlViewGroup_));
    auto makeTlBtn = [&](const QString& text, const QString& objName, const QString& tip, TimelapseViewMode mode) {
        auto* btn = new QToolButton(tlViewGroup_);
        btn->setObjectName(objName);
        btn->setText(text);
        btn->setCheckable(true);
        btn->setToolTip(tip);
        tlRow->addWidget(btn);
        connect(btn, &QToolButton::clicked, this, [this, mode] { setTimelapseViewMode(mode); });
        return btn;
    };
    tlViewLiveButton_ = makeTlBtn("Live camera", "tlViewLiveButton",
        "Show the live camera or recording stream in the main preview.", TimelapseViewMode::Live);
    tlViewLiveButton_->setChecked(true);
    tlViewLatestButton_ = makeTlBtn("Latest stack", "tlViewLatestButton",
        "Show the most recently saved stack in the main preview at full zoom and pan.", TimelapseViewMode::LatestStack);
    tlViewLoopButton_ = makeTlBtn("Sequence loop", "tlViewLoopButton",
        "Play all completed stacks so far as an animated loop right inside the main preview.", TimelapseViewMode::SequenceLoop);
    tlRow->addStretch(1);
    tlViewGroup_->hide();

    previewHintLabel_ = new ElidedLabel("Mouse wheel: zoom · Drag: pan", Qt::ElideRight, zoomBar);
    previewHintLabel_->setObjectName("previewHintLabel");
    previewHintLabel_->setStyleSheet("color: #888888;");
    previewHintLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    stabilizedViewButton_ = new QToolButton(rightGroup);
    stabilizedViewButton_->setObjectName("previewStabilizedView");
    stabilizedViewButton_->setText("Stabilized view");
    stabilizedViewButton_->setCheckable(true);
    stabilizedViewButton_->setEnabled(false);
    stabilizedViewButton_->setToolTip("Enable 'Stabilize detection against drift/shake' in the Detection panel to view "
        "the stabilized preview (display only; raw recordings and clips are never altered).");

    histogramToggleButton_ = new QToolButton(rightGroup);
    histogramToggleButton_->setObjectName("previewHistogramToggle");
    histogramToggleButton_->setText("Histogram");
    histogramToggleButton_->setCheckable(true);
    histogramToggleButton_->setToolTip("Show or hide the live native-ADU histogram in the right sidebar.");

    focusViewButton_ = new QToolButton(rightGroup);
    focusViewButton_->setObjectName("previewFocusView");
    focusViewButton_->setText("Focus view");
    focusViewButton_->setCheckable(true);
    focusViewButton_->setToolTip("Hide all side panels to maximize the live camera view (F11). Click again to restore.");

    leftRow->addWidget(zoomFitButton_);
    leftRow->addWidget(zoom100Button_);
    leftRow->addWidget(zoom200Button_);
    leftRow->addSpacing(6);
    leftRow->addWidget(zoomReadoutLabel_);
    leftRow->addSpacing(6);
    leftRow->addWidget(previewDrawLockButton_);
    leftRow->addWidget(previewClearLockButton_);
    leftRow->addWidget(previewShowLockCheckBox_);
    leftRow->addWidget(previewDrawAnchorButton_);
    leftRow->addWidget(previewDrawMaskButton_);
    leftRow->addWidget(previewDrawRoiButton_);
    leftRow->addWidget(measureButton_);
    rightRow->addWidget(stabilizedViewButton_);
    rightRow->addWidget(histogramToggleButton_);
    rightRow->addWidget(focusViewButton_);
    zoomBar->setupGroups(leftGroup, previewHintLabel_, rightGroup);

    const int previewIndex = ui_->verticalLayout->indexOf(ui_->previewWidget);
    ui_->verticalLayout->insertWidget(std::max(0, previewIndex), zoomBar);
    ui_->verticalLayout->insertWidget(std::max(0, previewIndex) + 1, tlViewGroup_);

    // Feature-51 Phase 4: collapsible bottom Latest stacks horizontal strip (Time-lapse mode only).
    timelapseStackStrip_ = new TimelapseStackStrip(ui_->centralWidget);
    timelapseStackStrip_->hide();
    ui_->verticalLayout->addWidget(timelapseStackStrip_);
    connect(timelapseStackStrip_, &TimelapseStackStrip::stackSelected, this, &MainWindow::inspectTimelapseStack);

    connect(zoomFitButton_, &QToolButton::clicked, this, [this] { ui_->previewWidget->setFitToWindow(); });
    connect(zoom100Button_, &QToolButton::clicked, this, [this] { ui_->previewWidget->setZoom(1.0); });
    connect(zoom200Button_, &QToolButton::clicked, this, [this] { ui_->previewWidget->setZoom(2.0); });
    connect(previewDrawLockButton_, &QToolButton::toggled, this, [this](bool on) {
        if (guidingPanel_) guidingPanel_->setDrawingLock(on);
        chooseDrawing(on ? Drawing::LockBox : Drawing::None);
        if (on) showMessage("Drag a rectangle on the preview around a crater or planet to lock on it.", 5000);
    });
    connect(previewClearLockButton_, &QToolButton::clicked, this, [this] {
        if (guidingPanel_ && guidingPanel_->drawingLock()) chooseDrawing(Drawing::None);
        const bool ownBox = !session_->guider().status().lock.automatic;
        session_->guider().requestUnlock();
        hasGuidingLock_ = false;
        if (ownBox) invalidateFlashesLunarSolve(QStringLiteral("lock cleared"), flashesLockedSolve_.has_value());
        ui_->previewWidget->setLockBoxes({}, {}, false);
        updateViewportDrawButtons();
        showMessage("Guiding lock cleared.", 3000);
    });
    connect(previewShowLockCheckBox_, &QCheckBox::toggled, this, [this](bool on) {
        QSettings().setValue("preview/showLockOverlay", on);
        syncLunarAtlasPreviewMode();
        updateStabilizeReadout(latestDetection_);
    });
    connect(previewDrawAnchorButton_, &QToolButton::toggled, this, [this](bool on) {
        if (timelapsePanel_) timelapsePanel_->setSelectingAnchor(on);
        chooseDrawing(on ? Drawing::Anchor : Drawing::None);
        if (on) showMessage("Drag a steady sunlit lunar region on the preview to set the time-lapse anchor.", 6000);
    });
    connect(previewDrawMaskButton_, &QToolButton::toggled, this, [this](bool on) {
        if (detectionPanel_) detectionPanel_->setDrawingMask(on);
        chooseDrawing(on ? Drawing::Mask : Drawing::None);
        if (on) showMessage("Drag a rectangle or click corners and double-click to close a mask shape.", 5000);
    });
    connect(previewDrawRoiButton_, &QToolButton::toggled, this, [this](bool on) {
        if (CameraFamilyPanel* camera = selectedCamera(); camera && camera->controls())
            camera->controls()->setDrawingRoi(on);
        chooseDrawing(on ? Drawing::CameraRoi : Drawing::None);
        if (on) showMessage("Drag a rectangle on the preview to set the camera's hardware ROI.", 5000);
    });
    connect(stabilizedViewButton_, &QToolButton::toggled, this, [this] { updateStabilizeReadout(latestDetection_); });
    connect(ui_->previewWidget, &PreviewWidget::zoomChanged, this, &MainWindow::updateZoomControls);
}

void MainWindow::updateZoomControls(double effectiveZoom, bool fitToWindow)
{
    if (!zoomFitButton_ || !zoom100Button_ || !zoom200Button_ || !zoomReadoutLabel_) return;
    const QSignalBlocker bFit(zoomFitButton_);
    const QSignalBlocker b100(zoom100Button_);
    const QSignalBlocker b200(zoom200Button_);
    zoomFitButton_->setChecked(fitToWindow);
    zoom100Button_->setChecked(!fitToWindow && std::abs(effectiveZoom - 1.0) < 0.01);
    zoom200Button_->setChecked(!fitToWindow && std::abs(effectiveZoom - 2.0) < 0.01);
    const int pct = std::max(1, static_cast<int>(std::lround(effectiveZoom * 100.0)));
    zoomReadoutLabel_->setText(fitToWindow ? QString("Fit (%1%)").arg(pct) : QString("%1%").arg(pct));
}

void MainWindow::setupBlipControls()
{
    const QSignalBlocker blocked(ui_->blipKindComboBox);
    ui_->blipKindComboBox->clear();
    ui_->blipKindComboBox->addItem("Bright flash", static_cast<int>(BlipKind::BrightFlash));
    ui_->blipKindComboBox->addItem("Dark transit", static_cast<int>(BlipKind::DarkTransit));
    ui_->blipKindComboBox->addItem("Moving streak (meteor)", static_cast<int>(BlipKind::MovingStreak));
    ui_->blipKindComboBox->addItem("Blinking mover (aircraft)", static_cast<int>(BlipKind::BlinkingMover));
    ui_->blipKindComboBox->addItem("Lightning", static_cast<int>(BlipKind::Lightning));
    ui_->blipKindComboBox->addItem("ISS silhouette (transit)", static_cast<int>(BlipKind::IssSilhouette));
    connect(ui_->blipKindComboBox, &QComboBox::currentIndexChanged, this, &MainWindow::onBlipKindChanged);
}

BlipKind MainWindow::selectedBlipKind() const
{
    const QVariant kindData = ui_->blipKindComboBox->currentData();
    return kindData.isValid() ? static_cast<BlipKind>(kindData.toInt()) : BlipKind::BrightFlash;
}

void MainWindow::onBlipKindChanged()
{
    const BlipKind kind = selectedBlipKind();
    ui_->blipFwhmSpinBox->setEnabled(kind != BlipKind::Lightning);
    // Feature-48: the ISS is sized by its length and darkens by a share of the light.
    const bool iss = kind == BlipKind::IssSilhouette;
    ui_->blipFwhmLabel->setText(iss ? "Length:" : "FWHM:");
    ui_->blipFwhmSpinBox->setToolTip(iss
        ? "The station's length in original frame pixels. The default is the ISS about 45° up (41″ long) at the "
          "image scale of Settings → Site and instrument, or 120 px without one. Overhead it is about 54″."
        : "Full width at half maximum of the Gaussian, in original frame pixels");
    ui_->blipAmplitudeLabel->setText(iss ? "Blocks:" : "Peak:");
    ui_->blipAmplitudeSpinBox->setSuffix(iss ? " %" : " ADU");
    ui_->blipAmplitudeSpinBox->setToolTip(iss
        ? "The share of the light the station's outline blocks. Against the sunlit Moon it is nearly black."
        : "Change in native sample units (ADU): 12-bit units for a 12-bit frame. Values clamp at the stream's limits.");
    switch (kind)
    {
    case BlipKind::BrightFlash:
        ui_->blipFwhmSpinBox->setValue(3.0);
        ui_->blipAmplitudeSpinBox->setValue(std::min(100.0, ui_->blipAmplitudeSpinBox->maximum()));
        ui_->blipFramesSpinBox->setValue(2);
        break;
    case BlipKind::DarkTransit:
        ui_->blipFwhmSpinBox->setValue(10.0);
        ui_->blipAmplitudeSpinBox->setValue(std::min(120.0, ui_->blipAmplitudeSpinBox->maximum()));
        ui_->blipFramesSpinBox->setValue(6);
        break;
    case BlipKind::MovingStreak:
        ui_->blipFwhmSpinBox->setValue(2.5);
        ui_->blipAmplitudeSpinBox->setValue(std::min(120.0, ui_->blipAmplitudeSpinBox->maximum()));
        ui_->blipFramesSpinBox->setValue(6);
        break;
    case BlipKind::BlinkingMover:
        ui_->blipFwhmSpinBox->setValue(3.0);
        ui_->blipAmplitudeSpinBox->setValue(std::min(140.0, ui_->blipAmplitudeSpinBox->maximum()));
        ui_->blipFramesSpinBox->setValue(55);
        break;
    case BlipKind::Lightning:
        ui_->blipAmplitudeSpinBox->setValue(std::min(50.0, ui_->blipAmplitudeSpinBox->maximum()));
        ui_->blipFramesSpinBox->setValue(2);
        break;
    case BlipKind::IssSilhouette:
    {
        const std::optional<double> scale = resolvedObservingSite().arcsecPerPixel();
        ui_->blipFwhmSpinBox->setValue(scale && *scale > 0 ? std::clamp(41.0 / *scale, 4.0, 1000.0) : 120.0);
        ui_->blipAmplitudeSpinBox->setValue(95.0);
        ui_->blipFramesSpinBox->setValue(4);
        break;
    }
    }
    updateBlipReadout();
}

void MainWindow::showMessage(const QString& text, int timeoutMs)
{
    messageLabel_->setText(text);
    // Feature-47: the status page shows the last message, after it has gone.
    if (!text.isEmpty())
    {
        lastMessage_ = text;
        lastMessageTime_ = QDateTime::currentDateTimeUtc();
    }
    if (timeoutMs > 0)
        messageTimer_->start(timeoutMs);
    else
        messageTimer_->stop();
}

bool MainWindow::recordingSelected() const
{
    return ui_->sourceComboBox->currentData().toString()=="recording";
}
void MainWindow::addCameraFamily(CameraFamilyPanel* panel,const QString& dockTitle,const QString& dockName)
{
    auto* dock=new QDockWidget(dockTitle,this);
    dock->setObjectName(dockName);
    auto* scroll=new QScrollArea(dock);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(panel);
    dock->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea,dock);
    dock->setFloating(true);
    dock->hide();
    QAction* toggle=dock->toggleViewAction();
    toggle->setVisible(false);
    viewMenu_->addAction(toggle);
    connect(dock, &QDockWidget::visibilityChanged, this, [this](bool) { syncToolButtons(); });
    connect(panel,&CameraFamilyPanel::applyRequested,this,&MainWindow::onApplyCamera);
    connect(panel,&CameraFamilyPanel::liveControlsRequested,this,&MainWindow::onApplyLiveCamera);
    connect(panel,&CameraFamilyPanel::availabilityChanged,this,[this] {
        syncEffectiveSite();
        updateControls();
    });
    if (CameraSettingsEditor* controls = panel->controls())
    {
        controls->setExposureRange(watch_ == Watch::MoonShadows ? ExposureRange::Planetary
            : watch_ == Watch::SkySlow ? ExposureRange::Sky : ExposureRange::Fast);
        connect(controls, &CameraSettingsEditor::roiDrawingChanged, this, [this, panel](bool drawing) {
            if (drawing && selectedCamera() != panel) return;
            chooseDrawing(drawing ? Drawing::CameraRoi : Drawing::None);
            if (drawing) showMessage("Drag a rectangle on the preview to set the camera ROI.", 5000);
        });
        connect(controls, &CameraSettingsEditor::roiApplyRequested, this, [this, panel](const QString& note) {
            if (selectedCamera() != panel) return;
            applyCameraRoiChange(note);
        });
        connect(controls, &CameraSettingsEditor::roiAdjusted, this, [this, panel](const QString& note) {
            if (selectedCamera() != panel || note.isEmpty()) return;
            showMessage(note, 5000);
        });
    }
    cameraFamilies_.push_back({panel,dock});
}
CameraFamilyPanel* MainWindow::selectedCamera() const
{
    const QString key=ui_->sourceComboBox->currentData().toString();
    for (const auto& family:cameraFamilies_)
        if (family.panel->sourceKey()==key) return family.panel;
    return nullptr;
}
CameraFamilyPanel* MainWindow::activeCamera() const
{
    for (const auto& family:cameraFamilies_)
        if (family.panel->madeSource()) return family.panel;
    return nullptr;
}

// Which controls can be used depends on the source and on whether it runs.
void MainWindow::updateControls()
{
    updateFlashWidth();
    updateLensFocus();
    const bool running = session_->isRunning();
    const bool recording = recordingSelected();
    const bool monitoring = session_->mode()==Session::Mode::Monitoring;
    const bool timeLapsing = session_->mode()==Session::Mode::TimeLapse;
    const bool timeLapseFinalizing = session_->timeLapseFinalizing();
    const QString finishing = session_->finishingWork();
    const bool finishingSession = !finishing.isEmpty();
    if (finishingSession && !finishingTimer_->isActive()) finishingTimer_->start();
    else if (!finishingSession) finishingTimer_->stop();
    // A time-lapse says so by itself, and a report of an earlier watch closes nothing.
    const bool closing = finishingSession && !timeLapseFinalizing && !monitoring && !timeLapsing;
    showClosingSession(closing ? finishing : QString{});
    const bool busy = running || timeLapseFinalizing || finishingSession;
    const bool recordPending = session_->recordingStartPending();
    const bool pending = session_->modeChangePending();

    CameraFamilyPanel* selected = selectedCamera();
    const QString sourceKey = ui_->sourceComboBox->currentData().toString();
    const bool chosen = !sourceKey.isEmpty();
    const bool syntheticSelected = sourceKey == "synthetic";
    ui_->startButton->setEnabled(!busy && !startWhenRead_ && chosen && (!selected || selected->hasCamera()));
    ui_->startButton->setVisible(!running);
    ui_->startButton->setText(closing ? "Closing…" : "Start preview");
    if (connectAtStartup_)
    {
        connectAtStartup_->setVisible(selected != nullptr);
        connectAtStartup_->setEnabled(!busy && selected);
        const QSignalBlocker blocked(connectAtStartup_);
        connectAtStartup_->setChecked(selected && startupCamera_ == selected->sourceKey());
    }
    if (recordingFileGroup_) recordingFileGroup_->setVisible(recording);
    if (testingAction_) testingAction_->setEnabled(!busy);
    ui_->stopButton->setEnabled(running || startWhenRead_.has_value());
    ui_->stopButton->setVisible(running || startWhenRead_.has_value());
    ui_->stopButton->setText(startWhenRead_ ? QStringLiteral("Cancel start") : QStringLiteral("Stop"));
    const bool showTlPrimary = (workspace_ == Workspace::TimeLapse) || timeLapsing || timeLapseFinalizing;
    const bool showAtlasPrimary = (workspace_ == Workspace::LunarAtlas) && !timeLapsing && !timeLapseFinalizing;
    ui_->monitoringButton->setEnabled(running && !showTlPrimary && !showAtlasPrimary && !session_->sourceFinished()
        && !pending && (monitoring || (!finishingSession && !mountStartBlocked() && !recordPending
            && !session_->recordingStatus().active)));
    ui_->monitoringButton->setVisible(running && !showTlPrimary && !showAtlasPrimary);
    ui_->monitoringButton->setText(monitoring ? "Stop monitoring" : closing ? "Closing…" : "Start monitoring");
    const bool canOpenImage = canOpenLunarAtlasImage();
    if (toolbarAtlasOpenImageButton_)
        toolbarAtlasOpenImageButton_->setVisible(canOpenImage);
    ui_->previewWidget->setAcceptDrops(canOpenImage);
    if (tlViewMode_ == TimelapseViewMode::Live)
        ui_->previewWidget->setEmptyText(canOpenImage
            ? "Drop a Moon image here or click Open image…"
            : "Choose a source and press Start");
    if (toolbarAtlasIdentifyButton_)
    {
        const bool atlasBusy = lunarAtlasStacking_ || (lunarAtlasClient_ && lunarAtlasClient_->isBusy());
        const bool hasImage = (running || latestFrame_ != nullptr || lunarAtlasImage_) && showAtlasPrimary;
        const bool ready = lunarAtlasCanIdentify();
        toolbarAtlasIdentifyButton_->setVisible(hasImage);
        toolbarAtlasIdentifyButton_->setEnabled(hasImage && ready);
        toolbarAtlasIdentifyButton_->setText(atlasBusy ? "Solving…" : "Identify Moon");
        toolbarAtlasIdentifyButton_->setStyleSheet((atlasBusy || !ready) ? QString{} : primaryActionStyle(currentUiTheme()));
    }
    if (lunarAtlasPanel_)
    {
        lunarAtlasPanel_->setStreamRunning(running || latestFrame_ != nullptr);
        lunarAtlasPanel_->setStillImage(lunarAtlasImage_.has_value(), lunarAtlasOpeningImage_);
        lunarAtlasPanel_->setIdentifyAllowed(lunarAtlasCanIdentify());
    }
    if (toolbarTimelapseButton_)
    {
        toolbarTimelapseButton_->setVisible((running && showTlPrimary) || timeLapseFinalizing);
        if (timeLapseFinalizing)
        {
            toolbarTimelapseButton_->setText("Finalizing…");
            toolbarTimelapseButton_->setEnabled(false);
            toolbarTimelapseButton_->setStyleSheet({});
        }
        else if (timeLapsing)
        {
            toolbarTimelapseButton_->setText("Stop time-lapse");
            toolbarTimelapseButton_->setEnabled(true);
            toolbarTimelapseButton_->setStyleSheet(stopActionStyle(currentUiTheme()));
        }
        else
        {
            toolbarTimelapseButton_->setText("Start time-lapse");
            toolbarTimelapseButton_->setEnabled(running && !monitoring && !pending && !session_->sourceFinished()
                && !session_->recordingStatus().active && !recordPending && !mountStartBlocked() && !finishingSession);
            toolbarTimelapseButton_->setStyleSheet(primaryActionStyle(currentUiTheme()));
        }
    }
    ui_->saveNowButton->setEnabled(running && monitoring && !pending && !session_->sourceFinished() && !session_->manualSavePending());
    ui_->saveNowButton->setVisible(running && monitoring);
    if (recordButton_)
    {
        updateRecordButton();
        recordButton_->setEnabled(session_->recordingStatus().active
            || (running && !timeLapsing && !finishingSession && !recordPending && !pending && !session_->sourceFinished() && !recordReserved()));
    }
    if (recordFramesSpinBox_)
        recordFramesSpinBox_->setEnabled(!session_->recordingStatus().active && !recordPending && !timeLapsing && !finishingSession && !recordReserved());
    ui_->injectFlashButton->setEnabled(running && !timeLapsing && !timeLapseFinalizing && synthetic_ != nullptr);
    ui_->injectFlashButton->setVisible(testingTools_ && syntheticSelected);

    ui_->sourceComboBox->setEnabled(!busy);
    const bool watchEditable = !busy || (!timeLapseFinalizing && session_->canChangePreviewWatch());
    if (workspaceButtons_)
    {
        for (QAbstractButton* btn : workspaceButtons_->buttons())
            btn->setEnabled(watchEditable);
    }
    if (detectionPanel_)
    {
        detectionPanel_->setTargetEditable(watchEditable);
        detectionPanel_->setWatchTimelapseEditable(!monitoring);
        detectionPanel_->setFaintSearchEditable(!monitoring);
        detectionPanel_->setNoiseMeasurable(running && !pending && session_->mode() == Session::Mode::Preview && !session_->sourceFinished());
        const bool tlTransits = timeLapsing && timelapsePanel_ && timelapsePanel_->settings().watchTransits;
        QString detail;
        if (tlTransits)
        {
            switch (session_->timeLapseStatus().transitWatch)
            {
            case TransitWatchState::Watching: detail = "watching between bursts"; break;
            case TransitWatchState::Saving: detail = "saving transit clip"; break;
            case TransitWatchState::Capturing: detail = "paused during burst capture"; break;
            case TransitWatchState::Stacking: detail = "paused during stacking"; break;
            case TransitWatchState::Off:
            case TransitWatchState::Finished: break;
            }
        }
        detectionPanel_->setTimeLapseState(timeLapsing, tlTransits, detail);
    }
    ui_->openFileButton->setEnabled(!busy && recording);
    ui_->loopCheckBox->setEnabled(!busy && recording);
    const bool loopActive = !busy && recording && ui_->loopCheckBox->isChecked();
    ui_->loopSecondsSpinBox->setEnabled(loopActive);
    ui_->loopModeComboBox->setEnabled(loopActive);

    // The speed may change while a recording plays.
    ui_->speedComboBox->setEnabled(recording);
    ui_->targetFpsSpinBox->setEnabled(!selected);
    if (fpsGroup_) fpsGroup_->setVisible(!selected && chosen);
    if (recordingPlaybackGroup_) recordingPlaybackGroup_->setVisible(recording);
    if (playbackBar_) playbackBar_->setVisible(!selected && chosen);
    if (captureStorageDialog_) captureStorageDialog_->setRunning(running, recording || selected);
    for (const auto& family : cameraFamilies_)
    {
        const bool thisFamily = family.panel == selected;
        family.dock->setEnabled(thisFamily);
        const bool cameraLocked = finishingSession || (running && !session_->cameraSettingsEditable());
        family.panel->setRunning(running && thisFamily, cameraLocked);
        family.dock->setToolTip(cameraLocked ? QStringLiteral("Camera settings are locked while capture owns the camera.") : QString());
    }
    syncToolButtons();
    if (guidingPanel_)
    {
        guidingPanel_->setAvailable(running);
        guidingPanel_->setMountStartBlocked(mountStartBlocked() || finishingSession);
    }
    if (timelapsePanel_)
    {
        const bool hasLock = session_->guider().status().lock.state == LockState::Locked;
        timelapsePanel_->setStreamInfo(running, monitoring || pending || mountStartBlocked() || finishingSession,
            session_->recordingStatus().active || recordPending, timeLapsing,
            measuredFps_, lastFrameWidth_, lastFrameHeight_, lastFrameBpp_, lastFrameStackChannels_, hasLock, timeLapseFinalizing);
        timelapsePanel_->setLiveCamera(!running || session_->streamInfo().liveExposureSeconds > 0);
        const bool transitStabilized = watch_ == Watch::MoonShadows
            ? detectionPanel_->settings().stabilizeDetection
            : savedDetectionSettings(Watch::MoonShadows).stabilizeDetection;
        timelapsePanel_->setTransitOptions(target() == Target::Moon,
            hasSavedDetectionSettings(Watch::MoonShadows), watchEditable, transitStabilized);
    }
    updateStabilizeReadout(latestDetection_);
    updateViewportDrawButtons();
}

void MainWindow::updateStabilizeReadout(const DetectionSummary& summary)
{
    const bool sky = target() == Target::Sky;
    const bool atlas = workspace_ == Workspace::LunarAtlas;
    const bool enabled = !sky && detectionPanel_ && detectionPanel_->settings().stabilizeDetection;
    if (stabilizedViewButton_)
    {
        stabilizedViewButton_->setVisible(!sky && !atlas);
        stabilizedViewButton_->setEnabled(enabled && !atlas);
        if (!atlas && !enabled && stabilizedViewButton_->isChecked())
        {
            const QSignalBlocker blocked(stabilizedViewButton_);
            stabilizedViewButton_->setChecked(false);
        }
        stabilizedViewButton_->setToolTip(enabled
            ? "Shifts the live preview to match detector stabilization so you can see the steady target and noise map. "
              "Display only — raw recordings and clips are never altered."
            : "Enable 'Stabilize detection against drift/shake' in the Detection panel to view the stabilized preview "
              "(display only; raw recordings and clips are never altered).");
    }
    if (ui_ && ui_->previewWidget)
    {
        const bool lockedOrHolding = summary.stabilizationState == StabilizationState::Locked
            || summary.stabilizationState == StabilizationState::GraceHold;
        const bool showDetectionStabilization = !atlas && tlViewMode_ == TimelapseViewMode::Live
            && enabled && lockedOrHolding;
        const bool shiftActive = showDetectionStabilization
            && stabilizedViewButton_ && stabilizedViewButton_->isChecked();
        ui_->previewWidget->setDisplayShift(shiftActive
            ? QPointF(summary.stabilizationDx, summary.stabilizationDy) : QPointF(0.0, 0.0));

        const bool showLocks = !previewShowLockCheckBox_ || previewShowLockCheckBox_->isChecked();
        const bool showStabilizeOverlay = showDetectionStabilization && showLocks;
        const bool showAutoBox = showStabilizeOverlay
            && (summary.stabilizationSource == StabilizationSource::AutoPatch
                || summary.stabilizationSource == StabilizationSource::IsolatedDisk)
            && summary.stabilizationLockWidth > 0 && summary.stabilizationLockHeight > 0;
        const bool stabUsesGuidingBox = showStabilizeOverlay
            && summary.stabilizationSource == StabilizationSource::GuidingBox;
        ui_->previewWidget->setGuidingLockLabel(stabUsesGuidingBox
            ? QStringLiteral("Guiding + Stabilize lock") : QStringLiteral("Guiding lock"));
        const std::optional<QRectF> autoBox = showAutoBox
            ? std::optional<QRectF>(QRectF(summary.stabilizationLockX, summary.stabilizationLockY,
                summary.stabilizationLockWidth, summary.stabilizationLockHeight))
            : std::nullopt;
        ui_->previewWidget->setAutoStabilizeBox(autoBox,
            summary.stabilizationMethod == StabilizationMethod::DiskCentroid ? "Auto stabilize (disk)" : "Auto stabilize");
        // Also while the lock is lost for a moment, behind a cloud for example.
        ui_->previewWidget->setStabilizationLegend(!atlas && tlViewMode_ == TimelapseViewMode::Live
            && enabled && showLocks && summary.stabilizationState != StabilizationState::Off);
        ui_->previewWidget->setStabilizedBorderShift(showStabilizeOverlay
            ? QPointF(summary.stabilizationDx, summary.stabilizationDy) : QPointF(0.0, 0.0));
    }
    if (!stabilizeLabel_ || !stabilizeSeparator_) return;
    // Feature-54: the Sky watches show star drift here too, for when the
    // Detection dock is closed. The preview is not shifted for them.
    const bool starDrift = sky && detectionPanel_ && detectionPanel_->settings().compensateStarDrift;
    stabilizeSeparator_->setVisible(enabled || starDrift);
    stabilizeLabel_->setVisible(enabled || starDrift);
    if (starDrift)
    {
        switch (summary.stabilizationState)
        {
        case StabilizationState::Locked:
            stabilizeLabel_->setText(QString("Star drift: %1 px/s").arg(summary.starDriftSpeed, 0, 'f', 1));
            break;
        case StabilizationState::GraceHold:
            stabilizeLabel_->setText("Star drift: following");
            break;
        case StabilizationState::LostFallback:
            stabilizeLabel_->setText("Star drift: lost");
            break;
        case StabilizationState::Off:
            stabilizeLabel_->setText("Star drift: looking");
            break;
        }
        return;
    }
    if (!enabled) return;
    switch (summary.stabilizationState)
    {
    case StabilizationState::Locked:
        stabilizeLabel_->setText(summary.stabilizationMethod == StabilizationMethod::DiskCentroid
            ? "Stab: Disk centroid" : "Stab: Feature Lock");
        break;
    case StabilizationState::GraceHold:
        stabilizeLabel_->setText("Stab: holding shift");
        break;
    case StabilizationState::LostFallback:
        stabilizeLabel_->setText("Stab: lost (unstabilized)");
        break;
    case StabilizationState::Off:
        stabilizeLabel_->setText("Stab: waiting");
        break;
    }
}

void MainWindow::updateBufferReadout()
{
    if (!bufferLabel_)
    {
        return;
    }

    // The memory is that of every live frame: the ring, clips being
    // collected or waiting for the writer, and buffers waiting for reuse.
    const auto memory = session_->memoryUsage();
    const auto history = session_->historyUsage();
    const auto writer = session_->writerUsage();
    bufferLabel_->setText(QString("History %1 s / %2 frames; RAM %3 / %4 MiB")
        .arg(history.seconds, 0, 'f', 1).arg(history.frames)
        .arg(memory.used / 1048576.0, 0, 'f', 1).arg(memory.limit / 1048576.0, 0, 'f', 0));
    if (captureStorageDialog_) captureStorageDialog_->showUsage(memory, history, writer);
    if (guidingPanel_) guidingPanel_->setLogFailed(writer.guidingWriteFailures > 0);
}

void MainWindow::updateProcessingReadout()
{
    using Level = ProcessingReading::Level;
    const bool running = session_->isRunning();
    processingLabel_->setVisible(running);
    if (!running)
    {
        processingWarning_->hide();
        processingWarning_->clear();
        processingLabel_->clear();
        return;
    }
    const auto r = session_->processing();
    const bool estimated = r.kind == FrameCadence::Kind::Camera;
    const bool nearLimit = r.level == Level::Near;
    QString text = "Processing · Measuring";
    if (r.level == Level::Unpaced)
        text = QString("Processing %1 ms · Fast playback").arg(r.mean.total, 0, 'f', 2);
    else if (r.level != Level::Measuring)
    {
        text = QString("Processing %1%2%").arg(estimated ? "~" : "").arg(r.loadPercent, 0, 'f', 0);
        if (r.behind) text += " · Behind";
        else if (nearLimit) text += " · Near limit";
        else if (r.level == Level::High) text += " · High";
    }
    QString warning;
    if (r.behind) warning = "Processing exceeds the target frame time.";
    else if (nearLimit) warning = "Little time left between frames. Reduce the frame rate or capture area.";
    if (r.recentDrops && r.level != Level::Unpaced)
        warning += QString(" Camera reported %1 recent drops.").arg(r.recentDrops);

    const bool night = currentUiTheme() == UiTheme::NightRed;
    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    QString color;
    if (nearLimit || r.recentDrops) color = night ? "#ff4444" : dark ? "#ff8585" : "#b02020";
    else if (r.level == Level::High) color = night ? "#ef3030" : dark ? "#ffcc66" : "#925500";
    else if (r.level == Level::Normal) color = night ? "#c82525" : dark ? "#8bd5ac" : "#216b42";
    processingLabel_->setStyleSheet(color.isEmpty() ? QString{} : "color: " + color);
    processingLabel_->setText(text);
    processingWarning_->setText(warning.trimmed());
    processingWarning_->setVisible(!warning.isEmpty());

    QString detail = "Waiting for a sustained frame rate.";
    if (r.fps > 0)
    {
        const auto& m = r.mean;
        detail = QString("Recent frames · %1 fps · %2 ms average · %3 ms at the 95th percentile")
            .arg(r.fps, 0, 'f', 1).arg(m.total, 0, 'f', 2).arg(r.p95Ms, 0, 'f', 2);
        if (r.level != Level::Unpaced)
            detail += QString("\n%1 frame interval · %2 ms")
                .arg(estimated ? "Observed (load is estimated from delivered frames)" : "Target")
                .arg(r.intervalMs, 0, 'f', 2);
        detail += QString("\nMean ms per frame · Alignment %1 · Detection %2 · Flash fits %3 · Time-lapse %4 · Other %5")
            .arg(m.alignment, 0, 'f', 2).arg(std::max(0.0, m.detector - m.fits), 0, 'f', 2)
            .arg(m.fits, 0, 'f', 2).arg(m.timelapse, 0, 'f', 2)
            .arg(std::max(0.0, m.total - m.alignment - m.detector - m.timelapse), 0, 'f', 2);
    }
    detail += QString("\nLimited searches since start · Patches %1 · Enhanced flash fits %2"
                      "\nProcessing excludes input decoding, display and background writes.")
        .arg(session_->limitedSearchFrames()).arg(session_->limitedFlashFrames());
    if (session_->skippedShadowFrames())
        detail += QString("\nShadow motion skipped on %1 frames (alignment, gap or search limit).")
            .arg(session_->skippedShadowFrames());
    processingLabel_->setToolTip(detail);
}

void MainWindow::updateStreamReadout()
{
    updateProcessingReadout();
    updateBufferReadout();
    updateBlipReadout();
    if (session_->recordingStatus().active) updateRecordButton();
    if (activeCamera() || session_->recordingStatus().active || session_->schedule() || session_->watchTimelapseStatus().active)
        updateStatusLabel();

    const auto now = std::chrono::steady_clock::now();
    const uint64_t acquired = session_->acquiredFrames();
    const double elapsed = std::chrono::duration<double>(now - lastFpsSampleTime_).count();

    if (elapsed > 0.0)
    {
        const double fps = static_cast<double>(acquired - lastAcquiredSample_) / elapsed;
        currentFps_ = fps;
        if (fps > 0.1) measuredFps_ = fps;
        fpsLabel_->setText(QString("FPS: %1").arg(fps, 0, 'f', 1));
    }
    if (session_->mode() == Session::Mode::TimeLapse && timelapsePanel_)
        timelapsePanel_->updateStatus(session_->timeLapseStatus());

    lastAcquiredSample_ = acquired;
    lastFpsSampleTime_ = now;
    framesLabel_->setText(QString("Frames: %1").arg(acquired));
    if (activeCamera())
    {
        const auto drops=session_->droppedFrames();
        framesLabel_->setText(framesLabel_->text()+QString(" | SDK drops: %1").arg(drops?QString::number(*drops):"unknown"));
    }
}

void MainWindow::updateCandidateReadout()
{
    QString text = QString("Candidates: %1").arg(candidates_);
    if (manualCaptures_>0) text += QString(" | Manual: %1").arg(manualCaptures_);
    if (clipsNotSaved_ > 0)
    {
        text += QString(" (%1 not saved)").arg(clipsNotSaved_);
    }
    if (clipsLimited_ > 0) text += QString(" (%1 RAM limits)").arg(clipsLimited_);
    candidatesLabel_->setText(text);
}

// The label is always worked out from the current state, so a late
// notification cannot leave a stale text behind.
void MainWindow::updateStatusLabel()
{
    const QString finishing = session_->finishingWork();
    if (pendingMount_) statusLabel_->setText("Waiting for mount to stop tracking");
    else if (!mountStopProblem_.isEmpty()) statusLabel_->setText("Mount stop needs attention");
    else if (!finishing.isEmpty()) statusLabel_->setText("Finishing previous session… " + finishing);
    else if (sourceFailed_)
    {
        statusLabel_->setText("Status: Source failed");
    }
    else if (recordFailed_)
    {
        statusLabel_->setText("Status: Storage error");
    }
    else if (session_->isRunning())
    {
        const auto m = session_->mode();
        statusLabel_->setText(m == Session::Mode::Monitoring ? "Status: Monitoring"
            : m == Session::Mode::TimeLapse ? "Status: Time-lapse" : "Status: Preview");
    }
    else if (playbackEnded_)
    {
        statusLabel_->setText("Status: Playback finished");
    }
    else
    {
        statusLabel_->setText("Status: Stopped");
    }
    const bool monitoring=session_->mode()==Session::Mode::Monitoring;
    const bool timeLapsing=session_->mode()==Session::Mode::TimeLapse;
    const bool running=session_->isRunning();
    detectionPanel_->setMonitoring(monitoring);
    modeLabel_->setStyleSheet(modePillStyle(monitoring, timeLapsing, running));
    QString pill;
    QString tip;
    QStringList shortPills;
    if (pendingMount_)
    {
        pill = "Waiting for mount to stop tracking";
        tip = mountStopProblem_.isEmpty() ? QStringLiteral("The previous session's tracking stop is pending.") : mountStopProblem_;
    }
    else if (!mountStopProblem_.isEmpty())
    {
        pill = "Mount stop needs attention";
        tip = mountStopProblem_;
    }
    else if (!finishing.isEmpty())
    {
        pill = "FINISHING";
        tip = "Finishing previous session… " + finishing;
    }
    else if (startWhenRead_)
    {
        pill = QString("Reading index for %1…").arg(QFileInfo(startWhenRead_->path).fileName());
        tip = pill;
    }
    else if (session_->previewWatchChangePending())
    {
        pill = "PREVIEW · Applying watch…";
        tip = "Applying the selected watch.";
    }
    else if (session_->modeChangePending())
    {
        pill = monitoring ? "Stopping monitoring…" : "Starting monitoring…";
        tip = monitoring ? "Finishing the current capture before returning to Preview."
                         : "Applying the capture boundary at the next frame.";
    }
    else if (!running)
    {
        pill = "STOPPED";
        tip = "Select an input and start Preview to tune it.";
    }
    else if (timeLapsing)
    {
        pill = timelapsePanel_->settings().watchTransits ? "TIME-LAPSE · Transits" : "TIME-LAPSE";
        tip = timelapsePanel_->settings().watchTransits
            ? "Transit watching between bursts and stacks."
            : "Stacking bursts into FITS. Flash detection is OFF.";
    }
    else if (monitoring)
    {
        pill = recordFailed_ ? "MONITORING · Storage error" : "MONITORING · Event clips on";
        tip = savingText(true) + (recordFailed_
            ? "\nThe session's log or list of candidates could not be written. Check the output drive."
            : "\nStop monitoring to return to Preview and tune camera settings.");
        if (!recordFailed_) shortPills << "MONITORING";
    }
    else
    {
        pill = "PREVIEW · Event clips off";
        tip = savingText(false) + "\nTune the camera and detector, then start monitoring. Clips from before can still finish writing.";
        shortPills << "PREVIEW";
    }
    if (activeCamera() && session_->isRunning() && latestFrame_
        && latestFrame_->steadyTimestamp != std::chrono::steady_clock::time_point{})
    {
        const auto age = std::chrono::duration<double>(std::chrono::steady_clock::now() - latestFrame_->steadyTimestamp).count();
        const auto exposure = session_->streamInfo().liveExposureSeconds;
        if (age >= Guider::frameStaleAfter(std::max(exposure, 1.0 / std::max(1.0, measuredFps_))))
        {
            pill += " · Waiting for fresh camera frames";
            tip += QString("\nLast camera frame %1 s ago.").arg(age, 0, 'f', 1);
        }
    }
    if (activeCamera() && session_->isRunning() && !session_->cameraSettingsEditable())
        tip += "\nCamera settings locked by capture.";
    if (const QString recording = recordingReadout(); !recording.isEmpty())
    {
        pill += " · " + recording;
        tip += "\n" + recording;
    }
    if (running && !continuousRecordingProblem_.isEmpty())
    {
        pill += " · Recording failed";
        shortPills = {"Recording failed"};
        tip += "\nThe continuous recording ended: " + continuousRecordingProblem_ + ".";
    }
    if (const QString timelapse = watchTimelapseReadout(); !timelapse.isEmpty())
    {
        pill += " · " + timelapse;
        tip += "\n" + timelapse;
    }
    // In the tooltip only: a number that grows by noise should not draw the eye.
    if (const QString faint = faintSearchReadout(); !faint.isEmpty()) tip += "\n" + faint;
    const FaintMeteorWatch::Status meteors = session_->faintMeteorStatus();
    detectionPanel_->showFaintMeteors(meteors.active ? faintMeteorLine(meteors) : QString());
    if (!shortPills.isEmpty() && session_->recordingStatus().active) shortPills.prepend(shortPills.first() + " · ● REC");
    modeLabel_->setShortForms(shortPills);
    modeLabel_->setText(pill);
    modeLabel_->setToolTip(tip);
}

void MainWindow::updateFrameLabel(const Frame& frame)
{
    QString text = QString("%1 x %2 %3").arg(frame.width).arg(frame.height).arg(pixelFormatName(frame.format));
    if (frame.format == PixelFormat::Mono16)
    {
        if (activeCamera()) text += ", delivered 16-bit words";
        else text += QString(", %1 bits %2").arg(frame.significantBits)
            .arg(frame.alignment == BitAlignment::High ? "high" : "low");
    }
    if (frame.bayer != BayerPattern::None)
    {
        text += QString(", Bayer %1").arg(bayerPatternName(frame.bayer));
    }
    if (frameLabel_->text() != text)
    {
        frameLabel_->setText(text);
    }
    const int maximum = frame.format == PixelFormat::Mono16 ? (1 << frame.significantBits) - 1 : 255;
    ui_->blipAmplitudeSpinBox->setMaximum(maximum);
    displayPanel_->setNativeMaximum(maximum);
}

void MainWindow::updateBlipReadout()
{
    const BlipKind kind = selectedBlipKind();
    const bool wholeFrame = (kind == BlipKind::Lightning);
    const auto centre = ui_->previewWidget->selectedPosition();
    const bool busy = session_->blipBusy();
    const bool ready = wholeFrame || centre.has_value();
    ui_->injectBlipButton->setEnabled(session_->isRunning() && !session_->sourceFinished() && ready && !busy);
    if (wholeFrame)
    {
        ui_->blipPositionLabel->setText("Whole frame (no pixel selection needed)");
    }
    else
    {
        ui_->blipPositionLabel->setText(centre
            ? QString("Centre: (%1, %2)").arg(centre->x()).arg(centre->y())
            : QString("Click the preview to place a flash"));
    }
    ui_->blipStatusLabel->setText(QString("Next peak: %1 ADU. %2")
        .arg(ui_->blipAmplitudeSpinBox->value(), 0, 'f', 1)
        .arg(busy ? "Injecting test frames; edits apply to the next flash."
                  : "Injected frames are marked as test data."));
    if (!wholeFrame && centre && latestDetection_.probeX == centre->x() && latestDetection_.probeY == centre->y()
        && latestDetection_.probeNoise > 0)
    {
        ui_->blipStatusLabel->setText(ui_->blipStatusLabel->text()
            + QString("  %1 sigma at centre (noise %2 ADU).")
                .arg(ui_->blipAmplitudeSpinBox->value() / latestDetection_.probeNoise, 0, 'f', 1)
                .arg(latestDetection_.probeNoise, 0, 'f', 2));
    }
    // Feature-31: the flashes watch does not test the sunlit side; a test
    // flash placed there is not caught, and the readout says why. The
    // detector's own decision is shown: it judges the pixel's learned
    // background, so the test flash itself, in the latest frame, does not
    // make its pixel look excluded.
    const double ceiling = detectionPanel_ ? detectionPanel_->settings().ignoreAboveShare : 0;
    if (!wholeFrame && centre && ceiling > 0 && latestDetection_.probeX == centre->x()
        && latestDetection_.probeY == centre->y() && latestDetection_.probeAboveCeiling)
        ui_->blipStatusLabel->setText(ui_->blipStatusLabel->text()
            + QString("  This pixel's background is at %1 % of full scale, above Ignore brighter than (%2 %): the "
                "flashes watch does not test it.")
                .arg(100 * latestDetection_.probeBackgroundShare, 0, 'f', 0).arg(100 * ceiling, 0, 'f', 0));
}

std::unique_ptr<FrameSource> MainWindow::makeSource()
{
    synthetic_ = nullptr;
    recording_ = nullptr;
    for (const auto& family : cameraFamilies_) family.panel->forgetSource();
    const int fps = ui_->targetFpsSpinBox->value();

    if (CameraFamilyPanel* camera = selectedCamera())
    {
        if (!camera->hasCamera())
        {
            showMessage(QString("Connect a %1 and refresh its list").arg(camera->sourceName()));
            return {};
        }
        if (CameraSettingsEditor* controls = camera->controls()) controls->alignRequestedRoi();
        followMountInSimulation();
        return camera->makeSource();
    }
    const QString kind = ui_->sourceComboBox->currentData().toString();
    if (kind.isEmpty())
    {
        showMessage("Choose a source first.");
        return {};
    }
    if (kind == "synthetic")
    {
        auto source = std::make_unique<SyntheticFrameSource>(kSyntheticWidth, kSyntheticHeight, fps);
        source->setScene(target() == Target::Sky ? SyntheticScene::Sky : SyntheticScene::Moon);
        // The simulated mount moves the painted Moon; it stays put while that mount is not connected.
        source->setSceneOffset([pointing = simulatedPointing_] {
            const auto offset = pointing->imageOffset(SimulatedPointing::Clock::now());
            return std::pair{offset.x, offset.y};
        });
        const int layout = captureStorageDialog_->syntheticFormat();
        if (layout) source->setPixelLayout(PixelFormat::Mono16, layout == 3 ? 16 : 12,
            layout == 2 || layout == 4 ? BitAlignment::High : BitAlignment::Low,
            layout == 4 ? BayerPattern::RGGB : BayerPattern::None);
        synthetic_ = source.get();
        return source;
    }

    if (recordingPath_.isEmpty())
    {
        showMessage("Choose a recording file first");
        return nullptr;
    }

    // The reader read off this thread when the file was chosen (startStream
    // makes sure it is this file's), shared from run to run.
    auto source = std::make_unique<RecordingSource>(std::filesystem::path(recordingPath_.toStdWString()), preparedReader_);
    source->setLoopSeconds(ui_->loopCheckBox->isChecked() ? ui_->loopSecondsSpinBox->value() : 0.0);
    RecordingSource::LoopMode loopMode = RecordingSource::LoopMode::ResetEachLap;
    if (ui_->loopModeComboBox->currentIndex() == kLoopPingPongEntry)
        loopMode = RecordingSource::LoopMode::ContinuousPingPong;
    else if (ui_->loopModeComboBox->currentIndex() == kLoopWrapEntry)
        loopMode = RecordingSource::LoopMode::ContinuousWrap;
    source->setLoopMode(loopMode);
    source->setNominalFps(fps);
    source->setSpeed(ui_->speedComboBox->currentIndex() == kFastEntry
        ? RecordingSource::Speed::Fast : RecordingSource::Speed::RealTime);
    recording_ = source.get();
    return source;
}

void MainWindow::onStartClicked()
{
    startStream(Session::Mode::Preview);
}

void MainWindow::startStream(Session::Mode mode, bool preserveMeasurements)
{
    if (!session_->finishingWork().isEmpty() || (mode == Session::Mode::Monitoring && mountStartBlocked()) || startWhenRead_)
        return;
    // A recording starts only when the index for this file and cadence is ready.
    if (recordingSelected() && !recordingPath_.isEmpty())
    {
        if (!preparing_.valid() && !recordingReady()) prepareRecording();
        if (preparing_.valid())
        {
            startWhenRead_ = PendingPlaybackStart{mode, recordingPath_, ui_->targetFpsSpinBox->value()};
            showMessage(QString("Reading index for %1…").arg(QFileInfo(recordingPath_).fileName()));
            updateControls();
            updateStatusLabel();
            return;
        }
        if (!preparedReader_)
        {
            showMessage(QString("Cannot start: %1").arg(preparedError_));
            return;
        }
    }
    std::unique_ptr<FrameSource> source = makeSource();
    if (!source)
    {
        return;
    }
    session_->setSource(std::move(source));
    if (flashesLockedSolve_ || flashesSolveCollecting_ || flashesSolveRunning_)
    {
        // They were measured from a place of the Moon that the new stabilization does not know.
        flashesSolveAgain_ = SolveAgain::Wanted;
        invalidateFlashesLunarSolve(QStringLiteral("camera opened again"), false);
    }
    ui_->previewWidget->clear();
    if (preserveMeasurements && latestFrame_)
        preservedMeasureLayout_ = MeasureLayout{latestFrame_->width, latestFrame_->height,
            latestFrame_->significantBits, latestFrame_->format, latestFrame_->alignment, latestFrame_->bayer};
    else
        preservedMeasureLayout_.reset();
    latestFrame_.reset();
    if (preserveMeasurements)
    {
        // Cancel an in-progress limb measurement without erasing a completed
        // Preview measurement or Measure area; the first reopened frame checks layout.
        ++limbGeneration_;
        if (limbRun_) limbResult_.clear(); // It says that the limb is being measured.
        limbRun_.reset();
    }
    else resetMeasurements();
    lunarAtlasImage_.reset();
    // Clear any Lunar Atlas overlay, lock, buffered frames, and pending solve from
    // the previous stream (including an EOF overlay kept for inspection) before
    // frames from the new source arrive.
    clearLunarAtlas(false);
    histogramPanel_->clear();
    lastHistogramTime_ = {};
    detectionPanel_->setView({});
    detectionPanel_->setNoiseMeasurement({});
    session_->setCaptureSettings(captureStorageDialog_->captureSettings());
    session_->setWatch(watch_);
    session_->setDetectionSettings(detectionPanel_->settings());
    syncEffectiveSite();
    latestDetection_ = {};
    updateDetectionDisplay();
    updateBlipReadout();

    QString error;
    if (!session_->start(error, mode, std::nullopt, [this] {
            if (CameraFamilyPanel* camera = activeCamera()) camera->showSourceReadback(false);
            syncEffectiveSite();
        }))
    {
        preservedMeasureLayout_.reset();
        synthetic_ = nullptr;
        recording_ = nullptr;
        for (const auto& family : cameraFamilies_) family.panel->forgetSource();
        invalidateFlashesLunarSolve(QStringLiteral("stream could not start"), false);
        flashesSolveWasLost_ = false;
        flashesSolveAgain_ = SolveAgain::No;
        updateFlashesLunarCoordsUi();
        syncEffectiveSite();
        updateMeasure();
        showMessage(QString("Cannot start: %1").arg(error));
        updateControls();
        updateStatusLabel();
        return;
    }

    sourceFailed_ = false;
    recordFailed_ = false;
    continuousRecordingProblem_.clear();
    playbackEnded_ = false;
    candidates_ = 0;
    manualCaptures_ = 0;
    clipsNotSaved_ = 0;
    clipsLimited_ = 0;
    lastAcquiredSample_ = 0;
    currentFps_ = 0;
    updateProcessingReadout();
    lastFpsSampleTime_ = std::chrono::steady_clock::now();
    framesLabel_->setText("Frames: 0");
    fpsLabel_->setText("FPS: --");
    updateCandidateReadout();
    updateBufferReadout();
    showMessage({});

    bufferReadoutTimer_->start();
    updateControls();
    updateStatusLabel();
    updateBlipReadout();
    QTimer::singleShot(0, this, &MainWindow::checkLegacyEventsNotice);
}

void MainWindow::onStopClicked()
{
    if (startWhenRead_)
    {
        startWhenRead_.reset();
        showMessage("Playback start cancelled.", 4000);
        updateControls();
        updateStatusLabel();
        return;
    }
    // Feature-32: the observer's stop leaves the mount as it is.
    sessionRun_.reset();
    endNote_.clear();
    stopAfterPartnerChecks([this] { finishStream(); });
}

// A partner's flash is searched for in the frames of this run, and what is
// found belongs in this run's report, so the observer's stop waits for it. A
// lost camera, the end of a recording and a planned end do not wait.
void MainWindow::stopAfterPartnerChecks(std::function<void()> stop)
{
    if (session_->mode() != Session::Mode::Monitoring || !collabDialog_ || !collabDialog_->finishChecks())
    {
        stop();
        return;
    }
    stopAfterPartnerChecks_ = std::move(stop);
    if (!partnerCheckProgress_)
    {
        partnerCheckProgress_ = new QProgressDialog("Finishing a partner's check…\nMonitoring stops when it is done, at most a minute from now.",
            "Stop now", 0, 0, this);
        partnerCheckProgress_->setObjectName("partnerCheckProgress");
        partnerCheckProgress_->setWindowTitle("Stopping Monitoring");
        partnerCheckProgress_->setWindowModality(Qt::WindowModal);
        partnerCheckProgress_->setAutoClose(false);
        partnerCheckProgress_->setAutoReset(false);
        partnerCheckProgress_->setMinimumDuration(0);
        connect(partnerCheckProgress_, &QProgressDialog::canceled, collabDialog_, &CollabDialog::finishChecksNow);
    }
    partnerCheckProgress_->show();
    partnerCheckProgress_->raise();
}

void MainWindow::onMonitoringClicked()
{
    if (!session_->isRunning() || session_->modeChangePending()) return;
    const bool monitoring=session_->mode()==Session::Mode::Monitoring;
    if (!monitoring && (mountStartBlocked() || !session_->finishingWork().isEmpty() || session_->recordingStartPending()
        || session_->recordingStatus().active)) return;
    if (!monitoring && !ensureOutputFolderReady("monitoring")) return;
    // Feature-32: the first start with a mount asks what it does at the end;
    // the observer's own stop leaves it as it is.
    if (!monitoring && !askMountAtEnd()) return;
    if (monitoring) sessionRun_.reset();
    if (monitoring)
    {
        stopAfterPartnerChecks([this] {
            (void)session_->requestMonitoring(false);
            updateControls(); updateStatusLabel();
        });
        return;
    }
    // Every start turns guiding off (safety rule 1). What the observer's agent turned on goes on.
    const bool agentGuides = liveAgent_->guides();
    if (beginMonitoring())
    {
        if (agentGuides) liveAgent_->guideOnInWatch();
        beginSessionRun(false);
        updateControls(); updateStatusLabel();
    }
}

void MainWindow::finishStream(const std::string& reason)
{
    bufferReadoutTimer_->stop();
    const bool keepAtlas = (reason == "recording ended") && workspace_ == Workspace::LunarAtlas;
    if (!keepAtlas)
    {
        if (workspace_ == Workspace::LunarAtlas)
        {
            latestFrame_.reset();
            ui_->previewWidget->clear();
        }
        clearLunarAtlas(false);
    }
    session_->stop(reason);
    invalidateFlashesLunarSolve(QStringLiteral("stream stopped"), false);
    flashesSolveWasLost_ = false;
    flashesSolveAgain_ = SolveAgain::No;
    updateFlashesLunarCoordsUi();
    chooseDrawing(Drawing::None);
    updateMeasure();
    saveDetectionPanel();
    saveDisplaySettings();

    updateStreamReadout();
    fpsLabel_->setText("FPS: --");
    syncEffectiveSite();
    updateControls();
    updateStatusLabel();
    updateBufferReadout();
    updateBlipReadout();
}

void MainWindow::onOpenFileClicked()
{
    const QString startDir = recordingPath_.isEmpty() ? QString() : QFileInfo(recordingPath_).absolutePath();
    const QString path = QFileDialog::getOpenFileName(this, "Open recording", startDir,
        "Recordings (*.ser *.avi);;SER (*.ser);;AVI (*.avi);;All files (*)");
    if (path.isEmpty())
    {
        return;
    }

    selectRecording(path);
}

void MainWindow::selectRecording(QString path)
{
    if (session_->isRunning() || !session_->finishingWork().isEmpty()) return;
    if (std::exchange(startWhenRead_, std::nullopt)) showMessage("Playback start cancelled because the file changed.", 4000);
    resetMeasurements();
    recordingPath_ = std::move(path);
    ui_->sourceComboBox->setCurrentIndex(ui_->sourceComboBox->findData("recording"));
    ui_->fileLabel->setToolTip(QDir::toNativeSeparators(recordingPath_));
    prepareRecording();
    updateControls();
    updateStatusLabel();
}

bool MainWindow::recordingReady() const
{
    return !preparing_.valid() && preparedPath_ == recordingPath_ && preparedFps_ == ui_->targetFpsSpinBox->value();
}

void MainWindow::prepareRecording()
{
    if (recordingPath_.isEmpty()) return;
    // One read at a time; a newer choice is read when the current one ends.
    if (preparing_.valid())
    {
        prepareAgain_ = true;
        return;
    }
    preparedReader_.reset();
    preparedPath_.clear();
    preparedError_.clear();
    ui_->fileLabel->setText(QString("%1 — reading its index…").arg(QFileInfo(recordingPath_).fileName()));
    preparing_ = std::async(std::launch::async, [path = recordingPath_, fps = ui_->targetFpsSpinBox->value()] {
        PreparedRecording prepared{path, fps, {}, {}, {}};
        std::string error;
        prepared.reader = openRecordingReader(std::filesystem::path(path.toStdWString()), fps, error);
        prepared.error = QString::fromStdString(error);
        if (prepared.reader)
        {
            const int count = prepared.reader->frameCount();
            const double seconds = std::chrono::duration<double>(
                prepared.reader->frameTime(count - 1) - prepared.reader->frameTime(0)).count();
            prepared.summary = QString("%1 frames, %2 s").arg(count).arg(seconds, 0, 'f', 1);
        }
        return prepared;
    });
    prepareTimer_->start();
}

bool MainWindow::takePreparedRecording(std::chrono::milliseconds wait)
{
    if (!preparing_.valid() || preparing_.wait_for(wait) != std::future_status::ready) return false;
    PreparedRecording prepared = preparing_.get();
    prepareTimer_->stop();
    // The choice or the frame rate changed while this one was read.
    if (prepareAgain_ || prepared.path != recordingPath_ || prepared.fps != ui_->targetFpsSpinBox->value())
    {
        prepareAgain_ = false;
        prepareRecording();
        return false;
    }
    preparedReader_ = std::move(prepared.reader);
    preparedPath_ = prepared.path;
    preparedFps_ = prepared.fps;
    preparedError_ = prepared.error;
    const QString name = QFileInfo(prepared.path).fileName();
    ui_->fileLabel->setText(preparedReader_ ? QString("%1 — %2").arg(name, prepared.summary) : QString("%1 — cannot be read").arg(name));
    if (!preparedReader_) showMessage(QString("Cannot read %1: %2").arg(name, prepared.error));
    if (const auto request = std::exchange(startWhenRead_, std::nullopt))
    {
        if (recordingSelected() && preparedReader_ && !session_->isRunning()
            && request->path == preparedPath_ && request->fps == preparedFps_)
            startStream(request->mode);
    }
    updateControls();
    updateStatusLabel();
    return true;
}

void MainWindow::onSourceKindChanged()
{
    if (session_->isRunning()) return;
    invalidateFlashesLunarSolve(QStringLiteral("source changed"), false);
    flashesSolveWasLost_ = false;
    flashesSolveAgain_ = SolveAgain::No;
    resetMeasurements();
    if (startWhenRead_)
    {
        startWhenRead_.reset();
        showMessage("Playback start cancelled because the source changed.", 4000);
        updateStatusLabel();
    }
    CameraFamilyPanel* selected = selectedCamera();
    bool hadOpenCameraDock = false;
    for (const auto& family : cameraFamilies_)
        if (!family.dock->isHidden()) hadOpenCameraDock = true;
    for (const auto& family : cameraFamilies_)
    {
        const bool isSelected = family.panel == selected;
        family.dock->toggleViewAction()->setVisible(isSelected);
        if (!isSelected)
        {
            family.dock->hide();
            continue;
        }
        family.panel->refresh();
        if (hadOpenCameraDock && !focusView_)
            toggleFloatingToolDock(family.dock, true, QSize(390, 520));
    }
    syncToolButtons();
    if (recordingSelected())
    {
        ui_->fileLabel->setText(recordingPath_.isEmpty()?"No recording chosen":QFileInfo(recordingPath_).fileName());
        ui_->fileLabel->setToolTip(QDir::toNativeSeparators(recordingPath_));
    }
    else
    {
        ui_->fileLabel->clear();
        ui_->fileLabel->setToolTip({});
    }
    followMountInSimulation();
    syncEffectiveSite();
    updateControls();
}

bool MainWindow::validateCameraSettings()
{
    CameraFamilyPanel* camera = selectedCamera();
    if (!camera || !camera->hasCamera()) return false;
    try
    {
        camera->validateSettings();
        return true;
    }
    catch (const std::exception& ex)
    {
        showMessage(QString::fromUtf8(ex.what()));
        return false;
    }
}

void MainWindow::onApplyCamera()
{
    applyCameraSettings({});
}

void MainWindow::applyCameraSettings(const QString& note)
{
    if (!session_->finishingWork().isEmpty() || (session_->isRunning() && !session_->cameraSettingsEditable())) return;
    QString finalNote = note;
    if (CameraFamilyPanel* camera = selectedCamera(); camera && camera->hasCamera() && camera->controls())
    {
        const AlignedRoi aligned = camera->controls()->alignRequestedRoi();
        if (aligned.adjusted && finalNote.isEmpty())
        {
            finalNote = QString("ROI rounded to %1 × %2 at (%3, %4) (%5).")
                .arg(aligned.width).arg(aligned.height).arg(aligned.x).arg(aligned.y)
                .arg(camera->controls()->alignmentHint());
        }
    }
    if (!validateCameraSettings()) return;
    if (session_->isRunning())
    {
        bufferReadoutTimer_->stop(); session_->stop("camera settings changed", true);
        startStream(Session::Mode::Preview);
        if (session_->isRunning() && !finalNote.isEmpty()) showMessage(finalNote, 5000);
    }
    else if (CameraFamilyPanel* camera = selectedCamera())
    {
        std::string error;
        if (camera->readBack(error))
        {
            syncEffectiveSite();
            showMessage(finalNote.isEmpty() ? "Camera settings read back; ready to Start" : finalNote, 5000);
        }
        else
            showMessage(QString::fromStdString(error));
    }
    updateControls();
}

void MainWindow::applyCameraRoiChange(const QString& note)
{
    if (!session_->finishingWork().isEmpty() || (session_->isRunning() && !session_->cameraSettingsEditable())) return;
    CameraFamilyPanel* camera = selectedCamera();
    if (!camera || !camera->hasCamera() || !camera->controls()) return;
    if (session_->isRunning() && session_->mode()==Session::Mode::Preview)
    {
        if (camera->controls()->requestedGeometry() == camera->controls()->actualGeometry())
        {
            if (!note.isEmpty()) showMessage(note, 4000);
            return;
        }
        applyCameraSettings(note);
    }
    else if (!session_->isRunning())
    {
        if (!note.isEmpty()) showMessage(note + " Click Start or Apply settings to use it.", 5000);
    }
}

void MainWindow::onApplyLiveCamera()
{
    if (!session_->cameraSettingsEditable()) return;
    try
    {
        if (CameraFamilyPanel* camera = activeCamera())
        {
            camera->requestLiveControls();
            focusRun_->observerChangedCamera();
            // A camera may finish an exposure first.
            const double exposure = std::max(session_->streamInfo().liveExposureSeconds, camera->controls()->controlValue(0).value_or(0) / 1e6);
            cameraAnswer_.setRemainingTime(10000 + int(4000 * std::min(exposure, 60.0)));
        }
    }
    catch (const std::exception& ex) { showMessage(QString::fromUtf8(ex.what())); }
}

void MainWindow::onInjectFlashClicked()
{
    if (synthetic_)
    {
        synthetic_->requestFlash();
    }
}

void MainWindow::onInjectBlipClicked()
{
    if (!testingTools_) return; // the test flash is a testing tool
    const BlipKind kind = selectedBlipKind();
    const auto centre = ui_->previewWidget->selectedPosition();
    if (kind != BlipKind::Lightning && !centre)
    {
        return;
    }
    const int cx = centre ? centre->x() : std::max(0, lastFrameWidth_ / 2);
    const int cy = centre ? centre->y() : std::max(0, lastFrameHeight_ / 2);
    double vx = 0.0, vy = 0.0;
    if (kind == BlipKind::DarkTransit) { vx = 8.0; vy = 2.0; }
    else if (kind == BlipKind::MovingStreak) { vx = 18.0; vy = 10.0; }
    else if (kind == BlipKind::BlinkingMover) { vx = 2.5; vy = 0.5; }
    else if (kind == BlipKind::IssSilhouette)
    {
        // Feature-48: at its real speed for this stream's frame rate, slightly downhill.
        const double travel = issTravelPerFrame(ui_->blipFwhmSpinBox->value(), 1.0 / std::max(1.0, measuredFps_));
        vx = travel * 0.97;
        vy = travel * 0.24;
    }
    const BlipSettings settings{cx, cy, ui_->blipFwhmSpinBox->value(),
        ui_->blipAmplitudeSpinBox->value(), ui_->blipFramesSpinBox->value(), kind, vx, vy};
    if (session_->requestBlip(settings))
    {
        showMessage("Test flash requested");
    }
    updateBlipReadout();
}

void MainWindow::onTargetFpsChanged(int fps)
{
    if (synthetic_)
    {
        synthetic_->setTargetFps(fps);
    }
    // A file without frame times or a rate is timed at this rate, so its
    // reader is read again.
    if (recordingSelected() && !session_->isRunning() && !recordingPath_.isEmpty())
    {
        if (startWhenRead_)
        {
            startWhenRead_.reset();
            showMessage("Playback start cancelled because the fallback rate changed.", 4000);
            updateControls();
            updateStatusLabel();
        }
        prepareRecording();
    }
}

void MainWindow::onSpeedChanged()
{
    if (recording_)
    {
        recording_->setSpeed(ui_->speedComboBox->currentIndex() == kFastEntry
            ? RecordingSource::Speed::Fast : RecordingSource::Speed::RealTime);
    }
}

void MainWindow::showLatestFrame()
{
    const PreviewFrame packet = session_->takePreview();
    const FramePtr& frame = packet.frame;
    if (frame)
    {
        lastFrameWidth_ = frame->width;
        lastFrameHeight_ = frame->height;
        lastFrameBpp_ = static_cast<int>(bytesPerPixel(frame->format));
        lastFrameStackChannels_ = (frame->format == PixelFormat::RGB888 || frame->bayer != BayerPattern::None) ? 3 : 1;
        updateFrameLabel(*frame);
        const bool firstFrame = !latestFrame_;
        bool changed = latestFrame_ && !sameFrameLayout(*latestFrame_, *frame);
        if (firstFrame && preservedMeasureLayout_)
        {
            changed = !preservedMeasureLayout_->matches(*frame);
            preservedMeasureLayout_.reset();
        }
        latestFrame_ = frame;
        if (changed) resetMeasurements();
        if (plateSolve_ && packet.detection) plateSolve_->preview(frame, packet.detection->settling);
        if (planetExposure_ && packet.detection) planetExposure_->addFrame(*frame, packet.detection->settling);
        focusRun_->addFrame(frame, packet.detection && packet.detection->settling);
        meterFrame(packet.detection && packet.detection->settling, firstFrame || changed);
        giveFrameToOccultation(frame, packet.detection && packet.detection->settling);
        if (firstFrame) updateMeasure();
        if (const int side = std::min(frame->width, frame->height); side != frameShortSide_)
        {
            frameShortSide_ = side;
            guidingPanel_->setFrameShortSide(side);
            sendTolerance();
        }
        // Update display stabilization shift before painting this frame so
        // frame N and its measured (dx, dy) render in lockstep (zero 1-frame lag).
        if (packet.detection)
        {
            latestDetection_ = packet.detection->summary;
            liveAgent_->onView(*packet.detection);
            updateStabilizeReadout(latestDetection_);
        }
        // Track Flashes "before solve" ("Determine Lunar Coordinates"): accumulate
        // deep aligned stack when requested, and immediately mark lost if stabilization breaks.
        if (watch_ == Watch::MoonFlashes && session_->isRunning())
        {
            const bool stabEnabled = detectionPanel_ && detectionPanel_->settings().stabilizeDetection;
            const StabilizationState st = latestDetection_.stabilizationState;
            const double cumDx = (latestDetection_.sensorDx - std::lround(latestDetection_.stabilizationDx))
                + latestDetection_.stabilizationDx;
            const double cumDy = (latestDetection_.sensorDy - std::lround(latestDetection_.stabilizationDy))
                + latestDetection_.stabilizationDy;
            if (st == StabilizationState::Locked || st == StabilizationState::GraceHold)
            {
                flashesLastCumDx_ = cumDx;
                flashesLastCumDy_ = cumDy;
                flashesTrack_.add(session_->stabilizerGeneration(), QDateTime::currentMSecsSinceEpoch(), {cumDx, cumDy});
                if (flashesLockedSolve_)
                    updateFlashesLunarOverlay(false);
            }
            if ((flashesLockedSolve_ || flashesSolveCollecting_ || flashesSolveRunning_)
                && (!stabEnabled || st == StabilizationState::LostFallback || st == StabilizationState::Off
                    || session_->stabilizerGeneration() != flashesSolveStabGen_))
            {
                invalidateFlashesLunarSolve(
                    session_->stabilizerGeneration() != flashesSolveStabGen_
                        ? QStringLiteral("stabilization reset")
                        : QStringLiteral("stabilization lost"),
                    true);
            }
            if (flashesSolveAgain_ == SolveAgain::Wanted && stabEnabled && st == StabilizationState::Locked && !flashesSolveCollecting_ && !flashesSolveRunning_)
                onDetermineLunarCoordsClicked();
            if (flashesSolveCollecting_ && st == StabilizationState::Locked && !flashesSolveRunning_)
            {
                if (flashesSolveStacker_.addFrame(*frame, cumDx, cumDy))
                {
                    if (flashesSolveStacker_.isFull())
                    {
                        solveFlashesStack();
                    }
                    else if (flashesSolveStacker_.count() % 10 == 0 || flashesSolveStacker_.count() == 1)
                    {
                        updateFlashesLunarCoordsUi();
                    }
                }
            }
            else
            {
                updateFlashesLunarCoordsUi();
            }
        }
        renderPreview();
        updateHistogram();
        onLunarAtlasFrame(frame);
        if (packet.detection)
        {
            const auto& view = *packet.detection;
            try { detectionPanel_->setView(view); }
            catch (const MemoryLimitError&) { showMessage("Overlay skipped: RAM ceiling reached"); }
            if (detectionDock_->isVisible() && tlViewMode_ == TimelapseViewMode::Live)
                ui_->previewWidget->setDetectionOverlay(detectionPanel_->overlayImage(),
                    {view.summary.boxX, view.summary.boxY, view.summary.boxWidth, view.summary.boxHeight});
        }
        updateBlipReadout();
    }
}

void MainWindow::onCandidateStarted()
{
    ++candidates_;
    ++remoteCounts_.candidates;
    updateCandidateReadout();
    showMessage(QString("Candidate %1 detected").arg(candidates_));
}

QString MainWindow::collabCaptureUtc(std::optional<std::chrono::system_clock::time_point> capture, std::chrono::milliseconds ago) const
{
    const bool playback = !activeCamera() || (latestFrame_ && (latestFrame_->replayed || !latestFrame_->timestampKnown));
    const QDateTime utc = playback || !capture ? QDateTime::currentDateTimeUtc().addMSecs(-ago.count()) : utcDateTime(*capture);
    return utc.toUTC().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ"));
}

void MainWindow::onFlashCandidatesDetected(const std::vector<DetectionSummary>& detected, FlashMoment moment)
{
    if (detected.empty()) return;
    if (watch_ != Watch::MoonFlashes || session_->mode() != Session::Mode::Monitoring) return;
    if (!collabDialog_ || !collabDialog_->acceptsNewDetections()) return;

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const double expMs = session_->streamInfo().liveExposureSeconds > 0
        ? session_->streamInfo().liveExposureSeconds * 1000.0 : 33.0;
    for (const DetectionSummary& s : detected)
    {
        if (!isRealFlash(s)) continue;
        if (flashesEpisode_.active && flashesEpisode_.moment != moment) flushImmediateCollabEpisode();
        if (!flashesLockedSolve_)
        {
            // The position is found after the clip is saved, 5 to 30 seconds
            // from now. The notice asks the partners to keep their frames.
            collabDialog_->notifyLocalFlashCandidate(
                collabCaptureUtc(s.timestampKnown ? std::optional(s.time) : std::nullopt), expMs, moment);
            continue;
        }
        const double cumDx = (s.sensorDx - std::lround(s.stabilizationDx)) + s.stabilizationDx;
        const double cumDy = (s.sensorDy - std::lround(s.stabilizationDy)) + s.stabilizationDy;
        if (!flashesEpisode_.active)
        {
            flashesEpisode_ = {};
            flashesEpisode_.active = true;
            flashesEpisode_.moment = moment;
            flashesEpisode_.onsetUtc = s.time;
            flashesEpisode_.onsetUtcKnown = s.timestampKnown;
            flashesEpisode_.captureUtc = collabCaptureUtc(s.timestampKnown ? std::optional(s.time) : std::nullopt);
            flashesEpisode_.onsetSteadyMs = nowMs;
            flashesEpisode_.exposureMs = expMs;
            flashesEpisode_.peakX = s.peakX;
            flashesEpisode_.peakY = s.peakY;
            flashesEpisode_.peakSigma = s.peakSigma;
            flashesEpisode_.cumDx = cumDx;
            flashesEpisode_.cumDy = cumDy;
        }
        else if (s.peakSigma >= flashesEpisode_.peakSigma)
        {
            flashesEpisode_.peakX = s.peakX;
            flashesEpisode_.peakY = s.peakY;
            flashesEpisode_.peakSigma = s.peakSigma;
            flashesEpisode_.cumDx = cumDx;
            flashesEpisode_.cumDy = cumDy;
        }
        if (s.track) flashesEpisode_.tracks.insert(s.track);
        flashesEpisode_.frames.insert(s.frameIndex);
    }
    waitForEndOfCollabEpisode();
}

// The faint search decides a good second after the flash. The group hears of a
// find like of any other flash, and of each moment once. One with too few frames
// after it can as well be light that stays or flickers.
void MainWindow::onFaintFlashFound(const ClipTrigger& found, FlashMoment moment, std::chrono::milliseconds ago)
{
    if (found.testFlash || found.faint.endedAfter || watch_ != Watch::MoonFlashes || !collabDialog_) return;
    if ((flashesEpisode_.active && flashesEpisode_.moment == moment) || collabDialog_->reportedAtOnce(moment)) return;
    PendingCollabFlashEpisode flash;
    flash.moment = moment;
    // The find is on the brightest frame. The group gets the first lit one.
    flash.onsetUtc = found.triggerTime - std::chrono::duration_cast<std::chrono::system_clock::duration>(found.faint.litBefore);
    flash.onsetUtcKnown = found.timestampKnown;
    flash.captureUtc = collabCaptureUtc(found.timestampKnown ? std::optional(flash.onsetUtc) : std::nullopt,
        ago + std::chrono::duration_cast<std::chrono::milliseconds>(found.faint.litBefore));
    if (const double exposure = session_->streamInfo().liveExposureSeconds; exposure > 0) flash.exposureMs = 1000 * exposure;
    if (!flashesLockedSolve_)
    {
        collabDialog_->notifyLocalFlashCandidate(flash.captureUtc, flash.exposureMs, moment);
        return;
    }
    flash.peakX = found.peakX;
    flash.peakY = found.peakY;
    flash.peakSigma = found.faint.score;
    flash.cumDx = (found.sensorDx - std::lround(found.stabilizationDx)) + found.stabilizationDx;
    flash.cumDy = (found.sensorDy - std::lround(found.stabilizationDy)) + found.stabilizationDy;
    reportFlashAtOnce(flash, found.faint.framesLit);
}

// A flash is a candidate only on its first frame. The frames after it count
// for how long it lasted.
void MainWindow::onPatchesFollowed(const std::vector<uint32_t>& tracks, uint64_t frameIndex)
{
    if (!flashesEpisode_.active || flashesEpisode_.frames.contains(frameIndex)
        || std::none_of(tracks.begin(), tracks.end(), [this](uint32_t track) { return flashesEpisode_.tracks.contains(track); }))
        return;
    flashesEpisode_.frames.insert(frameIndex);
    waitForEndOfCollabEpisode();
}

void MainWindow::waitForEndOfCollabEpisode()
{
    if (!flashesEpisode_.active || !flashesEpisodeTimer_) return;
    const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - flashesEpisode_.onsetSteadyMs;
    if (elapsed < 500)
    {
        flashesEpisodeTimer_->start(static_cast<int>(std::min<qint64>(350, 500 - elapsed)));
        return;
    }
    flashesEpisodeTimer_->stop();
    flushImmediateCollabEpisode();
}

void MainWindow::flushImmediateCollabEpisode()
{
    if (!flashesEpisode_.active) return;
    const PendingCollabFlashEpisode ep = flashesEpisode_;
    flashesEpisode_ = {};
    if (!flashesLockedSolve_ || !collabDialog_ || !collabDialog_->acceptsNewDetections()) return;
    reportFlashAtOnce(ep, static_cast<int>(ep.frames.size()));
}

void MainWindow::reportFlashAtOnce(const PendingCollabFlashEpisode& ep, int frameCount)
{
    if (session_->stabilizerGeneration() != flashesSolveStabGen_)
    {
        invalidateFlashesLunarSolve(QStringLiteral("stabilization reset"), true);
        return;
    }

    const LockedLunarSolve& locked = *flashesLockedSolve_;
    LunarView projView = locked.view;
    if (ep.onsetUtcKnown && ep.onsetUtc.time_since_epoch().count() != 0)
    {
        const ObservingSite site = effectiveObservingSite();
        const LunarEphemeris eph = computeLunarEphemeris(ep.onsetUtc, site.latitudeDeg, site.longitudeDeg);
        projView.lon0Deg = eph.lon0Deg;
        projView.lat0Deg = eph.lat0Deg;
    }
    const double deltaDx = ep.cumDx - locked.baseSensorDx;
    const double deltaDy = ep.cumDy - locked.baseSensorDy;
    const auto coord = projView.unproject(ep.peakX, ep.peakY, deltaDx, deltaDy);
    if (!coord) return;

    const double durationMs = frameCount * ep.exposureMs;
    const double errorKm = lunarPositionErrorKm(projView);
    collabDialog_->notifyImmediateFlashReport(ep.captureUtc, ep.exposureMs, durationMs, frameCount,
        coord->latDeg, coord->lonDeg, errorKm, std::max(3.0, ep.peakSigma), ep.moment);
}

void MainWindow::onFlashSolveFinished(const FlashSolveOutcome& outcome)
{
    if (!collabDialog_) return;
    for (const SolvedFlash& flash : outcome.flashes)
        if (flash.solved)
            collabDialog_->notifyLocalFlashClip(collabCaptureUtc(flash.captureUtc), flash.exposureMs, flash.durationMs,
                flash.frameCount, flash.latitudeDeg, flash.longitudeDeg, flash.positionErrorKm, flash.peakSigma,
                {outcome.clipNumber, flash.momentFrame},
                std::chrono::duration_cast<std::chrono::milliseconds>(flash.delay).count());
    collabDialog_->notifyLocalClipSolved(outcome.clipNumber);
}

void MainWindow::onDetermineLunarCoordsClicked()
{
    if (watch_ != Watch::MoonFlashes || !session_->isRunning()) return;
    const bool stabEnabled = detectionPanel_ && detectionPanel_->settings().stabilizeDetection;
    if (!stabEnabled || latestDetection_.stabilizationState != StabilizationState::Locked)
    {
        showMessage("Enable stabilization and lock on the Moon before clicking Determine Lunar Coordinates.", 5000);
        updateFlashesLunarCoordsUi();
        return;
    }
    ++flashesSolveGen_;
    flashesSolveRunning_ = false;
    flashesSolveWasLost_ = false;
    flashesLastSolveNote_.clear();
    flashesSolveStacker_.reset(120);
    flashesSolveStabGen_ = session_->stabilizerGeneration();
    flashesSolveCollecting_ = true;
    showMessage("Stacking 120 stabilized frames to determine lunar coordinates…", 5000);
    updateFlashesLunarCoordsUi();
}

// The picture is prepared and matched in the solver's thread. Only an upload to
// SkySolver starts here again, because its client belongs to the window.
void MainWindow::solveFlashesStack()
{
    const LunarAtlasSolverMode mode = detectionPanel_->lunarCoordsSolverMode();
    const bool online = mode == LunarAtlasSolverMode::SkySolverOnline;
    const ObservingSite site = effectiveObservingSite();
    const uint64_t gen = ++flashesSolveGen_;
    flashesSolveCollecting_ = false;
    flashesSolveRunning_ = true;
    if (flashesSolveAgain_ == SolveAgain::Wanted) flashesSolveAgain_ = SolveAgain::Trying;
    flashesSolveStatusText_ = online ? QStringLiteral("Querying SkySolver (stacked earthshine)…")
        : QStringLiteral("Matching stacked frames against NASA LRO/LOLA maps…");
    updateFlashesLunarCoordsUi();
    queueLunarAtlasJob([this, gen, mode, online, site, solver = lunarAtlasLocalSolver_,
                        stacker = std::exchange(flashesSolveStacker_, LunarFloatStacker(120))] {
        if (flashesSolveGen_.load(std::memory_order_acquire) != gen) return;
        MoonSolveStack stack = stacker.finalize(/*includeGlareFlat=*/true);
        LunarView lv;
        if (!online && solver)
        {
            LocalLunarSolveOptions opts;
            opts.utc = stacker.referenceUtc();
            opts.timestampReliable = stacker.referenceTimestampKnown() && opts.utc.time_since_epoch().count() != 0;
            opts.arcsecPerPixel = site.arcsecPerPixel();
            opts.observerLatDeg = site.latitudeDeg;
            opts.observerLonDeg = site.longitudeDeg;
            opts.allowHighResShaded = false;
            opts.allowAlbedoFallback = true;
            opts.allowBlindPhaseFallback = false;
            opts.activeGeneration = &flashesSolveGen_;
            opts.expectedGeneration = gen;
            lv = solver->solve(stack, opts);
        }
        const PendingFlashesSkySolve pending{gen, stacker.baseShiftDx(), stacker.baseShiftDy(), stacker.referenceUtc()};
        QMetaObject::invokeMethod(this, [this, pending, mode, online, site, stack = std::move(stack), lv = std::move(lv)]() mutable {
            if (flashesSolveGen_.load(std::memory_order_acquire) != pending.gen) return;
            const bool askSkySolver = online
                || (mode != LunarAtlasSolverMode::LocalOffline && !isAcceptableLunarSolution(lv));
            if (!askSkySolver || !flashesLunarClient_)
            {
                if (online) lv.error = QStringLiteral("SkySolver client is unavailable.");
                acceptFlashesLunarSolveResult(pending.gen, pending.baseDx, pending.baseDy, pending.refUtc, lv);
                return;
            }
            if (!online) flashesSolveStatusText_ = QStringLiteral("Local match unclear — falling back to SkySolver…");
            flashesPendingSkySolve_ = pending;
            updateFlashesLunarCoordsUi();
            flashesLunarClient_->solve(stack, site.arcsecPerPixel(), /*preferEarthshineFlat=*/true);
        }, Qt::QueuedConnection);
    });
}

void MainWindow::onFlashesSkySolverFinished(const LunarView& lv)
{
    if (!flashesPendingSkySolve_) return;
    const PendingFlashesSkySolve pending = *flashesPendingSkySolve_;
    flashesPendingSkySolve_.reset();
    if (pending.gen != flashesSolveGen_.load(std::memory_order_acquire)) return;
    acceptFlashesLunarSolveResult(pending.gen, pending.baseDx, pending.baseDy, pending.refUtc, lv);
}

void MainWindow::acceptFlashesLunarSolveResult(uint64_t gen, double baseDx, double baseDy,
    std::chrono::system_clock::time_point refUtc, const LunarView& lv)
{
    if (gen != flashesSolveGen_.load(std::memory_order_acquire)) return;
    const StabilizationState cur = latestDetection_.stabilizationState;
    if (!session_->isRunning() || watch_ != Watch::MoonFlashes
        || cur == StabilizationState::LostFallback || cur == StabilizationState::Off
        || session_->stabilizerGeneration() != flashesSolveStabGen_)
    {
        invalidateFlashesLunarSolve(
            session_->stabilizerGeneration() != flashesSolveStabGen_
                ? QStringLiteral("stabilization reset during solve")
                : QStringLiteral("stabilization lost during solve"),
            true);
        return;
    }

    flashesSolveRunning_ = false;
    flashesSolveAgain_ = SolveAgain::No;
    flashesSolveStatusText_.clear();
    if (isAcceptableLunarSolution(lv))
    {
        LockedLunarSolve locked{lv, baseDx, baseDy, refUtc};
        flashesLockedSolve_ = locked;
        flashesSolveWasLost_ = false;
        flashesLastSolveNote_.clear();
        session_->setLockedLunarSolve(locked);
        updateFlashesLunarOverlay(true);
        const QString centerStr = lv.frameCenter
            ? formatSelenographicCoord(*lv.frameCenter) : QStringLiteral("solved");
        showMessage(QString("Lunar coordinates locked (%1 · %2, %3 km/px).")
            .arg(lv.solverShortName(), centerStr).arg(lv.scaleKmPerPx, 0, 'f', 2), 6000);
    }
    else
    {
        flashesLastSolveNote_ = lv.error.isEmpty()
            ? QStringLiteral("No confident match — check focus/framing or enter focal length in Site settings.")
            : lv.error;
        showMessage("Could not determine lunar coordinates: " + flashesLastSolveNote_, 7000);
    }
    updateFlashesLunarCoordsUi();
}

void MainWindow::invalidateFlashesLunarSolve(const QString& reason, bool warnUser)
{
    const bool hadActive = flashesLockedSolve_.has_value() || flashesSolveCollecting_ || flashesSolveRunning_;
    ++flashesSolveGen_;
    flashesSolveCollecting_ = false;
    flashesSolveRunning_ = false;
    flashesPendingSkySolve_.reset();
    flashesSolveStatusText_.clear();
    if (flashesLunarClient_) flashesLunarClient_->cancel();
    flashesSolveStacker_.reset(120);
    flashesLockedSolve_.reset();
    updateFlashesLunarOverlay(true);
    if (flashesEpisodeTimer_) flashesEpisodeTimer_->stop();
    flashesEpisode_ = {};
    if (session_) session_->setLockedLunarSolve(std::nullopt);
    if (hadActive && warnUser && flashesSolveAgain_ != SolveAgain::Wanted)
    {
        // Not when the one try was under way, or the observer has switched the stabilization off.
        const bool again = flashesSolveAgain_ == SolveAgain::No && detectionPanel_ && detectionPanel_->settings().stabilizeDetection;
        flashesSolveAgain_ = again ? SolveAgain::Wanted : SolveAgain::No;
        flashesSolveWasLost_ = !again;
        showMessage(QString("Lunar coordinates lost (%1). ").arg(reason) + (again
            ? "SeleneWatch looks for them once more as soon as the stabilization holds the Moon."
            : "Re-lock stabilization and click Determine Lunar Coordinates."), 8000);
    }
    updateFlashesLunarCoordsUi();
}

void MainWindow::updateFlashesLunarCoordsUi()
{
    if (!detectionPanel_) return;
    const bool isFlashes = (watch_ == Watch::MoonFlashes);
    const bool running = session_ && session_->isRunning();
    const bool stabEnabled = detectionPanel_->settings().stabilizeDetection;
    const bool stabLocked = running && stabEnabled && latestDetection_.stabilizationState == StabilizationState::Locked;
    const bool busy = flashesSolveCollecting_ || flashesSolveRunning_;

    bool btnEnabled = isFlashes && stabLocked && !busy;
    QString btnText = QStringLiteral("Determine Lunar Coordinates");
    QString statusText;
    int tone = 0;

    if (flashesSolveCollecting_)
    {
        btnText = QStringLiteral("Stacking…");
        statusText = QStringLiteral("Stacking %1/%2 stabilized frames…")
            .arg(flashesSolveStacker_.count()).arg(flashesSolveStacker_.targetFrames());
        tone = 1;
    }
    else if (flashesSolveRunning_)
    {
        btnText = QStringLiteral("Solving…");
        statusText = !flashesSolveStatusText_.isEmpty()
            ? flashesSolveStatusText_
            : QStringLiteral("Matching stacked frames against NASA LRO/LOLA maps…");
        tone = 1;
    }
    else if (flashesLockedSolve_)
    {
        const double driftPx = std::hypot(
            flashesLastCumDx_ - flashesLockedSolve_->baseSensorDx,
            flashesLastCumDy_ - flashesLockedSolve_->baseSensorDy);
        const QString centerStr = flashesLockedSolve_->view.frameCenter
            ? formatSelenographicCoord(*flashesLockedSolve_->view.frameCenter) : QStringLiteral("locked");
        btnText = QStringLiteral("Re-determine Coordinates");
        statusText = QStringLiteral("Locked (%1 · %2 · %3 km/px · drift %4 px)")
            .arg(flashesLockedSolve_->view.solverShortName(), centerStr)
            .arg(flashesLockedSolve_->view.scaleKmPerPx, 0, 'f', 2)
            .arg(driftPx, 0, 'f', 1);
        tone = 2;
        if (collabDialog_)
            collabDialog_->setLunarCoordsLockStatus(true, statusText + QStringLiteral(" — instant full reports active"));
    }
    else if (flashesSolveAgain_ == SolveAgain::Wanted)
    {
        statusText = QStringLiteral("The stabilization began anew. SeleneWatch looks for the coordinates once more as soon as it holds the Moon.");
        tone = 1;
        if (collabDialog_)
            collabDialog_->setLunarCoordsLockStatus(false, QStringLiteral("Being found again (until then: early notice + post-clip solve)"));
    }
    else if (flashesSolveWasLost_)
    {
        statusText = stabLocked
            ? QStringLiteral("Lost earlier — stabilization is locked again; click Determine Lunar Coordinates.")
            : QStringLiteral("Lost — stabilization broke. Re-lock and click Determine Lunar Coordinates.");
        tone = 3;
        if (collabDialog_)
            collabDialog_->setLunarCoordsLockStatus(false, QStringLiteral("Lost (falls back to early notice + post-clip solve)"));
    }
    else if (!flashesLastSolveNote_.isEmpty())
    {
        statusText = QStringLiteral("Not solved: %1").arg(flashesLastSolveNote_);
        tone = 3;
        if (collabDialog_)
            collabDialog_->setLunarCoordsLockStatus(false, QStringLiteral("Not solved (falls back to early notice + post-clip solve)"));
    }
    else if (!running || !stabEnabled)
    {
        statusText = QStringLiteral("Not solved (start stream & enable stabilization)");
        if (collabDialog_)
            collabDialog_->setLunarCoordsLockStatus(false, QStringLiteral("Not locked (falls back to early notice + post-clip solve)"));
    }
    else if (!stabLocked)
    {
        statusText = QStringLiteral("Waiting for stabilization lock…");
        if (collabDialog_)
            collabDialog_->setLunarCoordsLockStatus(false, QStringLiteral("Not locked (falls back to early notice + post-clip solve)"));
    }
    else
    {
        statusText = QStringLiteral("Stabilization locked — ready to determine lunar coordinates");
        if (collabDialog_)
            collabDialog_->setLunarCoordsLockStatus(false, QStringLiteral("Not locked (falls back to early notice + post-clip solve)"));
    }

    detectionPanel_->setLunarCoordsState(btnEnabled, btnText, statusText, tone);
    updateCollabRecoveryReadiness();
}

void MainWindow::updateCollabRecoveryReadiness()
{
    if (!collabDialog_) return;
    collabDialog_->setRecoveryReadiness(
        watch_ == Watch::MoonFlashes && session_->mode() == Session::Mode::Monitoring,
        flashesLockedSolve_.has_value() && flashesLockedSolve_->view.valid,
        latestFrame_ && isRawBayer(*latestFrame_));
}

void MainWindow::updateFlashesLunarOverlay(bool force)
{
    const bool show = workspace_ == Workspace::Flashes && watch_ == Watch::MoonFlashes
        && flashesLockedSolve_.has_value() && flashesLockedSolve_->view.valid
        && detectionPanel_ && detectionPanel_->showLunarCoordsOverlay()
        && lastFrameWidth_ > 0 && lastFrameHeight_ > 0
        && tlViewMode_ == TimelapseViewMode::Live;
    if (!show)
    {
        if (workspace_ != Workspace::LunarAtlas && (flashesOverlayActive_ || force))
        {
            ui_->previewWidget->setLunarAtlasOverlay(std::nullopt);
            flashesOverlayActive_ = false;
        }
        return;
    }

    const double dx = flashesLastCumDx_ - flashesLockedSolve_->baseSensorDx;
    const double dy = flashesLastCumDy_ - flashesLockedSolve_->baseSensorDy;
    if (!force && flashesOverlayActive_
        && std::hypot(dx - flashesOverlayDriftDx_, dy - flashesOverlayDriftDy_) < 0.35)
    {
        return;
    }

    LunarAtlasOverlay overlay;
    overlay.view = flashesLockedSolve_->view;
    overlay.shiftDx = dx;
    overlay.shiftDy = dy;
    overlay.filter.showCraters = true;
    overlay.filter.showMaria = true;
    overlay.filter.showMountainsAndValleys = false;
    overlay.filter.showLandingSites = false;
    overlay.filter.showGrid = true;
    overlay.filter.showCraterRings = true;
    overlay.filter.showLimb = true;
    overlay.features = projectVisibleLunarFeatures(
        overlay.view, lastFrameWidth_, lastFrameHeight_, overlay.filter, dx, dy, 28);
    flashesOverlayDriftDx_ = dx;
    flashesOverlayDriftDy_ = dy;
    flashesOverlayActive_ = true;
    ui_->previewWidget->setLunarAtlasOverlay(std::move(overlay));
}

void MainWindow::onSaveNowClicked()
{
    if (session_->requestManualSave())
        showMessage("Manual capture requested",3000);
    updateControls();
}

void MainWindow::onClipWritten(const ClipWriteResult& result)
{
    // The group watch counts clips by number: a clip of the monitoring run
    // before this one can still belong to it.
    if (collabDialog_)
        collabDialog_->notifyLocalClipFinished(result.folder, collabCaptureUtc(result.captureUtc),
            result.clipNumber, result.collabEventId);
    if (result.runId && result.runId != session_->runId()) return;
    if (result.memoryLimited) { ++clipsLimited_; updateCandidateReadout(); }
    // Feature-47: what the status page counts. A clip folder is named by its
    // first trigger's UTC time.
    if (!result.folder.isEmpty())
    {
        ++remoteCounts_.saved;
        if (!result.group.isEmpty()) ++remoteCounts_.groups[result.group];
        remoteCounts_.lastClip = RemoteStatus::Clip{result.captureUtc ? utcDateTime(*result.captureUtc) : QDateTime{},
            result.group, result.groupFacts, QFileInfo(result.folder).fileName(), result.relativeSeconds, result.fallbackTiming};
        remoteCounts_.lastClipFolder = result.folder;
        remoteCounts_.lastClipFrame = QSize(lastFrameWidth_, lastFrameHeight_);
    }
    else if (!result.notSaved.isEmpty() || result.diskReserve) ++remoteCounts_.notSaved;
    if (result.recordFailed)
    {
        recordFailed_ = true;
    }

    if (result.diskReserve)
    {
        // Feature-11: saving stops before the drive fills. The candidates are still logged.
        ++clipsNotSaved_;
        updateCandidateReadout();
        const QString free = QString("%1 GiB free on the output drive, below the disk reserve of %2 GiB")
            .arg(static_cast<double>(result.freeBytes) / kGiB, 0, 'f', 1)
            .arg(static_cast<double>(captureStorageDialog_->captureSettings().diskReserveBytes) / kGiB, 0, 'f', 0);
        showMessage("Saving stopped: " + free + ". Candidates are still logged.");
        // Feature-32: Monitoring cannot save evidence any more, so it ends.
        if (sessionRun_ && !sessionRun_->timeLapse) endSession("the disk reserve: " + free);
    }
    else if (!result.notSaved.isEmpty())
    {
        ++clipsNotSaved_;
        updateCandidateReadout();
        showMessage(QString("Clip not saved: %1").arg(result.notSaved));
    }
    else if (!result.folder.isEmpty())
    {
        showMessage(result.memoryLimited ? "Clip saved at RAM limit: " + result.folder : result.folder);
    }

    updateStatusLabel();
}

void MainWindow::onPlaybackEnded()
{
    // A notification from an earlier run is ignored.
    if (!session_->isRunning() || !session_->sourceFinished())
    {
        return;
    }
    playbackEnded_ = true;
    finishStream("recording ended");
    showMessage("Playback finished");
    endSession("the recording ended");
}

void MainWindow::onSourceFailed(const QString& message)
{
    if (!session_->isRunning() || !session_->sourceFinished())
    {
        return;
    }
    sourceFailed_ = true;
    finishStream();
    showMessage(message);
    endSession("the source failed: " + message);
}
