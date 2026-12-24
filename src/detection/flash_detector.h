#pragma once

#include "core/frame.h"
#include "detection/detection_result.h"
#include "detection/shadow_motion.h"

#include <algorithm>
#include <deque>
#include <optional>
#include <utility>
#include <vector>

// Feature-50: how a frame is sampled relative to the detector's reference
// coordinates when shift stabilization is active. Off keeps the unshifted
// path; Integer shifts by whole pixels (even steps on raw Bayer mosaics);
// Subpixel uses bilinear interpolation (per-channel 2-pixel lattice on Bayer).
enum class ShiftMode { Off, Integer, Subpixel };

// Per-frame stabilization shift, estimator state, and visual lock bounds passed
// from FrameStabilizer into FlashDetector::analyze() without altering raw pixels.
struct FrameShift
{
    ShiftMode mode{ShiftMode::Off};
    // Displacement of the scene in this frame relative to the reference frame,
    // matching FeatureLock's sign: reference pixel (rx, ry) samples frame
    // coordinates (rx + dx, ry + dy).
    double dx{0};
    double dy{0};
    StabilizationState state{StabilizationState::Off};
    StabilizationMethod method{StabilizationMethod::None};
    StabilizationSource source{StabilizationSource::None};
    double estimatorMs{0};
    // Current-frame visual bounds of the active stabilization lock (AutoPatch
    // or IsolatedDisk) so the preview can show where stabilization locked.
    int lockX{0}, lockY{0}, lockWidth{0}, lockHeight{0};
    double driftSpeed{0}; // Pixels per second of source time, measured for the Sky watch.
    int recenterX{0}, recenterY{0}; // Reference change already applied to the live detector.
    bool referenceReset{false};
};

// A flash fit on native camera intensities (one per pixel). Width is the
// Gaussian FWHM in pixels. The score is a fit statistic, not a probability.
struct FlashFit
{
    int x{}, y{}, width{}, support{};
    double score{};
};

// Fits on one frame and whether the peak budget limited the search.
// The offline comparison omits already admitted patches.
struct FlashFits
{
    std::vector<FlashFit> peaks;
    int evaluated{};
    bool limited{};
    double bestScore{};
};

// Feature-9: per-pixel running reference and variance, in native sample
// units. A robust grid estimate supplies a noise floor. At least one compact
// patch over K must satisfy the size limits. Spatially separate patches have
// independent persistence; all new candidates are reported.
//
// The source thread owns all state. Frames are read only. Reference and
// variance are held only within passing patch boxes plus one pixel. Background
// elsewhere keeps learning, including while a clip is open. Measurement and
// learning are separate so capture can retain the actual pre-update difference.
// Display requests only produce derived data; they never change decisions.
//
// Feature-11 adds three settings, all off on the Moon. Masked pixels are not
// tested and do not count. A frame where a set share of the unmasked pixels
// is at K fires as a large brightening, and the whole frame is held from
// learning while it lasts. A patch or brightening that fires longer than the
// release limit is learned like the background.
//
// Feature-13 adds the same tests with the sign reversed, off by default:
// dark patches with their own size limits, and a large darkening. Since
// Feature-45 a detector looks for one direction only: with darkening (the
// shadows' watch) it tests falls and nothing that rises, and every
// measurement it reports, the history and the sigma map are of falls. The
// clip's peak preview is the strongest passing patch in the watched
// direction (rise or fall).
class FlashDetector
{
public:
    // Feature-52: initial learning period (1 x Reference time, capped at 15 s,
    // minimum 5 frames) so per-pixel noise settles before scoring or triggering.
    static constexpr double kMaxWarmupSeconds = 15.0;
    static constexpr size_t kMinWarmupFrames = 5;

    explicit FlashDetector(DetectionSettings settings = {}, MemoryBudget budget = {});
    // Repeated settling frames reuse charged arrays instead of reallocating
    // full images. A normal reset releases them for a new run/layout.
    void reset(bool releaseBuffers = true);
    // Retain the learned reference, but confirm patches again after arming.
    void rearm();
    void setSettings(const DetectionSettings& settings);
    void setWarmupEnabled(bool enabled) { warmupEnabled_ = enabled; }
    [[nodiscard]] bool warmupEnabled() const { return warmupEnabled_; }

    // Source thread, in this order for each frame: analyze, inspect/copy derived
    // measurements, updateReference with that same immutable frame.
    // An optional shift (Feature-50) samples frame coordinates (x + dx, y + dy)
    // while mapping reported peak/box coordinates back to native frame space.
    bool analyze(const Frame& frame, DetectionDisplayRequest display = {}, FrameShift shift = {});
    // Shared inputs let the next frame check limb motion without copying pixels.
    bool analyze(const FramePtr& frame, DetectionDisplayRequest display = {}, FrameShift shift = {});
    void updateReference(const Frame& frame);
    // Feature-50: in-place integer shift of the learned mean/variance by
    // (stepX, stepY) when accumulated drift exceeds margin, initializing only
    // the newly exposed border strip from frame at newShift.
    void recenterReference(int stepX, int stepY, const Frame& frame, FrameShift newShift);
    [[nodiscard]] const std::vector<DetectionSummary>& candidates() const;
    [[nodiscard]] const DetectionSummary& strongestPatch() const;
    // Feature-75: the passing patches of the last analysed frame, at most
    // kMaxRecordedPatches of the strongest, and how many more there were.
    static constexpr size_t kMaxRecordedPatches = 16;
    [[nodiscard]] const std::vector<PatchRecord>& framePatches() const { return framePatches_; }
    [[nodiscard]] int framePatchesOmitted() const { return framePatchesOmitted_; }

    [[nodiscard]] bool firing() const;
    [[nodiscard]] const DetectionSummary& summary() const;
    [[nodiscard]] DetectionView view() const;
    // Before updateReference: reuses the caller's charged buffer for this
    // frame's actual pre-update display difference.
    void difference(const Frame& frame, BudgetVector<float>& values) const;
    // Feature-26: the noise one pixel's test uses, in native ADU: its learned
    // spread, but never below the frame's noise floor. Zero before learning.
    [[nodiscard]] double pixelNoise(size_t pixel) const;
    // Offline experiment between analyze and updateReference, read-only.
    // No effect on thresholds, history, reference protection or clip admission.
    [[nodiscard]] FlashFits matchedFlashes(const Frame& frame, double minimumScore) const;
    // Bytes a copy of this detector holds for a frame of this many pixels.
    [[nodiscard]] static size_t workingBytes(size_t pixels, const DetectionSettings& settings);

private:
    [[nodiscard]] FlashFits fitFlashes(const Frame& frame, double minimumScore, bool supplementalOnly) const;
    bool analyzeFrame(const Frame& frame, DetectionDisplayRequest display, FrameShift shift, const Frame* previous);
    FramePtr previousFrame_;
    DetectionSettings settings_;
    DetectionSummary summary_;
    DetectionSummary strongest_;
    MemoryBudget budget_;
    ShadowMotion motion_;
    BudgetVector<float> mean_;
    BudgetVector<float> variance_;
    BudgetVector<float> grid_;
    // Sparse 8-connected patch work space, reused between frames.
    BudgetVector<size_t> thresholdPixels_;
    BudgetVector<float> thresholdSigma_;
    BudgetVector<uint8_t> visited_;
    BudgetVector<size_t> pending_;
    // Pixels that do not learn from this frame. Only patches count as
    // protected in the summary. Invalid samples and new seeds are skipped.
    BudgetVector<uint8_t> protected_;
    static constexpr uint8_t kProtectedPatch = 1;
    static constexpr uint8_t kNotLearning = 2;
    static constexpr uint8_t kOverflow = 4; // Search scratch only, does not suppress learning.
    // Feature-11: the mask as pixels, built for one mask and frame size.
    BudgetVector<uint8_t> masked_;
    // Valid samples since a shifted reference pixel came into view.
    // Keep tracking after mask removal until reset so newly uncovered
    // pixels get a clean seed. 255 denotes a mature reference.
    bool trackSamples_{false};
    BudgetVector<uint8_t> referenceAge_;
    [[nodiscard]] uint8_t referenceWarmupFrames() const;
    // Feature-85, stabilized shadows: referenceAge_ counts up on every frame that
    // teaches a pixel and down on every frame it is out of view. The outermost
    // rows and columns come into view only now and then. Without the count, one
    // sample passed for a reference without noise, and any ground was 20 sigma.
    [[nodiscard]] bool countsViews(const FrameShift& shift) const
    {
        return settings_.darkening && settings_.stabilizeDetection && shift.mode != ShiftMode::Off
            && shift.method != StabilizationMethod::StarField;
    }
    // Pixels with a lower count are "fresh": seen for less than about a second,
    // or early on in fewer than half the frames learned so far.
    [[nodiscard]] uint8_t matureAge() const
    {
        return static_cast<uint8_t>(std::min<size_t>(referenceWarmupFrames(), (learnedFrames_ + 1) / 2));
    }
    DetectionMask maskBuiltFor_;
    int maskWidth_{0}, maskHeight_{0};
    size_t unmaskedPixels_{0};
    // A large brightening or darkening in progress: since which frame and
    // for how long. While one is held, the whole frame is held from learning.
    struct LargeChange
    {
        bool active{false};
        uint64_t onset{0};
        double seconds{0};
    };
    LargeChange largeChange_;
    bool holdAll_{false};
    // Carries a passing patch across frames for spatial matching and confirmation.
    struct Patch
    {
        DetectionSummary measured;
        int refBoxX{0}, refBoxY{0}, refBoxWidth{0}, refBoxHeight{0};
        int consecutive{0};
        double seconds{0};
    };
    std::vector<Patch> active_;
    std::vector<PatchRecord> framePatches_;
    int framePatchesOmitted_{0};
    // Never reuse a number while an earlier clip or its history can survive.
    uint32_t nextTrack_{1};
    int recenteredX_{0}, recenteredY_{0};
    // The ground's position on the last frame that had one, including recentres.
    std::optional<std::pair<double, double>> groundPosition_;
    std::vector<DetectionSummary> candidates_;
    size_t learnedFrames_{0};
    double learnedSeconds_{0};
    bool warmupEnabled_{false};
    bool firstFrame_{false};
    std::deque<DetectionHistoryPoint> history_;
    std::shared_ptr<const DetectionMap> map_;
    int width_{0}, height_{0};
    PixelFormat format_{PixelFormat::Mono8};
    int bits_{0};
    BitAlignment alignment_{BitAlignment::Low};
    BayerPattern bayer_{BayerPattern::None};
    std::optional<std::chrono::nanoseconds> previousTime_;
    double frameInterval_{0};
    bool awaitingUpdate_{false};
    FrameShift lastShift_{};
    // Exact camera-to-reference mapping used by the last scoring pass.
    int nativeDx_{}, nativeDy_{}, left_{}, right_{}, top_{}, bottom_{};
    float ceiling_{};
    // Feature-79: the reference pixels above the ceiling, grown by the
    // margin. Empty when the margin or the ceiling is off.
    BudgetVector<uint8_t> glare_;
    void buildGlare(float ceiling);
    [[nodiscard]] bool aboveCeiling(size_t i, float ceiling) const
    {
        return glare_.empty() ? mean_[i] > ceiling : glare_[i] != 0;
    }
    std::vector<float> rowBuf_;
};
