#include "autotune/auto_tune_watch.h"
#include "core/sample_grid.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace {

double median(std::vector<double> values)
{
    if (values.empty()) return 0;
    const auto middle = values.begin() + static_cast<ptrdiff_t>(values.size() / 2);
    std::nth_element(values.begin(), middle, values.end());
    return *middle;
}
// The median noise the detector uses for the area's pixels, in native ADU.
double areaNoise(const FlashDetector& detector, const TuneArea& area, const Frame& frame)
{
    std::vector<double> noise;
    sampleGrid(frame.width, frame.height, 4096, [&](int x, int y) {
        const size_t i = static_cast<size_t>(y) * frame.width + x;
        if (!area.wholeFrame() && !area.inside[i]) return false;
        const double n = detector.pixelNoise(i);
        if (n <= 0) return false;
        noise.push_back(n);
        return true;
    });
    return median(std::move(noise));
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
            rows_.clear();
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
    if (context.settings != request_->settings)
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
        for (Row& row : rows_) row.result.stopped = reason;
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
            // The copies start from the live detector's background, so it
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
        // Brightness is measured from this frame; the K rows from the next.
        if (request_->kind == TuneWatchRequest::Kind::Sensitivity) return std::nullopt;
    }
    measure(frame, live, liveCandidates, context);
    return std::nullopt;
}

void AutoTuneWatch::begin(const Frame& frame, const FlashDetector& live, const Context& context)
{
    working_.state = TuneWatchStatus::State::Measuring;
    working_.note.clear();
    working_.format = frame.format;
    working_.significantBits = frame.significantBits;
    changed_ = true;
    if (request_->kind != TuneWatchRequest::Kind::Sensitivity) return;

    const TuneArea& area = request_->area;
    if (!area.wholeFrame() && std::none_of(area.inside.begin(), area.inside.end(), [](uint8_t v) { return v != 0; }))
    {
        finish(TuneWatchStatus::State::Cancelled, "The mask covers the whole frame: there is nothing to watch.");
        return;
    }
    working_.areaNoiseAdu = areaNoise(live, area, frame);
    const size_t wanted = request_->kValues.size();
    const size_t pixels = static_cast<size_t>(frame.width) * frame.height;
    const size_t perRow = std::max<size_t>(1, FlashDetector::workingBytes(pixels, request_->settings));
    // The live detector already takes its time; the copies share what is left
    // of seven tenths of a frame. Offline replay skips the frame-time cap.
    size_t byTime = wanted;
    const double processing = live.summary().processingMs;
    if (!request_->offline && processing > 0 && interval_ > 0)
        byTime = static_cast<size_t>(std::max(0.0, std::floor(0.7 * interval_ * 1000 / processing) - 1));
    const size_t byMemory = context.spareBytes / perRow;
    const size_t count = std::min({wanted, byTime, byMemory});
    std::string limit = byMemory < std::min(wanted, byTime) ? "the RAM ceiling's processing reserve" : "the time each frame leaves";
    for (size_t i = 0; i < count; ++i)
    {
        try
        {
            auto copy = std::make_unique<FlashDetector>(live);
            DetectionSettings settings = request_->settings;
            settings.sigma = request_->kValues[i];
            copy->setSettings(settings);
            copy->rearm();
            Row row;
            row.detector = std::move(copy);
            row.result.k = settings.sigma;
            rows_.push_back(std::move(row));
        }
        catch (const MemoryLimitError&)
        {
            limit = "the RAM ceiling";
            break;
        }
    }
    if (rows_.empty())
    {
        working_.liveOnly = true;
        Row row;
        row.result.k = request_->settings.sigma;
        rows_.push_back(std::move(row));
        working_.note = std::format("Only the current K was measured: {} leaves no room for more detectors. "
            "Use Try K for another value.", limit);
    }
    else if (rows_.size() < wanted)
        working_.note = std::format("{} of {} K values were compared: {} leaves no room for more.", rows_.size(), wanted, limit);
}

void AutoTuneWatch::record(KRowResult& result, const FlashDetector& detector,
    const std::vector<DetectionSummary>& candidates)
{
    if (detector.summary().patchSearchLimited || detector.summary().flash.limited || detector.summary().motionSkipped)
        ++result.limitedFrames;
    for (const DetectionSummary& c : candidates)
    {
        ++result.events;
        if (result.kept.size() < KRowResult::kMaxKept)
            result.kept.push_back({c.frameIndex, c.time, c.change, c.boxX, c.boxY, c.boxWidth, c.boxHeight, c.brightPixels, c.peakSigma});
    }
}

void AutoTuneWatch::measure(const Frame& frame, const FlashDetector& live, const std::vector<DetectionSummary>& liveCandidates,
    const Context& context)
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
    case TuneWatchRequest::Kind::Sensitivity:
        for (Row& row : rows_)
        {
            if (!row.result.stopped.empty()) continue;
            if (!row.detector)
                record(row.result, live, liveCandidates);
            else
            {
                try
                {
                    if (shift.recenterX || shift.recenterY)
                        row.detector->recenterReference(shift.recenterX, shift.recenterY, frame, shift);
                    if (context.publishedFrame) row.detector->analyze(context.publishedFrame, {}, shift);
                    else row.detector->analyze(frame, {}, shift);
                    record(row.result, *row.detector, row.detector->candidates());
                    row.detector->updateReference(frame);
                }
                catch (const MemoryLimitError&)
                {
                    row.result.stopped = "Stopped: the RAM ceiling was reached.";
                    row.detector.reset();
                    continue;
                }
            }
            ++row.result.frames;
            row.result.seconds = working_.seconds;
        }
        // The area's brightness too, on every fifth frame.
        if (working_.frames % 5 == 1)
            if (const auto sample = measureBrightness(frame, request.area, request.brightest))
            {
                levels_.push_back(sample->level);
                atZero_.push_back(sample->atZero);
                atMax_.push_back(sample->atMax);
            }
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

    if (working_.seconds >= request.seconds)
    {
        if (request.kind == TuneWatchRequest::Kind::Sensitivity)
            working_.areaNoiseAdu = areaNoise(live, request.area, frame);
        finish(TuneWatchStatus::State::Finished, working_.note);
    }
    else if (request.kind == TuneWatchRequest::Kind::Sensitivity && std::all_of(rows_.begin(), rows_.end(),
        [](const Row& row) { return !row.result.stopped.empty(); }))
        finish(TuneWatchStatus::State::Finished, "Every K row stopped early: the RAM ceiling was reached.");
}

void AutoTuneWatch::finish(TuneWatchStatus::State state, const std::string& note)
{
    working_.state = state;
    working_.note = note;
    if (!levels_.empty())
        working_.brightness = BrightnessSample{median(levels_), median(atZero_), median(atMax_), levels_.size(),
            noise_.median().value_or(0)};

    working_.rows.clear();
    for (const Row& row : rows_) working_.rows.push_back(row.result);
    rows_.clear();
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
    working_.rows.clear();
    for (const Row& row : rows_) working_.rows.push_back(row.result);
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
