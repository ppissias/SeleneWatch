#pragma once

#include "detection/detection_settings.h"
#include "core/frame.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

// Which derived detector map, if any, to show on the preview (Mask highlights
// pixels excluded by Ignore brighter than, a horizon mask, or shifted borders).
enum class DetectionOverlay { None, Sigma, Noise, Mask };

// A request for derived display data. It has no effect on trigger decisions.
struct DetectionDisplayRequest
{
    DetectionOverlay overlay{DetectionOverlay::None};
    int probeX{-1};
    int probeY{-1};
    bool makeMap{false};
};

// What a measurement found: a compact patch that rose or fell (Feature-13),
// or a large share of the frame that rose (Feature-11) or fell at once.
enum class ChangeKind { Rise, LargeRise, Fall, LargeFall };

// Feature-50: runtime shift stabilization state, active estimator, and why it was chosen.
enum class StabilizationState { Off, Locked, GraceHold, LostFallback };
enum class StabilizationMethod { None, FeatureLock, DiskCentroid, StarField };
enum class StabilizationSource { None, IsolatedDisk, GuidingBox, AutoPatch };

[[nodiscard]] inline const char* stabilizationStateName(StabilizationState state)
{
    switch (state)
    {
    case StabilizationState::Off: return "off";
    case StabilizationState::Locked: return "locked";
    case StabilizationState::GraceHold: return "grace_hold";
    case StabilizationState::LostFallback: return "lost_fallback";
    }
    return "off";
}

[[nodiscard]] inline const char* stabilizationMethodName(StabilizationMethod method)
{
    switch (method)
    {
    case StabilizationMethod::None: return "none";
    case StabilizationMethod::FeatureLock: return "feature_lock";
    case StabilizationMethod::DiskCentroid: return "disk_centroid";
    case StabilizationMethod::StarField: return "star_field";
    }
    return "none";
}

// Feature-76. Evidence at the trigger frame. A zero score means no
// qualifying fit. The width is the best template FWHM in camera pixels.
struct FlashEvidence
{
    double score{};
    int width{};
    bool enhancedOnly{};
    bool limited{};
    bool unsupported{};
    [[nodiscard]] const char* method() const
    {
        if (enhancedOnly) return "enhanced";
        return score > 0 ? "standard+enhanced" : "standard";
    }
};

// Measurements of one frame in native ADU and per-pixel noise units.
struct DetectionSummary
{
    ChangeKind change{ChangeKind::Rise};
    // A large change: the share of the unmasked pixels at K, and the
    // frame's median difference from the background.
    double share{0};
    double medianDifferenceAdu{0};
    // Patches, or a large change, that reached the release limit on this
    // frame and are now learned into the background.
    size_t newlyReleased{0};
    // Feature-13 and Feature-45: with darkening the detector looks for falls,
    // and every measurement here describes them: brightPixels counts pixels
    // that fell by K, peakSigma is the deepest fall in units of the noise,
    // peakAdu its (negative) difference in ADU, and the box and peak place
    // them. patchSearchLimited then says the dark pixels were too many.
    DetectionSettings settings;
    uint64_t frameIndex{0};
    std::chrono::system_clock::time_point time{};
    bool timestampKnown{true};
    bool fallbackTiming{false};
    bool testFlash{false}; // hasTestFlash() of the frame.
    double noiseFloor{0.5};
    double peakSigma{0};
    double peakAdu{0};
    uint32_t track{0}; // Passing patch, retained even on a clip boundary.
    int sensorDx{0}, sensorDy{0}; // Sensor minus initial reference, including recentres.
    int peakX{0};
    int peakY{0};
    int brightPixels{0};
    int boxX{0}, boxY{0}, boxWidth{0}, boxHeight{0};
    // Feature-75: the patch's shape from its pixels' spread: its length
    // along its long axis and how many times longer than wide it is, in
    // pixels. One pixel is 1 long and 1 wide.
    double patchLength{1}, patchElongation{1};
    double probeNoise{0};
    int probeX{-1}, probeY{-1};
    // The probe pixel's learned background, a share of full scale (negative
    // when not measured), and whether Ignore brighter than leaves it out.
    // The detector judges the ceiling on this background, not on the frame,
    // so a test flash at the probe does not exclude its own pixel.
    double probeBackgroundShare{-1};
    bool probeAboveCeiling{false};
    double processingMs{0};
    double flashFitMs{0}; // Included in processingMs.
    bool ready{false};
    bool warmingUp{false};
    double warmupTotalSeconds{0};
    double warmupRemainingSeconds{0};
    bool passed{false};
    bool triggered{false};
    bool firing{false};
    bool freshReference{false}; // The peak was in view too briefly to know its noise: a strip or edge of the stabilized view.
    bool limbMotion{false};     // The neighbouring limb explains the measured dimming.
    bool groundMotion{false};   // A pixel or two of moving ground explains it (Feature-85).
    bool limbUnchecked{false}; // No previous image or the per-frame fit budget ran out.
    int limbChecks{0}; // Total limb fits attempted on this frame.
    bool patchSearchLimited{false}; // Some dense regions were omitted from compact search.
    bool overlaySkipped{false};
    uint64_t onsetFrameIndex{0};
    size_t newCandidates{0}, activePatches{0}, protectedPixels{0}, learningFrames{0};
    double longestActiveSeconds{0};
    // Feature-50: stabilization telemetry for this frame.
    StabilizationState stabilizationState{StabilizationState::Off};
    StabilizationMethod stabilizationMethod{StabilizationMethod::None};
    StabilizationSource stabilizationSource{StabilizationSource::None};
    double stabilizationDx{0};
    double stabilizationDy{0};
    // How far the ground moved since the frame before, in px. Zero without one.
    double stabilizationStepDx{0};
    double stabilizationStepDy{0};
    double stabilizationMs{0};
    double starDriftSpeed{0}; // Pixels per second of source time.
    int stabilizationLockX{0};
    int stabilizationLockY{0};
    int stabilizationLockWidth{0};
    int stabilizationLockHeight{0};
    FlashEvidence flash;
    bool motionOnly{}; // Triggered by three locked shadow patches. Pixel count uses K = 6.
    double motionSpeed{0}; // Of that path, in px per second.
    bool motionSkipped{}; // Ready, but no usable alignment, continuity or search budget.
};

// Feature-75: one passing patch on one analysed frame, as the detector saw
// it. Patches that continue one another from frame to frame share a track:
// the number of the first patch of the chain, unique within a detector run.
// The centre is the mean of the patch's pixels in the detector's reference
// coordinates, which follow the Moon when detection is stabilized and the
// stars when star drift is compensated; elsewhere they are the frame's.
struct PatchRecord
{
    uint32_t track{0};
    int peakX{0}, peakY{0}; // The strongest pixel, on the sensor.
    double centreX{0}, centreY{0};
    int boxX{0}, boxY{0}, boxWidth{0}, boxHeight{0}; // On the sensor.
    int pixels{0};
    double peakSigma{0};
    double length{1}, elongation{1};
    bool triggered{false};
};

// A compact reading for the live history plot, on the source's interval clock.
// With darkening, the deepest fall and the pixels that fell by K.
struct DetectionHistoryPoint
{
    std::chrono::nanoseconds time;
    double peakSigma{0};
    int brightPixels{0};
};

// Only a brightening is told to a group watch, and a test flash stays on this PC.
[[nodiscard]] inline bool isRealFlash(const DetectionSummary& candidate)
{
    return candidate.passed && candidate.change == ChangeKind::Rise && !candidate.testFlash;
}

// A map of the exact pre-update reference/noise used for a frame's decision:
// the change in sigma (a fall, with darkening), or the noise in ADU. The GUI
// colours it without accessing detector state.
struct DetectionMap
{
    explicit DetectionMap(MemoryBudget budget = {}) : values(BudgetAllocator<float>(std::move(budget))) {}
    int width{0}, height{0};
    DetectionOverlay kind{DetectionOverlay::None};
    BudgetVector<float> values;
};

// Immutable display snapshot, sent together with its frame in the preview slot.
struct DetectionView
{
    DetectionSummary summary;
    std::vector<DetectionHistoryPoint> history;
    std::shared_ptr<const DetectionMap> map;
    bool monitoring{false};
    bool settling{false};
};
