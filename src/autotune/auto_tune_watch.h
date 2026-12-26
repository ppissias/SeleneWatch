#pragma once

#include "autotune/auto_tune.h"
#include "core/blip.h"
#include "detection/flash_detector.h"
#include "detection/noise_level.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

// Feature-26: what one auto-tune measurement is asked to do.
struct TuneWatchRequest
{
    enum class Kind
    {
        Brightness,   // The camera step: the area's brightness.
        Noise,        // How high the noise reaches, for K and the minimum patch (Feature-109).
        FlashCheck    // Whether the live detector finds a marked test flash.
    };
    Kind kind{Kind::Brightness};
    double seconds{2};
    TuneArea area;
    bool brightest{false};
    // The detection settings the watch is bound to: a change cancels it.
    DetectionSettings settings;
    // FlashCheck: the flash the session injects once the stream has settled.
    BlipSettings flash;
    // Feature-62: offline replay has no live camera frame deadline, so the
    // noise is measured on every frame, however long that takes.
    bool offline{false};
};

// What a measurement found so far, or at its end.
struct TuneWatchStatus
{
    enum class State { Idle, Waiting, Measuring, Finished, Cancelled };
    State state{State::Idle};
    uint64_t id{0};
    TuneWatchRequest::Kind kind{TuneWatchRequest::Kind::Brightness};
    double requestedSeconds{0};
    // Why it waits, or why it stopped.
    std::string note;
    double progress{0};
    uint64_t frames{0};
    double seconds{0};
    // The median over the measured frames; none without samples.
    std::optional<BrightnessSample> brightness;
    // Noise, once finished: empty when too few frames were measured.
    std::vector<NoiseLevel> noiseLevels;
    // FlashCheck.
    std::optional<bool> recovered;
    std::string checkText;
};

// Feature-26: one auto-tune measurement, run on the source thread.
//
// The window starts, cancels and reads it on its own thread. The session
// feeds it each frame in Preview, after the live detector has analysed and
// learned from that frame. It never changes a frame or a setting:
// - Brightness measures the area's brightness on every frame.
// - Noise runs a copy of the live detector, starting from the background it
//   has learned, and measures on it how high the noise reaches
//   (NoiseLevelMeter). Live it leaves out frames when it would take more than
//   half of the time. It needs room in the processing reserve of the RAM ceiling.
// - FlashCheck asks the session to inject one marked test flash, and watches
//   whether the live detector finds it at its place and time.
// It waits for the camera to settle and the detector to learn before it
// measures, and stops when its settings, the mode or the camera change.
class AutoTuneWatch
{
public:
    // Context thread. Replaces any measurement in progress; returns its id.
    uint64_t start(TuneWatchRequest request);
    // Any thread. Cancels the current measurement, if there is one.
    void cancel(const std::string& reason);
    [[nodiscard]] TuneWatchStatus status() const;
    // A measurement is pending, waiting or running.
    [[nodiscard]] bool busy() const { return busy_.load(); }

    // Source thread: what the session knows about this frame.
    struct Context
    {
        DetectionSettings settings;
        bool preview{true};
        bool settling{false};
        // Bytes of the processing reserve that the noise measurement may use.
        size_t spareBytes{0};
        FrameShift detectorShift; // Match the live detector's reference coordinates and recentering.
    };
    // Source thread, after the live detector learned from frame. Returns a
    // flash for the session to inject (FlashCheck), once.
    std::optional<BlipSettings> onFrame(const Frame& frame, const FlashDetector& live,
        const std::vector<DetectionSummary>& liveCandidates, const Context& context);
    // Source thread: the source ended or jumped (a loop). A measurement ends
    // with what it has, and says why.
    void sourceInterrupted(const std::string& reason);
    // Source thread, or while it is joined: the stream stopped.
    void stopped(const std::string& reason);
    // Source thread: whether the window should hear about a change now
    // (a new state, or a quarter of a second of progress).
    bool takeChanged(std::chrono::steady_clock::time_point now);
    // Source thread: a flash check has asked for its flash and not finished.
    [[nodiscard]] bool injecting() const { return injecting_; }

private:
    void begin(const Frame& frame, const FlashDetector& live, const Context& context);
    void measure(const Frame& frame, const std::vector<DetectionSummary>& liveCandidates,
        const Context& context);
    void finish(TuneWatchStatus::State state, const std::string& note);
    [[nodiscard]] bool currentRequestLocked() const;
    void publish();
    void measureNoise(const Frame& frame, const FrameShift& shift);

    mutable std::mutex mutex_;
    std::optional<TuneWatchRequest> pending_;
    // Visible to cancel() without reading the source thread's request_.
    std::optional<uint64_t> activeId_;
    TuneWatchStatus published_;
    uint64_t nextId_{1};
    std::atomic<bool> busy_{false};

    // Source thread only.
    std::optional<TuneWatchRequest> request_;
    TuneWatchStatus working_;
    std::vector<double> levels_, atZero_, atMax_;
    // Feature-34: Brightness also measures the area's temporal noise.
    TemporalNoise noise_;
    std::optional<std::chrono::nanoseconds> started_;
    std::chrono::nanoseconds lastTime_{};
    uint64_t lastIndex_{0};
    bool haveLast_{false};
    double interval_{0};
    bool changed_{false};
    std::chrono::steady_clock::time_point lastNotice_{};
    // Noise.
    std::unique_ptr<FlashDetector> noiseDetector_;
    std::optional<NoiseLevelMeter> meter_;
    std::chrono::nanoseconds nextNoiseFrame_{};
    // FlashCheck.
    bool injecting_{false};
    std::optional<uint64_t> flashFirst_, flashLast_;
    std::chrono::nanoseconds flashAsked_{};
};
