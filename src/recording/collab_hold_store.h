#pragma once

// The frames that Recover keeps for partners' flashes (Feature-93, Feature-95).
//
// The last seconds stay in memory, shared with the rest of the program and not
// copied. When a partner announces or reports a flash, the frames around it go
// to a temporary copy, <outputRoot>/collab_cache/hold-<n>/hold.ser: the ones
// still in memory, and those that follow. A check always reads that copy.
// events/ is never touched.
//
// The local capture comes first. The camera's thread never waits for the disk,
// and frames that wait to be written count as frames in memory. When that
// memory is full, or is needed for the capture, the copy is dropped, and the
// check says why it had no frames. A copy that has not begun starts later instead.

#include "core/frame.h"
#include "core/memory_budget.h"
#include "core/observing_site.h"
#include "core/stream_info.h"
#include "detection/detection_result.h"
#include "recording/flash_photometry.h"

#include <QtCore/QMap>
#include <QtCore/QSet>
#include <QtCore/QString>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>
#include <vector>

// What is known about one kept frame. Its pixels are in the copy.
struct CollabFrameMeta
{
    FrameInfo info;
    std::chrono::system_clock::time_point collabUtc{};
    // The image shift since the reference of the lock.
    double cumDx{0.0};
    double cumDy{0.0};
    StabilizationState stabState{StabilizationState::Off};
};

// The frames kept for one flash, ready for a check. The copy stays on disk as
// long as load exists.
struct CollabKeptFrames
{
    bool ok{false};
    QString failReason;
    QString sourceLabel; // "collab_cache/<hold>"
    std::vector<CollabFrameMeta> frames;
    // Reads one frame, by its place in frames. Empty when it cannot be read.
    // Throws MemoryLimitError when the capture needs the memory.
    std::function<FramePtr(size_t)> load;
    // How much a saved clip may take in memory.
    size_t clipByteLimit{std::numeric_limits<size_t>::max()};
    LockedLunarSolve lockedSolve;
    StreamInfo stream;
    ObservingSite site;
};

// What the Client tab shows.
struct CollabHoldStoreStatus
{
    bool enabled{false};
    int activeHolds{0};
    // How far back the memory reaches at the present data rate; 0 before it is known.
    double memorySeconds{0.0};
    uint64_t cachedBytes{0};
};

// Keeps the last seconds in memory and the temporary copies on the disk. Any
// thread may call it; one worker thread of its own does all the disk work.
class CollabHoldStore
{
public:
    static constexpr double kMemorySeconds = 10.0;
    // The longest that a copy is kept after it was last asked for.
    static constexpr double kLongestHoldSeconds = 120.0;
    static constexpr uint64_t kDefaultCacheBudgetBytes = uint64_t{5} * 1024 * 1024 * 1024;
    static constexpr size_t kDefaultMemoryBytes = size_t{512} * 1024 * 1024;

    CollabHoldStore();
    ~CollabHoldStore();

    CollabHoldStore(const CollabHoldStore&) = delete;
    CollabHoldStore& operator=(const CollabHoldStore&) = delete;

    // The folder for the copies, their greatest total size, and the free space
    // to leave on the disk. Copies left by an earlier run are deleted.
    void configure(const QString& outputRoot, uint64_t cacheBudgetBytes, uint64_t diskReserveBytes);

    // The program's memory, Recover's share of it, and how much the capture
    // must always find free: below that Recover gives its frames up.
    void setMemory(MemoryBudget memory, size_t shareBytes, size_t captureReserveBytes);

    // Off: the memory is emptied, and copies that are not complete are dropped.
    void setEnabled(bool enabled);

    // Camera thread. Never waits for the disk.
    void onFrame(const FramePtr& frame, std::chrono::system_clock::time_point collabUtc,
        double cumDx, double cumDy, uint64_t stabGen, StabilizationState stabState,
        const StreamInfo& stream, const ObservingSite& site);

    // Camera thread. A recording needs the disk: copies that are not complete are dropped.
    void giveWayToRecording();

    // Keeps the frames that a check of a flash at captureUtc needs, from
    // before the search to after it, until the owner releases them or the time
    // is over. The owner is one flash of one partner. Asking again only
    // extends the time. An existing copy is shared if it covers all of this.
    // False when they cannot be kept; a check then gives the reason.
    bool requestNoticeHold(const QString& ownerKey,
        std::chrono::system_clock::time_point captureUtc,
        std::chrono::system_clock::time_point expiresAt,
        const LockedLunarSolve& lockedSolve, uint64_t stabGen, double spanSec);

    // The owner needs its frames no more. The last owner's release deletes the copy.
    void cancelNoticeHold(const QString& ownerKey);

    // Keeps the owner's copy until the watch ends, because the clip could not
    // be saved. Returns its folder, or nothing when there is no copy.
    QString keepUntilWatchEnds(const QString& ownerKey);

    // Checker thread. Waits until the owner's copy is complete.
    [[nodiscard]] CollabKeptFrames acquireFrames(const QString& ownerKey);

    // The watch has ended: deletes every copy and empties the memory.
    void clearAll();
    // Blocks until nothing waits to be written or deleted.
    void waitIdle();
    void shutdown();

    [[nodiscard]] CollabHoldStoreStatus status() const;

    // Tests: a pause per frame, for a slow disk.
    void setWriteDelay(std::chrono::milliseconds delay);

private:
    struct RingFrame
    {
        FramePtr frame;
        uint64_t stabGen{0};
        CollabFrameMeta meta;
    };

    // One temporary copy.
    struct Hold
    {
        uint64_t id{0};
        QString folder;
        std::chrono::system_clock::time_point startUtc{};
        std::chrono::system_clock::time_point endUtc{};
        std::chrono::system_clock::time_point expiresAt{};
        QSet<QString> owners;
        LockedLunarSolve lockedSolve;
        uint64_t stabGen{0};
        StreamInfo stream;
        ObservingSite site;
        // Frames in memory are numbered. The copy has those from its start up
        // to next, and gets no more from end on.
        uint64_t next{0};
        bool begun{false}; // The worker has taken the first frame.
        std::optional<uint64_t> end;
        std::vector<CollabFrameMeta> written;
        uint64_t expectedBytes{0};
        uint64_t bytesOnDisk{0};
        bool opened{false};
        bool complete{false};
        QString failReason;
        bool keptForObserver{false};
        bool deleteFiles{false};
        bool filesGone{false};
        int readers{0};
    };
    using HoldPtr = std::shared_ptr<Hold>;

    // The next thing for the worker thread to do.
    enum class Step { Purge, Delete, Open, Write, Complete };
    struct Work
    {
        Step step{Step::Purge};
        HoldPtr hold;
        RingFrame frame;
    };
    struct Writer;

    void run(std::stop_token stop);
    void write(const Work& work, Writer& writer);
    // All of these need the lock.
    [[nodiscard]] std::optional<Work> nextWork();
    [[nodiscard]] HoldPtr holdOf(const QString& ownerKey) const;
    [[nodiscard]] bool belongs(const Hold& hold, const RingFrame& frame) const;
    // The frame that the hold still has to write, if it is in memory.
    [[nodiscard]] const RingFrame* nextFrame(Hold& hold) const;
    [[nodiscard]] double bytesPerSecond() const;
    void trimMemory();
    void clearMemory();
    void release(Hold& hold);
    void fail(Hold& hold, const QString& reason);
    void failUnfinished(const QString& reason);
    void removeExpired();

    mutable std::mutex mutex_;
    std::condition_variable workReady_;
    std::condition_variable changed_; // A copy moved on, or the worker is idle.
    bool workerBusy_{false};
    bool stopping_{false};
    bool enabled_{false};
    bool purge_{false};
    std::chrono::milliseconds writeDelay_{0};

    QString cacheDir_;
    uint64_t cacheBudgetBytes_{kDefaultCacheBudgetBytes};
    uint64_t diskReserveBytes_{0};

    MemoryBudget memory_;
    size_t shareBytes_{kDefaultMemoryBytes};
    size_t captureReserveBytes_{0};

    std::deque<RingFrame> ring_;
    uint64_t firstNumber_{0}; // Of the oldest frame in memory.
    size_t ringBytes_{0};
    bool rawColour_{false};
    StreamInfo stream_;
    ObservingSite site_;

    uint64_t nextHoldId_{1};
    uint64_t cachedBytes_{0};
    QMap<uint64_t, HoldPtr> holds_;

    std::jthread worker_;
};
