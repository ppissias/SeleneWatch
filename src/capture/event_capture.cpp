#include "capture/event_capture.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

int framesFollowed(const std::vector<FramePatches>& patches, const ClipTrigger& trigger)
{
    const auto frames = !trigger.track ? 0 : std::count_if(patches.begin(), patches.end(), [&](const FramePatches& frame) {
        return std::any_of(frame.patches.begin(), frame.patches.end(),
            [&](const PatchRecord& patch) { return patch.track == trigger.track; });
    });
    return std::max(1, static_cast<int>(frames));
}

EventCapture::EventCapture(CaptureSettings capture, CandidateStarted onCandidate, ClipReady onClip,
    DetectionSettings settings, MemoryBudget budget)
    : ring_(capture.memoryBytes / 4, capture.historySeconds), budget_(std::move(budget)),
      captureSettings_(capture), maxClipBytes_(capture.memoryBytes * 2 / 5), maxHistoryBytes_(capture.memoryBytes / 4),
      onCandidate_(std::move(onCandidate)), onClip_(std::move(onClip)), detector_(settings, budget_) {}

void EventCapture::configure(CaptureSettings capture, size_t clipBytes, size_t historyBytes)
{
    if (!capture.valid()) throw std::invalid_argument("invalid capture settings");
    reset();
    captureSettings_ = capture; maxClipBytes_ = clipBytes;
    maxHistoryBytes_ = historyBytes;
    ring_.configure(historyBytes, capture.historySeconds);
}

void EventCapture::reset(bool releaseDetectorBuffers)
{
    ring_.clear(); detector_.reset(releaseDetectorBuffers); collecting_ = false; lastFiringTime_ = {}; momentFrame_.reset();
    patchHistory_.clear();
    clip_ = {};
    openClip_ = 0;
    manualTail_.reset();
}

void EventCapture::resetDetector(bool releaseBuffers)
{
    detector_.reset(releaseBuffers);
}

void EventCapture::recenterDetector(int stepX, int stepY, const Frame& frame, FrameShift newShift)
{
    detector_.recenterReference(stepX, stepY, frame, newShift);
}

// Disarming hands off the available clip. Arming reconfirms ongoing patches in Monitoring.
void EventCapture::setMonitoring(bool monitoring)
{
    if (monitoring_ == monitoring) return;
    if (!monitoring) finishPartial("monitoring stopped");
    else detector_.rearm();
    manualTail_.reset();
    monitoring_ = monitoring;
}

void EventCapture::rememberPeak(const Frame& frame)
{
    const auto& strongest=detector_.strongestPatch();
    if (!strongest.passed || (clip_.peak.ready && strongest.peakSigma <= clip_.peak.peakSigma)) return;
    clip_.peak = strongest;
    try { detector_.difference(frame, clip_.peakDifference); }
    catch (const MemoryLimitError&)
    {
        clip_.peakDifference.clear();
        clip_.previewLimited = true;
    }
}

// A new clip starts a new moment, so handOff() ends the last one.
void EventCapture::followMoment(const Frame& frame)
{
    const auto& candidates = detector_.candidates();
    if (std::none_of(candidates.begin(), candidates.end(), isRealFlash)) return;
    if (!momentFrame_ || frame.intervalTime() - lastFlashTime_ > kFlashMomentGap) momentFrame_ = frame.frameIndex;
    lastFlashTime_ = frame.intervalTime();
}

// Feature-75: the frame's patches join the history, which keeps only the
// frames the ring still holds.
void EventCapture::rememberPatches(const Frame& frame)
{
    if (!detector_.framePatches().empty())
        patchHistory_.push_back({frame.frameIndex, detector_.framePatches(), detector_.framePatchesOmitted()});
    const auto oldest = ring_.oldestFrameIndex();
    while (!patchHistory_.empty() && (!oldest || patchHistory_.front().frameIndex < *oldest)) patchHistory_.pop_front();
}

// A frame added to the clip brings its patches, when it had any.
void EventCapture::addClipPatches(uint64_t frameIndex)
{
    if (!patchHistory_.empty() && patchHistory_.back().frameIndex == frameIndex) clip_.patches.push_back(patchHistory_.back());
}

void EventCapture::onFrame(const FramePtr& frame, DetectionDisplayRequest display, FrameShift shift)
{
    ring_.push(frame);
    detector_.analyze(frame, display, shift);
    rememberPatches(*frame);
    if (!monitoring_)
    {
        detector_.updateReference(*frame);
        return;
    }
    const bool firing = detector_.firing();
    if (!detector_.candidates().empty())
    {
        // Feature-92: on the Moon, a flash first seen on the frame that fills
        // the open clip starts the next clip, whose history holds this frame
        // and which goes on to the frames after it. Left in the full clip it
        // was the clip's last frame, so its spot check saw nothing after it,
        // and the next clip carried it again as a continuation.
        std::optional<std::chrono::system_clock::time_point> continuesFrom;
        bool carryManual = false;
        if (collecting_ && captureSettings_.target != Target::Sky)
            if (const std::string full = fullReason(*frame, frame->data.capacity()); !full.empty())
            {
                if (clip_.triggers.front().timestampKnown) continuesFrom = clip_.triggers.front().triggerTime;
                carryManual = manualTailOpen(*frame);
                handOff(full);
            }
        followMoment(*frame);
        // A new clip takes the current frame from the ring. An open clip appends it here.
        const bool starting = !collecting_;
        if (collecting_)
        {
            clip_.frames.push_back(frame); ++clip_.framesAfter;
            clip_.payloadBytes += frame->data.capacity();
            addClipPatches(frame->frameIndex);
        }
        else beginClip(currentTrigger(detector_.candidates().front(), *frame, false));
        for (size_t i=0;i<detector_.candidates().size();++i)
        {
            const auto trigger=currentTrigger(detector_.candidates()[i], *frame, false);
            if (!starting || i>0)
                clip_.triggers.push_back(trigger);
            if (onCandidate_) onCandidate_();
        }
        if (continuesFrom) clip_.continuesClipTriggeredAt = *continuesFrom;
        if (carryManual) clip_.triggers.push_back(manualContinuation(*frame));
    }
    else if (collecting_)
    {
        clip_.frames.push_back(frame); ++clip_.framesAfter;
        clip_.payloadBytes += frame->data.capacity();
        addClipPatches(frame->frameIndex);
    }
    if (collecting_)
    {
        rememberPeak(*frame);
        if (detector_.summary().newlyReleased) clip_.releases.push_back({frame->frameIndex, frame->timestamp, frame->timestampKnown});
        if (firing) lastFiringTime_ = frame->intervalTime();
        const double quiet = std::chrono::duration<double>(frame->intervalTime() - lastFiringTime_).count();
        if (quiet >= captureSettings_.postSeconds) handOff("post-event interval complete");
        else if (const std::string full = fullReason(*frame, 0); !full.empty())
        {
            const bool manualTail = manualTailOpen(*frame);
            const auto previous = clip_.triggers.front().triggerTime;
            const bool previousTimeKnown = clip_.triggers.front().timestampKnown;
            // On the Moon each clip of a long event starts with its own
            // history, so it stands on its own. In Sky mode an aircraft can
            // stay for minutes, so the next clip starts after this one.
            const bool withHistory = captureSettings_.target != Target::Sky;
            handOff(full);
            if (firing)
            {
                beginClip(currentTrigger(detector_.summary(), *frame, true), withHistory);
                if (previousTimeKnown) clip_.continuesClipTriggeredAt = previous;
                if (withHistory) rememberPeak(*frame);
            }
            if (manualTail)
            {
                // Preserve the original manual request as collection continues in the next clip.
                const ClipTrigger continuation = manualContinuation(*frame);
                if (collecting_) clip_.triggers.push_back(continuation);
                else
                {
                    beginClip(continuation, withHistory);
                    if (previousTimeKnown) clip_.continuesClipTriggeredAt = previous;
                    lastFiringTime_=manualTail_->intervalTime;
                }
            }
        }
    }
    // Snapshots above retain the difference used for the decision. Learning
    // follows them, independently of whether evidence is being collected.
    detector_.updateReference(*frame);
}

void EventCapture::finishPartial(std::string reason) { handOff(std::move(reason)); }
size_t EventCapture::bufferSize() const { return ring_.size(); }
RingUsage EventCapture::historyUsage() const { return ring_.usage(); }
void EventCapture::setDetectionSettings(const DetectionSettings& settings) { detector_.setSettings(settings); }
void EventCapture::setDetectorWarmupEnabled(bool enabled) { detector_.setWarmupEnabled(enabled); }
const DetectionSummary& EventCapture::detectionSummary() const { return detector_.summary(); }
const std::vector<DetectionSummary>& EventCapture::detectionCandidates() const { return detector_.candidates(); }
DetectionView EventCapture::detectionView() const { return detector_.view(); }

// Keep the observer's request time and the latest retained source frame time separately.
bool EventCapture::saveNow(std::chrono::system_clock::time_point requestedAt)
{
    if (!monitoring_) return false;
    const auto frames=ring_.stored();
    if (frames.empty()) return false;
    const auto& frame=*frames.back();
    ClipTrigger trigger;
    trigger.kind=TriggerKind::Manual; trigger.requestedAt=requestedAt;
    trigger.settings=detector_.summary().settings;
    trigger.onsetFrameIndex=trigger.triggerFrameIndex=frame.frameIndex;
    trigger.triggerTime=frame.timestamp;
    trigger.requestSourceTime=frame.timestamp;
    trigger.timestampKnown = trigger.requestSourceTimeKnown = frame.timestampKnown;
    trigger.intervalTime = frame.intervalTime();
    trigger.fallbackTiming = frame.fallbackTiming;
    if (collecting_) clip_.triggers.push_back(trigger);
    else beginClip(trigger);
    manualTail_=trigger;
    lastFiringTime_=frame.intervalTime();
    return true;
}

void EventCapture::beginClip(const ClipTrigger& trigger, bool withHistory)
{
    collecting_ = true;
    clip_ = EventClip(budget_);
    clip_.number = ++clipsBegun_;
    openClip_ = clip_.number;
    clip_.captureSettings = captureSettings_;
    clip_.historyByteLimit = maxHistoryBytes_; clip_.collectionByteLimit = maxClipBytes_;
    clip_.availableHistorySeconds = withHistory ? ring_.usage().seconds : 0;
    if (withHistory) clip_.frames = ring_.stored();
    for (const auto& frame : clip_.frames) clip_.payloadBytes += frame->data.capacity();
    // Feature-75: the detector ran on every frame of the clip, so its
    // patches go with them.
    clip_.patchesRecorded = true;
    if (!clip_.frames.empty())
        for (const FramePatches& entry : patchHistory_)
            if (entry.frameIndex >= clip_.frames.front()->frameIndex && entry.frameIndex <= clip_.frames.back()->frameIndex)
                clip_.patches.push_back(entry);
    clip_.triggers.push_back(trigger);
    clip_.framesBefore = clip_.frames.empty() ? 0 : static_cast<int>(clip_.frames.size()) - 1;
    lastFiringTime_ = trigger.intervalTime;
}

ClipTrigger EventCapture::currentTrigger(const DetectionSummary& measured, const Frame& frame, bool continuation) const
{
    ClipTrigger trigger{measured.onsetFrameIndex, measured.frameIndex, measured.time, measured.brightPixels, continuation};
    trigger.timestampKnown = frame.timestampKnown;
    trigger.intervalTime = frame.intervalTime();
    trigger.fallbackTiming = frame.fallbackTiming;
    trigger.testFlash = measured.testFlash;
    trigger.settings = measured.settings;
    trigger.flash = measured.flash;
    trigger.motionOnly = measured.motionOnly;
    trigger.motionSpeed = measured.motionSpeed;
    trigger.motionSkipped = measured.motionSkipped;
    trigger.track = measured.track;
    trigger.momentFrame = momentFrame_.value_or(0);
    trigger.sensorDx = measured.sensorDx;
    trigger.sensorDy = measured.sensorDy;
    trigger.peakSigma = measured.peakSigma; trigger.noiseFloor = measured.noiseFloor;
    trigger.peakX = measured.peakX; trigger.peakY = measured.peakY;
    trigger.boxX = measured.boxX; trigger.boxY = measured.boxY;
    trigger.boxWidth = measured.boxWidth; trigger.boxHeight = measured.boxHeight;
    trigger.activePatches=measured.activePatches; trigger.protectedPixels=measured.protectedPixels;
    trigger.learningFrames=measured.learningFrames; trigger.longestActiveSeconds=measured.longestActiveSeconds;
    trigger.change=measured.change; trigger.share=measured.share; trigger.medianDifferenceAdu=measured.medianDifferenceAdu;
    trigger.peakAdu=measured.peakAdu;
    trigger.stabilizationState=measured.stabilizationState;
    trigger.stabilizationMethod=measured.stabilizationMethod;
    trigger.stabilizationDx=measured.stabilizationDx;
    trigger.stabilizationDy=measured.stabilizationDy;
    trigger.stabilizationStepDx=measured.stabilizationStepDx;
    trigger.stabilizationStepDy=measured.stabilizationStepDy;
    trigger.starDriftSpeed=measured.starDriftSpeed;
    trigger.freshReference = measured.freshReference;
    trigger.limbMotion = measured.limbMotion;
    trigger.groundMotion = measured.groundMotion;
    trigger.limbUnchecked = measured.limbUnchecked;
    trigger.patchSearchLimited = measured.patchSearchLimited;
    return trigger;
}

std::string EventCapture::fullReason(const Frame& frame, size_t addedBytes) const
{
    const double after = std::chrono::duration<double>(frame.intervalTime() - clip_.triggers.front().intervalTime).count();
    if (after >= captureSettings_.maxPostSeconds) return "maximum post-event interval";
    if (clip_.payloadBytes + addedBytes >= maxClipBytes_) return "clip memory allowance";
    return {};
}

bool EventCapture::manualTailOpen(const Frame& frame) const
{
    return manualTail_
        && std::chrono::duration<double>(frame.intervalTime() - manualTail_->intervalTime).count() < captureSettings_.postSeconds;
}

ClipTrigger EventCapture::manualContinuation(const Frame& frame) const
{
    ClipTrigger continuation = *manualTail_;
    continuation.continuesPreviousClip = true;
    continuation.triggerFrameIndex = frame.frameIndex;
    continuation.triggerTime = frame.timestamp;
    continuation.timestampKnown = frame.timestampKnown;
    continuation.intervalTime = frame.intervalTime();
    return continuation;
}

void EventCapture::handOff(std::string reason)
{
    if (!collecting_) return;
    collecting_ = false; lastFiringTime_ = {}; momentFrame_.reset();
    clip_.endReason = std::move(reason);
    EventClip finished = std::move(clip_); clip_ = {};
    if (onClip_) onClip_(std::move(finished));
    openClip_ = 0;
}
