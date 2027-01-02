#pragma once

#include "core/frame.h"
#include "core/observing_site.h"
#include "core/point_width.h"
#include "core/stream_info.h"
#include "detection/detection_result.h"
#include "detection/faint_streak_search.h"
#include "core/capture_settings.h"

#include <chrono>
#include <optional>
#include <vector>

// How a trigger entered the clip: through detection, the observer's Save now
// request, the faint search for flashes (Feature-104) or the one for meteors (Feature-148).
enum class TriggerKind { Automatic, Manual, Faint, Streak };

// Feature-104: a possible faint flash as the search measured it, which asks
// for a clip. id is its number in the watch's faint.txt. The search decides
// after the flash, so its frame lies some frames back.
struct FaintFind
{
    int id{0};
    uint64_t frameIndex{0};
    std::chrono::system_clock::time_point timestamp{};
    int x{0}, y{0};
    double score{0};
    int framesSummed{1};
    double heightAdu{0}, backgroundAdu{0}, widthPixels{0};
    int framesLit{1};
    std::chrono::nanoseconds litBefore{}; // From its first lit frame to the brightest one, which is the trigger's.
    // Set when the watch or the recording ended this many frames after it, too
    // soon to judge the light. Such a find is saved, and no group hears of it.
    std::optional<int> endedAfter;

    // Feature-135: what the search read on each frame around it, from two before the trigger's
    // to three after it, in multiples of its own noise. A frame that it skipped is missing.
    struct Reading
    {
        uint64_t frameIndex{0};
        float sigma{0};
    };
    std::vector<Reading> readings;
    double searchWidthPixels{0};                // The width of a point of light that it looked for.
    uint64_t firstLitFrame{0}, lastLitFrame{0}; // About when it was lit. Zero when not known.
};

// The frames whose light made the score: the trigger's, or the last three up to it.
// Empty when the readings do not name them all.
[[nodiscard]] inline std::vector<uint64_t> framesOfScore(const FaintFind& find)
{
    std::vector<uint64_t> frames;
    for (const FaintFind::Reading& reading : find.readings)
        if (reading.frameIndex <= find.frameIndex) frames.push_back(reading.frameIndex);
    const auto used = static_cast<size_t>(std::max(1, find.framesSummed));
    if (frames.size() < used || frames.back() != find.frameIndex) return {};
    frames.erase(frames.begin(), frames.end() - static_cast<std::ptrdiff_t>(used));
    return frames;
}

// One candidate inside a clip.
struct ClipTrigger
{
    uint64_t onsetFrameIndex{0};
    uint64_t triggerFrameIndex{0};
    std::chrono::system_clock::time_point triggerTime{};
    int brightPixelCount{0};

    // True when this is not a new candidate: the previous clip reached its
    // length cap while the detector was still firing, and this clip carries on.
    bool continuesPreviousClip{false};

    DetectionSettings settings;
    double peakSigma{0};
    double noiseFloor{0.5};
    int peakX{0}, peakY{0};
    int boxX{0}, boxY{0}, boxWidth{0}, boxHeight{0};
    size_t activePatches{0}, protectedPixels{0}, learningFrames{0};
    double longestActiveSeconds{0};
    TriggerKind kind{TriggerKind::Automatic};
    std::chrono::system_clock::time_point requestedAt{}; // Host UTC for a manual request.
    std::chrono::system_clock::time_point requestSourceTime{}; // Original application time, retained across continuations.

    // What fired an automatic trigger: a patch that rose or fell (Feature-13),
    // or a large share of the frame (Feature-11), with that share and the
    // frame's median difference. peakAdu is the strongest pixel's difference
    // from the background, negative for a fall.
    ChangeKind change{ChangeKind::Rise};
    double share{0};
    double medianDifferenceAdu{0};
    double peakAdu{0};

    // Feature-50: stabilization state and measured shift on this trigger frame.
    StabilizationState stabilizationState{StabilizationState::Off};
    StabilizationMethod stabilizationMethod{StabilizationMethod::None};
    double stabilizationDx{0};
    double stabilizationDy{0};
    double stabilizationStepDx{0}, stabilizationStepDy{0}; // Since the frame before, px.
    double starDriftSpeed{0}; // Measured sky drift in pixels per second.
    bool freshReference{false};
    bool limbMotion{false};
    bool groundMotion{false};
    bool limbUnchecked{false};
    bool patchSearchLimited{false};
    bool timestampKnown{true};
    bool requestSourceTimeKnown{true};
    bool fallbackTiming{false};
    std::chrono::nanoseconds intervalTime{};
    FlashEvidence flash;
    bool motionOnly{}; // Three-frame shadow confirmation, with onset two source frames earlier.
    double motionSpeed{0}; // Of that path, px per second.
    bool motionSkipped{};
    bool testFlash{false}; // hasTestFlash() of the trigger frame.
    uint32_t track{0}; // Links a continuation to its patches even without the preceding frame.
    uint64_t momentFrame{0}; // FlashMoment::frame, for a real flash and for a find of the faint search.
    int sensorDx{0}, sensorDy{0};
    FaintFind faint; // Of a trigger of kind Faint. Its peak and box are the spot's place and width.
    FaintStreak streak; // Of a trigger of kind Streak, which is its first frame, with the light's place there.
};

// Feature-104, Feature-148: what became of a find's request for a clip.
struct FaintClipAnswer
{
    // Own: a clip was begun for it. Joined: it was added to the clip open then.
    // Held: another clip has the flash, because the live detection or a check
    // for the group caught it too. Gone: its frame is no longer in memory.
    enum class Result { Own, Joined, Held, Gone };
    Result result{Result::Gone};
    // The first trigger of the clip that holds it, which names that clip.
    uint64_t clipFrame{0};
    std::chrono::system_clock::time_point clipTime{};
    bool clipTimeKnown{true};
    uint64_t clip{0}; // EventClip::number of that clip.
    std::optional<ClipTrigger> trigger; // Of an own or joined clip: the find as the clip has it.
};

// A patch or large change in the clip that reached the release limit and
// from then on was learned into the background (Feature-11).
struct ReleaseRecord
{
    uint64_t frameIndex{0};
    std::chrono::system_clock::time_point time{};
    bool timestampKnown{true};
};

// Feature-75: the detector's passing patches on one frame of a clip.
struct FramePatches
{
    uint64_t frameIndex{0};
    std::vector<PatchRecord> patches;
    int omitted{0}; // More patches on that frame than were kept.
};

// Feature-145: where the picture stood on a frame, in whole pixels: its place
// on the sensor less the detector's reference.
struct FrameOffset
{
    uint64_t frameIndex{0};
    int x{0}, y{0};
};

// The frames on which the detector followed the patch of this trigger, the
// trigger's own included.
[[nodiscard]] int framesFollowed(const std::vector<FramePatches>& patches, const ClipTrigger& trigger);

// Flashes that follow each other within half a second are one moment of a clip,
// wherever they are in the picture. A group watch is told about each moment
// once. frame is the frame of its first flash.
struct FlashMoment
{
    uint64_t clip{0}; // EventClip::number
    uint64_t frame{0};
    [[nodiscard]] auto operator<=>(const FlashMoment&) const = default;
};
inline constexpr std::chrono::milliseconds kFlashMomentGap{500};

// Frames kept around one or more candidates, oldest first.
// The frames are shared with the ring and with any overlapping clip.
struct EventClip
{
    EventClip() = default;
    explicit EventClip(MemoryBudget budget) : peakDifference(BudgetAllocator<float>(std::move(budget))) {}
    std::vector<FramePtr> frames;

    // At least one. The first trigger names the clip.
    std::vector<ClipTrigger> triggers;

    // Strongest passing frame in this clip and its actual difference from
    // the pre-update reference. This is derived data, never evidence pixels.
    DetectionSummary peak;
    BudgetVector<float> peakDifference;
    bool previewLimited{false};
    CaptureSettings captureSettings;
    bool meteorOnly{false}; // Snapshot of the fast sky watch's opt-in retention policy.
    std::string endReason;
    size_t payloadBytes{0};
    size_t historyByteLimit{0}, collectionByteLimit{0}, writerByteLimit{0};
    double availableHistorySeconds{0};

    // Frames before and after the first trigger frame.
    int framesBefore{0};
    int framesAfter{0};

    std::vector<ReleaseRecord> releases;
    // Feature-75: what the detector saw on the clip's frames, for the frames
    // with passing patches, oldest first. Empty when it saw nothing; a clip
    // without the detector running has none either.
    std::vector<FramePatches> patches;
    bool patchesRecorded{false};
    // Feature-145: for the frames on which the picture had moved, oldest first.
    std::vector<FrameOffset> offsets;
    // When this clip continues a long event: the first trigger time of the
    // clip before, which names that clip's folder.
    std::optional<std::chrono::system_clock::time_point> continuesClipTriggeredAt;

    // What the source said about its stream. Added when the clip is handed
    // to the writer.
    StreamInfo stream;
    uint64_t runId{0};

    // Feature-14, added at hand-off too: who observed from where with what,
    // the last clock check, and the continuous recording the clip fell in.
    ObservingSite site;
    std::string clockRecord;
    // Feature-79: how wide a point of light is tonight, when known.
    PointWidth pointWidth;
    std::string duringRecording;
    // Feature-93: provenance tag when promoted from a collaborative recovery check,
    // and the group event the check was for.
    std::string collabOrigin;
    std::string collabEventId;
    // Feature-95: counts the clips begun since the program started, from 1, so
    // that the end of a group watch can wait for the clips begun before it.
    // Zero for a clip that did not come from the live detector.
    uint64_t number{0};
};

// Feature-104, Feature-148: only a faint search asked for this clip, neither the live
// detection nor the observer.
[[nodiscard]] bool fromFaintSearchOnly(const EventClip& clip);
// The answer that names a clip by its first trigger.
[[nodiscard]] FaintClipAnswer faintClipAnswer(FaintClipAnswer::Result result, const ClipTrigger& first, uint64_t clip);
