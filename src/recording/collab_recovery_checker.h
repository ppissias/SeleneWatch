#pragma once

// Offline 4-guard collaborative lunar flash recovery checker (Feature-93).
// Evaluates prompted reports against unmodified raw frames retrieved from
// CollabHoldStore (live RAM ring or collab_cache/ scratch SER) using the
// shared PSF-matched fitFlashSpot() scorer, trials-corrected threshold,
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
    QString eventId;
    QString senderStationId;
    QString observationId;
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
// lossless raw EventClip ready to promote into events/ on supporting_signal.
struct CollabRecoveryOutcome
{
    QString eventId;
    QString result; // "supporting_signal", "checked_negative", "inconclusive", "unable_to_check"
    QString reason;
    QString sourceLabel;
    QString checkedStartUtc;
    QString checkedEndUtc;
    QString peakUtc;
    int validFrames{0};
    int droppedFramesInWindow{0};
    double exposureMs{33.0};
    double searchRadiusKm{10.0};
    int trialsTested{1};
    double peakSigma{0.0};
    double limitSigma{4.3};
    double controlMaxSigma{0.0};
    double positionErrorKm{0.0};
    int apertureMm{200};
    std::optional<EventClip> promotedClip;
    std::optional<LockedLunarSolve> promotedLockedSolve;
};

// Pure deterministic 4-guard recovery evaluation over acquired raw frames.
// Exposed for direct unit testing against synthetic lunar drift scenes.
[[nodiscard]] CollabRecoveryOutcome evaluateCollabRecovery(
    const CollabRecoveryRequest& req, const CollabAcquiredFrames& acquired);

// Background worker queue that fetches frames from CollabHoldStore and runs
// evaluateCollabRecovery off the source thread and GUI thread.
class CollabRecoveryChecker
{
public:
    using AcquireFn = std::function<CollabAcquiredFrames(const CollabRecoveryRequest& req)>;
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
