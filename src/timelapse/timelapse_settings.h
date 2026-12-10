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
    KeepBestPct      // Keep the sharpest N% of stacks overall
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
[[nodiscard]] const char* stretchCurveName(StretchCurve curve);
[[nodiscard]] const char* regionMaskModeName(RegionMaskMode mode);
[[nodiscard]] const char* brightnessLevellingModeName(BrightnessLevellingMode mode);
[[nodiscard]] const char* qualityFilterModeName(QualityFilterMode mode);

// Linear float sharpening settings applied identically to every stack in
// the processed FITS stacks and the After preview. Video stretch is separate.
struct SharpeningSettings
{
    static constexpr int kWaveletLayers = 4;

    SharpeningPreset preset{SharpeningPreset::Mild};
    SharpeningMethod method{SharpeningMethod::UnsharpMask};
    double radius{1.4};       // Gaussian blur sigma in pixels (unsharp mask)
    double amount{0.6};       // Unsharp mask strength
    double threshold{0.004};  // Soft noise-floor threshold in normalized [0, 1] units
    double denoise{0.0};      // Optional light pre-sharpen denoise [0, 1]
    // Dyadic à trous B3-spline wavelet layer gains (scales ~1, 2, 4, 8 px) and
    // per-layer noise suppression [0, 1] calibrated to each layer's noise floor.
    std::array<double, kWaveletLayers> waveletStrength{0.0, 0.0, 0.0, 0.0};
    std::array<double, kWaveletLayers> waveletDenoise{0.0, 0.0, 0.0, 0.0};
    // When true and a dual-region mask is active, apply sharpening only inside
    // the feathered target region so sky noise around faint moons stays untouched.
    bool sharpenRegionOnly{false};
    QString profileName{"Mild"};

    [[nodiscard]] bool hasWavelets() const;
    [[nodiscard]] bool hasUsm() const;
    [[nodiscard]] bool valid() const;
    [[nodiscard]] bool operator==(const SharpeningSettings&) const = default;
};

// A crop in full FITS coordinates after any re-alignment and its size in
// preview pixels at the moment it was drawn.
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
    BrightnessLevellingMode brightnessMode{BrightnessLevellingMode::Global};
    QualityFilterMode qualityFilterMode{QualityFilterMode::LocalMedian};
    double minQualityRatio{0.0}; // 0 keeps all stacks; >0 drops stacks below ratio * local/global median quality
    double keepBestPercent{100.0}; // KeepBestPct mode: 100 keeps all; <100 keeps sharpest N% of stacks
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
// and optional transit watch between bursts.
struct TimelapseSettings
{
    static constexpr int kMaxFramesCap = 200;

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
    [[nodiscard]] bool valid() const;
};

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
