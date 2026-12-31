#pragma once

#include "core/capture_settings.h"
#include "core/frame.h"
#include "core/observing_site.h"
#include "core/stream_info.h"
#include "display/lunar_atlas.h"
#include "recording/frame_timing.h"
#include "recording/occultation_note.h"

#include <QtCore/QString>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

// A continuous recording (Feature-14 Part A): every frame from its start to
// its end, unchanged, in one SER file, with frames.txt (each frame's index
// and time) and recording.txt (what the recording is, and how it ended).
//
// The source thread hands it shared frames and never waits: the frames wait
// in a queue with a byte allowance, and this writer's own thread writes
// them. A recording never loses a frame silently. When the queue is full the
// disk is not keeping up, and when the free space falls below the disk
// reserve there is no room; either way the recording stops at once, the
// frames already queued are written, the file is finished, and the reason
// is recorded. Once a second the SER header's frame count is brought up to
// date and the text files are flushed, so a crash leaves a file that can be
// read up to then.
//
// One recording at a time; a new one may start while the last is still
// being finished. The Ended callback runs on the writer thread.
class RecordingWriter
{
public:
    // Parameters captured at recording start (output folder, stream/site
    // provenance, frame limit, disk reserve, and bounded queue budget).
    struct Start
    {
        // The recording goes in <folder>/<UTC stamp>/.
        QString folder;
        StreamInfo stream;
        ObservingSite site;
        Target target{Target::Moon};
        std::string sessionMode{"monitoring"};
        uint64_t maxFrames{0};
        uint64_t diskReserveBytes{0};
        std::string clockRecord;
        // Who started it: the observer, or a schedule.
        std::string startedBy;
        // Host UTC when the recording was started (recorded as recorded_at_utc,
        // and used for the folder stamp when frames have no absolute UTC).
        std::chrono::system_clock::time_point startedAtUtc{};
        // The queue's allowance.
        size_t queueBytes{0};
        // Optional Lunar Atlas snapshot to export alongside recording.ser when complete.
        std::optional<LunarAtlasRecordingSnapshot> lunarAtlas;
        // Optional reason why Lunar Atlas export was already skipped at start (e.g. moving).
        std::string lunarAtlasSkipReason;
        // Feature-144: occultation.txt and the pictures of the star beside the video.
        std::optional<OccultationNote> occultation;
    };

    // Value snapshot of the writer thread's active recording progress and stats.
    struct Status
    {
        // Taking frames.
        bool active{false};
        // The folder's name, once made.
        QString name;
        QString parentFolder;
        std::string sessionMode;
        uint64_t frames{0};
        uint64_t frameLimit{0};
        uint64_t bytes{0};
        double streamSeconds{0};
        double megabytesPerSecond{0};
        // True when lunar_atlas_overlay.png, lunar_atlas.txt, and lunar_atlas.json were written.
        bool lunarAtlasSaved{false};
        // Non-empty when Lunar Atlas export was intentionally skipped (e.g. telescope moved).
        std::string lunarAtlasSkipReason;
        // The first and the last frame written, by their own times; empty when those are unknown.
        std::optional<std::chrono::system_clock::time_point> firstTime, lastTime;
        // After its end: frames missing by their numbers, and how evenly they came.
        uint64_t missing{0};
        FrameTiming timing;
        // Why the last recording ended; empty while one runs.
        std::string endReason;
        // The disk ended it: too slow, full, or an error while writing.
        bool failed{false};
        // Why occultation.txt or its pictures are missing.
        QString occultationProblem;
    };

    using Ended = std::function<void(const Status& status)>;
    using FreeSpace = std::function<std::optional<uint64_t>(const QString& folder)>;

    explicit RecordingWriter(Ended ended = {});
    ~RecordingWriter();
    RecordingWriter(const RecordingWriter&) = delete;
    RecordingWriter& operator=(const RecordingWriter&) = delete;

    // Source thread. Begins a recording whose first frame is first. False
    // when one is already taking frames.
    bool start(Start start, const FramePtr& first);
    // Source thread. Queues a frame. False when the recording has stopped,
    // by a stop or by itself.
    bool push(const FramePtr& frame);
    // Any thread. Stops taking frames; those queued are still written.
    // Returns false if the writer had already stopped taking frames.
    bool stop(const std::string& reason);
    // Any thread. Attaches or refreshes the Lunar Atlas snapshot for the active
    // recording so it is exported alongside recording.ser when the recording finishes.
    void setLunarAtlas(LunarAtlasRecordingSnapshot snapshot);
    // Any thread. Cancels Lunar Atlas sidecar export for the active recording
    // (e.g. when the telescope slewed or moved during capture) and records reason.
    void clearLunarAtlas(std::string reason);
    // Any thread. What is known by now about the occultation that is being recorded.
    void setOccultation(OccultationNote note);
    // Any thread. Lines about the guiding during a recording in Preview, for guiding.txt
    // beside the video. A watch has a guiding.txt of its own. Nothing happens when no
    // recording takes frames.
    void logGuiding(const QString& lines);
    [[nodiscard]] Status status() const;

    // Tests: the drive query, and a pause per frame for a slow disk.
    void setFreeSpace(FreeSpace freeSpace);
    void setWriteDelay(std::chrono::milliseconds delay);
    // Waits until everything queued is written and finished.
    void waitIdle();
    [[nodiscard]] bool busy() const;
    // More than half of the allowance waits for the disk. When all of it does, the recording ends.
    [[nodiscard]] bool fallingBehind() const;
    // Run on the writer thread after all preceding recordings have finished.
    void afterQueued(std::function<void()> callback);

private:
    struct Job
    {
        uint64_t generation{0};
        std::function<void()> callback;
        std::optional<Start> start;
        FramePtr frame;
        std::optional<std::string> end;
        bool failed{false};
        std::optional<LunarAtlasRecordingSnapshot> lunarAtlas;
        std::optional<std::string> lunarAtlasSkipReason;
        QString guidingLines;
        std::shared_ptr<OccultationNote> occultation;
    };
    // Writer-thread state of the recording being written.
    struct Open;

    void run(std::stop_token stopToken);
    // Writer thread. The disk ends the recording: it stops taking frames with
    // this reason, and the end follows the queue.
    void endItself(uint64_t generation, const std::string& reason);

    Ended ended_;
    mutable std::mutex mutex_;
    std::condition_variable_any ready_;
    std::condition_variable idle_;
    std::deque<Job> queue_;
    size_t queuedBytes_{0};
    size_t allowance_{0};
    uint64_t generation_{0}; // The latest start; older SERs may still be draining.
    bool accepting_{false};
    bool busy_{false};
    Status status_;
    FreeSpace freeSpace_;
    std::chrono::milliseconds delay_{0};
    std::jthread thread_;
};

[[nodiscard]] RecordedSpan recordedSpan(const RecordingWriter::Status& ended);
