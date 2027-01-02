#pragma once

#include "capture/event_clip.h"
#include "detection/flash_detector.h"
#include "core/frame.h"
#include "capture/frame_ring_buffer.h"

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>

// Runs the detector on every frame and collects the clips around candidates.
//
// Owns the ring, the flash detector, and the clip in progress. It does not
// know how busy the writer is: every finished clip is handed to onClip, and
// whoever receives it decides whether it can be saved.
//
// A clip starts at a candidate with the frames before it in the ring. It ends
// after the configured quiet interval, maximum interval after its first
// trigger, or collection byte allowance. A candidate that fires while a clip is
// open joins that clip. If the detector is still firing when a clip reaches
// its cap, the next clip starts at once. On the Moon it starts with the ring's
// history and overlaps the one just ended; in Sky mode it starts with the
// next frame (Feature-11).
//
// The faint search decides about a flash a good second after it (Feature-104).
// Its finds begin and lengthen clips like candidates do, counted from the
// flash's own frame (Feature-126). For that the ring goes back further by the
// frames the search needs, and a clip that has ended waits as long before it is
// handed over: a flash found in its last frames lets it go on.
//
// The search for faint meteors (Feature-148) uses the same way. Its finds ask on
// their third picture and are renewed while the light moves on.
//
// The Session calls onFrame, reset, and finishPartial: on the source thread
// while the source runs, and on the window thread only while the source
// thread is joined or has not started. The buffer queries take the ring lock
// and may be called from the window timer during streaming.
class EventCapture
{
public:
    using CandidateStarted = std::function<void()>;
    using ClipReady = std::function<void(EventClip clip)>;

    EventCapture(CaptureSettings capture, CandidateStarted onCandidate, ClipReady onClip,
        DetectionSettings settings = {}, MemoryBudget budget = {});
    // Clears capture state before applying limits for the next frame layout.
    // Session uses the first delivered frame to size the working reserve.
    void configure(CaptureSettings capture, size_t clipBytes, size_t historyBytes);

    // Drops the ring, the detector state, and any clip still being collected.
    void reset(bool releaseDetectorBuffers = true);
    // Feature-50: resets or recenters only the detector reference, keeping the
    // pre-event ring buffer and any clip currently being collected intact.
    void resetDetector(bool releaseBuffers = false);
    void recenterDetector(int stepX, int stepY, const Frame& frame, FrameShift newShift);

    // Source thread. Preview keeps history and runs the identical detector,
    // but creates no clips or candidate notifications. Arming retains the
    // reference/history and requires fresh persistence for existing patches.
    void setMonitoring(bool monitoring);

    // Source thread. May call the candidate and clip callbacks before returning.
    void onFrame(const FramePtr& frame, DetectionDisplayRequest display = {}, FrameShift shift = {});
    void setDetectionSettings(const DetectionSettings& settings);
    void setDetectorWarmupEnabled(bool enabled);
    // Source thread. How many frames after a flash or the start of a streak a
    // faint search may still ask for it. 0 when none runs.
    void setLookBack(size_t frames);
    [[nodiscard]] const DetectionSummary& detectionSummary() const;
    [[nodiscard]] const std::vector<DetectionSummary>& detectionCandidates() const;
    // The passing patches of the last frame.
    [[nodiscard]] const std::vector<PatchRecord>& detectionPatches() const { return detector_.framePatches(); }
    // Source thread, or after it is joined. Marks the latest retained frame
    // and extends collection by the configured tail; no pixels are copied.
    bool saveNow(std::chrono::system_clock::time_point requestedAt);
    // Feature-104, source thread. A clip with the flash that the faint search
    // found: the one that has it already, the open one, or a new one. No pixels
    // are copied and no candidate is announced.
    [[nodiscard]] FaintClipAnswer saveFaint(const FaintFind& find);
    // Feature-148, source thread. The same for a faint streak. One that went on
    // brings its clip up to date. It is kept beside what the detector saw of the
    // same light, because it says more about the path.
    [[nodiscard]] FaintClipAnswer saveStreak(const FaintStreak& streak);
    [[nodiscard]] DetectionView detectionView() const;
    // Feature-26: the live detector, copied by auto-tune's K rows so they all
    // start from the same learned background.
    [[nodiscard]] const FlashDetector& detector() const { return detector_; }

    // Hands off a short clip when Stop interrupts collection.
    void finishPartial(std::string reason = "stream ended");

    [[nodiscard]] size_t bufferSize() const;
    [[nodiscard]] RingUsage historyUsage() const;
    // Source thread only. A clip is still collecting frames.
    [[nodiscard]] bool collectingClip() const { return collecting_; }
    // Any thread (Feature-95). The number of the last clip begun, and of the
    // clip still collecting frames or being handed over; zero without one.
    [[nodiscard]] uint64_t clipsBegun() const { return clipsBegun_.load(); }
    [[nodiscard]] uint64_t openClip() const { return openClip_.load(); }
    // Source thread, while a frame with a real flash is the last one.
    [[nodiscard]] FlashMoment flashMoment() const { return {clipsBegun(), momentFrame_.value_or(0)}; }

private:
    // Without history the clip starts empty and takes the next frames.
    void beginClip(const ClipTrigger& trigger, bool withHistory = true);
    // How many frames the open clip keeps, once it has been quiet for long
    // enough. The frames after them only wait for the faint search.
    [[nodiscard]] std::optional<size_t> endOfClip() const;
    // Hands the open clip over if it has ended: what comes now belongs to the next one.
    void endQuietClip();
    // Not older than the history that a clip with this first trigger wants.
    [[nodiscard]] bool inHistory(const Frame& frame, const ClipTrigger& trigger) const;
    void countFrames();
    void handOff(std::string reason);
    void rememberPeak(const Frame& frame);
    void followMoment(const Frame& frame);
    [[nodiscard]] ClipTrigger currentTrigger(const DetectionSummary& measured, const Frame& frame, bool continuation) const;
    // Why the open clip is full once this frame joins it; empty while not.
    [[nodiscard]] std::string fullReason(const Frame& frame, size_t addedBytes) const;
    // The observer's manual save still extends collection at this frame.
    [[nodiscard]] bool manualTailOpen(const Frame& frame) const;
    // That save, carried into the next clip at this frame.
    [[nodiscard]] ClipTrigger manualContinuation(const Frame& frame) const;
    // A trigger on a frame that is over already, with the picture's place then.
    [[nodiscard]] ClipTrigger pastTrigger(TriggerKind kind, const Frame& frame) const;
    [[nodiscard]] ClipTrigger faintTrigger(const FaintFind& find, const Frame& frame) const;
    [[nodiscard]] ClipTrigger streakTrigger(const FaintStreak& streak, const Frame& frame) const;
    // Adds the trigger that make returns for this frame to the clip that has the
    // frame, or begins a clip with it. Gone when no frame in memory is the one.
    [[nodiscard]] FaintClipAnswer saveAt(uint64_t frameIndex, std::chrono::system_clock::time_point time,
        const std::function<ClipTrigger(const Frame&)>& make);
    // The answer for a find that is the open clip's last trigger now.
    [[nodiscard]] FaintClipAnswer joined() const;

    FrameRingBuffer ring_;
    size_t lookBack_{0};
    MemoryBudget budget_;
    CaptureSettings captureSettings_;
    size_t maxClipBytes_;
    size_t maxHistoryBytes_;
    CandidateStarted onCandidate_;
    ClipReady onClip_;
    FlashDetector detector_;
    EventClip clip_;
    bool collecting_{false};
    std::atomic<uint64_t> clipsBegun_{0};
    std::atomic<uint64_t> openClip_{0};
    bool monitoring_{true};
    std::optional<ClipTrigger> manualTail_;

    std::chrono::nanoseconds lastFiringTime_{};
    std::optional<uint64_t> momentFrame_; // Of the open clip.
    std::chrono::nanoseconds lastFlashTime_{};
    // Feature-75: the detector's patches on the frames still in the ring.
    std::deque<FramePatches> patchHistory_;
    // Feature-104: where the picture stood on each frame still in the ring.
    struct FramePlace
    {
        uint64_t frameIndex;
        StabilizationState state;
        StabilizationMethod method;
        double dx, dy, stepDx, stepDy;
        int sensorDx, sensorDy;
    };
    std::deque<FramePlace> placeHistory_;
    // Feature-104: the clips handed over whose last frame is still in the ring.
    struct EndedClip
    {
        uint64_t lastFrame;
        std::vector<ClipTrigger> triggers;
        uint64_t number;
    };
    std::deque<EndedClip> endedClips_;
    void rememberFrame(const Frame& frame);
    void addClipRecords(uint64_t first, uint64_t last);
};
