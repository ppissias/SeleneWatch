#pragma once

#include "collab/collab_field.h"
#include "display/lunar_atlas.h"
#include "recording/event_writer.h"
#include "recording/flash_photometry.h"
#include "core/frame.h"
#include "session/session_end.h"
#include "sky/point_spread.h"
#include "sky/focus_meter.h"
#include "sky/sky_exposure.h"
#include "sky/target_aim.h"
#include "settings/plate_solve_settings.h"
#include "sources/frame_source.h"
#include "session/session.h"
#include "remote/status_page.h"
#include "ui/flash_ready.h"
#include "ui/measure_panel.h"
#include "ui/occultation_steps.h"
#include "ui/polar_alignment_dialog.h"
#include "ui/remote_status_dialog.h"
#include "ui/widgets/theme.h"
#include "ui/widgets/workspace_mode.h"

#include <QtCore/QDateTime>
#include <QtCore/QDeadlineTimer>
#include <QtCore/QElapsedTimer>
#include <QtCore/QSize>
#include <QtCore/QString>
#include <QtGui/QImage>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMainWindow>

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

class QAction;
class QActionGroup;
class QButtonGroup;
class QCheckBox;
class QDialog;
class PlateSolveDialog;
class FocusRun;
struct PolarCapture;
struct PolarPlan;
class QCloseEvent;
class QShowEvent;
class QProgressDialog;
class QMenu;
class QPushButton;
class QSpinBox;
class QTimer;
class QToolBar;
class QToolButton;
class WheelGuard;
class RecordingReader;
class RecordingSource;
class SyntheticFrameSource;
class CaptureStorageDialog;
class DetectionPanel;
class FlashReadyDialog;
class OccultationDialog;
class OccultationWatch;
class StarLookupClient;
class PlanetExposureDialog;
class DisplayPanel;
class HistogramPanel;
class GuidingPanel;
class LocalLunarSolver;
class SimulatedCameraPanel;
class TelescopeFollower;
class LunarAtlasClient;
class LunarAtlasPanel;
class LunarFeaturePopup;
struct LunarFeatureDetails;
class TimelapsePanel;
class TimelapseStackStrip;
class ResharpenDialog;
class ManualDialog;
class TipsDialog;
class AcknowledgementsDialog;
class AboutDialog;
class CollabDialog;
class LiveAgent;
class AgentDialog;
class QHBoxLayout;
class ReleaseChecker;
class SimulatedPointing;
class CameraFamilyPanel;
class ElidedLabel;
class StatusServer;
class ZwoApi;
class QhyApi;
class PlayerOneApi;
class ToupTekApi;
class QDockWidget;
namespace Ui { class MainWindowClass; }

// True lets the button Polar alignment in the Tools bar open the assistant. It is
// on while the maintainer tries it on a real mount. Whether it is on in a release is
// the maintainer's decision: ask before the packages are built.
inline constexpr bool kPolarAlignmentEnabled = true;
inline constexpr const char* kPolarAlignmentDisabledTip =
    "The polar alignment assistant is still under test and is switched off in this release.";

// Features 129 and 143, the same for Go to…: true lets its button open it for a real
// mount. On for the same reason.
inline constexpr bool kGoToEnabled = true;
inline constexpr const char* kGoToDisabledTip =
    "Go to… is still under test and is switched off in this release.";

// Feature-124: both of them with drawn stars and a mount simulator, beside the
// testing tools. False takes this practice out of a release.
inline constexpr bool kPolarSimulationEnabled = true;

// The window: source selection, preview, controls, and status.
//
// The frame path lives in the Session. The window makes the selected source
// at each Start, hands it to the Session, and is told about frames,
// candidates, written clips, and the end of a recording. Nothing on the
// frame path waits for the window.
class MainWindow : public QMainWindow
{
    Q_OBJECT
    // Feature-119: the observer's agent uses the same functions as the controls.
    friend class LiveAgent;

public:
    // Empty outputRoot writes beside the executable. Tests supply an isolated
    // directory and test cameras; a camera family without one uses its SDK,
    // when the build has it.
    explicit MainWindow(QWidget *parent = nullptr, QString outputRoot = {}, std::shared_ptr<ZwoApi> cameraApi = {},
        std::shared_ptr<QhyApi> qhyApi = {}, std::shared_ptr<PlayerOneApi> playerOneApi = {},
        std::shared_ptr<ToupTekApi> toupTekApi = {});
    ~MainWindow() override;
    // Selects a file while stopped; Start opens it. Shared by the file dialog
    // and the window test, which supplies an isolated recording.
    void selectRecording(QString path);
    // Optional explicit NASA LRO/LOLA map folder override (shared by tests
    // exercising disposable map copies without modifying bundled assets).
    void setLunarMapDirectory(QString mapDir);

signals:
    // Emitted once MainWindow accepts a close event (after closing owned
    // modeless windows and floating docks) so main() can exit this instance's
    // event loop cleanly without affecting any other running instance.
    void windowClosing();

private slots:
    void onStartClicked();
    void onStopClicked();
    void onOpenFileClicked();
    void onSourceKindChanged();
    void onTargetFpsChanged(int fps);
    void onSpeedChanged();
    void onInjectFlashClicked();
    void onInjectBlipClicked();
    void onSaveNowClicked();
    void onApplyCamera();
    void onApplyLiveCamera();
    void onMonitoringClicked();

private:
    void setupStatusBar();
    void setupPreviewZoomBar();
    void updateZoomControls(double effectiveZoom, bool fitToWindow);
    void setupBlipControls();
    void onBlipKindChanged();
    [[nodiscard]] BlipKind selectedBlipKind() const;
    // The status bar's message line. A message stays until the next one,
    // or for timeoutMs when that is above zero.
    void showMessage(const QString& text, int timeoutMs = 0);
    void startStream(Session::Mode mode, bool preserveMeasurements = false);
    // Feature-14: the Session menu (site and instrument, a scheduled
    // recording), the Record button, and the saved site and clock check.
    void setupSessionMenu();
    // The upper row of the status bar. The offers of reports and the agent's line
    // stand here too: beside the readouts they made the window wider than a laptop's screen.
    QHBoxLayout* messageRow_{nullptr};
    QWidget* reportOffer_{nullptr};
    // The saved reports of a group watch that has ended (Feature-95).
    QWidget* collabReportOffer_{nullptr};
    QPushButton* openCollabReport_{nullptr};
    QPushButton* openGroupReport_{nullptr};
    void setupHelpMenu();
    void showAcknowledgements();
    void showAbout();
    void onSiteAndInstrument();
    void onCameraSupport();
    void openCollabDialog();
    void showCollabDialog();
    void onScheduleRecording();
    void onOutputFolder();
    bool ensureOutputFolderReady(const QString& actionName);
    void checkLegacyEventsNotice();
    void onRecordClicked();
    void onRecordingChanged();
    [[nodiscard]] QString savingText(bool eventClips) const;
    // The recording's line under the capture mode, or none.
    [[nodiscard]] QString recordingReadout() const;

    [[nodiscard]] static ObservingSite savedSite();
    static void saveSite(const ObservingSite& site, bool ntp, const QString& server);
public:
    // Loads and exercises the packaged offline NASA lunar maps beside the executable
    // (no repository fallback); used by packaging/check_package.ps1 via --check-lunar-maps.
    [[nodiscard]] static bool verifyBundledLunarSolver(QString* errorOut = nullptr);
    // Saves the site and the clock check and hands them to the session; the
    // dialog's OK, and the window test.
    void applySite(const ObservingSite& site, bool ntp, const QString& server);
    // Design-7 (Option B): effective site for the active/selected source,
    // trusting a live camera SDK's positive pixel size (with binning) first
    // and falling back to the saved Site pixel size otherwise.
    [[nodiscard]] ObservingSite effectiveObservingSite(bool forStillImage = false) const;
    // Feature-79: the width a flash clip's sharpness test currently uses.
    [[nodiscard]] PointWidth currentPointWidth() const;
    // Saves the single remembered output folder (empty: the default) after
    // checking that it can be written; the dialog's OK, and the window test.
    bool applyOutputFolder(const QString& folder, QString& error);
    // Recreates the current output folder in place (safe even while Preview
    // is running because the configured output root does not change).
    bool recreateOutputFolder(QString& error);
    // Help → About: the release, the source revision and the licenses.
    [[nodiscard]] static QString aboutText();
    // Help → User Manual & Help → Tips (and non-modal startup tips).
    void showManual(const QString& section = {});
    void showTips();
    void maybeShowStartupTips();
    // Once at normal startup; asynchronous and independent of acquisition.
    void checkForUpdates();
    // View → Testing tools: the synthetic source and the test flash. Off by
    // default and remembered; changes only while stopped. The menu, and the
    // window tests.
    void setTestingTools(bool on);
private:
    void setupDetectionPanel();
    void updateDetectionDisplay();
    // Save the panels' settings under the watch they belong to
    // (settings/watch_settings.h keeps each watch's apart).
    void saveDetectionPanel();
    void saveCapturePanel();
    void onWatchRequested(Watch watch);
    // Guiding, the preview's mask, and the drag on the preview follow the target.
    void applyTarget();
    // Feature-28: what the next drag on the preview draws. Only one at a time.
    enum class Drawing { None, LockBox, Area, Anchor, Mask, CameraRoi, LimbBox };
    void chooseDrawing(Drawing drawing);
    void updatePreviewHint(Drawing drawing);
    void applyCameraSettings(const QString& note);
    void applyCameraRoiChange(const QString& note);
    void closePreviewShape();
public:
    // Feature-15, every 5 s: measures the sky and changes the camera's
    // exposure or gain when the rule says so. Public so the window test can
    // give the time.
    void checkSkyExposure(std::chrono::steady_clock::time_point now);
    // Feature-32, in mainwindow_session_end.cpp. Saves when a session ends
    // and what the mount does then; the dialog's OK, and the window test.
    void applySessionEnd(const SessionEndSettings& settings, MountAtEnd mount);
    // Feature-32, every second: ends the running session when a condition is
    // met or it stopped by itself, and updates the Ends row. Public so the
    // window test can give the time.
    void checkSessionEnd(std::chrono::system_clock::time_point now);
    // The simulated mount's sky, shared with the synthetic source; the window
    // test stops its tracking.
    [[nodiscard]] std::shared_ptr<SimulatedPointing> simulatedPointing() const { return simulatedPointing_; }
private:
    // Feature-15: the exposure follower of the watch, shown and saved.
    void saveSkyExtrasPanel();
    void showSkyExtras();
    // Feature-36: the slow sky's time-lapse setting, saved and given to the session.
    void applyWatchTimelapse();
    [[nodiscard]] QString watchTimelapseReadout() const;
    [[nodiscard]] QString faintSearchReadout() const;
    // Feature-73: measure immutable frames independently of the detector.
    void setupMeasure();
    void updateMeasure();
    void setMeasureShape(MaskShape shape);
    void resetMeasurements();
    void resetLimbMeasurement();
    void refreshAreaHistogram();
    void updateFlashWidth();
    // Feature-79: measures the limb on live frames, one at a time on a worker,
    // so no more than one frame is held; read-only, also while watching.
    void startLimbMeasurement();
    void stepLimbMeasurement(uint64_t generation);
    void finishLimbMeasurement();
    // Feature-79: shows the limb box and the stretches the last measured
    // frame used, while Seeing is open.
    void updateLimbMarks();
    // Resolved site and whether pixel size came from a live camera SDK (Option B).
    struct ResolvedSite
    {
        ObservingSite site;
        bool pixelFromCamera{false};
        [[nodiscard]] std::optional<double> arcsecPerPixel() const { return site.arcsecPerPixel(); }
    };
    [[nodiscard]] ResolvedSite resolvedObservingSite(bool forStillImage = false) const;
    void syncEffectiveSite();
    // Feature-118, in mainwindow_simulation.cpp.
    void setupSimulatedCamera();
    void followMountInSimulation();
    void forgetTelescopeSimulator();
    [[nodiscard]] QString starNote() const;
    // Feature-124: whether the polar alignment assistant and Go to… open as practice. They need the
    // testing tools, the simulated camera with the stars, and a mount simulator.
    [[nodiscard]] bool polarPractice() const;
    void simulatorToPoleHome();
    [[nodiscard]] QString simulatorHomeProblem() const;
    // In mainwindow_mount.cpp. What must stay the same while a window moves the telescope.
    struct MountRun
    {
        uint64_t run;
        CameraFamilyPanel* camera;
        PlateSolveSettings solver;
        GuideStatus guide;
        ObservingSite site;
        QSize frame;
        bool simulated;
        bool enabled; // For a real mount.
    };
    void updateMountTools();
    [[nodiscard]] MountRun mountRun(bool simulated, bool enabled) const;
    // Why the run cannot go on, or empty. moving: a mount that slews is no reason.
    [[nodiscard]] QString mountRunProblem(const MountRun& run, bool moving) const;
    [[nodiscard]] bool solverReady(const MountRun& run) const;
    // The callbacks for the windows. They are used only while the window is open.
    [[nodiscard]] PolarAlignmentDialog::Input mountRunInput(const MountRun& run);
    [[nodiscard]] std::function<QString()> mountRunWatch(const MountRun& run) const;
    // toStar: with the star of the occultation as its target.
    void openGoTo(bool toStar = false);
    // Feature-119, in mainwindow_agent.cpp.
    void setupAgent(QHBoxLayout* row);
    void askMyAgent();
    void showAgentDialog();
    bool beginMonitoring();
    // Feature-32, in mainwindow_session_end.cpp.
    struct SessionRun
    {
        bool timeLapse{false};
        std::chrono::system_clock::time_point start;
        // GuideStatus::unplannedStops at the start: a new one ends the session.
        int guideStops{0};
        QString folder;
    };
    // Where the mount's result goes once the guider has answered.
    struct MountRecord
    {
        int trackingStops{0};
        bool timeLapse{false};
        QString folder;
        // "04:30: the session ended (…)."
        QString note;
        MountAtEnd action;
    };
    [[nodiscard]] QWidget* makeSessionEndRow(QWidget* parent);
    void loadSessionEnd();
    void onChangeSessionEnd();
    [[nodiscard]] bool askMountAtEnd();
    [[nodiscard]] bool moonEnds() const;
    [[nodiscard]] bool mountForEnd() const;
    [[nodiscard]] bool mountStartBlocked() const { return pendingMount_.has_value() || !mountStopProblem_.isEmpty(); }
    void beginSessionRun(bool timeLapse);
    // Feature-79: once the Start's clock check is in, a flash watch says
    // what is wrong with the clock. Advice only; tries for about 15 s.
    void warnAboutClock(int attempt = 0);
    // Feature-47: the status page for a phone (mainwindow_remote.cpp). The
    // server answers from snapshots of what the window shows.
    void setupRemoteStatus();
    void stopRemoteStatus();
    void openRemoteStatus();
    QString applyRemoteStatus(const RemoteStatusDialog::Settings& settings);
    [[nodiscard]] RemoteStatus remoteStatus() const;
    [[nodiscard]] QByteArray remoteLastClipImage();
    [[nodiscard]] QByteArray remoteLastStack() const;
    [[nodiscard]] QByteArray remotePreview();
    void endSession(const QString& why);
    void updateSessionEndRow(std::chrono::system_clock::time_point now);
    void checkTrackingStop(const GuideStatus& guide);
    void recordMountAtEnd(const MountRecord& record, const QString& result);
    void writeTimeLapseMountLine(const QString& folder);
    void setupDisplayPanel();
    void onCaptureStorage();
    void setupHistogramPanel();
    void setupGuidingPanel();
    void setupTimelapsePanel();
    void setupLunarAtlasPanel();
    void syncLunarAtlasPreviewMode();
    [[nodiscard]] bool canOpenLunarAtlasImage() const;
    void chooseLunarAtlasImage();
    void openLunarAtlasImage(QString path);
    void editLunarAtlasImageUtc();
    void showLunarAtlasImageDetails();
    void queueLunarAtlasJob(std::function<void()> job);
    void cancelLunarAtlasWork();
    void onLunarAtlasIdentifyRequested(bool automatic = false);
    void onLunarAtlasFrame(const FramePtr& frame);
    void onLunarAtlasSolveFinished(const LunarView& view);
    void updateLunarAtlasOverlay(bool rebuildFeatureList = false);
    void onLunarAtlasCursorMoved(std::optional<QPoint> framePos);
    void onLunarAtlasFeatureHovered(int featureIndex);
    void onLunarAtlasInspectClicked(std::optional<QPoint> framePos, QPointF widgetPos, int featureIndex);
    void repositionLunarAtlasPopup();
    void ensureLunarMapsLoadedAsync();
    void onLunarMapsLoaded(bool ok, const QString& error);
    [[nodiscard]] LunarFeatureDetails buildLunarFeatureDetails(const ProjectedLunarFeature& pf) const;
    bool onLunarAtlasPositionClicked(QPoint framePos);
    void clearLunarAtlas(bool keepOverlay = false);
    [[nodiscard]] bool lunarAtlasCanIdentify() const;
    [[nodiscard]] std::optional<LunarAtlasRecordingSnapshot> currentLunarAtlasRecordingSnapshot() const;
    enum class TimelapseViewMode { Live, LatestStack, SequenceLoop, InspectStack };
    void setTimelapseViewMode(TimelapseViewMode mode);
    void inspectTimelapseStack(int stackNumber);
    void renderTimelapseViewport();
    void updateTimelapseWorkspaceUi();
    void toggleFloatingToolDock(QDockWidget* dock, bool on, QSize defaultSize);
    void syncToolButtons();
    void onStartTimeLapse();
    void onStopTimeLapse();
    void onTimeLapseFinished(const TimelapseFinishResult& result);
    // Closing during capture waits for the time-lapse stacks and log to finish saving.
    void closeEvent(QCloseEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showClosingProgress();
    void showClosingSession(const QString& work);
    // Feature-95: a group watch is finished before the program closes.
    void showCollabClosingProgress();
    void stopAfterPartnerChecks(std::function<void()> stop);
    void closeAfterCollabWatch();
    void offerCollabReport(const QString& path, bool hostReport);
    // Where an event of the group watch fell in this camera's image.
    [[nodiscard]] CollabFieldAnswer collabFieldOf(const QString& eventUtc, double lonDeg, double latDeg) const;
    void onProcessTimeLapse(const QString& sessionDir = {});
    void onLockChanged();
    void autoSelectLock();
    void onConnectMount();
    void onChooseMountDriver();
    void sendTolerance();
    void saveGuidingSettings();
    void saveDisplaySettings();
    void renderPreview();
    void updateHistogram(bool force = false);

    // The source the controls describe. Null, with a message, when none can be made.
    std::unique_ptr<FrameSource> makeSource();

    // Stops the session after Stop, the end of a recording, a failure, or an
    // end by itself (Feature-32); the reason goes into the session's record.
    void finishStream(const std::string& reason = "stopped");

    using Workspace = WorkspaceMode;
    void selectWorkspace(Workspace workspace);
    void syncWorkspaceButtons();
    void refreshWorkspaceVisuals();
    void fitWorkspaceBar();
    [[nodiscard]] QDockWidget* activeModeDock() const;
    void showActiveModeDock();
    void loadHistogramHeights();
    void saveHistogramHeights() const;
    void recordHistogramHeight(Workspace workspace);
    void applyHistogramHeight(Workspace workspace, bool deferReapply = false);
    void updateViewportDrawButtons();
    void updateControls();
    void updateRecordButton();
    void updateBufferReadout();
    void updateStreamReadout();
    void updateProcessingReadout();
    void updateCandidateReadout();
    void updateStatusLabel();
    void updateStabilizeReadout(const DetectionSummary& summary);
    void updateFrameLabel(const Frame& frame);
    void updateBlipReadout();

    // Session notifications, on the GUI thread.
    void showLatestFrame();
    void solvePreview(const PlateSolveSettings& settings, QWidget* parent, PolarCapture* capture = nullptr);
    void runPolarAlignment(const PolarPlan& plan, QWidget* parent, std::optional<MountPointing> verifiedHome = {});
    void openPolarAlignment();
    void configurePlateSolving(QWidget* parent);
    ObservingSite site_;
    PlateSolveSettings plateSolveSettings_;
    QDialog* mountDialog_ = nullptr; // The open window that may move the telescope.
    PlateSolveDialog* plateSolve_ = nullptr;
    PlanetExposureDialog* planetExposure_ = nullptr;
    std::optional<PlateSolveSettings> testedSettings_;
    uint64_t testedRun_ = 0;
    bool testPassed_ = false;
    // Until when a change of the running camera is waited for; over when it is read back.
    QDeadlineTimer cameraAnswer_;
    void onCandidateStarted();
    void onFlashCandidatesDetected(const std::vector<DetectionSummary>& detected, FlashMoment moment);
    void onFaintFlashFound(const ClipTrigger& found, FlashMoment moment, std::chrono::milliseconds ago);
    void onPatchesFollowed(const std::vector<uint32_t>& tracks, uint64_t frameIndex);
    void onFlashSolveFinished(const FlashSolveOutcome& outcome);
    // The time a flash has for the group: its own, or now for a replay and
    // for a frame without a known time.
    // ago: how long ago the flash was, for a recording that is played.
    [[nodiscard]] QString collabCaptureUtc(std::optional<std::chrono::system_clock::time_point> capture, std::chrono::milliseconds ago = {}) const;
    // Tells the group watch what decides whether Recover can work.
    void updateCollabRecoveryReadiness();
    void onClipWritten(const ClipWriteResult& result);
    void onDetermineLunarCoordsClicked();
    // Feature-131 (mainwindow_ready.cpp): exposure and gain of the camera. A recording has none.
    struct CameraTuning
    {
        double exposureUs{0}, gain{0};
        bool operator==(const CameraTuning&) const = default;
    };
    void setupFlashReady();
    [[nodiscard]] std::optional<CameraTuning> cameraTuning() const;
    void keepNoiseLevel(const TuneWatchStatus& status);
    [[nodiscard]] FlashReadyFacts flashReadyFacts();
    void updateFlashReady();
    void openFlashReady();
    void onReadyStep(FlashReadiness::Step step);
    // Feature-144 (mainwindow_occultation.cpp).
    void setupOccultation();
    // The recording of an occultation waits, and no other one may take its place.
    [[nodiscard]] bool recordReserved() const;
    // With a watch of the Moon, and with every watch for an occultation.
    [[nodiscard]] bool guidingOffered() const;
    void offerGuiding();
    void takeGuideStar();
    void openOccultation();
    void updateOccultation();
    void giveFrameToOccultation(const FramePtr& frame, bool settling);
    void showStarMark();
    // Feature-147: focusing a wide lens (mainwindow_focus.cpp).
    void setupLensFocus();
    void updateLensFocus();
    void showLensFocus();
    // Feature-149: the telescope tab shares the preview marks and clicks.
    void setupFocusMeter();
    void updateFocusMeter();
    void showFocusMeter();
    void meterFrame(bool settling, bool newLayout);
    [[nodiscard]] QString meterProblem() const;
    [[nodiscard]] bool lensFocusOpen() const;
    // Why the lens cannot be focused now. Empty when it can.
    [[nodiscard]] QString lensFocusProblem() const;
    [[nodiscard]] bool cameraBusy() const;
    // What the camera in use offers, in seconds. Empty when its exposure cannot change now.
    [[nodiscard]] std::optional<std::pair<double, double>> exposureRange() const;
    [[nodiscard]] OccultationFacts occultationFacts() const;
    [[nodiscard]] GotoTarget occultationTarget() const;
    // Why no picture can be solved and the telescope not be moved for it now.
    [[nodiscard]] QString occultationMoveProblem() const;
    void openGoToStar();
    void findOccultationStar();
    void markOccultationStar(const FramePtr& frame, const PolarSample& sample);
    void onOccultationStep(OccultationSteps::Step step);
    void findTheTwoExposures(); // Feature-141 (mainwindow_planet.cpp)
    void solveFlashesStack();
    void onFlashesSkySolverFinished(const LunarView& lv);
    void acceptFlashesLunarSolveResult(uint64_t gen, double baseDx, double baseDy,
        std::chrono::system_clock::time_point refUtc, const LunarView& lv);
    void invalidateFlashesLunarSolve(const QString& reason, bool warnUser);
    void updateFlashesLunarCoordsUi();
    void updateFlashesLunarOverlay(bool force = false);
    void waitForEndOfCollabEpisode();
    void flushImmediateCollabEpisode();
    void onPlaybackEnded();
    void onSourceFailed(const QString& message);

    // The chosen recording is opened off this thread, since an AVI file
    // without an index is walked chunk by chunk. Its reader is kept for
    // every run of that file at that frame rate.
    void prepareRecording();
    // Takes a finished read, waiting up to wait for it. False when none finished.
    bool takePreparedRecording(std::chrono::milliseconds wait);
    [[nodiscard]] bool recordingReady() const;

    [[nodiscard]] bool recordingSelected() const;
    // The Source list: "Choose a source…" (nothing chosen, as at start), the
    // synthetic source with the testing tools on, the recording file, and the
    // camera families. Rebuilt when the testing tools change; keeps the
    // choice when it is still listed.
    void setupSourceChoice();
    void arrangeTopControls();
    void setupViewMenuExtras();
    void applyDefaultDockLayout();
    void saveWindowLayout();
    void restoreWindowLayout();
    void resetWindowLayout();
    void setFocusView(bool on);
    void applyTheme(UiTheme theme, bool persist = true);
    void applyTestingTools(bool on);
    void rebuildSourceList();
    // Feature-16: a camera family's Source entry, dock and connections.
    void addCameraFamily(CameraFamilyPanel* panel, const QString& dockTitle, const QString& dockName);
    // The camera family chosen under Source, or null.
    [[nodiscard]] CameraFamilyPanel* selectedCamera() const;
    // The camera family that made the session's source, or null.
    [[nodiscard]] CameraFamilyPanel* activeCamera() const;
    [[nodiscard]] bool validateCameraSettings();

    std::unique_ptr<Ui::MainWindowClass> ui_;
    std::unique_ptr<Session> session_;
    ReleaseChecker* releaseChecker_{nullptr};
    DetectionPanel* detectionPanel_{nullptr};
    QDockWidget* detectionDock_{nullptr};
    // Feature-31, Feature-35: what is watched. The detection and display
    // panels hold its settings.
    Watch watch_{Watch::MoonFlashes};
    // The Moon or the sky: the watch's target.
    [[nodiscard]] Target target() const { return watchTarget(watch_); }
    // The corners of a mask shape being drawn (Feature-15).
    std::vector<MaskPoint> pendingShape_;
    // Feature-15: the exposure follower's timer and memory.
    QTimer* skyTimer_{nullptr};
    SkyExposureState skyExposureState_;
    // Feature-32: when a session ends and what the mount does then; the
    // running session (Monitoring or a time-lapse the observer started); a
    // tracking stop waiting for the guider's answer; a time-lapse's mount
    // line waiting for its timelapse.txt.
    SessionEndSettings sessionEnd_;
    MountAtEnd mountAtEnd_{MountAtEnd::Unset};
    std::optional<SessionRun> sessionRun_;
    int sessionRunGone_{0};
    std::optional<MountRecord> pendingMount_;
    QString mountStopProblem_;
    // Why the last session ended by itself, kept in the status line when its report arrives.
    QString endNote_;
    std::optional<std::pair<QString, QString>> timeLapseMountLine_;
    ElidedLabel* sessionEndSummary_{nullptr};
    QLabel* sessionEndWarning_{nullptr};
    QPushButton* sessionEndChange_{nullptr};
    QPushButton* acknowledgeMountStop_{nullptr};
    QTimer* sessionEndTimer_{nullptr};
    MeasurePanel* measurePanel_{nullptr};
    QDialog* measureWindow_{nullptr};
    QToolButton* measureButton_{nullptr};
    FocusRun* focusRun_{nullptr};
    QTimer* focusTimer_{nullptr};
    // One outstanding task, including while stale. The task owns no window objects.
    struct MeterRun
    {
        FocusMeter readings;
        QTimer* timer{nullptr};
        std::future<FocusMeter::Result> job;
        std::weak_ptr<const Frame> sampled;
        FocusMeter::Time next{};
        bool active{false}, stale{false}, settling{false};
        uint64_t run{0};
        Workspace workspace{Workspace::Flashes};
    } meter_;
    bool drawingArea_{false};
    MaskShape measureShape_;
    std::shared_ptr<const TuneArea> measureArea_;
    // One background read at a time. A new selection invalidates the old result.
    std::future<std::optional<AreaHistogram>> histogramJob_;
    std::shared_ptr<const TuneArea> histogramSelection_;
    std::weak_ptr<const Frame> histogramFrame_;
    std::optional<TuneAim> histogramAim_;
    std::optional<double> lastMeasureScale_;
    // Layout of the last Preview frame when reopening a live camera for
    // Monitoring, so Measure and limb seeing stay intact unless geometry or format changed.
    struct MeasureLayout
    {
        int width{0}, height{0}, significantBits{0};
        PixelFormat format{PixelFormat::Mono8};
        BitAlignment alignment{BitAlignment::Low};
        BayerPattern bayer{BayerPattern::None};
        [[nodiscard]] bool matches(const Frame& frame) const
        {
            return width == frame.width && height == frame.height && format == frame.format
                && significantBits == frame.significantBits && alignment == frame.alignment
                && bayer == frame.bayer;
        }
    };
    std::optional<MeasureLayout> preservedMeasureLayout_;
    QTimer* measureTimer_{nullptr};
    // Feature-79: a width measured on the limb during this session, and which
    // source (Off, Limb or Seeing) is active for the nightly report. Always
    // starts Off on launch until measured or chosen.
    std::optional<PointWidth> measuredWidth_;
    QString measuredLimbAt_;
    MeasurePanel::PointWidthMode pointWidthMode_{MeasurePanel::PointWidthMode::Off};
    struct LimbRun
    {
        std::vector<double> widths;
        QStringList problems;
        int frames{0}, edges{0};
        std::optional<uint64_t> lastFrame;
        std::chrono::steady_clock::time_point started;
        std::future<FrameWidth> job;
        std::optional<QRect> box; // Where it measures; none for the whole frame.
        // Feature-110: on the earthlit limb several frames make one width.
        bool earthlit{false};
        QString brightProblem; // Why the bright limb gave no width.
        std::vector<FramePtr> group;
    };
    std::optional<LimbRun> limbRun_;
    // Feature-131, for Get ready: what was measured, and with which camera settings.
    struct ReadyGround
    {
        double median{0}, high{0}; // Shares of full scale: the middle and the 95th percentile.
        std::optional<CameraTuning> tuning;
    };
    struct ReadyNoise
    {
        std::vector<NoiseLevel> levels;
        DetectionSettings settings;
        std::optional<CameraTuning> tuning;
    };
    // How much of the measured area the mask covers, worked out once for each pair.
    struct ReadyMasked
    {
        std::shared_ptr<const TuneArea> area;
        DetectionMask mask;
        double share{0};
    };
    std::optional<ReadyGround> readyGround_;
    std::optional<ReadyNoise> readyNoise_;
    ReadyMasked readyMasked_;
    FlashReadyDialog* readyDialog_{nullptr};
    // Feature-144.
    OccultationWatch* occultation_{nullptr};
    OccultationDialog* occultationDialog_{nullptr};
    StarLookupClient* starLookup_{nullptr};
    QString starAsked_, starProblem_, starRemark_;
    bool starSolving_{false};
    bool recordReserved_{false}; // As the controls show it.
    bool guidingForStar_{false}; // The window of the occultation is open or its recording is switched on.
    QString guideStarProblem_;
    std::optional<uint64_t> occultationRoom_; // On the disk, above the reserve.
    QElapsedTimer occultationRoomAge_;
    uint64_t limbGeneration_{0};
    // Feature-79: the box the observer drew over the limb, kept between runs.
    std::optional<QRect> limbBox_;
    bool drawingLimbBox_{false};
    // The stretches of limb the last measured frame used, in frame pixels.
    std::vector<QPointF> limbPlaces_;
    QString limbResult_;
    DetectionSummary latestDetection_;
    DisplayPanel* displayPanel_{nullptr};
    QDockWidget* displayDock_{nullptr};
    CaptureStorageDialog* captureStorageDialog_{nullptr};
    HistogramPanel* histogramPanel_{nullptr};
    QDockWidget* histogramDock_{nullptr};
    GuidingPanel* guidingPanel_{nullptr};
    QDockWidget* guidingDock_{nullptr};
    TimelapsePanel* timelapsePanel_{nullptr};
    QDockWidget* timelapseDock_{nullptr};
    QProgressDialog* closingProgress_{nullptr};
    QProgressDialog* collabClosingProgress_{nullptr};
    QProgressDialog* partnerCheckProgress_{nullptr};
    std::function<void()> stopAfterPartnerChecks_;
    bool closeAfterTimeLapse_{false};
    double measuredFps_{30.0};
    double currentFps_{};
    int lastFrameWidth_{640};
    int lastFrameHeight_{480};
    int lastFrameBpp_{1};
    int lastFrameStackChannels_{1};
    QLabel* lockLabel_{nullptr};
    QTimer* guidingTimer_{nullptr};
    // Moves the synthetic Moon for the simulated mount. Shared with the
    // synthetic source and the simulated mount on the guide thread.
    std::shared_ptr<SimulatedPointing> simulatedPointing_;
    SimulatedCameraPanel* simulatedCamera_{nullptr};
    // Shared with the camera thread, which asks it for each frame.
    std::shared_ptr<TelescopeFollower> telescopeFollower_;
    QTimer* simulatedMountTimer_{nullptr};
    // Feature-119: the observer's agent, its window, its button and the line that says it has access.
    LiveAgent* liveAgent_{nullptr};
    AgentDialog* agentDialog_{nullptr};
    QToolButton* agentButton_{nullptr};
    QWidget* agentLine_{nullptr};
    QString ascomDriver_;
    int frameShortSide_{0};
    FramePtr latestFrame_;
    std::chrono::steady_clock::time_point lastHistogramTime_{};
    // Feature-16: each camera family's panel and dock, in the Source list's
    // order. The panels hold their SDK boundaries.
    struct CameraFamily
    {
        CameraFamilyPanel* panel;
        QDockWidget* dock;
    };
    std::vector<CameraFamily> cameraFamilies_;
    // The camera family chosen at startup ("Connect at startup"), or none.
    QString startupCamera_;
    QCheckBox* connectAtStartup_{nullptr};
    // The testing tools, the View menu's switch and the badge beside Source.
    bool testingTools_{false};
    QMenu* viewMenu_{nullptr};
    QAction* testingAction_{nullptr};
    QLabel* testingBadge_{nullptr};

    // The current source, where it has controls of its own. Owned by the session.
    SyntheticFrameSource* synthetic_{nullptr};
    RecordingSource* recording_{nullptr};

    QString recordingPath_;
    // A read of the chosen recording, its result, and a start waiting for it.
    struct PreparedRecording
    {
        QString path;
        int fps{0};
        std::shared_ptr<RecordingReader> reader;
        QString error;
        QString summary;
    };
    std::future<PreparedRecording> preparing_;
    bool prepareAgain_{false};
    QTimer* prepareTimer_{nullptr};
    std::shared_ptr<RecordingReader> preparedReader_;
    QString preparedPath_;
    int preparedFps_{0};
    QString preparedError_;
    // A user Start stays tied to the exact file and cadence being prepared.
    struct PendingPlaybackStart
    {
        Session::Mode mode;
        QString path;
        int fps;
    };
    std::optional<PendingPlaybackStart> startWhenRead_;

    // The status bar: a line for messages, with the readouts below it, so
    // neither takes the other's width.
    QLabel* messageLabel_{nullptr};
    QTimer* messageTimer_{nullptr};
    QLabel* statusLabel_{nullptr};
    QLabel* fpsLabel_{nullptr};
    QLabel *processingLabel_{}, *processingWarning_{};
    QLabel* framesLabel_{nullptr};
    QLabel* candidatesLabel_{nullptr};
    QLabel* bufferLabel_{nullptr};
    QLabel* frameLabel_{nullptr};
    ElidedLabel* modeLabel_{nullptr};
    QFrame* stabilizeSeparator_{nullptr};
    QLabel* stabilizeLabel_{nullptr};
    QTimer* bufferReadoutTimer_{nullptr};
    QTimer* finishingTimer_{nullptr};
    // Feature-137: what is still being done after Stop. Shown once each time.
    QDialog* closingSession_{nullptr};
    QLabel* closingSessionText_{nullptr};
    QElapsedTimer closingSince_;
    bool closingSessionShown_{false};
    QPushButton* recordButton_{nullptr};
    // Whether the Record button is drawn as the red Stop button (Feature-33).
    bool recordButtonStops_{false};
    QSpinBox* recordFramesSpinBox_{nullptr};
    bool customOutputRoot_{false};

    uint64_t lastAcquiredSample_{0};
    std::chrono::steady_clock::time_point lastFpsSampleTime_{};

    int candidates_{0};
    int manualCaptures_{0};
    int clipsNotSaved_{0};
    int clipsLimited_{0};
    bool sourceFailed_{false};
    bool playbackEnded_{false};

    // The session's record is broken. Shown until the stream is restarted.
    // The session's log or list of candidates could not be written.
    bool recordFailed_{false};
    // Why the disk ended the last continuous recording of this stream; empty
    // when it did not.
    QString continuousRecordingProblem_;

    ManualDialog* manualDialog_{nullptr};
    TipsDialog* tipsDialog_{nullptr};
    AcknowledgementsDialog* acknowledgementsDialog_{nullptr};
    AboutDialog* aboutDialog_{nullptr};
    WheelGuard* wheelGuard_{nullptr};
    QObject* toolTipWrapFilter_{nullptr};
    QToolButton* zoomFitButton_{nullptr};
    QToolButton* zoom100Button_{nullptr};
    QToolButton* zoom200Button_{nullptr};
    QToolButton* previewDrawLockButton_{nullptr};
    QToolButton* previewClearLockButton_{nullptr};
    QCheckBox* previewShowLockCheckBox_{nullptr};
    QToolButton* previewDrawAnchorButton_{nullptr};
    QToolButton* previewDrawMaskButton_{nullptr};
    QToolButton* previewDrawRoiButton_{nullptr};
    bool hasGuidingLock_{false};
    QToolButton* stabilizedViewButton_{nullptr};
    QToolButton* histogramToggleButton_{nullptr};
    QToolButton* focusViewButton_{nullptr};
    QLabel* zoomReadoutLabel_{nullptr};
    ElidedLabel* previewHintLabel_{nullptr};
    QToolBar* workspaceToolBar_{nullptr};
    QWidget* workspaceBarWidget_{nullptr};
    ModeHeaderBadge* topModeBadge_{nullptr};
    QButtonGroup* workspaceButtons_{nullptr};
    QToolButton* workspaceFlashesButton_{nullptr};
    QToolButton* workspaceShadowsButton_{nullptr};
    QToolButton* workspaceSkyButton_{nullptr};
    QToolButton* workspaceTimelapseButton_{nullptr};
    QToolButton* toolCameraButton_{nullptr};
    QToolButton* toolGuidingButton_{nullptr};
    QToolButton* toolPolarButton_{nullptr};
    QToolButton* toolGoToButton_{nullptr};
    QToolButton* toolOccultationButton_{nullptr};
    QToolButton* toolDisplayButton_{nullptr};
    QWidget* tlViewGroup_{nullptr};
    QToolButton* tlViewLiveButton_{nullptr};
    QToolButton* tlViewLatestButton_{nullptr};
    QToolButton* tlViewLoopButton_{nullptr};
    TimelapseStackStrip* timelapseStackStrip_{nullptr};
    TimelapseViewMode tlViewMode_{TimelapseViewMode::Live};
    int inspectedStackNumber_{-1};
    int timelapseLoopIndex_{0};
    QTimer* timelapseLoopTimer_{nullptr};
    QPushButton* toolbarTimelapseButton_{nullptr};
    QToolButton* workspaceAtlasButton_{nullptr};
    QPushButton* toolbarAtlasIdentifyButton_{nullptr};
    QPushButton* toolbarAtlasOpenImageButton_{nullptr};
    LunarAtlasPanel* lunarAtlasPanel_{nullptr};
    LunarFeaturePopup* lunarAtlasPopup_{nullptr};
    QDockWidget* lunarAtlasDock_{nullptr};
    LunarAtlasClient* lunarAtlasClient_{nullptr};
    std::shared_ptr<LocalLunarSolver> lunarAtlasLocalSolver_;
    // The Atlas owns this still on the GUI thread. Solve jobs read their own
    // shared copy of its pixels and a snapshot of its optional capture time.
    struct LunarAtlasImage
    {
        QImage pixels;
        std::optional<MoonSolveStack> preparedSolve; // FITS is prepared while its float samples are available.
        QString fileName;
        QDateTime captureUtc;
    };
    std::optional<LunarAtlasImage> lunarAtlasImage_;
    bool lunarAtlasOpeningImage_{false};
    LunarAtlasTracker lunarAtlasTracker_;
    std::optional<LunarView> lunarAtlasView_;
    std::vector<ProjectedLunarFeature> lunarAtlasFeatures_;
    double lunarAtlasDriftDx_{0.0};
    double lunarAtlasDriftDy_{0.0};
    double lunarAtlasRenderedDriftDx_{0.0};
    double lunarAtlasRenderedDriftDy_{0.0};
    bool lunarAtlasOverlayHidden_{false};
    int lunarAtlasHoveredIndex_{-1};
    int lunarAtlasSelectedIndex_{-1};
    bool lunarAtlasStacking_{false};
    std::atomic<uint64_t> lunarAtlasSolveGen_{0};
    std::mutex lunarAtlasWorkerMutex_;
    std::condition_variable lunarAtlasWorkerCv_;
    std::function<void()> lunarAtlasPendingJob_;
    bool lunarAtlasMapLoadRequested_{false};
    bool lunarAtlasMapLoadInFlight_{false};
    bool lunarAtlasWorkerStop_{false};
    std::jthread lunarAtlasWorker_;
    void runLunarAtlasWorker();
    std::optional<QPoint> lunarAtlasLastCursorFramePos_;
    FramePtr lunarAtlasPendingRef_;
    std::chrono::steady_clock::time_point lunarAtlasLastSample_{};
    std::chrono::steady_clock::time_point lunarAtlasLastAutoSolve_{};
    int lunarAtlasRecordingMovingSamples_{0};
    bool lunarAtlasRecordingInvalidated_{false};
    Workspace workspace_{Workspace::Flashes};
    Watch lastLunarWatch_{Watch::MoonShadows};
    Watch lastSkyWatch_{Watch::Sky};
    bool switchingWorkspace_{false};
    std::array<int, kWorkspaceModeCount> histogramHeights_{};
    int histogramApplyDepth_{0};
    bool initialHistogramApplied_{false};
    QToolBar* commandToolBar_{nullptr};
    QWidget* recordingFileGroup_{nullptr};
    QWidget* playbackBar_{nullptr};
    QWidget* fpsGroup_{nullptr};
    QWidget* recordingPlaybackGroup_{nullptr};
    QAction* focusViewAction_{nullptr};
    QAction* resetLayoutAction_{nullptr};
    QActionGroup* themeActions_{nullptr};
    QAction* themeSystemAction_{nullptr};
    QAction* themeDarkAction_{nullptr};
    QAction* themeNightRedAction_{nullptr};
    bool focusView_{false};
    std::vector<QDockWidget*> focusSavedDocks_;

    // Feature-47: the status page's server, its dialog, and what the page
    // counts from the start of the observer's session (Monitoring or a
    // time-lapse), through the exposure follower's restarts of the stream.
    StatusServer* remoteServer_{nullptr};
    RemoteStatusDialog* remoteDialog_{nullptr};
    // Feature-93: modeless collaborative lunar flash watching window.
    CollabDialog* collabDialog_{nullptr};

    // Flashes mode "before solve" ("Determine Lunar Coordinates") state.
    LunarFloatStacker flashesSolveStacker_{120};
    bool flashesSolveCollecting_{false};
    bool flashesSolveRunning_{false};
    std::atomic<uint64_t> flashesSolveGen_{0};
    uint64_t flashesSolveStabGen_{0};
    LunarAtlasClient* flashesLunarClient_{nullptr};
    struct PendingFlashesSkySolve
    {
        uint64_t gen{0};
        double baseDx{0.0};
        double baseDy{0.0};
        std::chrono::system_clock::time_point refUtc{};
    };
    std::optional<PendingFlashesSkySolve> flashesPendingSkySolve_;
    QString flashesSolveStatusText_;
    std::optional<LockedLunarSolve> flashesLockedSolve_;
    bool flashesOverlayActive_{false};
    double flashesOverlayDriftDx_{0.0};
    double flashesOverlayDriftDy_{0.0};
    bool flashesSolveWasLost_{false};
    // The coordinates were lost, because a cloud broke the stabilization or the camera was
    // opened again. Wanted: they are looked for as soon as the stabilization holds the Moon.
    // Trying: the solver has the picture. There is one try; after it nothing happens by itself.
    enum class SolveAgain { No, Wanted, Trying };
    SolveAgain flashesSolveAgain_{SolveAgain::No};
    double flashesLastCumDx_{0.0};
    double flashesLastCumDy_{0.0};
    CollabImageTrack flashesTrack_;
    QString flashesLastSolveNote_;

    // Immediate collaborative flash episode accumulator (Option A: send full
    // solved report as soon as the brief flash episode ends, before quiet tail).
    struct PendingCollabFlashEpisode
    {
        bool active{false};
        FlashMoment moment;
        std::chrono::system_clock::time_point onsetUtc{};
        bool onsetUtcKnown{false};
        QString captureUtc; // As reported. In playback this is the PC's time at the onset.
        qint64 onsetSteadyMs{0};
        int peakX{0};
        int peakY{0};
        double peakSigma{0.0};
        double cumDx{0.0};
        double cumDy{0.0};
        std::set<uint32_t> tracks;
        std::set<uint64_t> frames; // On which the flash was seen.
        double exposureMs{33.0};
    };
    PendingCollabFlashEpisode flashesEpisode_;
    // Needs locked lunar coordinates.
    void reportFlashAtOnce(const PendingCollabFlashEpisode& flash, int frameCount);
    QTimer* flashesEpisodeTimer_{nullptr};
    struct RemoteCounts
    {
        int candidates{0};
        int saved{0};
        int notSaved{0};
        QMap<QString, int> groups;
        std::optional<RemoteStatus::Clip> lastClip;
        QString lastClipFolder;
        // The frame size the clip's overview was made from.
        QSize lastClipFrame;
    };
    RemoteCounts remoteCounts_;
    // The status bar's last message, and when (UTC).
    QString lastMessage_;
    QDateTime lastMessageTime_;
    // Made when the page asks: the last clip's crops, and the live view at
    // most every 5 s.
    QString remoteClipImageFolder_;
    QByteArray remoteClipImage_;
    QByteArray remotePreview_;
    std::chrono::steady_clock::time_point remotePreviewTime_{};
};
