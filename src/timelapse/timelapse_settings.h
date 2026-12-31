#pragma once

#include <QtCore/QDateTime>
#include "recording/ffmpeg_video.h"

#include <QtCore/QRect>
#include <QtCore/QString>

#include <array>
#include <optional>
#include <vector>

enum class TimelapsePreset
{
    Moon,
    Planet,
    FixedCamera
};

enum class SharpeningPreset
{
    Off,
    Mild,
    Medium,
    Custom
};

enum class SharpeningMethod
{
    UnsharpMask,
    Wavelets,
    WaveletsAndUsm
};

// Feature-84: spacing of the à trous wavelet layers. Dyadic doubles the
// kernel step each layer (1, 2, 4, 8, 16, 32 px); linear adds one (1 to 6 px).
enum class WaveletScales
{
    Dyadic,
    Linear
};

// Feature-84: where each wavelet layer's noise floor comes from. Measured is
// the layer's own noise, estimated from the finest layer; Shared is the
// Noise threshold on a 0–1 scale, which wavelets used before Feature-84.
enum class WaveletNoiseFloor
{
    Measured,
    Shared
};

// Feature-84: deconvolution applied before the wavelets.
enum class DeconvolutionMethod
{
    Off,
    LucyRichardson,
    Wiener
};

// Feature-84: the blur the deconvolution undoes.
enum class PsfShape
{
    Gaussian,
    Moffat,
    Image
};

enum class StretchCurve
{
    Gamma,
    Asinh
};

enum class RegionMaskMode
{
    Off,
    AutoBrightTarget, // Automatically wraps bright planet & rings above sky floor
    ManualEllipse,    // Observer-drawn ellipse on the preview
    ManualBox         // Observer-drawn rectangle on the preview
};

enum class BrightnessLevellingMode
{
    Off,
    Global,          // Robust affine match: removes uniform cloud dimming & haze while preserving shadows
    GlobalAndPatchy, // Global match + smooth low-frequency spatial grid for uneven clouds (Moon)
    PlanetTarget     // Matches the auto-detected bright planet disc & surrounding sky (ignores whole-frame sky)
};

enum class QualityFilterMode
{
    LocalMedian,     // Compare each stack against median of surrounding neighbors (robust to airmass/shadow drift)
    GlobalMedian,    // Compare each stack against overall session median
    KeepBestPct,     // Keep the sharpest N% of stacks overall
    AbsoluteMinimum  // Feature-87: keep stacks whose quality score is at least minQualityAbsolute
};

// Feature-32: a time-lapse also ends with the session's Ends setting; the
// window stops it then. The values are those saved before Duration and the
// UTC end time moved there.
enum class StopConditionKind
{
    Manual = 0,
    StackCount = 3
};

[[nodiscard]] const char* timelapsePresetName(TimelapsePreset preset);
[[nodiscard]] const char* sharpeningPresetName(SharpeningPreset preset);
[[nodiscard]] const char* sharpeningMethodName(SharpeningMethod method);
[[nodiscard]] const char* waveletScalesName(WaveletScales scales);
[[nodiscard]] const char* waveletNoiseFloorName(WaveletNoiseFloor floor);
[[nodiscard]] const char* deconvolutionMethodName(DeconvolutionMethod method);
[[nodiscard]] const char* psfShapeName(PsfShape shape);
[[nodiscard]] const char* stretchCurveName(StretchCurve curve);
[[nodiscard]] const char* regionMaskModeName(RegionMaskMode mode);
[[nodiscard]] const char* brightnessLevellingModeName(BrightnessLevellingMode mode);
[[nodiscard]] const char* qualityFilterModeName(QualityFilterMode mode);

// Linear float sharpening settings applied identically to every stack in
// the processed FITS stacks and the After preview. Video stretch is separate.
// The steps run in this order on linear data: pre-denoise, deconvolution,
// wavelets, unsharp mask, halo guard. A profile saved before Feature-84 has
// none of the Feature-84 keys and loads with the values that reproduce its
// earlier output (see sharpeningFromJson).
struct SharpeningSettings
{
    static constexpr int kWaveletLayers = 6;

    SharpeningPreset preset{SharpeningPreset::Mild};
    SharpeningMethod method{SharpeningMethod::UnsharpMask};
    double radius{1.4};       // Gaussian blur sigma in pixels (unsharp mask)
    double amount{0.6};       // Unsharp mask strength
    double threshold{0.004};  // Unsharp mask soft noise-floor threshold in normalized [0, 1] units
    double denoise{0.0};      // Optional light pre-sharpen denoise [0, 1]
    // À trous B3-spline wavelet layer gains (layer L adds gain L to its detail)
    // and per-layer noise suppression [0, 1] relative to that layer's noise floor.
    std::array<double, kWaveletLayers> waveletStrength{};
    std::array<double, kWaveletLayers> waveletDenoise{};
    WaveletScales waveletScales{WaveletScales::Dyadic};
    WaveletNoiseFloor waveletNoiseFloor{WaveletNoiseFloor::Measured};
    // Colour stacks: sharpen the luminance and keep each pixel's colour ratios.
    bool luminanceOnly{true};
    // 0 = off; 1 = no result outside the local minimum and maximum (5 × 5 px)
    // of the unsharpened image. Between them the allowed overshoot shrinks.
    double haloGuard{0.0};
    DeconvolutionMethod deconvolution{DeconvolutionMethod::Off};
    PsfShape psfShape{PsfShape::Gaussian};
    double psfSigma{1.5};        // Gaussian sigma in pixels; Moffat uses the same FWHM (2.3548 sigma)
    double moffatBeta{3.0};
    QString psfImagePath;        // PsfShape::Image: a FITS, PNG or TIFF image of a star
    int deconvIterations{30};    // Lucy–Richardson iterations
    // Lucy–Richardson: total-variation weight; Wiener: noise-to-signal power.
    double deconvRegularization{0.002};
    // Keeps the deconvolution within the local range of the input across strong
    // edges such as the limb, where it would otherwise ring.
    bool deconvDeringing{true};
    // When true and a dual-region mask is active, apply sharpening only inside
    // the feathered target region so sky noise around faint moons stays untouched.
    bool sharpenRegionOnly{false};
    QString profileName{"Mild"};

    [[nodiscard]] bool hasWavelets() const;
    [[nodiscard]] bool hasUsm() const;
    [[nodiscard]] bool hasDeconvolution() const;
    [[nodiscard]] bool valid() const;
    [[nodiscard]] bool operator==(const SharpeningSettings&) const = default;
};

// A crop in full FITS coordinates after any re-alignment and the size it was
// shown at on screen, in device pixels, when it was drawn (Feature-84; before
// it, Qt's scaled pixels). The cropped video is written at that size.
struct TimelapseExportCrop
{
    QRect region;
    QSize displaySize;

    [[nodiscard]] bool operator==(const TimelapseExportCrop&) const = default;
};

// Display/video tone-mapping and assembly settings applied only during MP4/GIF
// rendering (and optional stretched SER), leaving FITS stacks untouched.
struct VideoToneSettings
{
    static constexpr int kMaxCroppedExportSide = 4096;

    bool autoStretch{true};
    bool neutralizeBackground{true};
    double blackLevel{0.0};
    double whiteLevel{1.0};
    StretchCurve stretchCurve{StretchCurve::Gamma};
    double gamma{1.0};
    double asinhStretch{10.0}; // Colour-preserving Lupton asinh beta (0 = linear)
    // Optional dual-region tone-mapping: inner target uses the main stretch above;
    // outer background / moons region uses outerAsinhStretch blended smoothly
    // across a feathered Euclidean distance ramp.
    RegionMaskMode regionMaskMode{RegionMaskMode::Off};
    double autoMaskThreshold{0.04}; // Fraction of target contrast span above sky floor
    int maskMarginPx{8};            // Outward dilation around target/shape in pixels
    int maskFeatherPx{16};          // Smooth cosine transition width in pixels
    std::optional<QRect> manualRegion; // Full-FITS rect for ManualEllipse / ManualBox
    double outerAsinhStretch{80.0}; // Outer (moons/background) asinh stretch beta
    double outerGain{2.0};          // Outer linear pre-gain before asinh [0.5, 50.0] to lift very faint moons
    double outerBlackOffset{0.0};   // Extra normalized black-point shift for outer sky
    double outerDenoise{0.0};       // Optional light edge-preserving sky denoise [0, 1]
    // Feature-141, planets only: the outer stretch lifts what stands above the
    // planet's own glow, not the glow. For the Moon, that light can be earthshine.
    bool removePlanetGlow{false};
    BrightnessLevellingMode brightnessMode{BrightnessLevellingMode::Global};
    QualityFilterMode qualityFilterMode{QualityFilterMode::LocalMedian};
    double minQualityRatio{0.0}; // 0 keeps all stacks; >0 drops stacks below ratio * local/global median quality
    double keepBestPercent{100.0}; // KeepBestPct mode: 100 keeps all; <100 keeps sharpest N% of stacks
    double minQualityAbsolute{0.0}; // Feature-87: AbsoluteMinimum threshold in FITS quality-score units
    bool cropToOverlap{true};
    std::optional<TimelapseExportCrop> exportCrop;
    bool exportNearest{false};
    bool cropGifOnly{true};
    int fps{12};
    bool writeMp4{true};
    Mp4Quality mp4Quality{Mp4Quality::Medium};
    bool writeGif{false};
    bool writeSer{false};
    bool stretchSer{false}; // false = linear 16-bit mono / RGB; true = apply tone-mapping like MP4

    [[nodiscard]] bool cropsMp4() const { return exportCrop && writeMp4 && !cropGifOnly; }
    [[nodiscard]] bool cropsGif() const { return exportCrop && writeGif; }
    [[nodiscard]] bool valid() const;
    [[nodiscard]] bool operator==(const VideoToneSettings&) const = default;
};

// Observer settings for capturing one time-lapse:
// burst cadence, frame selection, lunar anchor, stop condition, raw SER bursts,
// optional transit watch between bursts, and an optional second exposure.
struct TimelapseSettings
{
    static constexpr int kMaxFramesCap = 200;
    // From 1 s on, QHY cameras restart their video, and guiding gets too few frames.
    static constexpr double kMaxLongExposureSeconds = 0.9;

    TimelapsePreset preset{TimelapsePreset::Moon};
    double intervalSeconds{60.0};
    double captureWindowSeconds{15.0};
    double keepPercent{25.0};
    int maxFramesPerPeriod{150};
    bool cropToLock{false};
    std::optional<QRect> region;
    // Optional sunlit lunar area expected to keep steady illumination across
    // the session for rigid translation + rotation alignment.
    std::optional<QRect> lunarAnchor;
    StopConditionKind stopKind{StopConditionKind::Manual};
    int targetStacks{60};
    bool saveRawSer{false};
    bool watchTransits{false};
    bool alignTiles{false}; // Moon only: every part of a frame by itself inside a burst
    // Feature-141. Planet and a live camera only: a second burst in each interval with this
    // longer exposure, for the faint moons. 0: one exposure.
    double longExposureSeconds{0};
    double longWindowSeconds{20.0};

    [[nodiscard]] bool twoExposures() const { return longExposureSeconds > 0; }
    // Planned after each burst: a long exposure under way ends first, and the frames of twice
    // its time and a second more may still have the exposure from before.
    [[nodiscard]] double exposureChangeSeconds() const { return 3 * longExposureSeconds + 1; }
    // That the bursts of one interval fit into it.
    [[nodiscard]] double shortestInterval() const;
    [[nodiscard]] bool valid() const;
};

// One burst of a time-lapse: when it is due, in seconds after the start, and its exposure.
struct BurstSlot
{
    int period{0};
    bool longExposure{false};
    double start{0}, end{0};
};

// The slots are numbered from 0. Each interval has one, or two with two exposures.
[[nodiscard]] BurstSlot burstSlot(const TimelapseSettings& settings, int number);
// The last slot whose start has come.
[[nodiscard]] int burstSlotDue(const TimelapseSettings& settings, double seconds);

[[nodiscard]] SharpeningSettings sharpeningForPreset(SharpeningPreset preset);
[[nodiscard]] TimelapseSettings defaultTimelapseSettings(TimelapsePreset preset);
[[nodiscard]] VideoToneSettings defaultTimelapseTone(TimelapsePreset preset);
[[nodiscard]] QString sanitizeProfileName(const QString& name);

bool saveProfileJson(const QString& path, const SharpeningSettings& sharpening,
    const VideoToneSettings& video, QString& error,
    const std::optional<QRect>& commonOverlap = std::nullopt);
bool loadProfileJson(const QString& path, SharpeningSettings& sharpening,
    VideoToneSettings& video, QString& error,
    std::optional<QRect>* outCommonOverlap = nullptr);

// Named sharpening and video-tone preset reused in Process time-lapse.
struct SavedSharpeningProfile
{
    QString name;
    SharpeningSettings sharpening;
    VideoToneSettings video;
};

[[nodiscard]] std::vector<SavedSharpeningProfile> loadSavedSharpeningProfiles();
void saveNamedSharpeningProfile(const SavedSharpeningProfile& profile);
void removeNamedSharpeningProfile(const QString& name);
