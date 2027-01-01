#include "timelapse/timelapse_session.h"

#include "timelapse/burst_tiles.h"
#include "recording/output_paths.h"

#include "recording/metadata_text.h"
#include "recording/ser_writer.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QSaveFile>
#include <QtCore/QMetaObject>
#include <QtCore/QScopeGuard>
#include <QtCore/QTextStream>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <opencv2/core.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <algorithm>
#include <cctype>
#include <cmath>

namespace {

constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;

QString captureTimeFields(std::chrono::system_clock::time_point time, bool known)
{
    const QString utc = "utc=" + captureUtcText(time, known);
    return known ? utc : utc + " relative_s=" + sourceOffsetText(time);
}

std::optional<double> parseOptionalDouble(const std::string& text)
{
    if (text.empty()) return std::nullopt;
    try
    {
        size_t idx = 0;
        const double val = std::stod(text, &idx);
        if (idx == 0 || !std::isfinite(val)) return std::nullopt;
        return val;
    }
    catch (...)
    {
        return std::nullopt;
    }
}

// Parses exposure text with explicit unit awareness:
// - Live cameras format as "<N> us" (microseconds)
// - Playback logs (FireCapture) format as "<N>ms", "<N>s", or "<N>us"
double parseExposureSeconds(const std::string& text)
{
    if (text.empty()) return 0.0;
    try
    {
        size_t idx = 0;
        const double val = std::stod(text, &idx);
        if (idx == 0 || !std::isfinite(val) || val <= 0.0) return 0.0;

        while (idx < text.size() && std::isspace(static_cast<unsigned char>(text[idx])))
            ++idx;
        std::string unit;
        for (size_t i = idx; i < text.size() && unit.size() < 8; ++i)
        {
            const unsigned char ch = static_cast<unsigned char>(text[i]);
            if (std::isspace(ch) || ch == '(' || ch == ',' || ch == ';') break;
            unit.push_back(static_cast<char>(std::tolower(ch)));
        }

        // UTF-8 micro sign U+00B5 (0xC2 0xB5) or Greek mu U+03BC (0xCE 0xBC) + "s".
        const bool isMicro = unit == "us" || unit == "usec" || unit == "usecs"
            || unit == "\xc2\xb5s" || unit == "\xce\xbcs";
        if (isMicro) return val * 1e-6;
        if (unit == "ms" || unit == "msec" || unit == "msecs") return val * 1e-3;
        if (unit == "s" || unit == "sec" || unit == "secs") return val;
        // Bare number without unit: treat as milliseconds for backwards compatibility.
        return val * 1e-3;
    }
    catch (...)
    {
        return 0.0;
    }
}

} // namespace

TimelapseSession::TimelapseSession(QObject* context, Config config)
    : context_(context)
    , config_(std::move(config))
    , useSourceTime_(!config_.stream.playback.empty())
{
    if (!config_.freeSpace) config_.freeSpace = freeBytesAt;

    if (config_.settings.preset == TimelapsePreset::FixedCamera)
    {
        config_.settings.lunarAnchor.reset();
        config_.lockRegion.reset();
    }
    if (config_.settings.region && config_.settings.region->isValid())
    {
        effectiveCropRoi_ = config_.settings.region;
    }
    else if (config_.settings.cropToLock && config_.lockRegion)
    {
        const LockRegion& lr = *config_.lockRegion;
        const int padX = std::max(32, lr.width / 2);
        const int padY = std::max(32, lr.height / 2);
        effectiveCropRoi_ = QRect(std::max(0, lr.x - padX), std::max(0, lr.y - padY),
            lr.width + 2 * padX, lr.height + 2 * padY);
    }

    // The anchor in the pixels of the stacks, which the crop may have cut out.
    std::optional<QRect> anchor = config_.settings.lunarAnchor;
    if (anchor && effectiveCropRoi_) anchor->translate(-effectiveCropRoi_->topLeft());
    registration_ = StackRegistration(config_.settings.preset, anchor);

    shortExposure_ = cameraExposure_ = config_.stream.liveExposureSeconds;

    const QString stamp = utcStamp(std::chrono::system_clock::now());
    sessionDir_ = createUniqueOutputFolder(config_.timelapsesRoot, stamp, initError_);
    bool dirsOk = !sessionDir_.isEmpty()
        && QDir(sessionDir_).mkdir("stacks")
        && (!config_.settings.twoExposures() || QDir(sessionDir_).mkdir("stacks_long"))
        && (!config_.settings.saveRawSer || QDir(sessionDir_).mkdir("raw"));
    if (!dirsOk)
    {
        initError_ = QString("Could not create time-lapse session folder under %1")
            .arg(QDir::toNativeSeparators(config_.timelapsesRoot));
        accepting_.store(false);
        status_.active = false;
        status_.stopReason = initError_;
        workerFinished_ = true;
        return;
    }

    QString error;
    (void)saveProfileJson(QDir(sessionDir_).filePath("sharpening_profile.json"),
        sharpeningForPreset(SharpeningPreset::Off), defaultTimelapseTone(config_.settings.preset), error);

    status_.active = true;
    status_.sessionDir = sessionDir_;

    worker_ = std::jthread([this](std::stop_token stopToken) { workerLoop(stopToken); });
}

TimelapseSession::~TimelapseSession()
{
    stop("the program closed");
    waitFinished();
}

void TimelapseSession::setStackDelay(std::chrono::milliseconds delay)
{
    std::lock_guard lock(mutex_);
    stackDelay_ = delay;
}

void TimelapseSession::setBeforeStackForTests(std::function<void(int periodIndex)> hook)
{
    std::lock_guard lock(mutex_);
    beforeStackForTests_ = std::move(hook);
}

bool TimelapseSession::budgetHasRoomFor(size_t bytes) const
{
    const MemoryUsage mem = config_.memory.usage();
    const size_t allowed = mem.limit / 100 * kBudgetHeadroomPercent;
    return mem.used <= allowed && bytes <= allowed - mem.used;
}

bool TimelapseSession::tryReserveBurstMemory(size_t bytes)
{
    if (bytes == 0) return true;
    // Check-then-acquire is not atomic, but only this (source) thread adds burst
    // bytes; a concurrent camera allocation can at most use part of the headroom.
    return budgetHasRoomFor(bytes) && config_.memory.acquire(bytes);
}

// A full-frame copy owned by the time-lapse, so the camera's pooled frame goes
// straight back for reuse. The copy's pixels are charged to the session budget
// by its allocator; nullptr when the headroom or the ceiling refuses it.
FramePtr TimelapseSession::copyRawFrame(const Frame& frame) const
{
    if (!budgetHasRoomFor(frame.data.size())) return {};
    try
    {
        auto copy = std::make_shared<Frame>(config_.memory);
        copy->width = frame.width;
        copy->height = frame.height;
        copy->format = frame.format;
        copy->significantBits = frame.significantBits;
        copy->alignment = frame.alignment;
        copy->bayer = frame.bayer;
        copy->frameIndex = frame.frameIndex;
        copy->timestamp = frame.timestamp;
        copy->timestampKnown = frame.timestampKnown;
        copy->steadyTimestamp = frame.steadyTimestamp;
        copy->replayed = frame.replayed;
        copy->fallbackTiming = frame.fallbackTiming;
        copy->blip = frame.blip;
        copy->syntheticFlash = frame.syntheticFlash;
        copy->testSource = frame.testSource;
        copy->sourceDroppedFrames = frame.sourceDroppedFrames;
        copy->data.assign(frame.data.begin(), frame.data.end());
        return copy;
    }
    catch (const MemoryLimitError&) { return {}; }
    catch (const std::bad_alloc&) { return {}; }
}

bool TimelapseSession::keepBurstFrame(const Frame& source, RawBurstFrame& candidate, size_t cap)
{
    const size_t bytes = candidate.storageBytes();
    // The old entry remains intact and charged until both copies succeed.
    if (!tryReserveBurstMemory(bytes)) return false;
    const auto minCmp = [](const RawBurstFrame& a, const RawBurstFrame& b) {
        return a.sharpness > b.sharpness;
    };
    try
    {
        if (config_.settings.saveRawSer)
        {
            candidate.rawFullFrame = copyRawFrame(source);
            if (!candidate.rawFullFrame)
            {
                releaseBurstMemory(bytes);
                return false;
            }
        }
        candidate.copyPixels(source);
        if (currentHeap_.size() < cap) currentHeap_.push_back(std::move(candidate));
        else
        {
            std::pop_heap(currentHeap_.begin(), currentHeap_.end(), minCmp);
            const size_t oldBytes = currentHeap_.back().data.size();
            currentHeap_.back() = std::move(candidate);
            currentBurstBytes_ -= oldBytes;
            releaseBurstMemory(oldBytes);
        }
    }
    catch (const std::bad_alloc&)
    {
        releaseBurstMemory(bytes);
        return false;
    }
    currentBurstBytes_ += bytes;
    std::push_heap(currentHeap_.begin(), currentHeap_.end(), minCmp);
    return true;
}

void TimelapseSession::releaseBurstMemory(size_t bytes)
{
    if (bytes > 0) config_.memory.release(bytes);
}

void TimelapseSession::discardCurrentBurstLocked()
{
    currentHeap_.clear();
    releaseBurstMemory(currentBurstBytes_);
    currentBurstBytes_ = 0;
    collecting_ = false;
    currentCaptured_ = 0;
    currentRamRefused_ = 0;
    currentLight_.clear();
}

bool TimelapseSession::cameraReady(bool longExposure, double tSec) const
{
    const bool cameraIsLong = std::abs(cameraExposure_ - config_.settings.longExposureSeconds) < std::abs(cameraExposure_ - shortExposure_);
    return cameraIsLong == longExposure && tSec >= settledAtSec_;
}

void TimelapseSession::askForNextExposureLocked(double tSec)
{
    // A burst that was skipped keeps its time, so that the one after it is not early.
    if (collecting_ || (currentSlot_ >= 0 && tSec < burstSlot(config_.settings, currentSlot_).end)) return;
    const bool longNext = burstSlot(config_.settings, currentSlot_ + 1).longExposure;
    if (cameraReady(longNext, std::numeric_limits<double>::infinity())) return;
    const double wanted = longNext ? config_.settings.longExposureSeconds : shortExposure_;
    if (askedExposure_ == wanted && tSec - askedAtSec_ < kAskAgainSeconds) return;
    askedExposure_ = wanted;
    askedAtSec_ = tSec;
    if (config_.requestExposure) (void)config_.requestExposure(wanted);
}

void TimelapseSession::exposureChanged(double seconds, std::chrono::duration<double> settling,
    std::chrono::steady_clock::time_point now)
{
    std::lock_guard collectorLock(collectorMutex_);
    if (!config_.settings.twoExposures()) return;
    // Nobody asks during a burst. If it happens all the same, the frames before it are good.
    if (accepting_.load()) finishCurrentWindowLocked(/*allowAfterStop=*/false);
    cameraExposure_ = seconds;
    askedExposure_.reset();
    settledAtSec_ = (clockStarted_ ? std::chrono::duration<double>(now - startSteady_).count() : 0.0) + settling.count();
}

// Adds up what stands above a fixed level: with a longer exposure it is always more. The
// level is a quarter of the planet's brightness in the first frame.
double TimelapseSession::lightOf(const Frame& frame)
{
    const auto sum = [this](const auto* codes, size_t count) {
        if (count < 100) return 0.0;
        if (!lightLevel_)
        {
            std::vector<size_t> histogram(65536, 0);
            for (size_t i = 0; i < count; ++i) ++histogram[codes[i]];
            const auto brightness = [&](size_t rank) {
                size_t code = 0;
                for (size_t seen = histogram[0]; seen <= rank; seen += histogram[code]) ++code;
                return static_cast<double>(code);
            };
            const double background = brightness(count / 2);
            // A few hot pixels are not the planet.
            lightLevel_ = background + 0.25 * (brightness(count - 8) - background);
        }
        const auto level = static_cast<uint32_t>(*lightLevel_);
        uint64_t light = 0;
        for (size_t i = 0; i < count; ++i) light += codes[i] > level ? codes[i] - level : 0u;
        return static_cast<double>(light);
    };
    if (frame.format == PixelFormat::Mono16)
        return sum(reinterpret_cast<const uint16_t*>(frame.data.data()), frame.data.size() / 2);
    return sum(frame.data.data(), frame.data.size());
}

uint64_t TimelapseSession::leaveOutWrongExposureLocked(bool longExposure)
{
    if (currentLight_.empty()) return 0;
    std::vector<double> lights;
    for (const auto& [index, light] : currentLight_) lights.push_back(light);
    const auto middle = lights.begin() + static_cast<std::ptrdiff_t>(lights.size() / 2);
    std::nth_element(lights.begin(), middle, lights.end());
    const double own = *middle;
    const double other = longExposure ? shortLight_ : longLight_;
    // A long burst that is no brighter than the short one before it: the camera still had the
    // short exposure, or a cloud came. Either way it does not show what its file would say.
    const bool fits = other <= 0 || (longExposure ? own > 1.1 * other : 1.1 * own < other);
    std::vector<uint64_t> wrong;
    // Nothing to compare with before the first change. Exposures that look nearly alike are
    // told apart as whole bursts only.
    const double limit = std::sqrt(own * other);
    const bool eachFrame = own > 0 && other > 0 && std::max(own, other) >= 1.3 * std::min(own, other);
    for (const auto& [index, light] : currentLight_)
        if (!fits || (eachFrame && (light > limit) != (own > limit))) wrong.push_back(index);
    if (fits) (longExposure ? longLight_ : shortLight_) = own;
    if (wrong.empty()) return 0;
    size_t bytes = 0;
    std::erase_if(currentHeap_, [&](const RawBurstFrame& frame) {
        if (!std::binary_search(wrong.begin(), wrong.end(), frame.frameIndex)) return false;
        bytes += frame.data.size();
        return true;
    });
    releaseBurstMemory(bytes);
    currentBurstBytes_ -= bytes;
    currentCaptured_ -= wrong.size();
    return wrong.size();
}

QString TimelapseSession::burstFields(int period, bool longExposure) const
{
    return QString("period=%1").arg(period)
        + (config_.settings.twoExposures() ? QString(" exposure=") + (longExposure ? "long" : "short") : QString());
}

TimelapseWork TimelapseSession::onFrame(const FramePtr& frame, bool transitClipBusy, bool settling)
{
    if (!accepting_.load(std::memory_order_acquire) || !frame) return TimelapseWork::Idle;

    {
        std::lock_guard collectorLock(collectorMutex_);
        if (!accepting_.load(std::memory_order_relaxed)) return TimelapseWork::Idle;

        if (!clockStarted_)
        {
            if (settling) return TimelapseWork::Idle;
            clockStarted_ = true;
            startSteady_ = frame->steadyTimestamp != std::chrono::steady_clock::time_point{}
                ? frame->steadyTimestamp : std::chrono::steady_clock::now();
            startSourceUtc_ = frame->timestamp;
            startWallUtc_ = std::chrono::system_clock::now();
        }

        const double tSec = useSourceTime_
            ? std::max(0.0, std::chrono::duration<double>(frame->timestamp - startSourceUtc_).count())
            : std::max(0.0, std::chrono::duration<double>(
                (frame->steadyTimestamp != std::chrono::steady_clock::time_point{}
                    ? frame->steadyTimestamp : std::chrono::steady_clock::now()) - startSteady_).count());

        if (collecting_ && tSec >= windowEndSec_)
            finishCurrentWindowLocked(/*allowAfterStop=*/false);

        startNextWindowIfDueLocked(tSec, frame->timestamp, frame->timestampKnown, transitClipBusy);
        if (config_.settings.twoExposures()) askForNextExposureLocked(tSec);

        if (collecting_)
        {
            std::optional<QRect> qualityRoi;
            if (config_.settings.lunarAnchor && config_.settings.lunarAnchor->isValid())
                qualityRoi = config_.settings.lunarAnchor;
            else if (config_.lockRegion)
                qualityRoi = QRect(config_.lockRegion->x, config_.lockRegion->y,
                    config_.lockRegion->width, config_.lockRegion->height);

            RawBurstFrame captured;
            try
            {
                captured = scoreRawBurstFrame(*frame, effectiveCropRoi_, qualityRoi);
            }
            catch (...)
            {
                // Never allow an allocation/scoring failure in time-lapse collection
                // to escape onto the camera acquisition thread.
                captured = {};
            }

            if (captured.width > 0 && captured.height > 0)
            {
                ++currentCaptured_;
                windowEndUtc_ = frame->timestamp;
                if (config_.settings.twoExposures()) currentLight_.emplace_back(frame->frameIndex, lightOf(*frame));
                // Of the long exposure every frame counts: the sharpness of a burnt-out disk says little.
                const size_t cap = static_cast<size_t>(burstSlot(config_.settings, currentSlot_).longExposure
                    ? TimelapseSettings::kMaxFramesCap
                    : std::clamp(config_.settings.maxFramesPerPeriod, 1, TimelapseSettings::kMaxFramesCap));
                if (currentHeap_.size() < cap || captured.sharpness > currentHeap_.front().sharpness)
                {
                    if (!keepBurstFrame(*frame, captured, cap)) ++currentRamRefused_;
                }
            }
        }

        // Update lightweight timing telemetry under lock without allocating.
        {
            std::lock_guard lock(mutex_);
            status_.elapsedSeconds = tSec;
            status_.nextBurstInSeconds = collecting_ ? 0.0
                : std::max(0.0, burstSlot(config_.settings, currentSlot_ + 1).start - tSec);
        }
        if (collecting_) return TimelapseWork::Capturing;
        return stackingOrQueued() ? TimelapseWork::Stacking : TimelapseWork::Idle;
    }
}

bool TimelapseSession::stackingOrQueued() const
{
    std::lock_guard lock(mutex_);
    return stacking_ || pendingJob_.has_value();
}

void TimelapseSession::skipSlot(int number, std::chrono::system_clock::time_point utc, bool timestampKnown,
    const QString& reason, uint64_t ramRefused)
{
    currentSlot_ = number;
    const BurstSlot slot = burstSlot(config_.settings, number);
    TimelapseStatus snap;
    {
        std::lock_guard lock(mutex_);
        ++status_.periodsSkipped;
        ++consecutiveSkips_;
        status_.overloadWarning = true;
        overloadWarningText_ = QString("Stack skipped (%1 skipped; %2).").arg(status_.periodsSkipped).arg(reason);
        skippedLogs_.push_back(QString("skip %1 %2 reason=\"%3\"")
            .arg(burstFields(slot.period, slot.longExposure), captureTimeFields(utc, timestampKnown), reason));
        if (ramRefused > 0) skippedLogs_.back() += QString(" ram_refused=%1").arg(ramRefused);
        refreshWarningTextLocked();
        snap = status_;
    }
    postStatusSnapshot(std::move(snap));
}

void TimelapseSession::startNextWindowIfDueLocked(double tSec, std::chrono::system_clock::time_point utcNow,
    bool timestampKnown, bool transitClipBusy)
{
    if (collecting_ || !accepting_.load(std::memory_order_relaxed)) return;

    // The number of the burst that is due. With one exposure, that is the period.
    const int k = burstSlotDue(config_.settings, tSec);
    if (k <= currentSlot_) return;

    const BurstSlot slot = burstSlot(config_.settings, k);
    if (config_.settings.twoExposures() && !slot.longExposure && config_.settings.stopKind == StopConditionKind::StackCount)
    {
        // The worker ends the time-lapse after the last long stack. If that one was lost, nothing new begins all the same.
        std::lock_guard lock(mutex_);
        if (status_.stacksCompleted >= config_.settings.targetStacks)
        {
            accepting_.store(false);
            requestStopLocked("target stack count reached", /*discardPending=*/false);
            cv_.notify_all();
            return;
        }
    }
    double kWindowEnd = slot.end;
    const bool waitingForTransit = config_.settings.watchTransits && (transitClipBusy || deferredSlot_ == k);
    const bool waitingForCamera = config_.settings.twoExposures() && !cameraReady(slot.longExposure, tSec);

    // Record any intermediate periods skipped due to stalls or timestamp jumps
    // (capped at 1000 entries to guard against malformed timestamps).
    const int firstMissed = currentSlot_ + 1;
    const int lastMissed = (!waitingForTransit && tSec >= kWindowEnd) ? k : (k - 1);
    if (lastMissed >= firstMissed)
    {
        const int logCount = std::min(lastMissed - firstMissed + 1, 1000);
        TimelapseStatus snap;
        {
            std::lock_guard lock(mutex_);
            status_.periodsSkipped += logCount;
            consecutiveSkips_ += logCount;
            status_.overloadWarning = true;
            overloadWarningText_ = QString("Capture window missed (%1 skipped).").arg(status_.periodsSkipped);
            for (int m = firstMissed; m < firstMissed + logCount; ++m)
            {
                const BurstSlot missed = burstSlot(config_.settings, m);
                skippedLogs_.push_back(QString("skip %1 %2 reason=\"%3\"")
                    .arg(burstFields(missed.period, missed.longExposure), captureTimeFields(utcNow, timestampKnown),
                        m == deferredSlot_ ? "transit clip occupied burst grace"
                        : m == k && waitingForCamera ? "exposure change not finished" : "window missed"));
            }
            refreshWarningTextLocked();
            snap = status_;
        }
        currentSlot_ = lastMissed;
        postStatusSnapshot(std::move(snap));
    }

    if (waitingForTransit)
    {
        constexpr double graceSeconds = 5;
        const double latestStart = slot.start
            + std::min(graceSeconds, config_.settings.intervalSeconds - config_.settings.captureWindowSeconds);
        if (tSec > latestStart + 1e-9 || (transitClipBusy && tSec >= latestStart - 1e-9))
        {
            skipSlot(k, utcNow, timestampKnown, "transit clip occupied burst grace");
            return;
        }
        if (transitClipBusy)
        {
            deferredSlot_ = k;
            return;
        }
        kWindowEnd = tSec + config_.settings.captureWindowSeconds;
    }
    else if (tSec >= kWindowEnd || waitingForCamera) return;

    // Pre-capture overload skip gate: skip period k immediately if the depth-1
    // pending slot is still occupied or memory is already tight.
    bool overload = false;
    {
        std::lock_guard lock(mutex_);
        overload = pendingJob_.has_value() || (config_.settings.watchTransits && stacking_);
    }
    if (!overload && config_.beforeBurst) config_.beforeBurst();
    const MemoryUsage mem = config_.memory.usage();
    const bool memTight = mem.limit > 0 && mem.used >= (mem.limit * 9) / 10;

    if (overload || memTight)
    {
        skipSlot(k, utcNow, timestampKnown, overload ? "processing overload" : "memory limit");
        return;
    }

    currentSlot_ = k;
    collecting_ = true;
    windowStartSec_ = slot.start;
    windowEndSec_ = kWindowEnd;
    windowStartUtc_ = utcNow;
    windowEndUtc_ = utcNow;
    windowRecordedAtUtc_ = std::chrono::system_clock::now();
    windowTimestampKnown_ = timestampKnown;
    currentCaptured_ = 0;
    currentRamRefused_ = 0;
    currentHeap_.clear();
    currentBurstBytes_ = 0;
    currentLight_.clear();
}

void TimelapseSession::finishCurrentWindowLocked(bool allowAfterStop)
{
    if (!collecting_) return;
    collecting_ = false;
    const BurstSlot slot = burstSlot(config_.settings, currentSlot_);
    const uint64_t wrongExposure = leaveOutWrongExposureLocked(slot.longExposure);
    if (currentCaptured_ == 0 || currentHeap_.empty())
    {
        // A window can start below the memory cutoff yet have no room for even one frame.
        if (currentRamRefused_ > 0)
            skipSlot(currentSlot_, windowStartUtc_, windowTimestampKnown_, "memory limit", currentRamRefused_);
        else if (wrongExposure > 0)
            skipSlot(currentSlot_, windowStartUtc_, windowTimestampKnown_, "brightness does not fit the exposure");
        discardCurrentBurstLocked();
        return;
    }

    // Keep best N% capped at maxFramesPerPeriod (<= 200).
    const int maxAllowed = std::clamp(config_.settings.maxFramesPerPeriod, 1, TimelapseSettings::kMaxFramesCap);
    const size_t want = slot.longExposure ? currentHeap_.size() : static_cast<size_t>(std::clamp(
        static_cast<int>(std::ceil(static_cast<double>(currentCaptured_) * config_.settings.keepPercent / 100.0)),
        1, maxAllowed));

    std::sort(currentHeap_.begin(), currentHeap_.end(), [](const RawBurstFrame& a, const RawBurstFrame& b) {
        return a.sharpness > b.sharpness;
    });
    size_t keptBytes = currentBurstBytes_;
    if (currentHeap_.size() > want)
    {
        size_t droppedBytes = 0;
        for (size_t i = want; i < currentHeap_.size(); ++i)
            droppedBytes += currentHeap_[i].data.size();
        // Resizing drops both raw pixel bytes and any rawFullFrame FramePtrs for evicted frames.
        currentHeap_.resize(want);
        releaseBurstMemory(droppedBytes);
        keptBytes -= droppedBytes;
    }

    BurstJob job;
    job.periodIndex = slot.period;
    job.longExposure = slot.longExposure;
    job.exposureSeconds = config_.settings.twoExposures() ? cameraExposure_ : parseExposureSeconds(config_.stream.exposure);
    job.wrongExposure = wrongExposure;
    job.windowStartUtc = windowStartUtc_;
    job.windowEndUtc = windowEndUtc_;
    job.windowRecordedAtUtc = windowRecordedAtUtc_;
    job.windowTimestampKnown = windowTimestampKnown_;
    job.framesCaptured = currentCaptured_;
    job.ramRefused = currentRamRefused_;
    job.frames = std::move(currentHeap_);
    job.chargedBytes = keptBytes;
    job.handedOver = std::chrono::steady_clock::now();
    currentHeap_.clear();
    currentBurstBytes_ = 0;

    bool droppedAtHandoff = false;
    std::optional<TimelapseStatus> statusSnap;
    {
        std::lock_guard lock(mutex_);
        if (pendingJob_.has_value() || (!allowAfterStop && !accepting_.load()))
        {
            droppedAtHandoff = true;
            if (accepting_.load())
            {
                ++status_.periodsSkipped;
                ++consecutiveSkips_;
                status_.overloadWarning = true;
                overloadWarningText_ = QString("Processing fell behind (%1 skipped).").arg(status_.periodsSkipped);
                skippedLogs_.push_back(QString("skip %1 %2 reason=\"queue full at handoff\"")
                    .arg(burstFields(job.periodIndex, job.longExposure), captureTimeFields(job.windowStartUtc, job.windowTimestampKnown)));
                refreshWarningTextLocked();
                statusSnap = status_;
            }
        }
        else
        {
            consecutiveSkips_ = 0;
            pendingJob_ = std::move(job);
            cv_.notify_one();
        }
    }
    if (droppedAtHandoff)
    {
        releaseBurstMemory(job.chargedBytes);
        if (statusSnap) postStatusSnapshot(std::move(*statusSnap));
    }
}

void TimelapseSession::setGuidingStatus(const GuiderStatus& status, bool guidingWanted)
{
    std::optional<TimelapseStatus> snap;
    {
        std::lock_guard lock(mutex_);
        const bool lost = guidingWanted && status.lock.state != LockState::Locked;
        if (status_.guidingLostWarning != lost)
        {
            status_.guidingLostWarning = lost;
            refreshWarningTextLocked();
            snap = status_;
        }
    }
    if (snap) postStatusSnapshot(std::move(*snap));
}

void TimelapseSession::refreshWarningTextLocked()
{
    if (!fatalWarningText_.isEmpty())
        status_.warningText = fatalWarningText_;
    else if (status_.diskLowWarning && !diskLowWarningText_.isEmpty())
        status_.warningText = diskLowWarningText_;
    else if (status_.guidingLostWarning)
        status_.warningText = "Guiding lock lost during time-lapse.";
    else if (status_.overloadWarning && !overloadWarningText_.isEmpty())
        status_.warningText = overloadWarningText_;
    else if (status_.cloudWarning)
        status_.warningText = "Sharpness dropped sharply (possible cloud).";
    else
        status_.warningText.clear();
}

void TimelapseSession::stop(const std::string& reason)
{
    {
        std::lock_guard collectorLock(collectorMutex_);
        const bool wasAccepting = accepting_.exchange(false);
        if (wasAccepting && collecting_)
            finishCurrentWindowLocked(/*allowAfterStop=*/true);
        else if (collecting_)
            discardCurrentBurstLocked();

        std::lock_guard lock(mutex_);
        if (!stopRequested_)
        {
            stopRequested_ = true;
            stopReason_ = reason;
        }
    }
    cv_.notify_all();
}

void TimelapseSession::waitFinished()
{
    std::unique_lock lock(mutex_);
    doneCv_.wait(lock, [this] { return workerFinished_; });
}

TimelapseStatus TimelapseSession::status() const
{
    std::lock_guard lock(mutex_);
    return status_;
}

void TimelapseSession::postStatusSnapshot(TimelapseStatus snap) const
{
    if (!config_.statusChanged || !context_) return;
    QMetaObject::invokeMethod(context_, [cb = config_.statusChanged, snap = std::move(snap)] { cb(snap); },
        Qt::QueuedConnection);
}

void TimelapseSession::requestStopLocked(const std::string& reason, bool discardPending)
{
    if (!stopRequested_)
    {
        stopRequested_ = true;
        stopReason_ = reason;
    }
    if (discardPending) discardPending_ = true;
}

void TimelapseSession::workerLoop(std::stop_token stopToken)
{
    std::string finalReason = "stopped by the observer";
    std::optional<BurstJob> discarded;
    for (;;)
    {
        std::optional<BurstJob> job;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, stopToken, [this] { return pendingJob_.has_value() || stopRequested_; });
            if (pendingJob_ && !discardPending_)
            {
                job = std::move(pendingJob_);
                pendingJob_.reset();
                stacking_ = true;
            }
            else if (stopRequested_ || stopToken.stop_requested())
            {
                // A burst queued behind the one that ended the session (target
                // reached, disk reserve, write failure, internal error) is not stacked.
                if (pendingJob_)
                {
                    discarded = std::move(pendingJob_);
                    pendingJob_.reset();
                }
                finalReason = stopReason_.empty() ? "stopped" : stopReason_;
                break;
            }
        }

        if (job)
        {
            processBurstGuarded(*job);
            job->frames.clear(); // Frees any raw copies before the bytes are released
            releaseBurstMemory(job->chargedBytes);

            {
                std::lock_guard lock(mutex_);
                stacking_ = false;
                // With two exposures, the pair of the last short stack is completed first.
                if (config_.settings.stopKind == StopConditionKind::StackCount
                    && status_.stacksCompleted >= config_.settings.targetStacks
                    && job->longExposure == config_.settings.twoExposures())
                {
                    accepting_.store(false);
                    requestStopLocked("target stack count reached", /*discardPending=*/true);
                }
            }
        }
    }

    if (discarded)
    {
        problemLogs_.push_back(QString("discarded %1 %2 reason=\"%3\"")
            .arg(burstFields(discarded->periodIndex, discarded->longExposure), captureTimeFields(discarded->windowStartUtc, discarded->windowTimestampKnown), QString::fromStdString(finalReason)));
        discarded->frames.clear();
        releaseBurstMemory(discarded->chargedBytes);
    }

    finalizeSession(finalReason);
}

// The worker thread's exception boundary. A RAM refusal costs one period; any
// other exception is unexpected, so the session stops rather than stacking on
// in an unknown state. The program itself always keeps running.
void TimelapseSession::processBurstGuarded(BurstJob& job)
{
    try
    {
        processBurst(job);
    }
    catch (const MemoryLimitError&)
    {
        skipBurstAfterError(job, "RAM limit while stacking");
    }
    catch (const std::bad_alloc&)
    {
        skipBurstAfterError(job, "out of memory while stacking");
    }
    catch (const cv::Exception& ex)
    {
        if (ex.code == cv::Error::StsNoMem)
            skipBurstAfterError(job, "out of memory while stacking");
        else
            stopAfterInternalError(&job, QString::fromStdString(ex.what()).trimmed());
    }
    catch (const std::exception& ex)
    {
        stopAfterInternalError(&job, QString::fromUtf8(ex.what()).trimmed());
    }
    catch (...)
    {
        stopAfterInternalError(&job, "unknown exception");
    }
}

void TimelapseSession::skipBurstAfterError(const BurstJob& job, const QString& reason)
{
    TimelapseStatus snap;
    {
        std::lock_guard lock(mutex_);
        ++status_.periodsSkipped;
        status_.overloadWarning = true;
        overloadWarningText_ = QString("Stack skipped: %1 (%2 skipped).").arg(reason).arg(status_.periodsSkipped);
        skippedLogs_.push_back(QString("skip %1 %2 reason=\"%3\"")
            .arg(burstFields(job.periodIndex, job.longExposure), captureTimeFields(job.windowStartUtc, job.windowTimestampKnown), reason));
        refreshWarningTextLocked();
        snap = status_;
    }
    postStatusSnapshot(std::move(snap));
}

void TimelapseSession::stopAfterInternalError(const BurstJob* job, const QString& what)
{
    accepting_.store(false);
    problemLogs_.push_back(QString("error %1 %2 what=\"%3\"")
        .arg(job ? burstFields(job->periodIndex, job->longExposure) : QString("period=-1"), job ? captureTimeFields(job->windowStartUtc, job->windowTimestampKnown)
                : "utc=" + utcText(std::chrono::system_clock::now()), what));
    TimelapseStatus snap;
    {
        std::lock_guard lock(mutex_);
        if (job)
        {
            ++status_.periodsSkipped;
            skippedLogs_.push_back(QString("skip %1 %2 reason=\"internal error\"")
                .arg(burstFields(job->periodIndex, job->longExposure), captureTimeFields(job->windowStartUtc, job->windowTimestampKnown)));
        }
        fatalWarningText_ = QString("Internal error while stacking (%1) — time-lapse stopped.").arg(what);
        refreshWarningTextLocked();
        requestStopLocked("internal error: " + what.toStdString(), /*discardPending=*/true);
        snap = status_;
    }
    postStatusSnapshot(std::move(snap));
}

void TimelapseSession::processBurst(BurstJob& job)
{
    const auto tStart = std::chrono::steady_clock::now();

    std::chrono::milliseconds delay{0};
    std::function<void(int)> beforeStack;
    {
        std::lock_guard lock(mutex_);
        delay = stackDelay_;
        beforeStack = beforeStackForTests_;
    }
    if (delay.count() > 0) std::this_thread::sleep_for(delay);
    if (beforeStack) beforeStack(job.periodIndex);

    // Free-space safety check before writing anything to disk.
    const uint64_t reserve = config_.diskReserveBytes;
    if (reserve > 0 && config_.freeSpace)
    {
        const auto free = config_.freeSpace(sessionDir_);
        if (free && *free < reserve)
        {
            accepting_.store(false);
            TimelapseStatus snap;
            {
                std::lock_guard lock(mutex_);
                status_.diskLowWarning = true;
                diskLowWarningText_ = QString("Low disk space (%1 GiB free, reserve %2 GiB) — stopping capture and assembling video.")
                    .arg(static_cast<double>(*free) / kGiB, 0, 'f', 1)
                    .arg(static_cast<double>(reserve) / kGiB, 0, 'f', 0);
                refreshWarningTextLocked();
                requestStopLocked("disk reserve", /*discardPending=*/true);
                snap = status_;
            }
            postStatusSnapshot(std::move(snap));
            return;
        }
    }

    // Write optional raw SER strictly from the kept frames in chronological order,
    // releasing the raw copies immediately afterwards. A failure costs only the
    // SER; it is recorded and the stack is still made.
    QString rawSer;
    if (config_.settings.saveRawSer && !sessionDir_.isEmpty())
    {
        QString serError;
        rawSer = writeRawSer(job, serError);
        if (rawSer.isEmpty())
        {
            rawSer = "failed";
            problemLogs_.push_back(QString("raw_ser_error period=%1 %2 error=\"%3\"")
                .arg(job.periodIndex).arg(captureTimeFields(job.windowStartUtc, job.windowTimestampKnown), serError));
        }
    }
    for (auto& f : job.frames) f.rawFullFrame.reset();
    if (stackedArea_.isEmpty() && !job.frames.empty())
    {
        const RawBurstFrame& f = job.frames.front();
        stackedArea_ = QRect(f.rawRegion.x() + f.innerOffsetX, f.rawRegion.y() + f.innerOffsetY, f.width, f.height);
    }

    const bool fixedCamera = config_.settings.preset == TimelapsePreset::FixedCamera;
    BurstStackResult stacked = stackFrames(job);
    if (!stacked.ok)
    {
        skipBurstAfterError(job, QString("stacking failed: %1").arg(stacked.error));
        return;
    }

    double avgSharp = 0;
    for (const auto& f : job.frames) avgSharp += f.sharpness;
    avgSharp /= static_cast<double>(job.frames.size());

    const QString burstAlignment = stacked.alignmentName();
    const QString alignmentFields = stacked.logFields();
    const QString tilesNotUsed = stacked.tilesNotUsed;
    const int burstPoints = stacked.tilesUsed ? stacked.tilePoints : 0;
    SessionAlignResult aligned = registration_.add(std::move(stacked), avgSharp, job.longExposure);

    // Track running median quality so an early cloudy stack does not permanently
    // depress the cloud-detection baseline.
    if (!job.longExposure)
    {
        qualityHistory_.push_back(avgSharp);
        std::vector<double> sortedQ = qualityHistory_;
        std::sort(sortedQ.begin(), sortedQ.end());
        baselineQuality_ = sortedQ[sortedQ.size() / 2];
    }

    const auto midOffset = (job.windowEndUtc - job.windowStartUtc) / 2;
    FitsMetadata meta;
    if (job.windowTimestampKnown)
    {
        meta.dateObs = job.windowStartUtc;
        meta.dateAvg = job.windowStartUtc + midOffset;
        meta.dateEnd = job.windowEndUtc;
    }
    else meta.sourceRelativeSeconds = std::chrono::duration<double>(job.windowStartUtc.time_since_epoch()).count();
    meta.exptimeSeconds = job.exposureSeconds;
    if (const auto parsedGain = parseOptionalDouble(config_.stream.gain))
    {
        meta.gain = *parsedGain;
        meta.hasGain = true;
    }
    meta.camera = config_.stream.camera;
    meta.telescope = config_.site.telescope;
    meta.observer = config_.site.observer;
    meta.siteName = config_.site.site;
    meta.targetPreset = timelapsePresetName(config_.settings.preset);
    meta.framesCaptured = job.framesCaptured;
    meta.framesKept = job.frames.size();
    meta.qualityScore = avgSharp;
    meta.shiftX = aligned.shiftX;
    meta.shiftY = aligned.shiftY;
    meta.rotationDeg = aligned.rotationDeg;
    meta.validArea = aligned.validOverlap;
    meta.burstAlignment = burstAlignment.toStdString();
    meta.burstPoints = burstPoints;
    meta.sharpeningProfile = "none";
    meta.softwareVersion = config_.softwareVersion;
    meta.rawMaxAdu = aligned.aligned.meta.rawMaxAdu;
    meta.testData = aligned.aligned.meta.testData;
    aligned.aligned.meta = meta;

    const int stackIdx = 1 + static_cast<int>(std::count_if(stackLogs_.begin(), stackLogs_.end(),
        [&](const StackLogEntry& e) { return e.longExposure == job.longExposure; }));
    const auto fileStamp = job.windowTimestampKnown ? job.windowStartUtc : job.windowRecordedAtUtc;
    const QString fitsName = QString("%1_%2.fits").arg(stackIdx, 4, 10, QChar('0')).arg(utcStamp(fileStamp));

    QString writeErr;
    if (!writeFitsFloat(QDir(sessionDir_).filePath((job.longExposure ? "stacks_long/" : "stacks/") + fitsName), aligned.aligned, writeErr))
    {
        accepting_.store(false);
        TimelapseStatus snap;
        {
            std::lock_guard lock(mutex_);
            fatalWarningText_ = QString("FITS write failed (%1) — stopping capture.").arg(writeErr);
            refreshWarningTextLocked();
            requestStopLocked("FITS write failed: " + writeErr.toStdString(), /*discardPending=*/true);
            snap = status_;
        }
        postStatusSnapshot(std::move(snap));
        return;
    }

    // The stack is on disk; from here a failure must not lose its log entry.
    QImage thumb;
    if (!job.longExposure) try
    {
        double b = 0, w = 1;
        std::array<double, 3> chBlack{0.0, 0.0, 0.0};
        const auto tone = defaultTimelapseTone(config_.settings.preset);
        bool useChBlack = aligned.aligned.channels == 3;
        if (fixedCamera)
            useChBlack = resolveStretchLevels(aligned.aligned, tone, registration_.commonOverlap(), b, w, chBlack);
        else
            computeAutoStretchLevels(aligned.aligned, b, w, registration_.commonOverlap(), &chBlack);
        thumb = toneMapFitsToImage(aligned.aligned, b, w, tone.gamma, 1.0, {}, 512,
            nullptr, BrightnessLevellingMode::Off, true, useChBlack ? &chBlack : nullptr, &tone);
    }
    catch (...)
    {
        thumb = {}; // Display only
    }
    const double procSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - tStart).count();
    const bool cloudDrop = !fixedCamera && !job.longExposure && baselineQuality_ > 0 && avgSharp < 0.35 * baselineQuality_;

    stackLogs_.push_back({stackIdx, fitsName, meta.dateObs, meta.dateEnd, job.windowTimestampKnown,
        meta.framesCaptured, meta.framesKept, avgSharp, aligned.shiftX, aligned.shiftY, aligned.rotationDeg,
        procSec, job.ramRefused, job.periodIndex, rawSer, alignmentFields,
        job.longExposure, job.exposureSeconds, job.wrongExposure, meta.testData});

    TimelapseStatus snap;
    {
        std::lock_guard lock(mutex_);
        if (job.longExposure)
        {
            status_.longStacksCompleted = stackIdx;
            status_.lastLongFrames = meta.framesKept;
        }
        else
        {
            status_.stacksCompleted = stackIdx;
            status_.lastCapturedFrames = meta.framesCaptured;
            status_.lastKeptFrames = meta.framesKept;
            status_.lastQuality = avgSharp;
            status_.lastShiftX = aligned.shiftX;
            status_.lastShiftY = aligned.shiftY;
            status_.lastRotationDeg = aligned.rotationDeg;
            status_.lastProcessingSeconds = procSec;
            status_.lastBurstAlignment = !config_.settings.alignTiles ? QString()
                : tilesNotUsed.isEmpty() ? QString("multi-point") : "one shift per frame (" + tilesNotUsed + ")";
            status_.latestThumbnail = thumb;
            status_.cloudWarning = cloudDrop;
        }
        // Two bursts share the interval.
        const double available = config_.settings.intervalSeconds / (config_.settings.twoExposures() ? 2 : 1);
        if (procSec > available * 0.9)
        {
            status_.overloadWarning = true;
            overloadWarningText_ = QString("Stacking took %1 s (near %2 s interval).")
                .arg(procSec, 0, 'f', 1).arg(available, 0, 'f', 0);
        }
        else if (consecutiveSkips_ == 0)
        {
            status_.overloadWarning = false;
            overloadWarningText_.clear();
        }
        refreshWarningTextLocked();
        snap = status_;
    }
    postStatusSnapshot(std::move(snap));
}

BurstStackResult TimelapseSession::stackFrames(const BurstJob& job) const
{
    const TimelapseSettings& settings = config_.settings;
    BurstAlignment alignment;
    alignment.frames = settings.preset != TimelapsePreset::FixedCamera;
    if (!effectiveCropRoi_ && settings.lunarAnchor && settings.lunarAnchor->isValid())
        alignment.area = settings.lunarAnchor;
    else if (!effectiveCropRoi_ && config_.lockRegion)
        alignment.area = QRect(config_.lockRegion->x, config_.lockRegion->y,
            config_.lockRegion->width, config_.lockRegion->height);
    if (!settings.alignTiles) return stackBurst(job.frames, alignment);

    // OpenCV's pictures lie outside the burst's own bytes, so they are reserved here.
    const size_t bytes = BurstTiles::workingBytes(job.frames.front().width, job.frames.front().height);
    if (!budgetHasRoomFor(bytes) || !config_.memory.acquire(bytes))
    {
        BurstStackResult single = stackBurst(job.frames, alignment);
        single.tilesNotUsed = "not enough memory";
        return single;
    }
    const auto giveBack = qScopeGuard([&] { config_.memory.release(bytes); });
    alignment.tiles = true;
    // The next burst must find the worker free: with the transit watch when its
    // window opens, otherwise when its frames are handed over. A fifth of that
    // time is left for registering, writing and a busy computer.
    const double untilNext = settings.intervalSeconds - (settings.watchTransits ? settings.captureWindowSeconds : 0);
    alignment.timeForTiles = [&job, limit = 0.8 * untilNext](double secondsNeeded) {
        const double gone = std::chrono::duration<double>(std::chrono::steady_clock::now() - job.handedOver).count();
        return gone + secondsNeeded < limit;
    };
    return stackBurst(job.frames, alignment);
}

QString TimelapseSession::writeRawSer(BurstJob& job, QString& error)
{
    std::vector<FramePtr> rawKept;
    rawKept.reserve(job.frames.size());
    for (auto& f : job.frames)
        if (f.rawFullFrame) rawKept.push_back(std::move(f.rawFullFrame));
    if (rawKept.empty())
    {
        error = "no raw frames kept";
        return {};
    }
    std::sort(rawKept.begin(), rawKept.end(), [](const FramePtr& a, const FramePtr& b) {
        return a->frameIndex < b->frameIndex;
    });
    const auto fileStamp = job.windowTimestampKnown ? job.windowStartUtc : job.windowRecordedAtUtc;
    const QString serName = QString("%1_%2.ser").arg(job.periodIndex + 1, 4, 10, QChar('0'))
        .arg(utcStamp(fileStamp));
    QFile serFile(QDir(sessionDir_).filePath("raw/" + serName));
    if (!serFile.open(QIODevice::WriteOnly))
    {
        error = QString("raw/%1: %2").arg(serName, serFile.errorString());
        return {};
    }
    SerWriter sw(serFile);
    QString err;
    bool ok = sw.start(*rawKept.front(), config_.stream.camera, err, false, config_.site.telescope, job.windowRecordedAtUtc);
    for (size_t i = 0; ok && i < rawKept.size(); ++i)
        ok = sw.append(*rawKept[i], err);
    if (ok) ok = sw.finish(err);
    if (!ok)
    {
        error = QString("raw/%1 (%2 of %3 frames): %4").arg(serName).arg(sw.frames()).arg(rawKept.size()).arg(err);
        return {};
    }
    return serName;
}

void TimelapseSession::finalizeSession(const std::string& reason)
{
    accepting_.store(false);
    {
        // Release any uncommitted collector burst (e.g., if worker stopped on
        // StackCount, disk reserve, or FITS write error without another onFrame).
        std::lock_guard collectorLock(collectorMutex_);
        if (collecting_ || !currentHeap_.empty() || currentBurstBytes_ > 0)
            discardCurrentBurstLocked();
    }

    TimelapseStatus snap;
    {
        std::lock_guard lock(mutex_);
        status_.finalizing = true;
        status_.stopReason = QString::fromStdString(reason);
        snap = status_;
    }
    postStatusSnapshot(std::move(snap));

    QString error;
    if (!sessionDir_.isEmpty())
    {
        const std::optional<QRect> overlap = registration_.commonOverlap().isValid()
            ? std::optional<QRect>(registration_.commonOverlap()) : std::nullopt;
        (void)saveProfileJson(QDir(sessionDir_).filePath("sharpening_profile.json"),
            sharpeningForPreset(SharpeningPreset::Off), defaultTimelapseTone(config_.settings.preset), error, overlap);
    }

    std::vector<QString> skippedCopy;
    {
        std::lock_guard lock(mutex_);
        skippedCopy = skippedLogs_;
    }
    if (!sessionDir_.isEmpty())
    {
        bool logged = false;
        try
        {
            logged = writeMetadataLog(QString::fromStdString(reason), skippedCopy);
        }
        catch (...)
        {
            // Still report completion. The individual stacks are already on disk.
        }
        if (!logged)
        {
            if (!error.isEmpty()) error += " ";
            error += "Could not save the time-lapse capture log.";
        }
    }

    TimelapseFinishResult finished;
    TimelapseStatus finalSnap;
    {
        std::lock_guard lock(mutex_);
        status_.active = false;
        status_.finalizing = false;
        workerFinished_ = true;
        finished.sessionDir = sessionDir_;
        finished.stopReason = status_.stopReason;
        finished.stacksCompleted = status_.stacksCompleted;
        finished.periodsSkipped = status_.periodsSkipped;
        finished.error = error;
        finalSnap = status_;
    }
    doneCv_.notify_all();
    postStatusSnapshot(std::move(finalSnap));

    if (config_.finished && context_)
    {
        QMetaObject::invokeMethod(context_, [cb = config_.finished, finished] { cb(finished); }, Qt::QueuedConnection);
    }
}

bool TimelapseSession::writeMetadataLog(const QString& reason, const std::vector<QString>& skippedLogs) const
{
    QSaveFile file(QDir(sessionDir_).filePath("timelapse.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QTextStream out(&file);
    out << "software: SeleneWatch " << QString::fromStdString(config_.softwareVersion) << "\n";
    out << "preset: " << timelapsePresetName(config_.settings.preset) << "\n";
    // Record the lunar anchor used for between-stack alignment, if any.
    const std::optional<QRect>& anchor = config_.settings.lunarAnchor;
    if (config_.settings.preset == TimelapsePreset::FixedCamera)
        out << "lunar_anchor: off (fixed camera)\n";
    else if (config_.settings.preset == TimelapsePreset::Planet)
        out << "lunar_anchor: not used (planet)\n";
    else if (anchor && anchor->isValid())
        out << "lunar_anchor: x=" << anchor->x() << " y=" << anchor->y() << " width=" << anchor->width()
            << " height=" << anchor->height() << " in frame pixels\n";
    else
        out << "lunar_anchor: none (alignment fitted over the whole frame)\n";
    // Feature-96: the areas a later rebuild from the raw recordings needs.
    const auto area = [&out](const char* name, const QRect& r) {
        out << name << ": x=" << r.x() << " y=" << r.y() << " width=" << r.width() << " height=" << r.height()
            << " in frame pixels\n";
    };
    if (effectiveCropRoi_ && !stackedArea_.isEmpty()) area("crop_roi", stackedArea_);
    else if (!effectiveCropRoi_) out << "crop_roi: none (whole frame)\n";
    if (config_.lockRegion)
        area("lock_region", QRect(config_.lockRegion->x, config_.lockRegion->y, config_.lockRegion->width, config_.lockRegion->height));
    else out << "lock_region: none\n";
    out << "interval_seconds: " << config_.settings.intervalSeconds << "\n";
    out << "capture_window_seconds: " << config_.settings.captureWindowSeconds << "\n";
    if (config_.settings.watchTransits) out << "transit_watch: transits/session.txt\n";
    if (config_.settings.twoExposures())
        out << "long_exposure_seconds: " << config_.settings.longExposureSeconds << "\n"
            << "long_window_seconds: " << config_.settings.longWindowSeconds << "\n";
    out << "burst_alignment: " << (config_.settings.preset == TimelapsePreset::FixedCamera ? "fixed"
        : config_.settings.alignTiles ? "tiles" : "single shift") << "\n";
    out << "keep_percent: " << config_.settings.keepPercent << "\n";
    out << "max_frames_per_period: " << config_.settings.maxFramesPerPeriod << "\n";
    out << "stop_reason: " << reason << "\n";
    const auto longStacks = std::count_if(stackLogs_.begin(), stackLogs_.end(), [](const StackLogEntry& e) { return e.longExposure; });
    out << "stacks_completed: " << stackLogs_.size() - longStacks << "\n";
    if (config_.settings.twoExposures()) out << "long_stacks_completed: " << longStacks << "\n";
    out << "periods_skipped: " << skippedLogs.size() << "\n";
    if (const QRect& overlap = registration_.commonOverlap(); !overlap.isEmpty())
    {
        out << "common_overlap: x=" << overlap.x() << " y=" << overlap.y()
            << " width=" << overlap.width() << " height=" << overlap.height() << "\n";
    }
    writeSiteLines(out, config_.site);
    writeStreamLines(out, config_.stream, nullptr);
    for (const QString& s : skippedLogs) out << s << "\n";
    for (const QString& s : problemLogs_) out << s << "\n";
    for (const StackLogEntry& e : stackLogs_)
    {
        out << "stack: index=" << e.index
            << " file=" << (e.longExposure ? "stacks_long/" : "") << e.fileName
            << " start=" << captureUtcText(e.dateObs, e.timestampKnown)
            << " end=" << captureUtcText(e.dateEnd, e.timestampKnown)
            << " captured=" << e.captured
            << " kept=" << e.kept
            << " quality=" << QString::number(e.quality, 'g', 6)
            << " dx=" << QString::number(e.shiftX, 'f', 2)
            << " dy=" << QString::number(e.shiftY, 'f', 2)
            << " rot_deg=" << QString::number(e.rotationDeg, 'f', 3)
            << " proc_s=" << QString::number(e.processSeconds, 'f', 3);
        out << e.burstAlignment << " " << burstFields(e.period, e.longExposure);
        if (config_.settings.twoExposures()) out << " exptime_s=" << QString::number(e.exposureSeconds, 'g', 6);
        if (e.wrongExposure > 0) out << " wrong_exposure=" << e.wrongExposure;
        if (!e.rawSer.isEmpty()) out << " raw_ser=" << e.rawSer;
        if (e.ramRefused > 0) out << " ram_refused=" << e.ramRefused;
        if (e.testData) out << " contains_test_signal=yes";
        out << "\n";
    }
    out.flush();
    return out.status() == QTextStream::Ok && file.commit();
}
