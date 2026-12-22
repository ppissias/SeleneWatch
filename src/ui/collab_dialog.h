#pragma once

// Modeless collaborative lunar flash watching window (Feature-93) opened from
// Moon Flashes monitoring and Session -> Watch lunar flashes together.
// Combines preparation and live real-time visualization: Server (Host) screen,
// Client (Observer) screen, Live Events inspector, local Test Nodes Lab, and a
// live static NASA lunar map showing confirmed multi-site hits, recovery
// checks, and protocol activity.

#include "collab/collab_client.h"
#include "collab/collab_process.h"
#include "collab/collab_session_log.h"
#include "collab/collab_types.h"
#include "core/observing_site.h"
#include "display/local_lunar_solver.h"
#include "recording/collab_hold_store.h"
#include "recording/collab_recovery_checker.h"
#include "ui/widgets/theme.h"

#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtWidgets/QDialog>

#include <functional>
#include <memory>
#include <optional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class QTextBrowser;
class QToolButton;
class CollabMoonMapWidget;

// Callbacks bridging CollabDialog (UI) to Session's disk-hold store and
// 4-guard recovery worker without coupling collab/ to session/.
struct CollabRecoveryBridge
{
    std::function<void(bool enabled, uint64_t cacheBudgetBytes)> configure;
    std::function<bool(const QString& ownerKey,
        std::chrono::system_clock::time_point captureUtc,
        std::chrono::system_clock::time_point expiresAt,
        double halfWinSec)> requestNoticeHold;
    std::function<void(const QString& ownerKey)> cancelNoticeHold;
    std::function<void(CollabRecoveryRequest req)> requestRecoveryCheck;
    std::function<void(EventClip clip, std::optional<LockedLunarSolve> lockedSolve)> promoteClip;
    std::function<CollabHoldStoreStatus()> holdStatus;
};

// Live collaborative flash-watching workspace housing the Server (Host),
// Client (Observer), Live Events, and Test Nodes Lab screens alongside the
// interactive NASA lunar map and real-time protocol feed.
class CollabDialog : public QDialog
{
    Q_OBJECT
public:
    explicit CollabDialog(std::shared_ptr<LocalLunarSolver> sharedSolver = {},
        const ObservingSite& site = {}, QWidget* parent = nullptr,
        const QString& outputRoot = {});
    ~CollabDialog() override;

    // Updates root folder for collaborative session logs & reports (zero videos copied).
    void setOutputRoot(const QString& root);
    // Supplies strictly local observing context (watch folder, camera, clock check, source).
    void setLocalContextProvider(std::function<CollabLocalContext()> provider);
    // Supplies live locked lunar FOV projection for remote-event manual-inspection hints.
    void setFovProjector(std::function<std::optional<QPointF>(double lonDeg, double latDeg, int& frameW, int& frameH)> projector);
    // Connects Session's collab_cache/ disk-hold store and 4-guard recovery checker.
    void setRecoveryBridge(CollabRecoveryBridge bridge);
    // Updates whether Recover-mode notice holds & recovery checks may run (Monitoring Flashes + locked solve).
    void setRecoveryReadiness(bool monitoringFlashes, bool lunarCoordsLocked);
    // Receives completed background recovery check outcomes from Session.
    void onRecoveryCheckFinished(const CollabRecoveryOutcome& outcome);

    // Updates default station nickname / coarse site group when Site settings change.
    void syncObservingSite(const ObservingSite& site);
    // Refreshes banner, pills, tables, and the lunar map for the active UI theme.
    void refreshTheme(UiTheme theme = currentUiTheme());

    // Optional hooks from MainWindow Moon Flashes monitoring (non-blocking, off frame path).
    void notifyLocalFlashCandidate(const QString& captureUtcIso, double exposureMs);
    void notifyImmediateFlashReport(const QString& captureUtcIso, double exposureMs,
        double durationMs, int frameCount, double latDeg, double lonDeg,
        double positionErrorKm, double peakSigma);
    void notifyLocalFlashClip(const QString& captureUtcIso, double exposureMs,
        double durationMs, int frameCount, std::optional<double> latDeg,
        std::optional<double> lonDeg, double positionErrorKm, double peakSigma,
        const QString& clipFolder = {});
    // Binds a freshly saved clip folder to an earlier immediate (Option A) flash report.
    void notifyLocalClipSaved(const QString& clipFolder, const QString& captureUtcIso);
    // Updates the Client tab indicator showing whether Flashes has a locked "before solve".
    void setLunarCoordsLockStatus(bool locked, const QString& summary);

    // Manual or automated report generation (returns path to HTML report, or empty on failure).
    QString generateHostReportNow(bool openBrowser = false);
    QString generateClientReportNow(bool openBrowser = false);
    [[nodiscard]] QString hostSessionDir() const { return hostLogger_.sessionDir(); }
    [[nodiscard]] QString clientSessionDir() const { return clientLogger_.sessionDir(); }

    // Stops any locally launched test nodes, tunnel, and local server cleanly.
    void shutdownAll();

    // Concise status label for the DetectionPanel "Watch together" badge.
    [[nodiscard]] QString statusBadgeText() const;
    [[nodiscard]] bool isActiveSession() const;

    // Accessors for automated verification tests.
    [[nodiscard]] CollabClient* hostClient() const { return hostClient_; }
    [[nodiscard]] CollabClient* observerClient() const { return observerClient_; }
    [[nodiscard]] CollabServerProcess* serverProcess() const { return serverProc_; }
    [[nodiscard]] CollabTestFleet* testFleet() const { return testFleet_; }
    [[nodiscard]] CollabMoonMapWidget* moonMap() const { return moonMap_; }

signals:
    void statusBadgeChanged(const QString& text, bool active);
    void watchCollabSummaryUpdated(const QString& watchFolder);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void buildUi();
    QWidget* buildHeaderBanner();
    QWidget* buildEventsTab();
    QWidget* buildServerTab();
    QWidget* buildClientTab();
    QWidget* buildTestLabTab();
    void wireSignals();

    [[nodiscard]] CollabClient* activeViewClient() const;
    void refreshAllViews();
    void refreshHeaderStats();
    void refreshEventsTable();
    void refreshEventDetail();
    void refreshActivityTable();
    void refreshHostTables();
    void refreshClientRoster();
    void refreshTestNodesTable();
    void refreshServerControls();
    void refreshClientControls();
    void appendBannerNote(const QString& text, bool isError = false);

    // Host actions.
    void onStartHostingClicked();
    void onStopServerClicked();
    void onCloseGroupClicked();
    void onGenerateInviteClicked();
    void onQuickTunnelClicked();

    // Client actions.
    void onJoinGroupClicked();
    void onDisconnectClientClicked();
    void onSendManualReportClicked();

    // Test Nodes Lab actions.
    void onLaunchDemoFleetClicked();
    void onAddCustomTestNodeClicked();
    void spawnDemoFleetOnActiveHost();
    void spawnAutoApprovedTestNode(const CollabTestNodeConfig& cfg);
    void onInjectBrightFlash();
    void onInjectFaintFlash();
    void onInjectDualFlashes();
    void onInjectCoLocatedGlint();

    // Session logging & report helpers.
    [[nodiscard]] QString effectiveOutputRoot() const;
    [[nodiscard]] QString makeSessionFolder(const QString& category, const QString& suffix = {}) const;
    [[nodiscard]] QByteArray captureMapPngBase64() const;
    void ensureClientLoggerStarted();
    void refreshClientLocalContext();
    void openLocalPath(const QString& path);
    void writeHostReportWithExport(bool openBrowser, bool fetchExport);
    void finalizeHostSession(bool fetchExport = false);
    void finalizeClientSession();
    void syncRecoveryReadiness();
    [[nodiscard]] bool isRecoveryReady() const;
    [[nodiscard]] uint64_t recoveryCacheBudgetBytes() const;
    [[nodiscard]] double recoveryHalfWinSec() const;

    std::shared_ptr<LocalLunarSolver> solver_;
    UiTheme theme_{UiTheme::Dark};
    QString outputRoot_;
    CollabServerProcess* serverProc_{nullptr};
    CollabTestFleet* testFleet_{nullptr};
    CollabClient* hostClient_{nullptr};
    CollabClient* observerClient_{nullptr};
    CollabSessionLogger hostLogger_{CollabSessionLogger::Mode::Host};
    CollabSessionLogger clientLogger_{CollabSessionLogger::Mode::Client};
    std::function<CollabLocalContext()> localContextProvider_;
    std::function<std::optional<QPointF>(double lonDeg, double latDeg, int& frameW, int& frameH)> fovProjector_;
    CollabRecoveryBridge recoveryBridge_;
    bool monitoringFlashes_{false};
    bool lunarCoordsLocked_{false};
    QSet<QString> checkedOrScheduledEvents_;
    bool hostHasSimulatedNodes_{false};
    bool clientHasSimulatedNodes_{false};
    QJsonObject lastHostExport_;
    bool hostReportWrittenForSession_{false};
    bool clientReportWrittenForSession_{false};

    QString pendingHostGroupName_;
    int pendingHostDurationHrs_{6};
    bool launchDemoAfterHostReady_{false};
    QSet<QString> autoApproveNicknames_;
    QString selectedEventId_;
    int localObsSeq_{1};
    QString activeNoticeObsId_;

    // Header banner & live KPI pills.
    QWidget* headerBanner_{nullptr};
    QLabel* bannerTitle_{nullptr};
    QLabel* bannerSubtitle_{nullptr};
    QLabel* statePill_{nullptr};
    QLabel* pillStations_{nullptr};
    QLabel* pillConfirmed_{nullptr};
    QLabel* pillPending_{nullptr};
    QLabel* pillNotices_{nullptr};
    QComboBox* viewSourceCombo_{nullptr};
    QLabel* feedbackLabel_{nullptr};

    // Left visualization pane.
    CollabMoonMapWidget* moonMap_{nullptr};
    QToolButton* mapPhaseBtn_{nullptr};
    QCheckBox* mapGridCheck_{nullptr};
    QCheckBox* mapLandmarksCheck_{nullptr};
    QCheckBox* mapErrorCheck_{nullptr};
    QLabel* mapLegendLabel_{nullptr};
    QTableWidget* activityTable_{nullptr};

    // Right tabbed workspace.
    QTabWidget* tabs_{nullptr};

    // Tab 1: Live Events.
    QTableWidget* eventsTable_{nullptr};
    QTextBrowser* eventDetail_{nullptr};

    // Tab 2: Server (Host).
    QLineEdit* hostGroupNameEdit_{nullptr};
    QLineEdit* hostListenEdit_{nullptr};
    QSpinBox* hostDurationSpin_{nullptr};
    QComboBox* hostDbCombo_{nullptr};
    QPushButton* hostStartBtn_{nullptr};
    QPushButton* hostStopBtn_{nullptr};
    QPushButton* hostCloseGroupBtn_{nullptr};
    QPushButton* hostReportBtn_{nullptr};
    QPushButton* hostFolderBtn_{nullptr};
    QLineEdit* hostUrlEdit_{nullptr};
    QPushButton* hostCopyUrlBtn_{nullptr};
    QLabel* tunnelStatusLabel_{nullptr};
    QPushButton* tunnelToggleBtn_{nullptr};
    QLineEdit* inviteLabelEdit_{nullptr};
    QSpinBox* inviteTtlSpin_{nullptr};
    QPushButton* generateInviteBtn_{nullptr};
    QLineEdit* inviteCodeEdit_{nullptr};
    QPushButton* copyInviteBtn_{nullptr};
    QPushButton* useInviteInClientBtn_{nullptr};
    QTableWidget* pendingJoinsTable_{nullptr};
    QTableWidget* hostRosterTable_{nullptr};

    // Tab 3: Client (Observer).
    QLineEdit* clientUrlEdit_{nullptr};
    QLineEdit* clientInviteEdit_{nullptr};
    QLineEdit* clientNicknameEdit_{nullptr};
    QLineEdit* clientSiteEdit_{nullptr};
    QComboBox* clientRoleCombo_{nullptr};
    QSpinBox* clientApertureSpin_{nullptr};
    QDoubleSpinBox* clientRecoveryHalfWinSpin_{nullptr};
    QDoubleSpinBox* clientCacheLimitSpin_{nullptr};
    QCheckBox* clientShareLiveCheck_{nullptr};
    QPushButton* clientJoinBtn_{nullptr};
    QPushButton* clientDisconnectBtn_{nullptr};
    QPushButton* clientReportBtn_{nullptr};
    QPushButton* clientFolderBtn_{nullptr};
    QLabel* verifyCodeBanner_{nullptr};
    QLabel* clientCoordsStatusLabel_{nullptr};
    QLabel* clientRecoveryStatusLabel_{nullptr};
    QLabel* clientStatsLabel_{nullptr};
    QTableWidget* clientRosterTable_{nullptr};
    QDoubleSpinBox* manualLatSpin_{nullptr};
    QDoubleSpinBox* manualLonSpin_{nullptr};
    QDoubleSpinBox* manualSigmaSpin_{nullptr};
    QPushButton* manualSendBtn_{nullptr};

    // Tab 4: Test Nodes Lab.
    QPushButton* launchDemoFleetBtn_{nullptr};
    QPushButton* stopAllNodesBtn_{nullptr};
    QCheckBox* fleetRandomCheck_{nullptr};
    QLineEdit* testNodeNameEdit_{nullptr};
    QLineEdit* testNodeSiteEdit_{nullptr};
    QComboBox* testNodeRoleCombo_{nullptr};
    QSpinBox* testNodeApertureSpin_{nullptr};
    QDoubleSpinBox* testNodeRandomSpin_{nullptr};
    QPushButton* addTestNodeBtn_{nullptr};
    QPushButton* triggerBrightBtn_{nullptr};
    QPushButton* triggerFaintBtn_{nullptr};
    QPushButton* triggerDualBtn_{nullptr};
    QPushButton* triggerCoLocBtn_{nullptr};
    QToolButton* clickInjectMapBtn_{nullptr};
    QTableWidget* testNodesTable_{nullptr};
};
