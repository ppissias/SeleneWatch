#pragma once

#include "core/frame.h"
#include "guiding/guider.h"
#include "core/memory_budget.h"
#include "core/observing_site.h"
#include "recording/output_paths.h"
#include "core/stream_info.h"
#include "timelapse/fits_io.h"
#include "timelapse/stack_processor.h"
#include "timelapse/stack_registration.h"
#include "timelapse/timelapse_settings.h"

#include <QtCore/QObject>
#include <QtCore/QRect>
#include <QtCore/QString>
#include <QtGui/QImage>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// Work on a frame boundary. The transit detector runs only when the stacker is idle.
enum class TimelapseWork { Idle, Capturing, Stacking };

// Coverage state for the optional lunar transit watch, published by Session.
enum class TransitWatchState { Off, Watching, Saving, Capturing, Stacking, Finished };

// Periodic value snapshot of an active or finalizing TimelapseSession, copied
// to the window for progress bars, telemetry labels, warnings, and thumbnails.
struct TimelapseStatus
{
    bool active{false};
    bool finalizing{false};
    QString sessionDir;
    int stacksCompleted{0};
    int longStacksCompleted{0}; // Feature-141: of the long exposure, beside stacksCompleted
    uint64_t lastLongFrames{0}; // in the latest of them
    int periodsSkipped{0};      // bursts, with two exposures
    double elapsedSeconds{0};
    double nextBurstInSeconds{0};
    double lastProcessingSeconds{0};

    // Latest completed stack telemetry and thumbnail.
    uint64_t lastCapturedFrames{0};
    uint64_t lastKeptFrames{0};
    double lastQuality{0};
    double lastShiftX{0};
    double lastShiftY{0};
    double lastRotationDeg{0};
    // Feature-96, with "Multi-point alignment in each burst": "multi-point", or why not.
    QString lastBurstAlignment;
    QImage latestThumbnail;

    // Warnings (empty when clear).
    bool overloadWarning{false};
    bool cloudWarning{false};
    bool guidingLostWarning{false};
    bool diskLowWarning{false};
    QString warningText;
    QString stopReason;
    TransitWatchState transitWatch{TransitWatchState::Off};
};

// Final summary delivered once TimelapseSession finishes stacking and video
// export (including stop reason, stack counts, export paths, and transit folder).
struct TimelapseFinishResult
{
    QString sessionDir;
    QString stopReason;
    int stacksCompleted{0};
    int periodsSkipped{0};
    QString error;
    QString transitFolder;
};

// Captures lunar, planetary, and fixed camera time-lapse stacks:
// - Source thread collects up to 100-200 best frames per fixed-cadence period,
//   never holding camera FramePool frames or blocking acquisition. Every byte it
//   keeps (cropped copies and, with saveRawSer, full raw copies) is charged to the
//   session RAM budget and admitted only below kBudgetHeadroomPercent of the
//   ceiling, so a full burst refuses frames instead of starving the camera.
// - Worker thread aligns, stacks, and writes 32-bit float FITS immediately.
// - Depth-1 pending burst queue + pre-capture overload skip gate prevent RAM
//   blowup if processing falls behind the interval.
// - Errors: a RAM refusal while stacking skips that period; any other exception
//   stops the session (never the program) and is written to timelapse.txt.
// - With two exposures (Feature-141) every period has a second slot. The session asks
//   for the exposure of the next slot when one has ended, and uses frames again only
//   after the camera has reported the change and its settling time is over.
class TimelapseSession
{
public:
    // Immutable session configuration and notification callbacks supplied when
    // constructing a TimelapseSession.
    struct Config
    {
        QString timelapsesRoot;
        TimelapseSettings settings;
        StreamInfo stream;
        ObservingSite site;
        std::string softwareVersion;
        uint64_t diskReserveBytes{0};
        MemoryBudget memory;
        std::optional<LockRegion> lockRegion;
        FreeSpaceQuery freeSpace;
        // Source thread, just before a transit-enabled burst claims RAM.
        std::function<void()> beforeBurst;
        // Two exposures: source thread. Asks the camera for this exposure in seconds; false
        // when it cannot take it. The answer comes through exposureChanged().
        std::function<bool(double)> requestExposure;
        std::function<void(const TimelapseStatus&)> statusChanged;
        std::function<void(const TimelapseFinishResult&)> finished;
    };

    explicit TimelapseSession(QObject* context, Config config);
    ~TimelapseSession();

    TimelapseSession(const TimelapseSession&) = delete;
    TimelapseSession& operator=(const TimelapseSession&) = delete;

    // Source thread. Offers a published frame to the active period collector. While the camera
    // still settles from a change made in Preview, the first interval does not begin: such a
    // frame can have the exposure from before.
    TimelapseWork onFrame(const FramePtr& frame, bool transitClipBusy = false, bool settling = false);
    // Source thread. The camera reported its exposure. Frames count again after settling.
    void exposureChanged(double seconds, std::chrono::duration<double> settling,
        std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
    // Any thread. Updates guiding status flag for warnings.
    void setGuidingStatus(const GuiderStatus& status, bool guidingWanted);
    // Any thread. Requests session stop (also triggered by stop condition or disk reserve).
    void stop(const std::string& reason = "stopped by the observer");
    // Blocks until the worker has saved the final stack and capture log.
    void waitFinished();

    [[nodiscard]] TimelapseStatus status() const;
    [[nodiscard]] bool active() const { return accepting_.load(); }
    [[nodiscard]] bool valid() const { return initError_.isEmpty(); }
    [[nodiscard]] QString initError() const { return initError_; }
    [[nodiscard]] const QString& sessionDir() const { return sessionDir_; }

    // Tests: inject processing delay, or run code (which may throw) at the start
    // of each stack on the worker thread.
    void setStackDelay(std::chrono::milliseconds delay);
    void setBeforeStackForTests(std::function<void(int periodIndex)> hook);

    // New burst bytes are admitted only while the RAM budget stays below this
    // share of its ceiling, keeping room for the camera's own frames.
    static constexpr size_t kBudgetHeadroomPercent = 90;
    // A change of the exposure that the camera has not reported by then is asked for again.
    static constexpr double kAskAgainSeconds = 10;

private:
    struct BurstJob
    {
        int periodIndex{0};
        bool longExposure{false};
        double exposureSeconds{0};
        uint64_t wrongExposure{0}; // Frames left out because their brightness fits the other exposure
        std::chrono::system_clock::time_point windowStartUtc{};
        std::chrono::system_clock::time_point windowEndUtc{};
        std::chrono::system_clock::time_point windowRecordedAtUtc{};
        bool windowTimestampKnown{true};
        uint64_t framesCaptured{0};
        std::vector<RawBurstFrame> frames;
        size_t chargedBytes{0};
        std::chrono::steady_clock::time_point handedOver{}; // when the worker could start on it
        uint64_t ramRefused{0}; // Frames not admitted because of the RAM budget
    };

    struct StackLogEntry
    {
        int index{0};
        QString fileName;
        std::chrono::system_clock::time_point dateObs{};
        std::chrono::system_clock::time_point dateEnd{};
        bool timestampKnown{true};
        uint64_t captured{0};
        uint64_t kept{0};
        double quality{0};
        double shiftX{0};
        double shiftY{0};
        double rotationDeg{0};
        double processSeconds{0};
        uint64_t ramRefused{0};
        // Feature-96: what finding the burst again needs. A skipped period makes
        // the numbers of the stack and of the period differ.
        int period{0};
        QString rawSer; // file in raw/, or why there is none; empty when not asked for
        QString burstAlignment; // fields for the log: what was used, and why not tiles
        bool longExposure{false};
        double exposureSeconds{0};
        uint64_t wrongExposure{0};
        bool testData{false};
    };

    void workerLoop(std::stop_token stopToken);
    void processBurst(BurstJob& job);
    void processBurstGuarded(BurstJob& job);
    // Aligns and averages the frames, with tiles when asked for and time and memory allow.
    [[nodiscard]] BurstStackResult stackFrames(const BurstJob& job) const;
    void skipBurstAfterError(const BurstJob& job, const QString& reason);
    void stopAfterInternalError(const BurstJob* job, const QString& what);
    void requestStopLocked(const std::string& reason, bool discardPending);
    // The file name in raw/, or empty with the reason.
    QString writeRawSer(BurstJob& job, QString& error);
    void finalizeSession(const std::string& reason);
    [[nodiscard]] bool writeMetadataLog(const QString& reason, const std::vector<QString>& skippedLogs) const;
    void postStatusSnapshot(TimelapseStatus snap) const;
    void refreshWarningTextLocked();
    [[nodiscard]] bool budgetHasRoomFor(size_t bytes) const;
    bool keepBurstFrame(const Frame& source, RawBurstFrame& candidate, size_t cap);
    bool tryReserveBurstMemory(size_t bytes);
    [[nodiscard]] FramePtr copyRawFrame(const Frame& frame) const;
    void releaseBurstMemory(size_t bytes);
    void startNextWindowIfDueLocked(double tSec, std::chrono::system_clock::time_point utcNow,
        bool timestampKnown, bool transitClipBusy);
    void skipSlot(int slot, std::chrono::system_clock::time_point utc, bool timestampKnown,
        const QString& reason, uint64_t ramRefused = 0);
    // "period=3", and the exposure when there are two.
    [[nodiscard]] QString burstFields(int period, bool longExposure) const;
    // Two exposures only.
    [[nodiscard]] bool cameraReady(bool longExposure, double tSec) const;
    void askForNextExposureLocked(double tSec);
    [[nodiscard]] double lightOf(const Frame& frame);
    // Takes frames out of the burst whose light fits the other exposure, or all of them when
    // the burst as a whole does not fit its own; returns how many.
    uint64_t leaveOutWrongExposureLocked(bool longExposure);
    [[nodiscard]] bool stackingOrQueued() const;
    void finishCurrentWindowLocked(bool allowAfterStop);
    void discardCurrentBurstLocked();

    QObject* context_;
    Config config_;
    bool useSourceTime_{false};
    std::optional<QRect> effectiveCropRoi_;
    QRect stackedArea_; // of the camera frame, as the first burst was really cut
    QString initError_;

    // Collector state (protected by collectorMutex_; never touched by worker thread).
    // Lock order: collectorMutex_ before mutex_.
    std::mutex collectorMutex_;
    bool clockStarted_{false};
    std::chrono::steady_clock::time_point startSteady_{};
    std::chrono::system_clock::time_point startSourceUtc_{};
    std::chrono::system_clock::time_point startWallUtc_{};
    int currentSlot_{-1}; // of burstSlot(); with one exposure, the period
    int deferredSlot_{-1}; // A due burst waiting for the current transit clip.
    bool collecting_{false};
    double windowStartSec_{0};
    double windowEndSec_{0};
    std::chrono::system_clock::time_point windowStartUtc_{};
    std::chrono::system_clock::time_point windowEndUtc_{};
    std::chrono::system_clock::time_point windowRecordedAtUtc_{};
    bool windowTimestampKnown_{true};
    uint64_t currentCaptured_{0};
    uint64_t currentRamRefused_{0};
    std::vector<RawBurstFrame> currentHeap_; // Min-heap by sharpness
    size_t currentBurstBytes_{0};
    // Two exposures only. The camera's present exposure is the one it last reported.
    double shortExposure_{0}, cameraExposure_{0};
    double settledAtSec_{0};
    std::optional<double> askedExposure_;
    double askedAtSec_{0};
    std::optional<double> lightLevel_; // Raw code above which the light of a frame is added up
    std::vector<std::pair<uint64_t, double>> currentLight_; // Frame index and light of each captured frame
    double shortLight_{0}, longLight_{0}; // Typical for the last good burst of each exposure

    // Shared queue (depth-1 pending slot), status, and skip tracking (protected by mutex_).
    mutable std::mutex mutex_;
    std::condition_variable_any cv_;
    std::condition_variable doneCv_;
    std::optional<BurstJob> pendingJob_;
    bool stacking_{false}; // Under mutex_, from dequeue through release of burst memory.
    std::atomic<bool> accepting_{true};
    bool workerFinished_{false};
    bool stopRequested_{false};
    // Set with stopRequested_ when a queued burst must not be stacked (target
    // reached, disk reserve, write failure, internal error).
    bool discardPending_{false};
    std::string stopReason_;
    std::chrono::milliseconds stackDelay_{0};
    std::function<void(int)> beforeStackForTests_;
    int consecutiveSkips_{0};           // Protected by mutex_ (source increments, worker reads/clears)
    std::vector<QString> skippedLogs_;  // Protected by mutex_ (collector also appends)

    // Worker-only session state.
    QString sessionDir_;
    StackRegistration registration_;
    double baselineQuality_{0};
    std::vector<double> qualityHistory_;
    std::vector<StackLogEntry> stackLogs_;
    std::vector<QString> problemLogs_;  // Worker-only: raw SER failures, discarded bursts, errors

    // Warning detail messages protected by mutex_.
    QString fatalWarningText_;
    QString diskLowWarningText_;
    QString overloadWarningText_;

    TimelapseStatus status_;
    std::jthread worker_;
};
