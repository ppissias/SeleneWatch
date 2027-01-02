#pragma once

#include "autotune/auto_tune_watch.h"
#include "session/blip_injector.h"
#include "session/clock_check.h"
#include "session/faint_flash_watch.h"
#include "session/faint_meteor_watch.h"
#include "session/processing_monitor.h"
#include "session/frame_stabilizer.h"
#include "session/star_drift_tracker.h"
#include "capture/event_capture.h"
#include "guiding/guider.h"
#include "core/observing_site.h"
#include "core/point_width.h"
#include "recording/collab_hold_store.h"
#include "recording/collab_recovery_checker.h"
#include "recording/event_writer.h"
#include "recording/recording_writer.h"
#include "core/frame.h"
#include "sources/frame_source.h"
#include "session/latest_frame_slot.h"
#include "core/stream_info.h"
#include "timelapse/sky_timelapse.h"
#include "timelapse/timelapse_session.h"

#include <QtCore/QObject>
#include <QtCore/QString>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

// The frame path from a source to the capture, the writer, the preview, and
// the feature lock.
//
// Owns the selected source, the capture, the writer, and the guider. On the
// source thread it adds a requested test blip, publishes each frame, offers
// it to the preview slot and the guider, and runs the capture. When the source says the next
// frame does not follow the previous one, it restarts the capture as Start
// would. When a recording ends, it hands off the clip still being collected.
//
// The window owns the Session, gives it a source, starts and stops it, and
// reads its counters. It hears about events through Notifications. A test
// can run a Session with no window.
//
// start, stop, and setSource are called on the context object's thread.
class Session final : private FrameSourceListener
{
public:
    // Preview analyses the stream with capture off. Monitoring also collects evidence clips.
    // TimeLapse stacks bursts at fixed intervals and can watch for transits in the gaps.
    enum class Mode { Stopped, Preview, Monitoring, TimeLapse };
    // Each one runs on the context object's thread, queued. Any may be empty.
    struct Notifications
    {
        // A frame and its detection snapshot wait in the preview slot.
        // Take them together with takePreview().
        std::function<void()> previewReady;
        std::function<void()> candidateStarted;
        // Feature-62: every candidate fired on a frame (both Preview and
        // Monitoring), delivered in frame order before ended().
        // While Monitoring, the moment says which clip a real flash is in.
        std::function<void(std::vector<DetectionSummary>, FlashMoment moment)> candidatesDetected;
        // The tracks of the patches on a frame while Monitoring, for the first
        // half second after a candidate: how long a flash lasts.
        std::function<void(std::vector<uint32_t> tracks, uint64_t frameIndex)> patchesFollowed;
        // Feature-126: the faint search found a flash that the live detection
        // did not catch. ago is the time from the flash to the newest frame.
        std::function<void(const ClipTrigger&, FlashMoment, std::chrono::milliseconds ago)> faintFlashFound;
        // Something about the running watch that the observer should know now.
        std::function<void(const QString&)> watchWarning;
        std::function<void()> modeChanged;
        std::function<void()> cameraSettingsChanged;
        std::function<void(bool)> manualSaveHandled;
        std::function<void(const ClipWriteResult&)> clipWritten;
        // Posted on context_ when a queued post-clip offline lunar solve finishes.
        std::function<void(const FlashSolveOutcome&)> flashSolveFinished;
        // Posted on context_ when a collaborative recovery check finishes.
        std::function<void(const CollabRecoveryOutcome&)> collabCheckFinished;
        // Feature-113: the clip of the faint search that also serves the group
        // event named in collabEventId. Its folder is empty when it was not saved.
        std::function<void(const ClipWriteResult&)> groupClipFinished;
        // The guider has a new status. Read it with guider().status().
        std::function<void()> lockChanged;
        // A continuous recording started or ended. Read recordingStatus().
        std::function<void()> recordingChanged;
        // Time-lapse progress or finished (Feature-18).
        std::function<void(const TimelapseStatus&)> timeLapseChanged;
        std::function<void(const TimelapseFinishResult&)> timeLapseFinished;
        // Feature-26: an auto-tune measurement changed. Read autoTuneStatus().
        std::function<void()> autoTuneChanged;
        std::function<void(QString path, QString error)> reportReady;
        // Feature-36: the time-lapse beside the slow sky watch ended.
        std::function<void(const SkyTimelapse::Status&)> watchTimelapseEnded;

        // The recording has no more frames. Call stop() to finish.
        std::function<void()> ended;

        // The source failed. Call stop() to finish.
        std::function<void(const QString&)> failed;
    };

    // Clips and candidates.txt go under outputRoot. context must outlive the session.
    Session(QObject* context, QString outputRoot, Notifications notifications);
    ~Session();

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // While stopped only. The session owns the source from here on.
    void setSource(std::unique_ptr<FrameSource> source);
    // While stopped. Limits are applied at Start; writer-held old frames
    // remain charged and may prevent lowering the ceiling until they drain.
    void setCaptureSettings(CaptureSettings settings);

    // Opens the source and starts Preview by default. Diagnostic tools may
    // explicitly start Monitoring. An optional initialAutoTune is armed before
    // the source thread starts, avoiding any startup race under fast replay.
    // An optional afterOpen callback runs on the context thread right after
    // source_->open() succeeds and before Monitoring logs session_start.
    // False, with the reason, when the source cannot be opened; nothing runs then.
    bool start(QString& error, Mode mode = Mode::Preview,
        std::optional<TuneWatchRequest> initialAutoTune = std::nullopt,
        const std::function<void()>& afterOpen = {});

    // Context thread. Applied before the next delivered frame, or at a camera
    // wait checkpoint when no frame is ready. Disarming ends the available
    // clip before that frame, without stopping the source.
    // A camera tuned live must be reopened before arming to exclude buffered
    // frames whose settings cannot be established by the SDK.
    bool requestMonitoring(bool monitoring);
    // Context thread. Switch detector and limits on the current Preview stream.
    [[nodiscard]] bool canChangePreviewWatch() const;
    [[nodiscard]] bool cameraSettingsEditable() const override;
    // Feature-141: also the exposure that a time-lapse with two exposures has asked for.
    [[nodiscard]] bool exposureEditable(double seconds) const override;
    [[nodiscard]] bool recordingStartPending() const;
    // Feature-147. Context thread: a tool of Preview takes another exposure for a while. The
    // camera's other settings stay, and so does what the observer has entered. False when the
    // camera cannot take it now. The camera gets the observer's own exposure back after
    // returnExposure(), and before anything is recorded.
    bool borrowExposure(double seconds);
    void returnExposure();
    // The observer has set the camera meanwhile, so there is nothing to put back.
    void keepExposure();
    [[nodiscard]] bool exposureBorrowed() const;
    // In seconds, also while another one is set for a tool or a time-lapse.
    [[nodiscard]] double observersExposure() const;
    // Empty when a new capture can begin, otherwise the unfinished work for the window.
    [[nodiscard]] QString finishingWork() const;
    [[nodiscard]] uint64_t runId() const { return runId_.load(); }
    [[nodiscard]] uint64_t stabilizerGeneration() const;
    [[nodiscard]] bool previewWatchChangePending() const;
    bool requestPreviewWatch(Watch watch, const DetectionSettings& detection, CaptureSettings capture);
    [[nodiscard]] Mode mode() const;
    [[nodiscard]] bool modeChangePending() const;

    // Stops the source and hands off a clip still being collected. Safe when stopped.
    void stop(std::string reason = "stopped", bool resumeWatch = false);
    // Feature-32: the folder of the last Monitoring session that ended, or empty.
    [[nodiscard]] QString lastWatchFolder() const;
    // Active Monitoring watch folder while Monitoring is running, or empty.
    [[nodiscard]] QString activeWatchFolder() const;
    // Feature-32: a line added to a finished session's record by the writer
    // (what the mount did at its end), after everything queued before it.
    // With rewriteReport, that session's nightly report is written again.
    void addToRecord(const QString& folder, const QString& fileName, const QString& line, bool rewriteReport);
    // Writes a finished session's nightly report again, after everything
    // queued before it, for example when its group watch has ended.
    void rewriteReport(const QString& folder);
    void finishInterruptedWatch() { if (!running_) closeWatch("camera restart failed"); }

    // Context thread. One request at a time, while running only. Settings
    // are copied; later control edits do not change an active injection.
    bool requestBlip(const BlipSettings& settings);
    [[nodiscard]] bool blipBusy() const;
    bool requestManualSave();
    [[nodiscard]] bool manualSavePending() const;

    // Feature-93: collaborative disk-hold (collab_cache/) and recovery-check pipeline.
    void configureCollabRecovery(bool enabled, uint64_t cacheBudgetBytes);
    bool requestCollabNoticeHold(const QString& ownerKey,
        std::chrono::system_clock::time_point captureUtc,
        std::chrono::system_clock::time_point expiresAt, double spanSec);
    void cancelCollabNoticeHold(const QString& ownerKey);
    QString keepCollabFramesUntilWatchEnds(const QString& ownerKey);
    // False when recovery is off, so no outcome will follow.
    bool requestCollabRecoveryCheck(CollabRecoveryRequest req);
    // False when monitoring has ended, so that the clip has no watch to go to.
    // A flash is recorded once (Feature-113): when the faint search has asked for
    // a clip of it, that clip serves the event and this one is not written.
    bool promoteCollabRecoveryClip(EventClip clip, std::optional<LockedLunarSolve> lockedSolve);
    [[nodiscard]] CollabHoldStoreStatus collabHoldStatus() const;
    // Feature-95: the number of the last flash clip begun, and what is still
    // unfinished of the clips up to a number (empty when all are written and
    // solved), so that the end of a group watch waits for exactly those.
    [[nodiscard]] uint64_t clipsBegun() const { return capture_.clipsBegun(); }
    [[nodiscard]] QString pendingClip(uint64_t lastClip) const;

    // Context thread. Copied by the source before the next frame.
    void setDetectionSettings(const DetectionSettings& settings);
    // While stopped. Feature-52 learning period is enabled by default for all sessions.
    void setDetectorWarmupEnabled(bool enabled);

    // Feature-26: one auto-tune measurement at a time, in Preview only. It
    // reads frames and never changes them, except that a flash check has one
    // marked test flash injected, never into a recording. Context thread.
    // Returns the measurement's id, or 0 when it cannot start now.
    uint64_t startAutoTune(TuneWatchRequest request);
    void cancelAutoTune(const std::string& reason);
    [[nodiscard]] TuneWatchStatus autoTuneStatus() const { return tuneWatch_.status(); }
    [[nodiscard]] bool autoTuneBusy() const { return tuneWatch_.busy(); }
    void setDetectionDisplay(DetectionOverlay overlay, int probeX, int probeY);

    // The feature lock and mount guiding. The window sends requests through
    // guider() and reads guider().status() when lockChanged arrives.
    [[nodiscard]] Guider& guider() { return guider_; }

    // Feature-14. Context thread. Copied into each clip and recording from now on.
    void setSite(const ObservingSite& site);
    // Context thread. Whether the window's testing tools (synthetic source,
    // test flash) are on; recorded on each session_start line.
    void setTestingTools(bool on);
    // Feature-35: which watch, recorded on monitoring_start. Context thread.
    void setWatch(Watch watch);
    void setMeteorOnly(bool enabled) { meteorOnlyRequested_.store(enabled); }
    // Feature-36: while Monitoring, keep a frame every this many seconds of
    // source time for a time-lapse in the watch folder; 0 is off. Context
    // thread; taken when a watch folder opens.
    void setWatchTimelapse(double intervalSeconds);
    [[nodiscard]] SkyTimelapse::Status watchTimelapseStatus() const { return skyTimelapse_.status(); }
    // Feature-100: while watching for flashes, also search for fainter ones
    // for the nightly report, and save a clip of each that has none (Feature-104).
    // Context thread; taken when a watch folder opens.
    void setFaintSearch(bool enabled);
    [[nodiscard]] FaintFlashWatch::Status faintSearchStatus() const { return faintWatch_.status(); }
    // How many frames after a flash the faint search may still find it. 0 when it does not run.
    [[nodiscard]] size_t faintSearchLookBack() const { return faintWatch_.searching() ? FaintFlashWatch::kLookBack : 0; }
    // Feature-148: while watching for fast sky events, also search for meteors
    // too faint for the detector, and save a clip of each. Context thread; taken
    // when a watch folder opens.
    void setFaintMeteors(bool enabled);
    [[nodiscard]] FaintMeteorWatch::Status faintMeteorStatus() const { return meteorWatch_.status(); }
    // Feature-17. Context thread, while stopped only. Updates the single
    // output root used for events/<mode>/, recordings/, and timelapses/.
    void setOutputRoot(const QString& outputRoot);
    // Standalone Preview recordings. Monitoring uses the active watch.
    [[nodiscard]] QString recordingFolder() const;
    // Parent of the monitoring watch folders for the active target.
    [[nodiscard]] QString eventsRoot() const;
    // Where time-lapses go (<outputRoot>/timelapses).
    [[nodiscard]] QString timelapsesFolder() const;
    // Feature-119: the next watch or time-lapse is a trial by the observer's agent. Its folder
    // is made here and not under events or timelapses, until this is set back to empty.
    void setTrialFolder(QString folder) { trialFolder_ = std::move(folder); }
    // The unified output root (<outputRoot>).
    [[nodiscard]] QString outputRoot() const { return outputRoot_; }
    // Context thread. At each Start, on its own thread: the Windows time
    // service's status and, with a server given, an SNTP check. The result
    // goes into the clips and recordings that follow, and into session_start.
    void setClockCheck(bool enabled, std::string ntpServer);
    [[nodiscard]] std::string clockRecord() const;
    // The comparison with the time server in it. Empty when none was made or none answered.
    [[nodiscard]] std::optional<NtpResult> clockComparison() const;
    // Context thread. Compares the clock with this time server now, whatever the setting for a Start is.
    // clockCheckBusy() and then clockRecord() give the result. False while a check runs.
    bool checkClock(const std::string& server);
    // Feature-79: how wide a point of light is tonight, for the flash clips
    // that follow. Any thread.
    void setPointWidth(const PointWidth& width);
    [[nodiscard]] PointWidth pointWidth() const;
    // True while the clock check started at Start is still running.
    [[nodiscard]] bool clockCheckBusy() const { return clockBusy_.load(); }

    // Feature-14 / Feature-17 manual continuous recording. Context thread.
    // Starts or stops one while Preview or Monitoring; maxFrames > 0 stops
    // automatically after that many frames. False when stopped.
    // When lunarAtlas is supplied on start, the writer also exports the
    // annotated overlay PNG and feature catalogs alongside recording.ser.
    bool requestRecording(bool record, uint64_t maxFrames = 0,
        std::optional<LunarAtlasRecordingSnapshot> lunarAtlas = std::nullopt,
        std::string lunarAtlasSkipReason = {});
    // Shares a single LocalLunarSolver instance with EventWriter so NASA maps load at most once.
    void setLocalLunarSolver(std::shared_ptr<LocalLunarSolver> solver);
    // Stores or clears the pre-solved locked lunar view used by Flashes clips to skip post-clip solving.
    void setLockedLunarSolve(std::optional<LockedLunarSolve> solve);
    // Feature-62: offline replay helpers (never enabled for live cameras).
    void setOfflineBackpressure(bool enabled);
    void setFlashSolveEnabled(bool enabled);
    void waitForFlashSolves();
    void waitForWriterIdle();
    // Attaches or updates a Lunar Atlas snapshot for an already-running recording.
    void setRecordingLunarAtlas(LunarAtlasRecordingSnapshot snapshot);
    // Cancels Lunar Atlas sidecar export for an active recording (e.g. when the
    // telescope slews or drifts off the solved field during capture).
    void clearRecordingLunarAtlas(std::string reason);
    // A scheduled recording: from start, for seconds, by frame time. It runs
    // while Monitoring. Stopping it explicitly or by writer failure clears
    // the schedule that started it. A new schedule replaces the last. A running
    // recording keeps its own end, also when its schedule is cleared or replaced.
    struct Schedule
    {
        std::chrono::system_clock::time_point start{};
        std::chrono::system_clock::time_point end{};
        // Feature-144: runs in Preview instead, waits for a settled camera, and is
        // cleared when that Preview stops. Monitoring, a time-lapse and another recording
        // are refused meanwhile.
        bool inPreview{false};
    };
    void scheduleRecording(Schedule schedule);
    void cancelSchedule();
    // Feature-144. Context thread. What the next recording in Preview, or the one that runs, is about. Empty: nothing special.
    void setOccultation(std::optional<OccultationNote> note);
    // Writes occultation.txt of a finished recording once more, for the clock check that came after it.
    void completeOccultation(const RecordingWriter::Status& ended, OccultationNote note);
    [[nodiscard]] std::optional<Schedule> schedule() const;
    [[nodiscard]] RecordingWriter::Status recordingStatus() const;
    // Any thread. Lines for candidates.txt that are not about a clip, such as
    // an exposure change (Feature-15). Ignored outside Monitoring so no
    // top-level candidates.txt is created outside session folders.
    void logRecord(const QString& lines);
    // Any thread. Auto-tune entries logged during Preview (held in memory per
    // target and flushed into <watchFolder>/autotune.txt when Monitoring opens).
    void logAutoTune(const QString& lines);
    // Tests: the recording writer's drive query and pace.
    [[nodiscard]] RecordingWriter& recordingWriter() { return recorder_; }
    // Tests: the pace of the faint searches.
    [[nodiscard]] FaintMeteorWatch& faintMeteorWatch() { return meteorWatch_; }
    [[nodiscard]] FaintFlashWatch& faintWatch() { return faintWatch_; }

    // Feature-18 time-lapse mode. Starts from Preview (or starts Preview if
    // Stopped). The optional detector settings belong to the Moon shadows watch.
    bool startTimeLapse(const TimelapseSettings& settings, QString& error,
        FreeSpaceQuery freeSpace = {}, std::chrono::milliseconds stackDelay = {},
        std::optional<DetectionSettings> transitDetection = {});
    void stopTimeLapse(const std::string& reason = "stopped by the observer");
    void waitTimeLapseFinished();
    // Abandons MP4/GIF assembly of every finalizing time-lapse (closing the
    // program); their FITS stacks stay on disk.
    [[nodiscard]] bool timeLapseFinalizing() const;
    [[nodiscard]] TimelapseStatus timeLapseStatus() const;

    // Started and not yet stopped. Stays true after the recording has
    // ended, until stop().
    [[nodiscard]] bool isRunning() const;

    // The source of this run has ended or failed and delivers nothing more.
    // Lets the window tell a late notification from an earlier run apart.
    [[nodiscard]] bool sourceFinished() const;

    // The stream of the current or last run. Context thread only.
    [[nodiscard]] StreamInfo streamInfo() const;

    // Safe from any thread.
    [[nodiscard]] uint64_t acquiredFrames() const;
    [[nodiscard]] ProcessingReading processing() const { return processing_.reading(); }
    [[nodiscard]] uint64_t skippedShadowFrames() const { return skippedShadowFrames_.load(std::memory_order_relaxed); }
    [[nodiscard]] uint64_t limitedFlashFrames() const { return limitedFlashFrames_.load(std::memory_order_relaxed); }
    [[nodiscard]] uint64_t unsupportedFlashFrames() const { return unsupportedFlashFrames_.load(std::memory_order_relaxed); }
    [[nodiscard]] uint64_t limitedSearchFrames() const { return limitedSearchFrames_.load(std::memory_order_relaxed); }
    [[nodiscard]] std::optional<uint64_t> droppedFrames() const;
    [[nodiscard]] size_t bufferSize() const;
    [[nodiscard]] RingUsage historyUsage() const;
    [[nodiscard]] MemoryUsage memoryUsage() const;
    [[nodiscard]] WriterUsage writerUsage() const;
    [[nodiscard]] PreviewFrame takePreview();

private:
    // Source thread.
    void onFrame(std::shared_ptr<Frame> frame) override;
    void finishFrame(ProcessingMonitor::Clock::time_point start, const Frame& frame, FrameWork costs, bool detected);
    void logProcessingLimit(bool nearLimit);
    void clearProcessingWindow();
    void onDiscontinuity() override;
    void onSettingsChanged(const StreamInfo& info, std::chrono::duration<double> settling) override;
    // Feature-141, Feature-147. Another exposure than the observer's own, for a time-lapse or
    // for a tool of Preview, until the camera has its own back.
    struct ExposureLoan
    {
        enum class To { TimeLapse, Tool } to;
        double own;
        bool over{false}; // The tool has finished. A time-lapse is asked.
    };
    // False when the camera cannot take it.
    bool askForExposure(double seconds, ExposureLoan::To borrower);
    // Source thread: gives the camera the observer's exposure back when a time-lapse or a tool
    // has ended.
    void restoreExposure();
    [[nodiscard]] std::shared_ptr<TimelapseSession> runningTimeLapse() const;
    void onIdle() override;
    void onEnded() override;
    void onFailed(const std::string& message) override;

    void post(std::function<void()> call);
    // The observer's Save now, and the clips that a faint search asks for (Feature-104, Feature-148).
    void applySaveRequests();
    // The end of a watch, or a break in its frames. The faint search decides
    // about its last spots first, so that they get their clips too. Without a
    // limit only where no camera's frame and no window waits for it.
    void finishClips(const std::string& reason, std::optional<std::chrono::milliseconds> limit = std::chrono::seconds{1});
    void warnAboutFaintSearchMemory();
    // True when a clip of the faint search has this flash, and now serves the event.
    bool useFaintClip(const EventClip& recovered);
    // The other way round: Held when a clip saved for the group has this find.
    FaintClipAnswer clipOfGroup(const FaintFind& find);
    void clipWritten(const ClipWriteResult& result);
    void applyModeRequest();
    [[nodiscard]] bool canChangePreviewWatchLocked() const;
    bool applyPreviewWatch();
    void prepareCaptureBudget(const Frame& frame);
    QString prepareWatchFolder(QString& error) const;
    void openWatch(QString preparedFolder);
    void retryReport(const QString& folder, const QString& error, int attemptsLeft);
    void closeWatch(const QString& reason, bool resume = false);
    // Owned by the source thread during acquisition, otherwise by its caller.
    QString watchFolder_;
    // Feature-32: written on the source or context thread, read by the window.
    mutable std::mutex lastWatchMutex_;
    QString activeWatchFolder_;
    QString trialFolder_; // Context thread.
    QString lastWatchFolder_;
    bool watchIntervalOpen_{false};
    std::atomic<bool> meteorOnlyRequested_{false};
    bool meteorOnlyActive_{false};
    std::chrono::steady_clock::time_point watchStart_{};
    // Source thread: per-monitoring-interval stream health and active detector config.
    uint64_t watchFrames_{0}, watchLimitedSearches_{0};
    uint64_t watchSkippedShadows_{0};
    std::optional<std::chrono::nanoseconds> lastCandidateTime_; // On the interval clock.
    uint64_t watchLimitedFits_{0}, watchUnsupportedFits_{0};
    uint64_t watchFrameGaps_{0};
    bool watchHasFrameIndex_{false};
    std::optional<std::chrono::system_clock::time_point> lastWatchFrameUtc_;
    std::chrono::nanoseconds lastWatchFrameInterval_{};
    uint64_t watchLastFrameIndex_{0};
    std::optional<uint64_t> watchSourceDropsStart_;
    std::optional<uint64_t> watchSourceDropsLast_;
    uint64_t watchStabActiveFrames_{0};
    uint64_t watchStabFallbackFrames_{0};
    DetectionSettings watchLoggedDetection_;
    bool watchDetectionLogged_{false};
    // Under requestMutex_: Preview auto-tune entries flushed to <watch>/autotune.txt.
    Target pendingAutoTuneTarget_{Target::Moon};
    QStringList pendingAutoTune_;
    // Source thread: starts, feeds and ends the continuous recording.
    void updateRecording(const FramePtr& frame);
    void beginRecording(const FramePtr& first, const std::string& startedBy, uint64_t maxFrames = 0,
        std::optional<LunarAtlasRecordingSnapshot> lunarAtlas = std::nullopt,
        std::string lunarAtlasSkipReason = {});
    void endRecording(const std::string& reason, bool discardSchedule = false);
    void clearScheduleIfCurrent(uint64_t revision);
    void startClockCheck();
    // Source thread: computes optional sub-pixel shift and handles reset/recenter/logging.
    FrameShift stepStabilizer(const Frame& frame, bool enabled, const QString& logFolder,
        const DetectionMask* skyMask = nullptr);
    void resetCapture(bool releaseDetectorBuffers = true, bool clearLocked = true);
    void resetStabilizer(bool clearLocked = true);

    QObject* context_;
    Notifications notifications_;

    // Changed at start or by source-thread Preview readbacks. Context queries
    // copy it under requestMutex_; clips receive it on the source thread.
    StreamInfo streamInfo_;

    MemoryBudget memory_{size_t{2} * 1024 * 1024 * 1024};
    CaptureSettings captureSettings_;
    bool budgetPrepared_{false};
    // Feature-26: the part of the processing reserve no buffer is sized for,
    // which auto-tune's detector copies may use. Set with the budget.
    std::atomic<size_t> tuneSpareBytes_{0};
    AutoTuneWatch tuneWatch_;

    EventWriter writer_;
    EventCapture capture_;
    // Feature-93: disk-backed scratch holds and 4-guard recovery worker for Recover mode.
    CollabHoldStore collabHolds_;
    CollabRecoveryChecker collabChecker_;
    std::atomic<bool> collabRecoveryEnabled_{false};
    uint64_t collabCacheBudgetBytes_{CollabHoldStore::kDefaultCacheBudgetBytes};
    // Source thread only (Feature-50): shift estimator for stabilized detection.
    FrameStabilizer stabilizer_;
    StarDriftTracker starDrift_{memory_};
    bool prevStabilizeEnabled_{false};
    std::optional<std::chrono::nanoseconds> lastStabilizerTime_;
    LatestFrameSlot previewSlot_;
    BlipInjector blip_;
    mutable std::mutex requestMutex_;
    DetectionSettings detectionSettings_;
    DetectionDisplayRequest displayRequest_;
    std::optional<std::chrono::system_clock::time_point> manualRequest_;
    // Context prepares the folder before publication. The source claims
    // it at the frame boundary only if camera settings are still valid.
    struct MonitoringRequest
    {
        bool enable;
        QString preparedFolder;
    };
    std::optional<MonitoringRequest> monitoringRequest_;
    // Whole watch selection, copied at the next source-thread boundary.
    struct PreviewWatch
    {
        Watch watch;
        DetectionSettings detection;
        CaptureSettings capture;
    };
    std::optional<PreviewWatch> previewWatchRequest_;
    std::atomic<Mode> mode_{Mode::Stopped};
    bool cameraTuned_{false}; // protected by requestMutex_
    std::optional<ExposureLoan> exposureLoan_; // protected by requestMutex_
    // The one last asked for.
    double askedExposure_{0};
    bool exposurePending_{false}; // asked for and not reported yet
    std::chrono::steady_clock::time_point exposureAskedAt_{};
    std::chrono::steady_clock::time_point settlingUntil_{};
    std::chrono::steady_clock::time_point lastPreviewTime_{};
    ProcessingMonitor processing_;
    std::atomic<uint64_t> acquiredFrames_{0};
    std::atomic<uint64_t> limitedSearchFrames_{0};
    std::atomic<uint64_t> skippedShadowFrames_{0};
    std::atomic<uint64_t> limitedFlashFrames_{0}, unsupportedFlashFrames_{0};
    std::atomic<uint64_t> droppedFrames_{0};
    std::atomic<bool> dropsKnown_{false};
    std::atomic<bool> sourceFinished_{false};
    std::atomic<bool> running_{false};
    mutable std::atomic<bool> finishing_{false};
    std::atomic<int> reportsPending_{0};
    std::atomic<uint64_t> runId_{0};
    std::atomic<uint64_t> sourceGeneration_{0};

    // After the writer, which it feeds; stopped before the writer shuts down.
    Guider guider_;

    // Feature-14. The site, the clock check and the requests are under
    // requestMutex_; the recording's state is the source thread's.
    QString outputRoot_;
    bool testingTools_{false};
    Watch watch_{Watch::MoonFlashes};
    double watchTimelapseSeconds_{0};
    bool faintSearch_{false}, faintMeteors_{false};
    // Feature-113, under requestMutex_: the clips that the faint search asked
    // for, with the group events that each one serves, and those that were saved
    // for an event of the group.
    struct FlashPlace
    {
        QString watch; // Its folder. A recording can be played twice.
        std::chrono::system_clock::time_point time;
        int x, y;
        [[nodiscard]] bool sameAs(const FlashPlace& other) const;
    };
    struct FaintClip
    {
        FlashPlace flash;
        FaintClipAnswer clip;
        std::optional<ClipWriteResult> written;
        QStringList groupEvents;
    };
    struct GroupClip
    {
        FlashPlace flash;
        FaintClipAnswer clip; // Its number is for the faint search only. The clip itself has none.
        QString event;
        bool lost{false}; // It could not be saved.
    };
    std::vector<FaintClip> faintClips_;
    std::vector<GroupClip> groupClips_;
    ObservingSite site_;
    std::string clockRecord_;
    PointWidth pointWidth_;
    std::optional<LockedLunarSolve> lockedLunarSolve_;
    std::atomic<uint64_t> stabilizerGeneration_{0};
    bool clockCheck_{false};
    std::string ntpServer_;
    std::optional<NtpResult> clockComparison_;
    std::atomic<bool> clockBusy_{false};
    std::jthread clockThread_;
    std::optional<bool> recordRequest_;
    bool recordStarting_{false}; // Under requestMutex_, between request and writer admission.
    uint64_t recordMaxFrames_{0};
    std::optional<LunarAtlasRecordingSnapshot> recordLunarAtlas_;
    std::string recordLunarAtlasSkipReason_;
    std::optional<Schedule> schedule_;
    std::optional<OccultationNote> occultation_; // Under requestMutex_.
    uint64_t scheduleRevision_{0}; // Under requestMutex_, changes on replacement.
    RecordingWriter recorder_;
    // Feature-36. After the recorder and the writer, which record its end;
    // finished before they shut down.
    SkyTimelapse skyTimelapse_;
    // Feature-100. Finished before the nightly report, which reads what it wrote.
    FaintFlashWatch faintWatch_;
    bool faintMemoryTold_{false};
    FaintMeteorWatch meteorWatch_; // Feature-148. Finished before the nightly report as well.
    std::chrono::nanoseconds lastFrameTime_{}; // intervalTime() of the newest frame.
    bool recording_{false};
    std::optional<uint64_t> recordingScheduleRevision_; // Schedule that started the recording.
    std::optional<Schedule> recordingSchedule_;         // As it was then: the recording keeps its end.
    std::string recordingName_;
    uint64_t recordingFirstIndex_{0}, recordingLastIndex_{0};
    uint64_t recordingFrames_{0}, recordingMaxFrames_{0};
    bool recordingKnown_{false};
    size_t recordingQueueBytes_{0};

    // Declared last, so it is stopped and destroyed before what it feeds.
    void openTransitWatch();
    void updateTransitWatch(const FramePtr& frame, TimelapseWork work);
    void setTransitState(TransitWatchState state, std::chrono::system_clock::time_point utc, bool timestampKnown);
    void closeTransitWatch(const std::string& reason);
    void finishTimeLapse(uint64_t id, TimelapseFinishResult result);

    // The source thread owns the folder and detector while running. The
    // writer acknowledges closed clips and the last queued record in order.
    QString transitFolder_;
    std::atomic<TransitWatchState> transitState_{TransitWatchState::Off};
    std::atomic<unsigned> transitWrites_{0};
    std::chrono::steady_clock::time_point transitWatchStart_{};
    uint64_t transitSkippedShadows_{};
    std::chrono::system_clock::time_point transitFrameUtc_{};
    bool transitFrameUtcKnown_{true};
    std::atomic<bool> captureResetRequested_{false};
    mutable std::mutex timelapseMutex_;
    std::optional<DetectionSettings> transitDetection_;
    bool transitDraining_{false};
    std::optional<std::pair<uint64_t, TimelapseFinishResult>> transitFinish_;
    QObject timeLapseCallbacks_;
    uint64_t nextTimelapseId_{0};
    uint64_t activeTimelapseId_{0};
    std::shared_ptr<TimelapseSession> timelapse_;
    std::vector<std::pair<uint64_t, std::shared_ptr<TimelapseSession>>> finishingTimelapses_;
    std::unique_ptr<FrameSource> source_;
};
