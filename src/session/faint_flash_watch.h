#pragma once

#include "capture/event_clip.h"
#include "detection/faint_flash_search.h"
#include "detection/flash_detector.h"

#include <QtCore/QString>

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <variant>
#include <vector>

// Feature-100: the faint search beside the watch for flashes.
//
// While Monitoring, the session offers every frame. A worker of low priority
// searches it (FaintFlashSearch) and writes into <watch folder>/faint/:
// - faint.txt: one line for each possible flash, and the counts at the end;
// - 001.png, ...: the square around it on the frames around the flash, stretched;
// - 001.ser, ...: the same square, the camera's samples unchanged, from half a
//   second before to more than a second after, for a find that no clip has.
// The nightly report lists them. Nothing here warns anyone or reaches a group.
//
// Feature-104, Feature-112: a flash is recorded once. Each find asks which clip
// has its moment, and one at a new place may begin a clip of the whole picture.
// The capture has the frames, so the session takes the requests on the source
// thread and brings the answers back. At most kMostClips clips are begun in one
// watch. The square is kept in memory until the clip is written, and becomes the
// find's recording if that fails. Without videos of clips from a recording
// (Feature-106) no square is written either: the recording has the frames.
// faint.txt says what became of each request, and why a find has no clip.
//
// A camera's thread offers frames and never waits: at most kWaiting shared
// frames wait. A frame that finds them all taken is skipped and counted. The
// playback of a recording does wait, so that every frame is searched. One
// search per watch folder: it spans the watch's automatic restarts and ends
// when the folder closes.
class FaintFlashWatch
{
public:
    // Value snapshot for the window.
    struct Status
    {
        bool active{false};
        QString folder;
        uint64_t possible{0};
        uint64_t searched{0}, skipped{0};
        int clips{0}; // Begun for a find.
        // Why nothing more is searched or written, if so.
        QString problem;
        // At the end: what the observer could set differently, if anything.
        QString advice;
    };

    FaintFlashWatch();
    ~FaintFlashWatch();
    FaintFlashWatch(const FaintFlashWatch&) = delete;
    FaintFlashWatch& operator=(const FaintFlashWatch&) = delete;

    // Any thread. Ignored while one is active. withoutVideos: frames that are in the
    // recording that is played are not saved again.
    void start(const QString& watchFolder, const FaintSearchSettings& settings, uint64_t diskReserveBytes, bool withoutVideos = false);
    // Source thread, before a frame: the detector's mask, Ignore brighter than and
    // its margin, which count from this frame on.
    void leaveOut(const DetectionSettings& settings);
    // Source thread. Never waits for a camera's frame. shift is what the
    // stabilization measured on this frame, so that the search follows the Moon.
    void offer(const FramePtr& frame, const FrameShift& shift);
    // Source thread: the next frame does not follow the last one.
    void interrupted();
    // Source thread. The finds that ask for a clip, each once, and what became of one.
    [[nodiscard]] std::vector<FaintFind> takeClipRequests();
    void clipAnswered(int id, const FaintClipAnswer& answer);
    // Any thread: a clip of any kind goes to the writer, and later, whether it
    // was saved. number stands for a clip that has none of its own.
    void clipClosed(const EventClip& clip, uint64_t number = 0);
    void clipWritten(uint64_t clip, bool saved);
    // Any thread. No more frames; the worker decides about the last spots and writes the counts.
    void finish(const QString& reason);
    // Waits until everything offered so far is searched and written. Never on the source thread.
    void waitIdle();
    [[nodiscard]] Status status() const;

    static constexpr size_t kWaiting = 4;
    // More than this in one watch, and only the lines are written.
    static constexpr int kMostPictures = 200;
    // Feature-104: more than this in one watch, and only the small recordings are written.
    static constexpr int kMostClips = 30;

private:
    struct Begin
    {
        QString folder;
        FaintSearchSettings settings;
        uint64_t diskReserveBytes;
        bool withoutVideos;
    };
    // A frame, and how far the Moon has moved in it since the watch began, in sensor pixels.
    struct Offered
    {
        FramePtr frame;
        double moonX, moonY;
    };
    struct Interrupted {};
    struct LeftOut { FaintSearchSettings settings; };
    struct Answered { int id; FaintClipAnswer answer; };
    // A clip that ended, the watch it is of, and the moments of its first and last frame.
    struct Closed
    {
        QString folder;
        FaintClipAnswer clip;
        uint64_t firstFrame, lastFrame;
        std::chrono::system_clock::time_point firstTime, lastTime;
        std::optional<bool> saved;
    };
    struct Written { uint64_t clip; bool saved; };
    struct Finish { QString reason; };
    using Item = std::variant<Begin, Offered, Interrupted, LeftOut, Answered, Closed, Written, Finish>;
    // A find whose square is not written yet.
    struct Waiting
    {
        FaintFind find;
        FaintFlash flash;
        QString folder;
        QString noClip; // Why it may not begin a clip.
        bool room{true}; // On the disk, for the square.
        bool inRecording{false}; // The square is not written: its frames are there, and no videos are wanted.
        uint64_t clip{0}; // The clip that has it, when answered.
    };

    void run(std::stop_token stop);
    // Worker thread.
    void begin(const Begin& job);
    void search(const Offered& offered);
    void write(const std::vector<FaintFlash>& decided);
    void answer(const Answered& answered);
    void closed(const Closed& clip);
    void written(const Written& result);
    void inClip(Waiting& waiting, const FaintClipAnswer& answer);
    void withoutClip(const Waiting& waiting, const QString& reason);
    void forgetWritten();
    void end(const QString& reason);
    void stopSearching(const QString& problem);

    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    std::condition_variable idle_;
    void enqueue(Item item); // With mutex_ held.
    struct Queued { uint64_t number; Item item; };
    std::deque<Queued> queue_;
    uint64_t queued_{0}, done_{0}; // The numbers of the last item queued and of the last one done.
    size_t framesWaiting_{0};
    bool busy_{false};
    bool searching_{false};
    bool finishQueued_{false};
    FaintSearchSettings asked_;            // With what is left out now.
    double moonX_{0}, moonY_{0};           // On the last frame offered.
    double referenceX_{0}, referenceY_{0}; // Where the stabilization's reference was then.
    std::vector<FaintFind> clipRequests_;
    Status status_;

    // Worker thread only.
    std::optional<FaintFlashSearch> search_;
    FaintSearchSettings settings_;
    bool leftOutChanged_{false}; // The next frame searched is the first with it.
    QString folder_;
    uint64_t diskReserveBytes_{0};
    bool withoutVideos_{false};
    int written_{0};
    std::vector<Waiting> waiting_;
    std::deque<Closed> closed_; // The last clips that ended.

    std::jthread thread_;
};
