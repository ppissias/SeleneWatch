#pragma once

#include "capture/event_clip.h"
#include "detection/faint_flash_search.h"
#include "detection/flash_detector.h"
#include "session/search_thread.h"

#include <QtCore/QString>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

// Feature-100: the faint search beside the watch for flashes.
//
// While Monitoring, the session offers every frame. A worker of low priority
// searches it (FaintFlashSearch) and writes into <watch folder>/faint/:
// - faint.txt: one line for each possible flash, and the counts at the end;
// - 001.png, ...: the square around it on the frames around the flash, stretched.
// The nightly report lists them.
//
// Feature-104, Feature-126: a find is saved like every other flash, and once.
// Each asks for a clip of the whole picture, unless a clip has the flash
// already. The capture has the frames, so the session takes the requests on the
// source thread, brings the answers back and tells the group. It asks before it
// writes, so that a slow disk does not cost the clip. faint.txt says what
// became of each request.
//
// At most kWaiting shared frames wait for the search (SearchThread). A frame
// that finds them all taken is skipped and counted. One search per watch folder:
// it spans the watch's automatic restarts and ends when the folder closes.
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

    // Any thread. Ignored while one is active.
    void start(const QString& watchFolder, const FaintSearchSettings& settings, uint64_t diskReserveBytes);
    // Source thread, before a frame: the detector's mask, Ignore brighter than and
    // its margin, which count from this frame on.
    void leaveOut(const DetectionSettings& settings);
    // Source thread. Never waits for a camera's frame. shift is what the
    // stabilization measured on this frame, so that the search follows the Moon.
    void offer(const FramePtr& frame, const FrameShift& shift);
    // Source thread: the next frame does not follow the last one, so the worker
    // decides about the last spots.
    void interrupted();
    // Source thread. The finds that ask for a clip, each once, and what became of one.
    [[nodiscard]] std::vector<FaintFind> takeClipRequests();
    void clipAnswered(int id, const FaintClipAnswer& answer);
    // Any thread. No more frames; the worker decides about the last spots and writes the counts.
    void finish(const QString& reason);
    // Waits until everything offered so far is searched and written, as SearchThread does.
    bool waitIdle(std::optional<std::chrono::milliseconds> limit = std::nullopt) { return thread_.waitIdle(limit); }
    [[nodiscard]] Status status() const;
    // Whether frames are searched now: not after a problem, for example a colour camera.
    [[nodiscard]] bool searching() const;
    // Something the observer should change, although the search goes on.
    void advise(const QString& advice);

    // Tests: a pause before each find is written, for a slow disk.
    void setWriteDelay(std::chrono::milliseconds delay) { writeDelay_ = delay; }

    static constexpr size_t kWaiting = 4;
    // So many frames after a flash its request has certainly come, unless
    // frames were skipped: the search decides after kDecisionFrames, some
    // frames may wait, and one is being searched.
    static constexpr size_t kLookBack = FaintFlashSearch::kDecisionFrames + kWaiting + 2;

private:
    // All of these on the search's thread.
    void begin(const QString& folder, const FaintSearchSettings& settings, uint64_t diskReserveBytes);
    void changeLeftOut(const FaintSearchSettings& settings);
    // moonX, moonY: how far the Moon has moved in the frame since the watch began, in sensor pixels.
    void search(const FramePtr& frame, double moonX, double moonY);
    void decideAndRestart();
    void take(const std::vector<FaintFlash>& decided);
    void write(const std::vector<std::pair<int, const FaintFlash*>>& finds);
    void answer(int id, const FaintClipAnswer& clip);
    void withoutClip(int id, const QString& reason);
    void end(const QString& reason);
    void stopSearching(const QString& problem);

    mutable std::mutex mutex_;
    bool searching_{false};
    bool finishQueued_{false};
    FaintSearchSettings asked_;            // With what is left out now.
    double moonX_{0}, moonY_{0};           // On the last frame offered.
    double referenceX_{0}, referenceY_{0}; // Where the stabilization's reference was then.
    std::vector<FaintFind> clipRequests_;
    Status status_;
    std::atomic<std::chrono::milliseconds> writeDelay_{};

    // The search's thread only.
    std::optional<FaintFlashSearch> search_;
    bool stopped_{false};        // By a problem. Nothing more is searched.
    FaintSearchSettings settings_;
    bool leftOutChanged_{false}; // The next frame searched is the first with it.
    QString folder_;
    uint64_t diskReserveBytes_{0};
    int found_{0};
    std::vector<int> unanswered_; // The finds whose request has no answer yet.

    SearchThread thread_; // Last, so that it ends before what it works on.
};
