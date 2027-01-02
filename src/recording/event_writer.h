#pragma once

#include "capture/event_clip.h"
#include "recording/clip_overview.h"
#include "recording/flash_photometry.h"

#include <QtCore/QObject>
#include <QtCore/QThreadPool>
#include <QtCore/QString>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>

class LocalLunarSolver;
class QDir;

// A trigger as the clip's group sees it (Feature-46): the fields event.txt
// records, from which the nightly report groups the clip again.
[[nodiscard]] TriggerPoint triggerPointOf(const ClipTrigger& trigger);

// Feature-106: the clip gets no event.ser, because the observer does not want a
// copy (CaptureSettings::recordingClipVideo) and every frame is in the recording
// that was played, under its own number. Never true for a camera's clip, for a
// looped recording or with a test flash injected. Only keep meteors needs the
// video to check a clip, so its clips keep theirs.
[[nodiscard]] bool videoLeftInRecording(const EventClip& clip);

// What became of one clip handed to the writer.
//
// A result with neither a folder nor a reason is about the record alone: the
// session_start line could not be written.
struct ClipWriteResult
{
    // The clip folder. Empty when the clip was not saved.
    QString folder;

    // Why the clip was not saved. Empty when it was.
    QString notSaved;

    // The session's record is broken: candidates.txt could not be written,
    // or the writer thread has ended. Later candidates are not on record.
    bool recordFailed{false};
    bool memoryLimited{false};

    // The clip was not written because the output drive had less free space
    // than the clip's disk reserve (Feature-11). freeBytes is what was free.
    bool diskReserve{false};
    uint64_t freeBytes{0};

    // The clip's group (Feature-46): brief, moving, wide, other or faint, and what
    // was measured.
    QString group;
    QString groupFacts;
    std::optional<std::chrono::system_clock::time_point> captureUtc;
    QString relativeSeconds;
    bool fallbackTiming{false};
    uint64_t runId{0};
    // EventClip::number and EventClip::collabEventId, also for a clip that was not saved.
    uint64_t clipNumber{0};
    QString collabEventId;
};

// A guide pulse, kept by the writer to mark candidates that fall inside a
// mount correction and to list the pulses inside each clip (Evidence rule 9).
struct GuidePulseRecord
{
    std::chrono::system_clock::time_point start{};
    int milliseconds{0};
    // The image is still settling for this long after the pulse ends.
    double settleSeconds{0};
    std::string direction;
    bool calibration{false};
};

// The guiding state at one moment, from the guider's once-per-second line.
struct GuideStateRecord
{
    std::chrono::system_clock::time_point time{};
    // The lock state, and "guiding" or "calibrating" when the mount is being corrected.
    std::string state;
    double dx{0}, dy{0};
};

// Queued and active clip payload, outstanding clip count and cumulative write measurements.
struct WriterUsage
{
    size_t retainedBytes{0}, outstandingClips{0};
    uint64_t writtenBytes{0};
    double writeSeconds{0};
    // Batches of guiding.txt lines that could not be written.
    uint64_t guidingWriteFailures{0};
};

// Writes finished clips, the candidate log, and the guiding log on a
// background thread.
//
// submit never blocks and never touches the disk. The writer owns its
// backlog: queued and active clips share a byte allowance. A clip that does
// not fit is dropped at once and its candidates are logged as not saved.
//
// Every clip gets one line per candidate in <outputRoot>/candidates.txt,
// saved or not. Each entry to Monitoring gets a session_start line there
// first, naming the source, so a candidate that was not saved still says
// where it came from. One clip that fails to write is one failed clip; the
// writer goes on to the next. Each result is reported through Finished on
// the context object's thread.
//
// Before a clip is written, the free space on the output drive is checked
// against the clip's disk reserve. Below it, the clip is not written and its
// candidates are logged with not_saved=disk reserve.
class EventWriter
{
public:
    using Finished = std::function<void(const ClipWriteResult& result)>;
    using FlashSolveFinished = std::function<void(const FlashSolveOutcome& outcome)>;
    // The free bytes on the drive holding a folder, or none when unknown.
    using FreeSpace = std::function<std::optional<uint64_t>(const QString& folder)>;

    // context and finished must be valid for the writer's lifetime.
    EventWriter(QObject* context, QString outputRoot, size_t maxQueuedBytes, Finished finished);
    ~EventWriter();

    EventWriter(const EventWriter&) = delete;
    EventWriter& operator=(const EventWriter&) = delete;

    // Any thread. Takes the clip, or drops its frames and logs it as not saved.
    void submit(EventClip clip, std::optional<LockedLunarSolve> lockedSolve = std::nullopt);

    // Any thread. Queues the session_start line for a stream that starts now,
    // with the site and the last clock check (Feature-14). Only a failure to
    // write it is reported.
    void logSessionStart(const StreamInfo& stream, const ObservingSite& site = {}, const std::string& clockRecord = {},
        bool testingTools = false);

    // Any thread. Queues finished lines for candidates.txt that are not
    // about a clip: a recording's start and stop, a clock check, an exposure
    // change (Features 14 and 15). Only a failure to write them is reported.
    void logRecord(QString lines, QString folder = {}, QString fileName = "candidates.txt");

    // Any thread. Queues finished lines for <outputRoot>/guiding.txt (none
    // when empty) and the records that go with them. The records are kept in
    // memory, in order with the clips, so each clip can say whether its
    // triggers fell inside a mount correction. A failure to write is counted
    // in usage(), not reported as a clip result.
    void logGuiding(QString lines, std::optional<GuidePulseRecord> pulse = {}, std::optional<GuideStateRecord> state = {});

    // Writes what is queued, then stops the thread.
    void shutdown();
    void setByteLimit(size_t bytes);
    // Feature-62: offline replay only. When true, submit() waits for queued
    // clips to drain instead of refusing a clip with "writer busy" under fast
    // file playback. Never enabled for live camera capture.
    void setBlockOnQueueFull(bool block);
    // Feature-62: toggles background offline lunar plate solving on flash clips.
    void setFlashSolveEnabled(bool enabled);
    // Feature-62: waits until queued and active offline lunar solves finish.
    void waitForFlashSolves();
    [[nodiscard]] QString pendingWork() const;
    // Any thread (Feature-95). What is still unfinished of the clips numbered
    // 1 to lastClip, or empty when all of them are written and solved. A
    // result posted just before may not have reached the context thread yet.
    [[nodiscard]] QString pendingClip(uint64_t lastClip) const;
    // Any thread. Queues a folder switch so previously queued clips finish
    // writing to the old folder first.
    void setOutputRoot(QString outputRoot, bool sessionLayout = false);
    // Finish a specific watch after earlier evidence jobs have drained.
    // afterSolves: the places of the saved flashes are found first, so that the report has
    // them. Only for a watch that has just ended: clips of a running one would wait too.
    void finishReport(QString folder, std::function<void(QString, QString)> finished, bool afterSolves = false);
    // Called once earlier jobs finish or the writer stops. May run on the
    // writer thread or the caller's thread if the writer has already ended.
    void afterQueued(std::function<void()> finished);
    // Before the first submit. Replaces the drive query, for tests.
    void setFreeSpace(FreeSpace freeSpace);
    // Shares an offline LocalLunarSolver instance with the main window so NASA
    // reference maps are loaded at most once across the process.
    void setLocalLunarSolver(std::shared_ptr<LocalLunarSolver> solver);
    // Optional callback posted on context_ when a queued post-clip offline solve finishes.
    void setFlashSolveFinished(FlashSolveFinished finished);
    // Called on the writer's thread as soon as a clip is written or given up, before Finished.
    void setClipWritten(Finished written);
    [[nodiscard]] WriterUsage usage() const;

private:
    // The start of a stream, for its session_start line.
    struct SessionStart
    {
        std::chrono::system_clock::time_point time;
        StreamInfo stream;
        ObservingSite site;
        std::string clockRecord;
        bool testingTools{false};
    };

    // Work waiting for the writer: a session_start line, guiding lines, a
    // clip, or a clip refused with a reason (it has no frames and only waits
    // to be logged).
    struct Job
    {
        std::optional<QString> setOutputRoot;
        bool sessionLayout{false};
        QString folder, fileName;
        std::function<void(QString, QString)> reportFinished;
        bool afterSolves{false};
        std::function<void()> drained;
        std::optional<SessionStart> sessionStart;
        bool guiding{false};
        QString guidingLines;
        QString recordLines;
        std::optional<GuidePulseRecord> pulse;
        std::optional<GuideStateRecord> guideState;
        EventClip clip;
        std::optional<LockedLunarSolve> lockedSolve;
        QString notSavedReason;
        bool containsTestSignal{false}; // Kept even when a refused clip drops its frames.
        QString recordId;
        size_t payloadBytes{0};
    };

    void run(std::stop_token stopToken);
    void writeQueuedJobs(std::stop_token stopToken);
    ClipWriteResult process(Job& job);
    void deliver(const ClipWriteResult& result);
    void deliverReport(std::function<void(QString, QString)> done, const QString& path, const QString& error);

    QString writeClip(EventClip& clip, QString& error, QString& group, QString& groupFacts,
        const LockedLunarSolve* lockedSolve = nullptr);
    // Writer thread. Writes the clip's frames to event.ser. undatedAnchor times
    // the frames of a recording without dates.
    bool writeVideo(const EventClip& clip, const QDir& folder, std::chrono::system_clock::time_point undatedAnchor, QString& error);
    // Without the caption, which depends on what the clip shows.
    OverviewRequest overviewRequest(const EventClip& clip) const;
    // Writer thread. Saves the clip's overview (Feature-12) in its folder and
    // returns its metadata line, or why it was not written. Gives the clip's
    // group (Feature-46), from its triggers alone when no overview was made.
    QString writeOverview(const EventClip& clip, const QString& folder, const OverviewRequest& request,
        ClipDescription& description, ClipOverview* outOverview = nullptr) const;
    // Writer thread. True, with the result filled in, when writing the clip
    // would go below its disk reserve.
    bool belowDiskReserve(const Job& job, ClipWriteResult& result) const;
    bool appendCandidates(const Job& job, const ClipWriteResult& result, bool pending) const;
    bool appendSessionStart(const SessionStart& start) const;
    bool appendLog(const QString& lines, const QString& fileName = "candidates.txt", const QString& folder = {}) const;
    // Writer thread. Whether a trigger at this time falls inside a pulse or its settling.
    [[nodiscard]] bool duringMountCorrection(std::chrono::system_clock::time_point time) const;

    QObject* context_;
    QString outputRoot_;
    bool sessionLayout_{false};
    size_t maxQueuedBytes_;
    Finished finished_;
    FreeSpace freeSpace_;

    mutable std::mutex mutex_;
    std::condition_variable ready_;
    std::condition_variable spaceAvailable_;
    std::deque<Job> queue_;
    WriterUsage usage_;
    bool ended_{false};
    bool busy_{false};
    uint64_t activeClip_{0}; // The number of the clip being written.
    bool blockOnQueueFull_{false};
    std::atomic<bool> flashSolveEnabled_{true};

    // Writer thread only: the guiding records of the last minutes.
    std::deque<GuidePulseRecord> pulses_;
    std::deque<GuideStateRecord> guideStates_;
    // Writer thread only (Feature-79): the sensor pixels where flash
    // triggers fired since the session started.
    std::vector<std::pair<int, int>> firedPixels_;

    // Optional post-clip offline lunar solver thread so plate solving never delays evidence writing.
    void enqueueFlashSolve(PendingFlashSolve job);
    void cancelFlashSolves();
    void deliverFlashOutcome(FlashSolveOutcome outcome);
    void runFlashSolver(std::stop_token stopToken);
    mutable std::mutex flashSolveMutex_;
    std::condition_variable flashSolveCv_;
    std::condition_variable flashSolveIdleCv_;
    std::deque<PendingFlashSolve> flashSolveQueue_;
    std::shared_ptr<LocalLunarSolver> localLunarSolver_;
    FlashSolveFinished flashSolveFinished_;
    Finished clipWritten_;
    std::atomic<uint64_t> flashSolveGen_{0};
    bool flashSolveActive_{false};
    uint64_t activeSolveClip_{0}; // The number of the clip being solved.
    bool flashSolveEnded_{false};
    std::jthread flashSolveThread_;

    // At most one completed clip under review. Never queue pixel buffers.
    QThreadPool meteorWorker_;
    std::jthread thread_;
};
