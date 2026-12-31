#pragma once

#include "guiding/feature_lock.h"

#include <chrono>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>

enum class LockState
{
    Off,
    Locked,
    // Valid matches stopped for longer than kLockLostSeconds. The search is
    // wider and the lock resumes when two matches agree.
    Searching,
    // The wide search found nothing for the search time. Nothing is measured
    // until the observer locks again; while guiding, the session ends
    // (Feature-32).
    Lost
};

[[nodiscard]] const char* lockStateName(LockState state);

// What the lock knows after its latest step. A copy goes to the window.
struct LockStatus
{
    LockState state{LockState::Off};
    LockMethod method{LockMethod::FeatureLock};
    LockRegion region;
    // Taken by lockAutomatically, not as a box of the observer's.
    bool automatic{false};
    int binning{1};
    LockQuality quality;
    int templateRefreshes{0};

    // The latest search, valid or not. Empty before the first one.
    std::optional<LockMatch> lastMatch;
    // Where the feature was last found, relative to its lock position.
    double foundDx{0}, foundDy{0};
    // The drift estimate: the median of the valid offsets of the last
    // kEstimateSeconds. Decisions use this, never one measurement.
    bool estimateValid{false};
    double estimateDx{0}, estimateDy{0};
    int estimateSamples{0};
    // Feature-41: live drift speed (frame px/s), fitted over up to
    // kDriftWindowSeconds of unpulsed valid matches. Useful both for polar
    // alignment feedback while locked and for drift-compensated guide pulses.
    bool driftRateValid{false};
    double driftRateDx{0}, driftRateDy{0};
    double driftRateSpanSeconds{0};

    // The frame of the latest step.
    uint64_t frameIndex{0};
    std::chrono::system_clock::time_point frameTime{};
    std::chrono::nanoseconds intervalTime{};
    bool timestampKnown{false};
    // Why the lock was refused, ended, or lost. Empty otherwise.
    std::string message;
};

// The state of one lock, stepped with frames: the template, where the
// feature was last found, the recent offsets and their median, and the
// lost-lock rule. Time is the frames' own time, so a recording played fast
// behaves as it did at the telescope. Plain data: no thread and no clock of
// its own, so a test can step it.
class LockTracker
{
public:
    // Frames closer together than this in source time are skipped.
    static constexpr double kMeasureIntervalSeconds = 0.2;
    static constexpr double kEstimateSeconds = 3.0;
    static constexpr int kMinEstimateSamples = 3;
    static constexpr double kDriftWindowSeconds = 20.0;
    static constexpr double kMinDriftSpanSeconds = 4.0;
    static constexpr int kMinDriftSamples = 5;
    static constexpr double kLockLostSeconds = 2.0;
    // Feature-32: how long the wide search lasts, the guiding's grace period
    // for a passing cloud. The observer sets it in the Guiding dock.
    static constexpr double kDefaultSearchSeconds = 120.0;
    static constexpr double kMinSearchSeconds = 30.0;
    static constexpr double kMaxSearchSeconds = 600.0;
    // Search radius in frame pixels while locked and while searching.
    static constexpr int kTrackRadius = 24;
    static constexpr int kSearchRadius = 64;
    // Two matches this close resume a lost lock.
    static constexpr double kReacquirePixels = 3.0;
    // Conservative score-triggered template refresh for multi-hour lunar
    // field rotation and changing crater shadows: never fires while score >= 0.85,
    // requires steady decay for 5 s, and waits at least 5 minutes between refreshes.
    static constexpr double kRefreshScoreCeiling = 0.85;
    static constexpr double kRefreshScoreFloor = 0.72;
    static constexpr double kRefreshDecaySeconds = 5.0;
    static constexpr double kRefreshCooldownSeconds = 300.0;

    // Takes the template from frame. False, with the reason in the status,
    // when the region cannot be locked; an earlier lock is then released.
    bool lock(const Frame& frame, LockRegion region);
    // The same without a chosen region (Feature-121): the Moon by nearly the
    // whole picture, a planet by its middle.
    bool lockAutomatically(const Frame& frame);
    // Clamped to kMinSearchSeconds..kMaxSearchSeconds; a search in progress uses it at once.
    void setSearchSeconds(double seconds);
    [[nodiscard]] double searchSeconds() const { return searchSeconds_; }
    void unlock(std::string reason = {});

    // The next frame does not follow the last one (a loop restarting, or a
    // stream started again). The estimate starts afresh; the lock stays.
    void discontinuity();
    // Require two agreeing matches after a frame delivery stall.
    void reacquire();

    // The image has moved on purpose (a guide pulse): only matches from now
    // on count towards the estimate. The lock and its timers stay.
    void restartEstimate() { clearEstimate(); }

    // Feature-141. The frames from now on have another exposure, this many times the one at
    // the lock, and none came while the camera changed it. The lock, its place and the drift
    // stay. The estimate and the wait before a lock counts as lost start again, and the first
    // whole disk shows how large it looks now.
    void exposureChanged(double timesAtLock);

    // The place where the feature is now counts as the place of the lock from here on:
    // guiding holds it there. The template, the estimate and its drift go on.
    void startHere();

    // Searches frame when it is due. True when a search was made.
    bool step(const Frame& frame);

    [[nodiscard]] const LockStatus& status() const { return status_; }
    [[nodiscard]] bool active() const { return lock_.has_value() && status_.state != LockState::Lost; }

private:
    struct Offset
    {
        std::chrono::nanoseconds time;
        double dx, dy;
    };

    bool adopt(const Frame& frame, std::optional<FeatureLock> taken, const std::string& refusal);
    [[nodiscard]] LockMatch measure(const Frame& frame, int radius) const;
    // A new template from this frame, at the offset that match found.
    bool renew(const Frame& frame, const LockMatch& match);
    void updateEstimate(std::chrono::nanoseconds now);
    void clearEstimate();

    std::optional<FeatureLock> lock_;
    LockStatus status_;
    std::deque<Offset> offsets_;
    std::deque<Offset> driftOffsets_;
    std::optional<std::chrono::nanoseconds> lastStep_;
    std::chrono::nanoseconds lastValid_{};
    std::chrono::nanoseconds searchingSince_{};
    // The first of two agreeing matches while searching.
    std::optional<LockMatch> candidate_;
    bool restart_{false};
    bool resume_{false}; // after a change of the exposure, until the next frame
    std::optional<double> newExposure_; // times the one at the lock, until the disk's area is learned
    double searchSeconds_{kDefaultSearchSeconds};
    // Anchor offset accumulated across conservative Feature Lock template refreshes.
    double anchorDx_{0}, anchorDy_{0};
    std::optional<std::chrono::nanoseconds> decaySince_;
    std::optional<std::chrono::nanoseconds> lastRefresh_;
};
