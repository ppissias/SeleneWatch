#pragma once

#include "core/frame.h"
#include "guiding/calibrator.h"
#include "guiding/guide_controller.h"
#include "guiding/lock_tracker.h"
#include "mounts/mount.h"

#include <QtCore/QString>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <stdexcept>
#include <string>
#include <thread>

class EventWriter;

// Read-only driver query for a series of fields, in degrees. The first
// hour angle stays fixed as the sidereal clock advances before departure.
struct SetupPrediction
{
    std::uint64_t connection;
    double firstHour, declination, westStep;
    int views;
};

// A different plan may work. Missing predictions and driver errors must
// instead be resolved before suggesting a live plan.
struct PredictedFlip : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

// Feature-129. A place for one slew, in the mount's own coordinates.
struct SlewTarget
{
    double raDeg, decDeg;
};

// Outcome of one setup command. Stopped requires fresh standstill
// readings after abort. Unknown blocks further turns until disconnection.
struct SetupResult
{
    enum class State { Refused, Arrived, Stopped, Unknown };
    State state;
    std::string reason;
    std::optional<MountPointing> position{};
};

enum class GuideMode
{
    Idle,
    Calibrating,
    Guiding
};

[[nodiscard]] const char* guideModeName(GuideMode mode);

// The mount half of what the guider knows. A copy goes to the window.
struct GuideStatus
{
    std::string mountName;
    bool mountConnected{false};
    bool mountIsSimulator{false}; // The connected one, from its driver.
    MountState mount;
    // The last failure to connect or to talk to the mount. Empty when none.
    std::string mountError;
    // A mount call has been running for longer than kMountCallLimitSeconds.
    bool mountNotResponding{false};
    // Last fresh position during a setup turn, cleared on exit.
    std::optional<MountPointing> setupPosition;
    // Nonzero only for a mount that can take the slews of a polar alignment.
    // Another number after each reconnect, which ends every approval.
    std::uint64_t liveConnection = 0;

    GuideMode mode{GuideMode::Idle};
    std::string calibrationProgress;
    std::optional<GuideCalibration> calibration;
    double guideSpeedPixelsPerFrame{0};
    double tolerancePixels{0};
    double frameInterval{0};
    // The latest estimate along the mount axes while guiding, image pixels.
    double raErrorPixels{0}, decErrorPixels{0};
    // Active RA/Dec drift speed used by GuideController while guiding (px/s).
    bool driftEstimateValid{false};
    double driftRaPxPerSec{0}, driftDecPxPerSec{0};
    // Pulses of the current or last calibration or guiding run.
    int pulses{0};
    std::optional<GuidePulse> lastPulse;
    std::chrono::system_clock::time_point lastPulseTime{};
    // Why calibration or guiding last ended, or why a request was refused.
    std::string message;
    // Feature-32: how many times guiding has stopped by itself: a safety
    // stop, a mount that did not answer, or a lock lost for the search
    // time. Not the observer's stops, nor the stream's. A session ends on a new one.
    int unplannedStops{0};
    // Feature-32: how many tracking stops were asked for, and the result of the last one.
    int trackingStops{0};
    std::string trackingStopResult;
    bool trackingStopConfirmed{false};
    bool framesStale{false};
    double lastFrameAge{0};
    bool pulseInFlight{false};
};

// Value snapshot of the guider thread's combined feature-lock and mount-guiding
// state, copied to the window whenever status changes.
struct GuiderStatus
{
    LockStatus lock;
    GuideStatus guide;
};

// Runs the feature lock, the calibration, and the guiding on one thread.
//
// The source thread offers each published frame. The guider keeps only the
// newest and skips the rest, so it never holds up the frame path; with no
// lock and no lock request it does not even keep that one. The window sends
// requests (lock, unlock, connect, calibrate, guide on or off, and at a
// session's end stop tracking) and reads a copy of the status; it holds no
// guiding state of its own.
//
// The mount is created, used, and destroyed on this thread (COM apartment
// rules). A driver call that hangs stalls this thread only; the status then
// says the mount is not responding. Guiding is off at every start: the
// session ends it when the stream stops or starts, and the observer turns
// it on again. What the observer's agent had turned on, LiveAgent asks for
// again after the observer's start (Feature-119).
//
// While the stream is Monitoring, the guider hands the writer its lines for
// guiding.txt: one offset line per second of source time, each lock change,
// each pulse, and each calibration and guiding start and stop. The writer
// keeps every pulse, recorded or not, to mark candidates that fall inside a
// correction. The guide thread never touches the disk.
//
// The lock survives Stop and Start: the first frame of a new run begins a
// fresh estimate. A frame of another size or format releases it.
class Guider
{
public:
    using MountFactory = std::function<std::unique_ptr<Mount>()>;

    static constexpr double kMountCallLimitSeconds = 5.0;
    // The mount's state is read this often while idle; every step otherwise.
    static constexpr double kIdleStateSeconds = 1.0;
    [[nodiscard]] static double frameStaleAfter(double normalInterval);
    // When a stream starts. Afterwards exposureChanged() keeps it.
    void setLiveExposure(double seconds) { liveExposure_.store(seconds); }

    // statusChanged runs on the guide thread and must only post. It is called
    // again only after status() has been read, so a slow reader is not flooded.
    // logOutsideWatch runs on the guide thread, with the lines about pulses, calibration and the
    // mount that are not written into a watch: a recording in Preview keeps them.
    Guider(EventWriter& writer, std::function<void()> statusChanged, std::function<void(const QString&)> logOutsideWatch = {});
    ~Guider();

    // Any thread. One line about the guiding at this moment, with the last pulse, which may
    // still be moving the picture. Empty without a mount.
    [[nodiscard]] QString stateLine() const;

    Guider(const Guider&) = delete;
    Guider& operator=(const Guider&) = delete;

    // Source thread. recording is true while the stream is Monitoring.
    void offer(const FramePtr& frame, bool recording);
    // Any thread. The next frame does not follow the previous one.
    void discontinuity();
    // Feature-141. Source thread: the camera reported its exposure. When it is another one than
    // before, no frame is looked at and no correction starts until settling is over, because a
    // frame does not say which exposure it had. Then the same lock goes on.
    void exposureChanged(double seconds, std::chrono::duration<double> settling);

    // Any thread. The lock is taken on the next frame offered.
    void requestLock(LockRegion region);
    // Feature-121: without a box of the observer's.
    void requestAutomaticLock();
    void requestUnlock();

    // Any thread. The factory runs on the guide thread.
    void requestConnect(MountFactory factory);
    void requestDisconnect();
    // One idle, read-only snapshot on the owning thread. Poll the future
    // without blocking the GUI. A failed driver read rethrows on get().
    [[nodiscard]] std::future<MountPointing> requestPointing(std::optional<SetupPrediction> prediction = {});
    // The same, with the side of the pier on which a slew there would end.
    [[nodiscard]] std::future<MountPointing> requestPointing(SlewTarget target);
    // One relative RA turn in degrees, west positive. The approved reading
    // names the connection that may move. No queue or implicit retry.
    [[nodiscard]] std::future<SetupResult> requestSetupTurn(MountPointing approved, double westDeg);
    // Only the first move from pole home may change declination. With an
    // earlier verified home reading, an hour angle that followed sidereal
    // tracking since then is accepted at home.
    [[nodiscard]] std::future<SetupResult> requestSetupDeparture(MountPointing home,
        double westDeg, double targetDecDeg, std::optional<MountPointing> verifiedHome = {});
    // Feature-129. One slew to any place. The mount may change its side of the pier, but
    // only as the approved reading said (MountPointing::destination).
    [[nodiscard]] std::future<SetupResult> requestSlew(MountPointing approved, SlewTarget target);
    // Feature-143: tells the mount that it looks at that place, and reads its position back.
    // Arrived with the new reading, or Refused. The mount decides how far it lets itself be
    // corrected.
    [[nodiscard]] std::future<SetupResult> requestSync(MountPointing approved, SlewTarget place);
    // Ends a requested slew. After a stop that could not be confirmed it sends the abort
    // once more, each time that it is called.
    void abortSetupTurn();
    // Feature-121: without a lock, it first takes the automatic one from the next frame.
    void requestCalibration();
    // Any thread. Before supervised slews: another place in the sky, or an adjusted polar
    // axis, needs a new guide calibration and lock. No command goes to the mount.
    void discardForSlews();
    void requestGuiding(bool on);
    void setTolerance(double pixels);
    // Feature-144. Any thread, for the next start of guiding: a pulse may move the picture fast,
    // because nothing is searched in these frames. Off, and always while Monitoring: only so
    // slowly that no search is disturbed.
    void allowFastPulses(bool allowed) { fastPulses_.store(allowed); }
    void setGiveUpTolerance(double pixels);
    void setCorrectionTuning(double gain, int maxPulseMs);
    // At a stream boundary, before the next source can offer frames. Ends
    // calibration or guiding and expires the previous stream's setup veto.
    void endGuiding(std::string reason);
    // Any thread. Feature-32: how long a lost lock is searched for before it
    // is given up, which ends guiding (and so a guided session).
    void setLostAfter(double seconds);
    // Any thread. Feature-32: the session has ended and the observer chose to
    // stop the mount's tracking. Ends guiding first. The result is in
    // status().guide.trackingStopResult once trackingStops has grown.
    void requestStopTracking();
    // Any thread. When Monitoring opens a watch folder, records the active
    // mount, calibration and guide tuning in guiding.txt (writes nothing if
    // neither a mount nor a lock is active).
    void requestWatchSnapshot();

    // Any thread.
    [[nodiscard]] GuiderStatus status() const;

    // Ends the thread and disconnects the mount. Called before the writer shuts down.
    void shutdown();

private:
    // One approval passed to the guide thread with a monotonic expiry.
    struct SetupRequest
    {
        MountPointing approved;
        double westDeg;
        std::optional<double> departureDec;
        std::optional<MountPointing> verifiedHome;
        std::optional<SlewTarget> target; // Instead of a turn of the polar alignment.
        std::chrono::steady_clock::time_point submitted;
        std::promise<SetupResult> reply;
        bool sync = false; // target is where the mount looks now.
    };

    struct Requests
    {
        struct Lock { std::optional<LockRegion> region; }; // Empty: chosen by the program.
        std::optional<Lock> lock;
        bool unlock{false};
        bool discontinuity{false};
        bool exposureChanged{false};
        std::optional<MountFactory> connect;
        bool disconnect{false};
        std::optional<std::promise<MountPointing>> pointing;
        std::optional<SetupPrediction> prediction;
        std::optional<SlewTarget> destination;
        std::optional<SetupRequest> setup;
        bool abortAgain{false};
        bool calibrate{false};
        bool discardCalibration{false};
        std::optional<bool> guide;
        std::optional<double> tolerance;
        std::optional<double> giveUpTolerance;
        std::optional<double> gain;
        std::optional<int> maxPulseMs;
        std::optional<std::string> end;
        std::optional<double> lostAfter;
        bool stopTracking{false};
        bool watchSnapshot{false};

        [[nodiscard]] bool conflictsWithSetup() const;
    };

    void run(std::stop_token stopToken);
    std::future<SetupResult> submitSetup(SetupRequest request);
    std::future<MountPointing> submitPointing(std::optional<SetupPrediction> prediction, std::optional<SlewTarget> target);
    // Unknown when the driver does not say.
    [[nodiscard]] PierSide predictedSide(SetupMotion& motion, SlewTarget target);
    [[nodiscard]] SetupResult performSync(const SetupRequest& request);
    [[nodiscard]] MountPointing readPointing(bool updateState = false);
    [[nodiscard]] SetupResult performSetupTurn(const SetupRequest& request, std::stop_token shutdown);
    void handleMountRequests(Requests& requests, bool recording);
    // One step of calibration or guiding, and the idle state reads.
    bool stepMount(bool recording);
    void execute(const GuideDecision& decision, bool calibration, bool recording);
    // unplanned: guiding stopped by itself, which ends a guided session.
    void stopActivity(const std::string& reason, bool recording, bool unplanned = false);
    void stopTracking(bool recording);
    void connectMount(const MountFactory& factory, bool recording);
    void disconnectMount(bool recording);
    [[nodiscard]] GuideObservation observation(const MountState& state) const;
    void noteFrame(const Frame& frame);
    [[nodiscard]] bool freshFrames(std::chrono::steady_clock::time_point now) const;

    // Guide thread. Runs a mount call with the not-responding watch.
    template <typename Call>
    auto mountCall(Call&& call);

    // Guide thread. Hands the writer the lines for guiding.txt that this lock
    // step produced, with the once-per-second state record.
    void logLock(const LockStatus& before, const LockStatus& after, bool locked, bool unlocked, bool measured, bool recording);
    void log(const QString& lines, bool recording);
    void publish();

    EventWriter& writer_;
    std::function<void()> statusChanged_;
    std::function<void(const QString&)> logOutsideWatch_;

    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    FramePtr pending_;
    std::chrono::steady_clock::time_point pausedUntil_{};
    bool recording_{false};
    Requests requests_;
    bool setupBusy_ = false, setupCancelled_ = false, shuttingDown_ = false;
    // offer() normally skips frames while unlocked. A monitoring frame
    // must still veto setup without retaining its pixels or taking a lock.
    std::atomic<bool> monitoring_{false};
    // A lock is held or requested, so frames are worth keeping.
    std::atomic<bool> wanted_{false};

    mutable std::mutex statusMutex_;
    GuiderStatus status_;
    mutable std::atomic<bool> notifyPending_{false};
    // Steady-clock ticks when the running mount call began; 0 when none runs.
    std::atomic<int64_t> callStarted_{0};
    std::atomic<double> liveExposure_{0};

    // Guide thread only.
    LockTracker tracker_;
    double lockExposure_{0};
    std::chrono::steady_clock::time_point framesAgainAt_{}; // pausedUntil_, as this thread knows it
    std::optional<std::chrono::nanoseconds> lastLogTime_;
    std::unique_ptr<Mount> mount_;
    std::optional<MountPointing> setupPosition_;
    std::uint64_t setupConnection_ = 0;
    bool motionUnknown_ = false;
    MountState mountState_;
    std::string mountError_;
    std::chrono::steady_clock::time_point lastStateRead_{};
    GuideMode mode_{GuideMode::Idle};
    std::optional<Calibrator> calibrator_;
    std::optional<GuideController> controller_;
    std::optional<GuideCalibration> calibration_;
    double tolerance_{10};
    std::atomic<bool> fastPulses_{false};
    double giveUpTolerance_{0};
    double gain_{GuideController::Settings{}.gain};
    int maxPulseMs_{GuideController::Settings{}.maxPulseMs};
    std::string message_;
    int unplannedStops_{0};
    int trackingStops_{0};
    std::string trackingStopResult_;
    bool trackingStopConfirmed_{false};
    int pulses_{0};
    std::optional<GuidePulse> lastPulse_;
    std::chrono::system_clock::time_point lastPulseTime_{};
    std::optional<std::pair<uint64_t, std::chrono::nanoseconds>> lastFrame_;
    std::chrono::steady_clock::time_point lastFrameArrival_{}, measurementArrival_{}, steppedMeasurement_{};
    std::chrono::steady_clock::time_point pulseEndsAt_{}, pulseSettledAt_{};
    std::optional<std::chrono::steady_clock::time_point> staleSince_;
    bool pulseInFlight_{false};
    std::deque<double> frameIntervals_;
    double frameInterval_{0};

    std::jthread thread_;
};
