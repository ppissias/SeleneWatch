#pragma once

// Temporary disk-backed frame hold store for Feature-93 collaborative lunar
// flash recovery (Recover mode). Keeps a short zero-copy RAM ring and spills
// unmodified raw frames to <outputRoot>/collab_cache/hold-<n>/hold.ser along
// with per-frame cumulative stabilization drift sidecars (hold_frames.txt) and
// locked lunar plate-solve metadata (hold_solve.json). Never touches events/.

#include "core/frame.h"
#include "core/observing_site.h"
#include "core/stream_info.h"
#include "detection/detection_result.h"
#include "recording/flash_photometry.h"

#include <QtCore/QDateTime>
#include <QtCore/QMap>
#include <QtCore/QSet>
#include <QtCore/QString>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>
#include <vector>

// One unmodified raw frame paired with its collaborative UTC index and
// cumulative stabilization shift relative to the active reference.
struct CollabFrameMeta
{
    FramePtr frame;
    std::chrono::system_clock::time_point collabUtc{};
    double cumDx{0.0};
    double cumDy{0.0};
    uint64_t stabGen{0};
    StabilizationState stabState{StabilizationState::Off};
};

// Frames gathered from either the live RAM ring or a disk-spilled collab_cache
// hold, ready for offline 4-guard recovery photometry.
struct CollabAcquiredFrames
{
    bool ok{false};
    QString sourceLabel; // "live_ram" or "collab_cache/<hold>"
    QString failReason;
    std::vector<CollabFrameMeta> frames;
    LockedLunarSolve lockedSolve;
    uint64_t stabGen{0};
    StreamInfo stream;
    ObservingSite site;
};

// Lightweight status snapshot displayed in the Client tab readout.
struct CollabHoldStoreStatus
{
    bool enabled{false};
    int activeHolds{0};
    int liveRingFrames{0};
    uint64_t cachedBytes{0};
    uint64_t cacheBudgetBytes{uint64_t{5} * 1024 * 1024 * 1024};
};

// Background scratch-SER writer and ref-counted lease manager for collaborative
// notice holds. Source-thread calls only push zero-copy FramePtr references
// and never touch disk.
class CollabHoldStore
{
public:
    static constexpr double kMaxHoldSpanSec = 15.0;
    static constexpr double kHardCapSeconds = 120.0;
    static constexpr double kPostReportGraceSec = 35.0;
    static constexpr double kLiveRingHorizonSec = 10.0;
    static constexpr uint64_t kDefaultCacheBudgetBytes = uint64_t{5} * 1024 * 1024 * 1024;

    CollabHoldStore();
    ~CollabHoldStore();

    CollabHoldStore(const CollabHoldStore&) = delete;
    CollabHoldStore& operator=(const CollabHoldStore&) = delete;

    // Configures cache folder (<outputRoot>/collab_cache), byte budget, disk reserve,
    // and live RAM ring byte cap. Purges stale hold-* folders inside collab_cache/.
    void configure(const QString& outputRoot, uint64_t cacheBudgetBytes,
        uint64_t diskReserveBytes, size_t liveRingMaxBytes = 512u * 1024u * 1024u);

    // Enables or disables frame retention; disabling clears the live ring immediately.
    void setEnabled(bool enabled);

    // Source thread: retains a zero-copy FramePtr in the live RAM ring and streams
    // it to the writer queue when an open scratch hold is active.
    void onFrame(const FramePtr& frame, std::chrono::system_clock::time_point collabUtc,
        double cumDx, double cumDy, uint64_t stabGen, StabilizationState stabState,
        const StreamInfo& stream, const ObservingSite& site);

    // Requests or merges a scratch disk hold for an incoming notice. Returns false
    // when lunar coordinates are not locked, over cache budget, or below disk reserve.
    bool requestNoticeHold(const QString& ownerKey,
        std::chrono::system_clock::time_point captureUtc,
        std::chrono::system_clock::time_point expiresAt,
        const LockedLunarSolve& lockedSolve, uint64_t stabGen, double halfWinSec);

    // Releases ownerKey across all holds and immediately deletes any hold whose
    // owner lease set becomes empty (freeing scratch disk right away).
    void cancelNoticeHold(const QString& ownerKey);

    // Releases ownerKey across all holds (with post-report grace window on empty)
    // and returns frames covering [captureUtc - halfWinSec, captureUtc + halfWinSec]
    // from live RAM first, then the best-covering collab_cache hold.
    [[nodiscard]] CollabAcquiredFrames acquireFramesForCheck(
        const QString& ownerKey,
        std::chrono::system_clock::time_point captureUtc,
        double halfWinSec,
        double controlSpanSec,
        const LockedLunarSolve* liveLocked,
        uint64_t liveStabGen,
        const StreamInfo& liveStream = {},
        const ObservingSite& liveSite = {});

    // Closes open holds and deletes all scratch hold-* directories under collab_cache/.
    void clearAll();
    // Blocks until all currently queued writer commands (open/write/finalize/delete) finish.
    void waitIdle();
    // Finishes all work, purges collab_cache/hold-* folders, and stops the worker thread.
    void shutdown();

    [[nodiscard]] CollabHoldStoreStatus status() const;

private:
    struct HoldEntry
    {
        uint64_t id{0};
        QString dirPath;
        std::chrono::system_clock::time_point startUtc{};
        std::chrono::system_clock::time_point endUtc{};
        std::chrono::system_clock::time_point createdAt{};
        std::chrono::system_clock::time_point expiresAt{};
        QSet<QString> owners;
        LockedLunarSolve lockedSolve;
        uint64_t stabGen{0};
        StreamInfo stream;
        ObservingSite site;
        bool openForAppending{false};
        bool finalized{false};
        bool deleting{false};
        bool deleted{false};
        int readerPins{0};
        uint64_t bytesOnDisk{0};
        uint64_t writtenFrames{0};
        std::chrono::system_clock::time_point lastQueuedUtc{};
    };

    enum class JobKind { Open, Write, Finalize, Delete };
    struct Job
    {
        JobKind kind{JobKind::Write};
        uint64_t holdId{0};
        CollabFrameMeta meta;
        StreamInfo stream;
        ObservingSite site;
        LockedLunarSolve lockedSolve;
        uint64_t stabGen{0};
        QString dirPath;
    };

    void workerLoop(std::stop_token stop);
    void purgeStaleCacheDirsLocked();
    void enqueueLocked(Job job);
    [[nodiscard]] bool hasFreeSpaceForHold() const;
    [[nodiscard]] CollabAcquiredFrames readHoldFromDisk(
        const QString& dirPath, const LockedLunarSolve& lockedSolve, uint64_t stabGen,
        const StreamInfo& stream, const ObservingSite& site, const QString& label) const;

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::condition_variable idleCv_;
    std::deque<Job> jobs_;
    bool workerBusy_{false};
    bool stopping_{false};

    std::atomic<bool> enabled_{false};
    QString cacheDir_;
    uint64_t cacheBudgetBytes_{kDefaultCacheBudgetBytes};
    uint64_t diskReserveBytes_{0};
    size_t liveRingMaxBytes_{512u * 1024u * 1024u};

    std::deque<CollabFrameMeta> liveRing_;
    size_t liveRingBytes_{0};
    StreamInfo lastStream_;
    ObservingSite lastSite_;

    uint64_t nextHoldId_{1};
    uint64_t cachedBytes_{0};
    QMap<uint64_t, std::shared_ptr<HoldEntry>> holds_;

    std::jthread worker_;
};
