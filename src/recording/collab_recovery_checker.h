#pragma once

// Offline 4-guard collaborative lunar flash recovery checker (Feature-93).
// Evaluates prompted reports against the unmodified raw frames that
// CollabHoldStore kept on disk, using the shared PSF-matched fitFlashSpot() scorer, trials-corrected threshold,
// empirical off-time control windows, and fixed-sensor-pixel drift rejection.

#include "capture/event_clip.h"
#include "recording/collab_hold_store.h"

#include <QtCore/QString>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

// Parameters describing one prompted collaborative recovery check.
struct CollabRecoveryRequest
{
    // Tells this check from every other one; the outcome carries it back.
    uint64_t checkId{0};
    QString eventId;
    QString senderStationId;
    QString observationId;
    QString frameOwner; // Under which CollabHoldStore keeps the frames.
    std::chrono::system_clock::time_point captureUtc{};
    double latitudeDeg{0.0};
    double longitudeDeg{0.0};
    double positionErrorKm{8.0};
    double exposureMs{33.0};
    QString senderTimeBasis{QStringLiteral("host_arrival_estimated")};
    QString localTimeBasis{QStringLiteral("host_arrival_estimated")};
    double configuredHalfWinSec{1.0};
    double controlSpanSec{1.5};
    int apertureMm{200};
    QString clockRecord;
};

// Result of evaluating one prompted recovery check, optionally carrying a
// lossless raw EventClip ready to be saved in events/.
struct CollabRecoveryOutcome
{
    uint64_t checkId{0};
    QString eventId;
    QString result; // "supporting_signal", "checked_negative", "inconclusive", "unable_to_check"
    QString reason;
    QString sourceLabel;
    // The frames searched for the flash. Everything below stays empty or zero
    // when nothing could be searched.
    QString checkedStartUtc;
    QString checkedEndUtc;
    int validFrames{0};
    int droppedFramesInWindow{0};
    double searchRadiusKm{0.0};
    int trialsTested{0};
    // The strongest spot found; 0 when nothing stood out from the noise.
    std::optional<double> peakSigma;
    std::optional<double> controlMaxSigma;
    double limitSigma{0.0};
    // Only for a supporting signal: when it was, and how far from the reported place.
    QString peakUtc;
    std::optional<double> offsetKm;
    double exposureMs{0.0}; // This station's; 0 when unknown.
    int apertureMm{200};
    // A flash was found, or a spot that may be one. Its clip must be saved;
    // without promotedClip the frames could not be loaded.
    bool clipWanted{false};
    std::optional<EventClip> promotedClip;
    std::optional<LockedLunarSolve> promotedLockedSolve;
};

// Pure deterministic 4-guard recovery evaluation over acquired raw frames.
// Exposed for direct unit testing against synthetic lunar drift scenes.
[[nodiscard]] CollabRecoveryOutcome evaluateCollabRecovery(
    const CollabRecoveryRequest& req, const CollabKeptFrames& kept);

// Background worker queue that fetches frames from CollabHoldStore and runs
// evaluateCollabRecovery off the source thread and GUI thread.
class CollabRecoveryChecker
{
public:
    using AcquireFn = std::function<CollabKeptFrames(const CollabRecoveryRequest& req)>;
    using FinishedFn = std::function<void(const CollabRecoveryOutcome& outcome)>;

    CollabRecoveryChecker(AcquireFn acquire, FinishedFn finished);
    ~CollabRecoveryChecker();

    CollabRecoveryChecker(const CollabRecoveryChecker&) = delete;
    CollabRecoveryChecker& operator=(const CollabRecoveryChecker&) = delete;

    // Enqueues one recovery check job; non-blocking.
    void enqueue(CollabRecoveryRequest req);
    // Cancels queued jobs not yet started and joins the worker thread.
    void shutdown();

private:
    void workerLoop(std::stop_token stop);

    AcquireFn acquire_;
    FinishedFn finished_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<CollabRecoveryRequest> queue_;
    bool stopping_{false};
    std::jthread worker_;
};
