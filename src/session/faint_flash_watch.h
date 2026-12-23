#pragma once

#include "detection/faint_flash_search.h"

#include <QtCore/QString>

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <variant>

// Feature-100: the faint search beside the watch for flashes.
//
// While Monitoring, the session offers every frame. A worker of low priority
// searches it (FaintFlashSearch) and writes into <watch folder>/faint/:
// - faint.txt: one line for each possible flash, and the counts at the end;
// - 001.ser, 002.ser, ...: the square around each one, the camera's samples
//   unchanged, from half a second before to more than a second after;
// - 001.png, ...: the same square on the frames around the flash, stretched.
// The nightly report lists them. Nothing here triggers a clip, warns anyone
// or reaches a group.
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
        // Why nothing more is searched or written, if so.
        QString problem;
    };

    FaintFlashWatch();
    ~FaintFlashWatch();
    FaintFlashWatch(const FaintFlashWatch&) = delete;
    FaintFlashWatch& operator=(const FaintFlashWatch&) = delete;

    // Any thread. Ignored while one is active.
    void start(const QString& watchFolder, const FaintSearchSettings& settings, uint64_t diskReserveBytes);
    // Source thread. Never waits for a camera's frame.
    void offer(const FramePtr& frame);
    // Source thread: the next frame does not follow the last one.
    void interrupted();
    // Any thread. No more frames; the worker decides about the last spots and writes the counts.
    void finish(const QString& reason);
    // Waits until everything offered is searched and written. Never on the source thread.
    void waitIdle();
    [[nodiscard]] Status status() const;

    static constexpr size_t kWaiting = 4;
    // More than this in one watch, and only the lines are written.
    static constexpr int kMostPictures = 200;

private:
    struct Begin
    {
        QString folder;
        FaintSearchSettings settings;
        uint64_t diskReserveBytes;
    };
    struct Interrupted {};
    struct Finish { QString reason; };
    using Item = std::variant<Begin, FramePtr, Interrupted, Finish>;

    void run(std::stop_token stop);
    // Worker thread.
    void begin(const Begin& job);
    void search(const FramePtr& frame);
    void write(const std::vector<FaintFlash>& decided);
    void end(const QString& reason);
    void stopSearching(const QString& problem);

    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    std::condition_variable idle_;
    std::deque<Item> queue_;
    size_t framesWaiting_{0};
    bool busy_{false};
    bool searching_{false};
    bool finishQueued_{false};
    Status status_;

    // Worker thread only.
    std::optional<FaintFlashSearch> search_;
    FaintSearchSettings settings_;
    QString folder_;
    uint64_t diskReserveBytes_{0};
    int written_{0};

    std::jthread thread_;
};
