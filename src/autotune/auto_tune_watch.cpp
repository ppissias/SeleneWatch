#include "autotune/auto_tune_watch.h"
#include "core/statistics.h"
#include "core/sample_grid.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace {

// Whether the mask and the brightness limit leave the detector any pixel to test.
bool testsAnyPixel(const FlashDetector& detector, const Frame& frame)
{
    bool any = false;
    sampleGrid(frame.width, frame.height, 4096, [&](int x, int y) {
        const bool tested = detector.pixelNoise(static_cast<size_t>(y) * frame.width + x) > 0;
        any = any || tested;
        return tested;
    });
    return any;
}

} // namespace

uint64_t AutoTuneWatch::start(TuneWatchRequest request)
{
    std::lock_guard lock(mutex_);
    const uint64_t id = nextId_++;
    published_ = {};
    published_.state = TuneWatchStatus::State::Waiting;
    published_.id = id;
    published_.kind = request.kind;
    published_.requestedSeconds = request.seconds;
    published_.note = "Starting…";
    pending_ = std::move(request);
    busy_.store(true);
    return id;
}

void AutoTuneWatch::cancel(const std::string& reason)
{
    std::lock_guard lock(mutex_);
    if (!busy_.load()) return;
    pending_.reset();
    // Before the first frame there is no source work to drain.
    busy_.store(activeId_.has_value());
    if (published_.state == TuneWatchStatus::State::Waiting || published_.state == TuneWatchStatus::State::Measuring)
    {
        published_.state = TuneWatchStatus::State::Cancelled;
        published_.note = reason;
    }
}

TuneWatchStatus AutoTuneWatch::status() const
{
    std::lock_guard lock(mutex_);
    return published_;
}

std::optional<BlipSettings> AutoTuneWatch::onFrame(const Frame& frame, const FlashDetector& live,
    const std::vector<DetectionSummary>& liveCandidates, const Context& context)
{
    std::optional<std::string> cancelled;
    {
        std::lock_guard lock(mutex_);
        if (pending_)
        {
            request_ = std::move(*pending_);
            pending_.reset();
            working_ = published_;
            activeId_ = working_.id;
            noiseDetector_.reset();
            meter_.reset();
            nextNoiseFrame_ = {};
            levels_.clear(); atZero_.clear(); atMax_.clear();
            noise_ = {};
            started_ = {};
            haveLast_ = false;
            interval_ = 0;
            injecting_ = false;
            flashFirst_.reset(); flashLast_.reset();
            changed_ = true;
        }
        if (activeId_ && published_.state == TuneWatchStatus::State::Cancelled)
            cancelled = published_.note;
    }
    if (cancelled)
    {
        if (request_) finish(TuneWatchStatus::State::Cancelled, *cancelled);
        return std::nullopt;
    }
    if (!request_) return std::nullopt;

    // The stream's pace, for the detector's learning time and the frame budget.
    if (haveLast_ && frame.intervalTime() > lastTime_)
    {
        const double dt = std::chrono::duration<double>(frame.intervalTime() - lastTime_).count();
        interval_ = interval_ > 0 ? 0.9 * interval_ + 0.1 * dt : dt;
    }
    const bool looped = haveLast_ && frame.frameIndex <= lastIndex_;
    haveLast_ = true;
    lastTime_ = frame.intervalTime();
    lastIndex_ = frame.frameIndex;

    if (!context.preview)
    {
        finish(TuneWatchStatus::State::Cancelled, "Monitoring started: auto-tune measures only in Preview.");
        return std::nullopt;
    }
    DetectionSettings settings = context.settings;
    // The noise is measured at a K of its own, so the observer may move K meanwhile.
    if (request_->kind == TuneWatchRequest::Kind::Noise) settings.sigma = request_->settings.sigma;
    if (settings != request_->settings)
    {
        finish(TuneWatchStatus::State::Cancelled,
            "The detection settings changed during the measurement, so its results would not match them.");
        return std::nullopt;
    }
    if (!request_->area.fits(frame))
    {
        finish(TuneWatchStatus::State::Cancelled, "The frame size changed during the measurement.");
        return std::nullopt;
    }
    if (looped && working_.state == TuneWatchStatus::State::Measuring)
    {
        sourceInterrupted("the recording started again from its beginning");
        return std::nullopt;
    }
    if (context.detectorShift.referenceReset && working_.state == TuneWatchStatus::State::Measuring
        && request_->kind != TuneWatchRequest::Kind::Brightness)
    {
        const std::string reason = "Stabilization reset the detector reference during the measurement. Watch again.";
        finish(TuneWatchStatus::State::Cancelled, reason);
        return std::nullopt;
    }

    if (working_.state == TuneWatchStatus::State::Waiting)
    {
        if (context.settling)
        {
            working_.note = "Waiting for the camera to settle…";
            return std::nullopt;
        }
        if (request_->kind != TuneWatchRequest::Kind::Brightness)
        {
            // The copy starts from the live detector's background, so it
            // must have learned for a few of its time constants first.
            const DetectionSummary& summary = live.summary();
            const double needed = std::min(10.0, 3 * request_->settings.referenceTimeConstantSeconds);
            const double learned = static_cast<double>(summary.learningFrames) * (interval_ > 0 ? interval_ : 1.0 / 30);
            if (!summary.ready || learned < needed)
            {
                working_.note = std::format("Waiting for the detector to learn the background ({:.0f} of {:.0f} s)…",
                    std::min(learned, needed), needed);
                return std::nullopt;
            }
        }
        begin(frame, live, context);
        if (!request_) return std::nullopt;
        if (request_->kind == TuneWatchRequest::Kind::FlashCheck)
        {
            std::lock_guard lock(mutex_);
            if (!currentRequestLocked()) return std::nullopt;
            injecting_ = true;
            flashAsked_ = frame.intervalTime();
            return request_->flash;
        }
        // Brightness is measured from this frame; the noise from the next.
        if (request_->kind == TuneWatchRequest::Kind::Noise) return std::nullopt;
    }
    measure(frame, liveCandidates, context);
    return std::nullopt;
}

void AutoTuneWatch::begin(const Frame& frame, const FlashDetector& live, const Context& context)
{
    working_.state = TuneWatchStatus::State::Measuring;
    working_.note.clear();
    changed_ = true;
    if (request_->kind != TuneWatchRequest::Kind::Noise) return;

    if (!testsAnyPixel(live, frame))
    {
        finish(TuneWatchStatus::State::Cancelled, "There is nothing to measure: the mask and the brightness limit leave out every pixel.");
        return;
    }
    const size_t pixels = static_cast<size_t>(frame.width) * frame.height;
    bool room = context.spareBytes >= FlashDetector::workingBytes(pixels, request_->settings) + NoiseLevelMeter::workingBytes(pixels);
    if (room)
        try
        {
            noiseDetector_ = std::make_unique<FlashDetector>(live);
            DetectionSettings settings = request_->settings;
            settings.sigma = NoiseLevelMeter::kMeasuringSigma;
            settings.enhancedFlashes = false;
            settings.enhancedShadows = false;
            noiseDetector_->setSettings(settings);
            noiseDetector_->rearm();
            meter_.emplace(request_->settings);
        }
        catch (const MemoryLimitError&) { room = false; }
    if (!room) finish(TuneWatchStatus::State::Cancelled, "The RAM ceiling leaves no room for this measurement. Raise it and measure again.");
}

void AutoTuneWatch::measureNoise(const Frame& frame, const FrameShift& shift)
{
    if (shift.recenterX || shift.recenterY) noiseDetector_->recenterReference(shift.recenterX, shift.recenterY, frame, shift);
    if (!request_->offline && frame.intervalTime() < nextNoiseFrame_) return;
    const auto begun = std::chrono::steady_clock::now();
    noiseDetector_->analyze(frame, {}, shift);
    meter_->add(*noiseDetector_, frame);
    noiseDetector_->updateReference(frame);
    nextNoiseFrame_ = frame.intervalTime() + 2 * (std::chrono::steady_clock::now() - begun);
}

void AutoTuneWatch::measure(const Frame& frame, const std::vector<DetectionSummary>& liveCandidates, const Context& context)
{
    const FrameShift shift = context.detectorShift;
    const TuneWatchRequest& request = *request_;
    if (!started_) started_ = frame.intervalTime();
    ++working_.frames;
    const double frameSeconds = interval_ > 0 ? interval_ : 1.0 / 30;
    working_.seconds = std::chrono::duration<double>(frame.intervalTime() - *started_).count() + frameSeconds;
    working_.progress = request.seconds > 0 ? std::min(1.0, working_.seconds / request.seconds) : 1.0;

    switch (request.kind)
    {
    case TuneWatchRequest::Kind::Brightness:
        if (const auto sample = measureBrightness(frame, request.area, request.brightest))
        {
            levels_.push_back(sample->level);
            atZero_.push_back(sample->atZero);
            atMax_.push_back(sample->atMax);
            noise_.add(frame, request.area);
        }
        break;
    case TuneWatchRequest::Kind::Noise:
        try { measureNoise(frame, shift); }
        catch (const MemoryLimitError&)
        {
            finish(TuneWatchStatus::State::Cancelled, "The RAM ceiling was reached during the measurement.");
            return;
        }
        working_.frames = static_cast<uint64_t>(meter_->frames());
        working_.progress = std::min(working_.progress, meter_->frames() / static_cast<double>(NoiseLevelMeter::kLeastFrames));
        // A slow stream needs longer to deliver enough frames.
        if (meter_->frames() < NoiseLevelMeter::kLeastFrames) return;
        break;
    case TuneWatchRequest::Kind::FlashCheck:
    {
        if (frame.blip)
        {
            if (!flashFirst_) flashFirst_ = frame.frameIndex;
            flashLast_ = frame.frameIndex;
        }
        if (flashFirst_)
        {
            const BlipSettings& flash = request.flash;
            const int reach = static_cast<int>(std::ceil(flash.fwhm)) + 1;
            for (const DetectionSummary& c : liveCandidates)
            {
                if (c.change != ChangeKind::Rise && c.change != ChangeKind::LargeRise) continue;
                if (flash.x < c.boxX - reach || flash.x > c.boxX + c.boxWidth - 1 + reach
                    || flash.y < c.boxY - reach || flash.y > c.boxY + c.boxHeight - 1 + reach) continue;
                working_.recovered = true;
                working_.checkText = std::format("Caught: the detector at K {:.1f} found the test flash ({:.0f} ADU) "
                    "at its place, {} frame(s) after it began, at {:.1f} sigma.", request.settings.sigma, flash.amplitude,
                    frame.frameIndex - *flashFirst_, c.peakSigma);
                finish(TuneWatchStatus::State::Finished, {});
                return;
            }
            if (frame.frameIndex > *flashLast_ + 2)
            {
                working_.recovered = false;
                working_.checkText = std::format("Missed: the detector at K {:.1f} did not find the test flash ({:.0f} ADU) "
                    "at its place and time.", request.settings.sigma, flash.amplitude);
                finish(TuneWatchStatus::State::Finished, {});
                return;
            }
        }
        else if (frame.intervalTime() - flashAsked_ > std::chrono::seconds{3})
            finish(TuneWatchStatus::State::Cancelled, "The test flash was not injected; another flash may have been in progress.");
        return;
    }
    }

    if (working_.seconds >= request.seconds) finish(TuneWatchStatus::State::Finished, working_.note);
}

void AutoTuneWatch::finish(TuneWatchStatus::State state, const std::string& note)
{
    working_.state = state;
    working_.note = note;
    if (!levels_.empty())
        working_.brightness = BrightnessSample{upperMedian(levels_), upperMedian(atZero_), upperMedian(atMax_), levels_.size(),
            noise_.median().value_or(0)};
    if (meter_ && state == TuneWatchStatus::State::Finished)
    {
        working_.noiseLevels = meter_->levels(interval_ > 0 ? 1 / interval_ : 30);
        if (working_.noiseLevels.empty())
            working_.note += std::format("{}Only {} frames could be measured; at least {} are needed.",
                working_.note.empty() ? "" : " ", meter_->frames(), NoiseLevelMeter::kLeastFrames);
    }
    noiseDetector_.reset();
    meter_.reset();
    request_.reset();
    injecting_ = false;
    changed_ = true;
    std::lock_guard lock(mutex_);
    if (currentRequestLocked()) published_ = working_;
    activeId_.reset();
    busy_.store(pending_.has_value());
}

// A cancel or a restart can arrive while a frame is being measured.
bool AutoTuneWatch::currentRequestLocked() const
{
    return activeId_ == published_.id && published_.state != TuneWatchStatus::State::Cancelled;
}

void AutoTuneWatch::publish()
{
    std::lock_guard lock(mutex_);
    if (currentRequestLocked()) published_ = working_;
}

bool AutoTuneWatch::takeChanged(std::chrono::steady_clock::time_point now)
{
    const bool running = request_.has_value();
    if (!changed_ && !(running && now - lastNotice_ >= std::chrono::milliseconds{250})) return false;
    if (running) publish();
    changed_ = false;
    lastNotice_ = now;
    return true;
}

void AutoTuneWatch::sourceInterrupted(const std::string& reason)
{
    if (!request_) return;
    if (working_.state == TuneWatchStatus::State::Measuring && request_->kind != TuneWatchRequest::Kind::FlashCheck)
        finish(TuneWatchStatus::State::Finished, std::format("Ended early: {}. It covered {:.1f} s of the {:.0f} s asked for.",
            reason, working_.seconds, request_->seconds));
    else if (working_.state == TuneWatchStatus::State::Waiting)
        finish(TuneWatchStatus::State::Cancelled, "Stopped while the detector was still learning the background: " + reason + ".");
    else finish(TuneWatchStatus::State::Cancelled, "Stopped: " + reason + ".");
}

void AutoTuneWatch::stopped(const std::string& reason)
{
    {
        std::lock_guard lock(mutex_);
        pending_.reset();
    }
    if (request_) finish(TuneWatchStatus::State::Cancelled, "Stopped: " + reason + ".");
    std::lock_guard lock(mutex_);
    if (published_.state == TuneWatchStatus::State::Waiting || published_.state == TuneWatchStatus::State::Measuring)
    {
        published_.state = TuneWatchStatus::State::Cancelled;
        published_.note = "Stopped: " + reason + ".";
    }
    busy_.store(false);
}
