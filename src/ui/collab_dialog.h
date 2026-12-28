#pragma once

// Modeless collaborative lunar flash watching window (Feature-93) opened from
// Moon Flashes monitoring and Session -> Watch lunar flashes together.
// Combines preparation and live real-time visualization: Server (Host) screen,
// Client (Observer) screen, Live Events inspector, local Test Nodes Lab, and a
// live static NASA lunar map showing confirmed multi-site hits, recovery
// checks, and protocol activity.

#include "capture/event_clip.h"
#include "collab/collab_client.h"
#include "collab/collab_field.h"
#include "collab/collab_process.h"
#include "collab/collab_session_log.h"
#include "collab/collab_station_activity.h"
#include "collab/collab_types.h"
#include "core/observing_site.h"
#include "display/local_lunar_solver.h"
#include "recording/collab_hold_store.h"
#include "recording/collab_recovery_checker.h"
#include "ui/widgets/theme.h"

#include <QtCore/QHash>
#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtWidgets/QDialog>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>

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
class QTimer;
class QToolButton;
class CollabMoonMapWidget;
class CollabStationPanel;

// Callbacks bridging CollabDialog (UI) to Session's disk-hold store and
// 4-guard recovery worker without coupling collab/ to session/.
struct CollabRecoveryBridge
{
    std::function<void(bool enabled, uint64_t cacheBudgetBytes)> configure;
    std::function<bool(const QString& ownerKey,
        std::chrono::system_clock::time_point captureUtc,
        std::chrono::system_clock::time_point expiresAt,
        double spanSec)> requestNoticeHold;
    std::function<void(const QString& ownerKey)> cancelNoticeHold;
    // For a clip that could not be saved. Returns the folder of the temporary copy.
    std::function<QString(const QString& ownerKey)> keepUntilWatchEnds;
    // False when no outcome will follow.
    std::function<bool(CollabRecoveryRequest req)> requestRecoveryCheck;
    // False when the monitoring run has ended, so that the clip has no watch to go to.
    std::function<bool(EventClip clip, std::optional<LockedLunarSolve> lockedSolve)> promoteClip;
    std::function<CollabHoldStoreStatus()> holdStatus;
    // For the end of a group watch (Feature-95): sends a flash still being
    // measured, the number of the last clip begun, and what is unfinished of
    // the clips up to a number (empty when all are saved and solved).
    std::function<void()> sendPendingFlash;
    std::function<uint64_t()> clipsBegun;
    std::function<QString(uint64_t lastClip)> pendingClip;
    // How long after a flash the faint search may still find it; zero when it does not run.
    std::function<std::chrono::milliseconds()> faintSearchDelay;
};

// Live collaborative flash-watching workspace housing the Server (Host),
// Client (Observer), Live Events, My Station, and Test Nodes Lab screens
// alongside the interactive NASA lunar map.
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
    // Supplies where an event falls in this station's image, for Live Events and the report.
    void setFieldProvider(CollabSessionLogger::FieldOf provider);
    // Connects Session's collab_cache/ disk-hold store and 4-guard recovery checker.
    void setRecoveryBridge(CollabRecoveryBridge bridge);
    // Updates whether Recover-mode notice holds & recovery checks may run: Monitoring
    // Flashes with a locked solve, and a camera without a raw colour grid.
    void setRecoveryReadiness(bool monitoringFlashes, bool lunarCoordsLocked, bool rawColour = false);
    // Receives completed background recovery check outcomes from Session.
    void onRecoveryCheckFinished(const CollabRecoveryOutcome& outcome);

    // Updates default station nickname / coarse site group when Site settings change.
    void syncObservingSite(const ObservingSite& site);
    // Refreshes banner, pills, tables, and the lunar map for the active UI theme.
    void refreshTheme(UiTheme theme = currentUiTheme());

    // Monitoring is about to stop. True while a partner's flash still has to be
    // checked, or was announced and its position has not come yet;
    // checksFinished follows, at most a minute later. No new ones are taken.
    [[nodiscard]] bool finishChecks();
    void finishChecksNow();

    // This station's own flashes, from MainWindow (non-blocking, off frame path).
    // Each moment of a clip has one notice and one report. Without locked
    // coordinates the notice comes first, and the report when the clip is
    // solved. A notice is cancelled when no report can follow.
    void notifyLocalFlashCandidate(const QString& captureUtcIso, double exposureMs, FlashMoment moment);
    void notifyImmediateFlashReport(const QString& captureUtcIso, double exposureMs,
        double durationMs, int frameCount, double latDeg, double lonDeg,
        double positionErrorKm, double peakSigma, FlashMoment moment);
    // A flash of a clip that is saved and solved. A clip begun before the end
    // of the group watch still belongs to it; a later one does not. delayMs is
    // the time from the first flash of its moment, which the notice gave.
    void notifyLocalFlashClip(const QString& captureUtcIso, double exposureMs,
        double durationMs, int frameCount, double latDeg, double lonDeg,
        double positionErrorKm, double peakSigma, FlashMoment moment, qint64 delayMs = 0);
    // The flash of this moment was reported at once, so it is not reported again.
    [[nodiscard]] bool reportedAtOnce(FlashMoment moment) const { return reportedMoments_.contains(moment); }
    // Every report of this clip was made. Its other notices are cancelled.
    void notifyLocalClipSolved(uint64_t clipNumber);
    // Links a finished clip to its report, or to the event its recovery check
    // was for. The folder is empty when the clip was not saved.
    void notifyLocalClipFinished(const QString& clipFolder, const QString& captureUtcIso,
        uint64_t clipNumber, const QString& recoveryEventId = {});
    // Updates the Client tab indicator showing whether Flashes has a locked "before solve".
    void setLunarCoordsLockStatus(bool locked, const QString& summary);
    // In a group watch, in the role that looks for the flashes of the others.
    [[nodiscard]] bool checksPartners() const;

    // Ends this station's watch and the hosted group, and stops the server. The
    // reports are written when the work already begun has finished, at most a
    // minute later. True when that takes time; watchesEnded follows.
    [[nodiscard]] bool endWatches();
    // Writes the reports now, without what has not finished.
    void finishWatchesNow();
    // Tries once more to save a report that could not be saved, and asks when
    // it fails again. False when the observer wants to keep it for another try.
    [[nodiscard]] bool settleUnsavedReports();
    // The saved report of the watch that ended last; empty during a watch.
    [[nodiscard]] QString hostReportPath() const { return hostLogger_.lastReportPath(); }
    [[nodiscard]] QString clientReportPath() const { return clientLogger_.lastReportPath(); }
    [[nodiscard]] QString hostSessionDir() const { return hostLogger_.sessionDir(); }
    [[nodiscard]] QString clientSessionDir() const { return clientLogger_.sessionDir(); }

    // Stops everything at once, without waiting for unfinished work or partners.
    void shutdownAll();

    // Concise status label for the DetectionPanel "Watch together" badge.
    [[nodiscard]] QString statusBadgeText() const;
    [[nodiscard]] bool isActiveSession() const;
    // This station is in a group watch that has not begun to end, so a new
    // detection belongs to it.
    [[nodiscard]] bool acceptsNewDetections() const { return clientWatch_.phase == WatchPhase::Running; }
    // How long the end of a watch waits for unfinished work; tests shorten it.
    void setFinishLimit(std::chrono::milliseconds limit) { finishLimit_ = limit; }

    // Accessors for automated verification tests.
    [[nodiscard]] CollabClient* hostClient() const { return hostClient_; }
    [[nodiscard]] CollabClient* observerClient() const { return observerClient_; }
    [[nodiscard]] CollabServerProcess* serverProcess() const { return serverProc_; }
    [[nodiscard]] CollabTestFleet* testFleet() const { return testFleet_; }
    [[nodiscard]] CollabMoonMapWidget* moonMap() const { return moonMap_; }
    [[nodiscard]] const CollabStationActivity& stationActivity() const { return activity_; }

signals:
    void statusBadgeChanged(const QString& text, bool active);
    void watchCollabSummaryUpdated(const QString& watchFolder);
    // A group watch has ended and its report is saved.
    void watchReportReady(const QString& path, bool hostReport);
    // What the end of a watch is waiting for, about once a second.
    void finishingChanged(const QString& text);
    // After finishChecks: monitoring can stop.
    void checksFinished();
    // After endWatches: everything is finished and the server has stopped.
    void watchesEnded();

protected:
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    // A group watch from its start until its final report is written. This
    // station and the host each have one (collab_dialog_watch_end.cpp).
    enum class WatchPhase
    {
        None,      // No watch yet.
        Running,
        Finishing, // Over; waiting for work that had already begun.
        Ended,     // The report is saved, or unsaved holds what it is made from.
    };
    struct GroupWatch
    {
        WatchPhase phase{WatchPhase::None};
        qint64 finishByMs{0};
        qint64 endedMs{0};
        std::optional<CollabWatchRecord> unsaved;
    };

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
    // My Station: the tasks, the history and the highlights, and the line under the map.
    void refreshStation();
    [[nodiscard]] QString stationStatusText() const;
    // Empties the tab when this is another group than the one it shows.
    void startHistory(const QString& groupId);
    // The tab shows the group this station observes in, or else the hosted one.
    [[nodiscard]] bool historyFollows(const CollabClient* client) const;
    void refreshHostTables();
    void setRosterRow(QTableWidget* table, int row, const CollabRosterMember& member);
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
    void refreshHostAddresses();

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
    [[nodiscard]] QByteArray captureMapPngBase64(const CollabSnapshot& snapshot);
    void refreshClientLocalContext();
    void openLocalPath(const QString& path);
    void syncClientEvents();
    void syncRecoveryReadiness();

    // Checks of partners' flashes, and this station's own notices and reports
    // (collab_dialog_checks.cpp).
    struct PartnerCheck
    {
        CollabRecoveryRequest request;
        qint64 captureMs{0};
        qint64 framesReadyMs{0};
        qint64 waitForOwnUntilMs{0};
        bool searching{false};
    };
    struct OwnNotice
    {
        QString observationId;
        QString captureUtc;
        qint64 captureMs{0};
    };
    void onPartnerNotice(const CollabNotice& notice);
    void onPartnerNoticeCancelled(const QString& stationId, const QString& observationId);
    void onPartnerReport(const QString& eventId, const CollabReport& report);
    void continueChecks();
    void keepFrames(const CollabRecoveryRequest& request, qint64 untilMs);
    void releaseFrames(const QString& owner);
    void tellClipNotSaved(const QString& eventId, const QString& owner);
    void dropCheck(const QString& eventId, const QString& reason);
    void dropChecks(const QString& reason);
    // This station has reported or checked the event, or one linked to it.
    [[nodiscard]] bool answeredByThisStation(const QString& eventId) const;
    [[nodiscard]] bool ownReportOnItsWay(qint64 captureMs) const;
    [[nodiscard]] bool sharesOwnFlashes() const;
    // A flash belongs to the watch in which it was seen, also when the faint
    // search finds it a moment after the end. Its clip then belongs to it too.
    [[nodiscard]] bool acceptsFlash(qint64 captureMs, FlashMoment moment);
    void tellNotSent(const QString& kind, const QString& id, const QString& reason);
    void tellKept(const QString& kind, const QString& id);
    [[nodiscard]] QString newObservationId(const QString& prefix);
    void sendOwnReport(const CollabReport& report, const QString& mode, uint64_t clipNumber);
    void cancelOwnNotices(uint64_t clipNumber, const QString& reason);

    // The end of a group watch (collab_dialog_watch_end.cpp).
    void startClientWatch();
    [[nodiscard]] QString startHostLog(const QString& category, const QString& listenAddr, bool useFile);
    void endClientWatch(bool disconnectAfter);
    void endHostWatch(bool stopServerAfter);
    void continueEnding();
    [[nodiscard]] QStringList clientPendingWork() const;
    void finishClientWatch(const QStringList& unfinished);
    void closeHostGroup();
    void finishHostWatch(const QStringList& unfinished);
    void stopServerWhenTold();
    void stopServerNow();
    void saveClientReport(CollabWatchRecord record);
    void saveHostReport(CollabWatchRecord record);
    [[nodiscard]] bool settleUnsavedReport(GroupWatch& watch);
    [[nodiscard]] QString finishingText() const;
    void refreshReportButton(QPushButton* button, const GroupWatch& watch, const QString& path);
    [[nodiscard]] bool acceptsClip(uint64_t clipNumber) const;
    [[nodiscard]] bool observing() const; // In a group watch, until its report is written.
    [[nodiscard]] bool observesInHostedGroup() const;
    [[nodiscard]] bool isRecoveryReady() const;
    // Why partners' flashes cannot be checked now. Empty when they can.
    [[nodiscard]] QString whyNoChecks() const;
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
    CollabSessionLogger::FieldOf fieldProvider_;
    CollabRecoveryBridge recoveryBridge_;
    CollabStationActivity activity_;
    QString historyGroupId_;
    QTimer* stationTimer_{nullptr};
    bool monitoringFlashes_{false};
    bool lunarCoordsLocked_{false};
    bool rawColour_{false};
    bool hostHasSimulatedNodes_{false};
    bool clientHasSimulatedNodes_{false};

    GroupWatch clientWatch_;
    GroupWatch hostWatch_;
    std::chrono::milliseconds finishLimit_{std::chrono::seconds{60}};
    QTimer* endingTimer_{nullptr};
    bool exiting_{false};
    // This station's watch.
    QString clientGroupId_;
    uint64_t clipsBeforeWatch_{0};
    uint64_t lastWatchClip_{0};
    qint64 faintSearchUntilMs_{0}; // Until then it may find a flash from before the end.
    QMap<QString, PartnerCheck> checks_;    // By event ID, until the result is sent or dropped.
    QSet<QString> checkedEvents_;           // Every event that had a check in this watch.
    QHash<QString, qint64> partnerNotices_; // Frames kept for a flash without a position yet, until this time.
    QHash<QString, QString> pendingRecoveredClips_; // By event ID: the owner of the frames, while the clip is being saved.
    uint64_t lastCheckId_{0};
    QTimer* checkTimer_{nullptr};
    bool finishingChecks_{false};
    qint64 finishChecksByMs_{0};
    std::map<FlashMoment, OwnNotice> ownNotices_; // Until the clip is solved.
    std::set<FlashMoment> reportedMoments_;       // With a flash that was reported at once.
    QHash<QString, qint64> unansweredReports_; // By observation ID: the time of the flash.
    QSet<QString> ownEvents_;                  // Events that the server gave to our reports.
    bool disconnectAfterClient_{false};
    int quietChecks_{0};
    bool clientSnapshotAsked_{false};
    bool clientSnapshotReady_{false};
    // The hosted group.
    bool stopServerAfterHost_{false};
    bool hostCloseAsked_{false};
    qint64 groupClosedMs_{0};
    int hostEndId_{0};
    QJsonObject hostExport_;

    QString pendingHostGroupName_;
    int pendingHostDurationHrs_{6};
    bool launchDemoAfterHostReady_{false};
    QSet<QString> autoApproveNicknames_;
    QString selectedEventId_;
    int localObsSeq_{1};

    // Header banner & live KPI pills.
    QWidget* headerBanner_{nullptr};
    QLabel* bannerTitle_{nullptr};
    QLabel* bannerSubtitle_{nullptr};
    QLabel* statePill_{nullptr};
    QLabel* pillStations_{nullptr};
    QLabel* pillConfirmed_{nullptr};
    QLabel* pillFaint_{nullptr};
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
    QLabel* presentTaskLabel_{nullptr};

    // Right tabbed workspace.
    QTabWidget* tabs_{nullptr};
    CollabStationPanel* stationPanel_{nullptr};
    QWidget* clientTab_{nullptr};

    // Tab 1: Live Events.
    QTableWidget* eventsTable_{nullptr};
    QTextBrowser* eventDetail_{nullptr};

    // Tab 2: Server (Host).
    QLineEdit* hostGroupNameEdit_{nullptr};
    QComboBox* hostAddressCombo_{nullptr};
    QSpinBox* hostPortSpin_{nullptr};
    QSpinBox* hostDurationSpin_{nullptr};
    QComboBox* hostDbCombo_{nullptr};
    QPushButton* hostStartBtn_{nullptr};
    QPushButton* hostStopBtn_{nullptr};
    QPushButton* hostCloseGroupBtn_{nullptr};
    QPushButton* hostReportBtn_{nullptr};
    QPushButton* hostFolderBtn_{nullptr};
    QLineEdit* hostUrlEdit_{nullptr};
    QPushButton* hostCopyUrlBtn_{nullptr};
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
