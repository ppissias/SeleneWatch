#pragma once

#include "capture/event_clip.h"
#include "detection/faint_streak_search.h"
#include "session/search_thread.h"

#include <QtCore/QString>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <vector>

// Feature-148: fits the search for faint meteors to the camera and to the
// computer. The frame rate decides how many frames are added together, and the
// work that the search needs decides how large its cells are. Ten seconds of
// frames decide together, so that one slow moment changes nothing.
class StreakPace
{
public:
    // A frame on the clock of the intervals, and how long its search took. True
    // when the choices below have changed.
    bool add(uint64_t frameIndex, std::chrono::nanoseconds time, std::chrono::nanoseconds work);
    // The next frame does not follow the last one.
    void restart() { first_.reset(); }

    // Zero until the frame rate is known, and when there are too few frames for a search.
    [[nodiscard]] int framesTogether() const { return framesTogether_; }
    [[nodiscard]] int cellPixels() const { return cellPixels_; }
    [[nodiscard]] double framesPerSecond() const { return framesPerSecond_; }

    static constexpr double kFewestFrames = 15; // A second. Fewer do not show a short meteor three times.

private:
    struct Start
    {
        uint64_t frameIndex;
        std::chrono::nanoseconds time;
    };
    std::optional<Start> first_; // Of the frames that decide next.
    std::chrono::nanoseconds work_{};
    double framesPerSecond_{0}; // Zero until it was measured once.
    int framesTogether_{0}, cellPixels_{2};
};

// Feature-148: the search for faint meteors beside the fast sky watch.
//
// While Monitoring, the session offers every frame, and FaintStreakSearch looks
// at it on a thread of its own (SearchThread). A find asks for a clip at once
// and goes on growing while the light moves on. The capture has the frames, so
// the session takes the finds on the source thread and brings the answers back.
// <watch folder>/faint_meteors.txt gets a line for each find when it has ended,
// with what became of its clip, and the counts when the watch ends.
//
// One search per watch folder: it spans the watch's automatic restarts.
class FaintMeteorWatch
{
public:
    // Value snapshot for the window and the scanner.
    struct Status
    {
        bool active{false};
        int finds{0};
        uint64_t frames{0}, skipped{0}; // Offered by the source, and those of them that were not searched.
        double framesPerSecond{0};      // Zero until it is known.
        int framesTogether{0}, cellPixels{2};
        double readySeconds{0};         // In which a meteor could have been found.
        QString problem;                // Why nothing more is searched, if so.
    };

    FaintMeteorWatch();
    ~FaintMeteorWatch();
    FaintMeteorWatch(const FaintMeteorWatch&) = delete;
    FaintMeteorWatch& operator=(const FaintMeteorWatch&) = delete;

    // Any thread. Ignored while one is active.
    void start(const QString& watchFolder, const DetectionMask& mask);
    // Source thread, before a frame: the detector's mask, which counts from this frame on.
    void leaveOut(const DetectionMask& mask);
    // Source thread. Never waits for a camera's frame.
    void offer(const FramePtr& frame);
    // Source thread: the next frame does not follow the last one, and the sky may look different.
    void interrupted();
    // Source thread. The finds that are new or went on since the last call, and what became of one.
    [[nodiscard]] std::vector<FaintStreak> takeFinds();
    void clipAnswered(int id, const FaintClipAnswer& answer);
    // Any thread. No more frames; the counts are written.
    void finish(const QString& reason);
    bool waitIdle(std::optional<std::chrono::milliseconds> limit = std::nullopt) { return thread_.waitIdle(limit); }
    [[nodiscard]] Status status() const;
    [[nodiscard]] bool searching() const;
    // So many frames after the first one of a find its request has certainly
    // come, unless frames were skipped. Zero when nothing is searched.
    [[nodiscard]] size_t lookBack() const;

    // Tests: every frame takes at least so long.
    void setSearchDelay(std::chrono::milliseconds delay) { searchDelay_ = delay; }

private:
    // All of these on the search's thread.
    void begin(const QString& folder, const DetectionMask& mask);
    void search(const FramePtr& frame);
    void look(const Frame& frame);
    void newSearch();
    void writeEnded(std::optional<std::chrono::nanoseconds> now);
    void end(const QString& reason);
    void stopSearching(const QString& problem);

    mutable std::mutex mutex_;
    bool searching_{false}, finishQueued_{false};
    DetectionMask asked_; // What is left out now.
    std::vector<FaintStreak> finds_;
    Status status_;
    std::atomic<std::chrono::milliseconds> searchDelay_{};

    // The search's thread only.
    QString file_;
    DetectionMask mask_;
    StreakPace pace_;
    std::optional<FaintStreakSearch> search_; // None while the frame rate is not known or too low.
    bool stopped_{false};
    int earlierFinds_{0};                   // Of the searches before this one.
    std::chrono::nanoseconds earlierReady_{};
    // A find that is not in the list yet, by its number.
    struct Listed
    {
        FaintStreak streak;
        std::chrono::nanoseconds seen{}; // When it went on last, on the clock of the intervals.
        std::optional<FaintClipAnswer> clip;
    };
    std::map<int, Listed> unwritten_;

    SearchThread thread_; // Last, so that it ends before what it works on.
};

// The line about the search under its box and in the scanner's output.
[[nodiscard]] QString faintMeteorLine(const FaintMeteorWatch::Status& status);
