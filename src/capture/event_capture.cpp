#include "capture/event_capture.h"

#include <algorithm>
#include <cmath>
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

bool fromFaintSearchOnly(const EventClip& clip)
{
    return !clip.triggers.empty() && std::all_of(clip.triggers.begin(), clip.triggers.end(),
        [](const ClipTrigger& trigger) { return trigger.kind == TriggerKind::Faint || trigger.kind == TriggerKind::Streak; });
}

namespace {

// Whether light that began this much later than a find's brightest frame belongs
// to its moment. The find may have been lit before that frame.
bool sameMoment(std::chrono::nanoseconds later, const FaintFind& find)
{
    return later >= -find.litBefore - kFlashMomentGap && later <= kFlashMomentGap;
}

// The live detection caught this flash too: at the same moment, in or beside its box.
bool caughtAsWell(const ClipTrigger& trigger, const FaintFind& find)
{
    constexpr int beside = 12;
    return trigger.kind == TriggerKind::Automatic && sameMoment(trigger.triggerTime - find.timestamp, find)
        && find.x >= trigger.boxX - beside && find.x < trigger.boxX + trigger.boxWidth + beside
        && find.y >= trigger.boxY - beside && find.y < trigger.boxY + trigger.boxHeight + beside;
}

// A find's place as the trigger's peak, in the middle of its box.
void setSquare(ClipTrigger& trigger, std::pair<long, long> place, long half, const Frame& frame)
{
    const auto [x, y] = place;
    half = std::max(1L, half);
    trigger.peakX = static_cast<int>(x);
    trigger.peakY = static_cast<int>(y);
    trigger.boxX = static_cast<int>(std::max(0L, x - half));
    trigger.boxY = static_cast<int>(std::max(0L, y - half));
    trigger.boxWidth = static_cast<int>(std::min<long>(frame.width - 1, x + half)) - trigger.boxX + 1;
    trigger.boxHeight = static_cast<int>(std::min<long>(frame.height - 1, y + half)) - trigger.boxY + 1;
}

} // namespace

// The clip's first trigger names it.
FaintClipAnswer faintClipAnswer(FaintClipAnswer::Result result, const ClipTrigger& first, uint64_t clip)
{
    return {result, first.triggerFrameIndex, first.triggerTime, first.timestampKnown, clip};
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
    placeHistory_.clear();
    endedClips_.clear();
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
    // A clip of the faint search shows the flash found, not a patch that never triggered.
    if (fromFaintSearchOnly(clip_)) return;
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

// Feature-75, Feature-104: the frame's patches and place join their histories,
// which keep only the frames the ring still holds.
void EventCapture::rememberFrame(const Frame& frame)
{
    if (!detector_.framePatches().empty())
        patchHistory_.push_back({frame.frameIndex, detector_.framePatches(), detector_.framePatchesOmitted()});
    const DetectionSummary& now = detector_.summary();
    placeHistory_.push_back({frame.frameIndex, now.stabilizationState, now.stabilizationMethod, now.stabilizationDx,
        now.stabilizationDy, now.stabilizationStepDx, now.stabilizationStepDy, now.sensorDx, now.sensorDy});
    const auto oldest = ring_.oldestFrameIndex();
    while (!patchHistory_.empty() && (!oldest || patchHistory_.front().frameIndex < *oldest)) patchHistory_.pop_front();
    while (!placeHistory_.empty() && (!oldest || placeHistory_.front().frameIndex < *oldest)) placeHistory_.pop_front();
    while (!endedClips_.empty() && (!oldest || endedClips_.front().lastFrame < *oldest)) endedClips_.pop_front();
}

// Frames added to the clip bring their patches and the place of the picture,
// when there is something to say. Frames before the clip's go to its front.
void EventCapture::addClipRecords(uint64_t first, uint64_t last)
{
    const auto add = [&](const auto& history, auto& kept, const auto& recordOf, const auto& says) {
        auto at = std::lower_bound(history.begin(), history.end(), first,
            [](const auto& entry, uint64_t frame) { return entry.frameIndex < frame; });
        auto to = !kept.empty() && kept.front().frameIndex > last ? kept.begin() : kept.end();
        for (; at != history.end() && at->frameIndex <= last; ++at)
            if (says(*at)) to = std::next(kept.insert(to, recordOf(*at)));
    };
    add(patchHistory_, clip_.patches, [](const FramePatches& entry) { return entry; }, [](const FramePatches&) { return true; });
    add(placeHistory_, clip_.offsets, [](const FramePlace& place) { return FrameOffset{place.frameIndex, place.sensorDx, place.sensorDy}; },
        [](const FramePlace& place) { return place.sensorDx || place.sensorDy; });
}

std::optional<size_t> EventCapture::endOfClip() const
{
    const auto quiet = [this](const FramePtr& frame) {
        return std::chrono::duration<double>(frame->intervalTime() - lastFiringTime_).count() >= captureSettings_.postSeconds;
    };
    size_t kept = clip_.frames.size();
    while (kept > 0 && quiet(clip_.frames[kept - 1])) --kept;
    return kept < clip_.frames.size() ? std::optional(kept + 1) : std::nullopt;
}

void EventCapture::endQuietClip()
{
    if (collecting_ && endOfClip()) handOff("post-event interval complete");
}

void EventCapture::onFrame(const FramePtr& frame, DetectionDisplayRequest display, FrameShift shift)
{
    ring_.push(frame);
    detector_.analyze(frame, display, shift);
    rememberFrame(*frame);
    if (!monitoring_)
    {
        detector_.updateReference(*frame);
        return;
    }
    const bool firing = detector_.firing();
    if (!detector_.candidates().empty())
    {
        endQuietClip();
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
            addClipRecords(frame->frameIndex, frame->frameIndex);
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
        addClipRecords(frame->frameIndex, frame->frameIndex);
    }
    if (collecting_)
    {
        // A flash without a new candidate does not bring back a clip that has ended.
        if (firing && endOfClip().value_or(clip_.frames.size()) == clip_.frames.size()) lastFiringTime_ = frame->intervalTime();
        const std::optional<size_t> end = endOfClip();
        const size_t waited = end ? clip_.frames.size() - *end : 0;
        if (!waited) rememberPeak(*frame);
        if (detector_.summary().newlyReleased) clip_.releases.push_back({frame->frameIndex, frame->timestamp, frame->timestampKnown});
        if (end)
        {
            if (waited >= lookBack_ || clip_.payloadBytes >= maxClipBytes_) handOff("post-event interval complete");
        }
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
void EventCapture::setLookBack(size_t frames)
{
    if (frames == lookBack_) return;
    lookBack_ = frames;
    ring_.setLookBack(frames);
}
const DetectionSummary& EventCapture::detectionSummary() const { return detector_.summary(); }
const std::vector<DetectionSummary>& EventCapture::detectionCandidates() const { return detector_.candidates(); }
DetectionView EventCapture::detectionView() const { return detector_.view(); }

// Keep the observer's request time and the latest retained source frame time separately.
bool EventCapture::saveNow(std::chrono::system_clock::time_point requestedAt)
{
    if (!monitoring_) return false;
    const auto frames=ring_.stored();
    if (frames.empty()) return false;
    endQuietClip();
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

FaintClipAnswer EventCapture::saveFaint(const FaintFind& find)
{
    if (!monitoring_) return {};
    const auto caught = [&find](const ClipTrigger& trigger) { return caughtAsWell(trigger, find); };
    if (collecting_ && std::any_of(clip_.triggers.begin(), clip_.triggers.end(), caught))
        return faintClipAnswer(FaintClipAnswer::Result::Held, clip_.triggers.front(), clip_.number);
    for (const EndedClip& ended : endedClips_)
        if (std::any_of(ended.triggers.begin(), ended.triggers.end(), caught))
            return faintClipAnswer(FaintClipAnswer::Result::Held, ended.triggers.front(), ended.number);
    return saveAt(find.frameIndex, find.timestamp, [&](const Frame& frame) { return faintTrigger(find, frame); });
}

FaintClipAnswer EventCapture::saveStreak(const FaintStreak& streak)
{
    if (!monitoring_) return {};
    const auto isSame = [&streak](const ClipTrigger& trigger) { return trigger.kind == TriggerKind::Streak && trigger.streak.id == streak.id; };
    // The clip goes on as long as the light does, as with a light that the detector follows.
    const auto goOn = [&] {
        if (endOfClip()) return;
        for (const FramePtr& frame : clip_.frames)
            if (frame->frameIndex == streak.places.back().lastFrame) lastFiringTime_ = std::max(lastFiringTime_, frame->intervalTime());
    };
    if (collecting_)
        if (const auto known = std::find_if(clip_.triggers.begin(), clip_.triggers.end(), isSame); known != clip_.triggers.end())
        {
            known->streak = streak;
            goOn();
            return faintClipAnswer(FaintClipAnswer::Result::Joined, clip_.triggers.front(), clip_.number);
        }
    for (const EndedClip& ended : endedClips_)
        if (std::any_of(ended.triggers.begin(), ended.triggers.end(), isSame))
            return faintClipAnswer(FaintClipAnswer::Result::Held, ended.triggers.front(), ended.number);
    const StreakPlace& first = streak.places.front();
    const FaintClipAnswer answer = saveAt(first.firstFrame, first.firstTime, [&](const Frame& frame) { return streakTrigger(streak, frame); });
    if (answer.result != FaintClipAnswer::Result::Gone) goOn();
    return answer;
}

FaintClipAnswer EventCapture::saveAt(uint64_t frameIndex, std::chrono::system_clock::time_point time,
    const std::function<ClipTrigger(const Frame&)>& make)
{
    const auto itsFrame = [&](const FramePtr& frame) { return frame->frameIndex == frameIndex && frame->timestamp == time; };
    const auto inClip = std::find_if(clip_.frames.begin(), clip_.frames.end(), itsFrame);
    if (collecting_ && inClip != clip_.frames.end())
    {
        // After the end of the clip a new one begins, as with a candidate.
        if (static_cast<size_t>(inClip - clip_.frames.begin()) >= endOfClip().value_or(clip_.frames.size())) endQuietClip();
        else
        {
            clip_.triggers.push_back(make(**inClip));
            lastFiringTime_ = std::max(lastFiringTime_, clip_.triggers.back().intervalTime);
            return joined();
        }
    }
    const std::vector<FramePtr> history = ring_.stored();
    const auto inRing = std::find_if(history.begin(), history.end(), itsFrame);
    if (inRing == history.end()) return {};
    const ClipTrigger trigger = make(**inRing);
    if (collecting_)
    {
        // With a very short history the open clip began after the flash. In the sky, a
        // clip that goes on from a full one begins without any history.
        size_t bytes = 0;
        std::vector<FramePtr> older;
        for (const FramePtr& frame : history)
            if ((clip_.frames.empty() || frame->frameIndex < clip_.frames.front()->frameIndex) && inHistory(*frame, trigger))
            {
                older.push_back(frame);
                bytes += frame->data.capacity();
            }
        if (clip_.payloadBytes + bytes >= maxClipBytes_) return {};
        addClipRecords(older.front()->frameIndex, older.back()->frameIndex);
        clip_.frames.insert(clip_.frames.begin(), older.begin(), older.end());
        clip_.payloadBytes += bytes;
        clip_.triggers.push_back(trigger);
        countFrames();
        return joined();
    }
    beginClip(trigger);
    FaintClipAnswer own = faintClipAnswer(FaintClipAnswer::Result::Own, trigger, clip_.number);
    own.trigger = trigger;
    return own;
}

FaintClipAnswer EventCapture::joined() const
{
    FaintClipAnswer answer = faintClipAnswer(FaintClipAnswer::Result::Joined, clip_.triggers.front(), clip_.number);
    answer.trigger = clip_.triggers.back();
    return answer;
}

ClipTrigger EventCapture::pastTrigger(TriggerKind kind, const Frame& frame) const
{
    ClipTrigger trigger;
    trigger.kind = kind;
    trigger.settings = detector_.summary().settings;
    trigger.onsetFrameIndex = trigger.triggerFrameIndex = frame.frameIndex;
    trigger.triggerTime = frame.timestamp;
    trigger.timestampKnown = frame.timestampKnown;
    trigger.intervalTime = frame.intervalTime();
    trigger.fallbackTiming = frame.fallbackTiming;
    trigger.testFlash = hasTestFlash(frame);
    const auto place = std::find_if(placeHistory_.begin(), placeHistory_.end(),
        [&](const FramePlace& p) { return p.frameIndex == frame.frameIndex; });
    if (place != placeHistory_.end())
    {
        trigger.stabilizationState = place->state;
        trigger.stabilizationMethod = place->method;
        trigger.stabilizationDx = place->dx;
        trigger.stabilizationDy = place->dy;
        trigger.stabilizationStepDx = place->stepDx;
        trigger.stabilizationStepDy = place->stepDy;
        trigger.sensorDx = place->sensorDx;
        trigger.sensorDy = place->sensorDy;
    }
    return trigger;
}

ClipTrigger EventCapture::faintTrigger(const FaintFind& find, const Frame& frame) const
{
    ClipTrigger trigger = pastTrigger(TriggerKind::Faint, frame);
    trigger.faint = find;
    trigger.momentFrame = frame.frameIndex;
    // A group is told about each moment once, whichever search saw it.
    if (collecting_)
        for (const ClipTrigger& other : clip_.triggers)
            if (other.momentFrame && other.kind != TriggerKind::Manual && other.testFlash == trigger.testFlash
                && sameMoment(other.intervalTime - trigger.intervalTime, find))
                trigger.momentFrame = other.momentFrame;
    setSquare(trigger, {find.x, find.y}, std::lround(find.widthPixels / 2), frame);
    return trigger;
}

ClipTrigger EventCapture::streakTrigger(const FaintStreak& streak, const Frame& frame) const
{
    ClipTrigger trigger = pastTrigger(TriggerKind::Streak, frame);
    trigger.streak = streak;
    // While the camera exposes, the light moves on by about one step.
    const StreakPlace &first = streak.places[0], &second = streak.places[1];
    setSquare(trigger, {std::lround(first.x), std::lround(first.y)}, std::lround(std::hypot(second.x - first.x, second.y - first.y) / 2) + 2, frame);
    return trigger;
}

bool EventCapture::inHistory(const Frame& frame, const ClipTrigger& trigger) const
{
    return std::chrono::duration<double>(trigger.intervalTime - frame.intervalTime()).count() <= captureSettings_.historySeconds;
}

// Counts the clip's frames before and after its first trigger. A clip that goes on from another
// one does not hold that frame: it is the last one of the clip before.
void EventCapture::countFrames()
{
    const uint64_t first = clip_.triggers.front().triggerFrameIndex;
    clip_.framesAfter = static_cast<int>(std::count_if(clip_.frames.begin(), clip_.frames.end(),
        [first](const FramePtr& frame) { return frame->frameIndex > first; }));
    clip_.framesBefore = static_cast<int>(std::count_if(clip_.frames.begin(), clip_.frames.end(),
        [first](const FramePtr& frame) { return frame->frameIndex < first; }));
}

void EventCapture::beginClip(const ClipTrigger& trigger, bool withHistory)
{
    collecting_ = true;
    clip_ = EventClip(budget_);
    clip_.number = ++clipsBegun_;
    openClip_ = clip_.number;
    clip_.captureSettings = captureSettings_;
    clip_.historyByteLimit = maxHistoryBytes_; clip_.collectionByteLimit = maxClipBytes_;
    // The ring can go back further than the history that the observer wants.
    if (withHistory)
        for (FramePtr& frame : ring_.stored())
            if (inHistory(*frame, trigger)) clip_.frames.push_back(std::move(frame));
    if (!clip_.frames.empty())
        clip_.availableHistorySeconds = std::max(0.0,
            std::chrono::duration<double>(trigger.intervalTime - clip_.frames.front()->intervalTime()).count());
    for (const auto& frame : clip_.frames) clip_.payloadBytes += frame->data.capacity();
    // Feature-75: the detector ran on every frame of the clip, so its
    // patches go with them.
    clip_.patchesRecorded = true;
    if (!clip_.frames.empty()) addClipRecords(clip_.frames.front()->frameIndex, clip_.frames.back()->frameIndex);
    clip_.triggers.push_back(trigger);
    countFrames();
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
    if (const std::optional<size_t> end = endOfClip())
    {
        reason = "post-event interval complete";
        while (clip_.frames.size() > *end)
        {
            clip_.payloadBytes -= clip_.frames.back()->data.capacity();
            clip_.frames.pop_back();
        }
        const uint64_t last = clip_.frames.back()->frameIndex;
        std::erase_if(clip_.patches, [last](const FramePatches& entry) { return entry.frameIndex > last; });
        std::erase_if(clip_.releases, [last](const ReleaseRecord& release) { return release.frameIndex > last; });
        countFrames();
    }
    collecting_ = false; lastFiringTime_ = {}; momentFrame_.reset();
    clip_.endReason = std::move(reason);
    if (!clip_.frames.empty()) endedClips_.push_back({clip_.frames.back()->frameIndex, clip_.triggers, clip_.number});
    EventClip finished = std::move(clip_); clip_ = {};
    if (onClip_) onClip_(std::move(finished));
    openClip_ = 0;
}
