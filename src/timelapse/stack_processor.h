#pragma once

#include "core/frame.h"
#include "timelapse/fits_io.h"
#include "timelapse/timelapse_settings.h"

#include <QtCore/QRect>
#include <QtGui/QImage>

#include <array>
#include <atomic>
#include <chrono>
#include <optional>
#include <vector>

// Lightweight raw frame cropped on the source thread without debayering or
// float32 conversion; converted on the stacker worker thread for the <=200 kept frames.
struct RawBurstFrame
{
    uint64_t frameIndex{0};
    std::chrono::system_clock::time_point timestamp{};
    int width{0};
    int height{0};
    QRect rawRegion; // Padded source coordinates. The inner offsets locate the requested crop.
    [[nodiscard]] size_t storageBytes() const { return frameBytes(rawRegion.width(), rawRegion.height(), format); }
    // Call once, only after admission, with the frame that was scored.
    void copyPixels(const Frame& source);
    int innerOffsetX{0};
    int innerOffsetY{0};
    PixelFormat format{PixelFormat::Mono8};
    int significantBits{8};
    BitAlignment alignment{BitAlignment::Low};
    BayerPattern bayer{BayerPattern::None};
    double rawMaxAdu{255.0};
    std::vector<uint8_t> data;
    double sharpness{0};
    double targetBrightness{0};
    // saveRawSer only: a full-frame copy owned by the time-lapse and charged to
    // the session RAM budget (never the camera's pooled frame); evicted with the
    // heap entry and released once its burst SER is written.
    FramePtr rawFullFrame;
};

// Outcome of aligning and sigma-clipping one burst of frames into a linear
// 32-bit float FITS stack, together with its valid overlap rectangle.
struct BurstStackResult
{
    FitsImage stack;
    QRect validOverlap;
    bool ok{false};
    QString error;
};

enum class StackRealignMode
{
    Off,
    FeatureBox,
    AutoMultiPoint
};

// Outcome of aligning or re-aligning a stack onto the session reference stack:
// warped FITS image, measured shift/rotation, valid overlap, and RANSAC inliers.
struct SessionAlignResult
{
    FitsImage aligned;
    double shiftX{0};
    double shiftY{0};
    double rotationDeg{0};
    QRect validOverlap;
    bool usedFallback{false};
    int inliers{0};
    int totalPoints{0};
};

// Scores the source samples and calculates the padded region without retaining
// pixels. Call copyPixels on the same frame only if the burst accepts this score.
[[nodiscard]] RawBurstFrame scoreRawBurstFrame(const Frame& raw,
    const std::optional<QRect>& cropRoi = {},
    const std::optional<QRect>& qualityRoi = {});

// Two-pass apodized subpixel phase-correlation alignment and sigma-clipped
// floating-point averaging over kept burst frames (<= 200). Fixed camera
// bursts average samples at their original coordinates.
[[nodiscard]] BurstStackResult stackBurst(const std::vector<RawBurstFrame>& kept,
    const std::optional<QRect>& alignRoi = {},
    std::atomic<bool>* cancel = nullptr,
    bool alignFrames = true);

// Aligns a finished stack to the session reference stack:
// - Planet: intensity centroid / limb centering (robust against surface rotation)
// - Moon: 2D rigid translation + rotation (robust against Alt-Az field rotation),
//   prioritizing lunarAnchor when specified.
// - Fixed camera: keeps the input coordinates and full overlap.
[[nodiscard]] SessionAlignResult alignStackToReference(const FitsImage& stack,
    const FitsImage& reference,
    TimelapsePreset preset,
    const std::optional<QRect>& lunarAnchor = {});

// Post-capture stack re-alignment onto a chosen reference stack:
// - Off: returns stack unchanged.
// - FeatureBox: aligns using featureBox (rigid shift + rotation via ECC when
//   allowRotation is true, or sub-pixel shift-only inside featureBox when false).
// - AutoMultiPoint: automatically selects high-contrast lunar control points across
//   reference, tracks local sub-pixel patch shifts, rejects moving-shadow or cloud
//   outliers via deterministic 2D rigid RANSAC, and fits a global rigid transform
//   (shift + rotation when allowRotation is true, shift-only when false).
//   Feature-87: exclusionZone, in reference stack pixels, hides that area from
//   control-point selection (each grid cell picks its strongest point whose
//   patch stays clear of it). With fewer than 4 points, the fallback aligns by
//   ECC with the zone masked out.
[[nodiscard]] SessionAlignResult realignStackToReference(const FitsImage& stack,
    const FitsImage& reference,
    StackRealignMode mode,
    bool allowRotation,
    const std::optional<QRect>& featureBox = {},
    const std::optional<QRect>& exclusionZone = {});

// Returns the largest inscribed rectangle excluding any border-connected zero-filled
// warp margins already present in a saved FITS stack.
[[nodiscard]] QRect fitsValidOverlapRect(const FitsImage& image);

// Applies, on linear float data and without gamma/stretch: the optional
// pre-denoise, deconvolution (Feature-84), wavelets, thresholded unsharp
// mask and halo guard, in that order. Colour stacks are sharpened on their
// luminance when settings.luminanceOnly is set. When settings.sharpenRegionOnly
// is true and regionTone has an active dual-region mask, sharpening is smoothly
// blended into the target region only so faint background sky and moons stay
// unsharpened. A PSF image that cannot be read skips the deconvolution; check
// it first with loadPsfImage.
[[nodiscard]] FitsImage applyLinearSharpening(const FitsImage& unsharpened,
    const SharpeningSettings& settings,
    const VideoToneSettings* regionTone = nullptr);

// Feature-84: the standard deviation of each à trous wavelet layer for white
// noise of standard deviation 1. The measured noise floor scales these by the
// noise found in the finest layer.
[[nodiscard]] std::array<double, SharpeningSettings::kWaveletLayers> waveletNoiseRatios(WaveletScales scales);

// Feature-84: reads a star image (FITS, PNG or TIFF) as a deconvolution PSF:
// mono, background removed, cropped round its centroid to at most 65 × 65 px
// and normalised to a sum of 1.
[[nodiscard]] bool loadPsfImage(const QString& path, FitsImage& psf, QString& error);

// Feature-84: the blur of an unsharpened stack measured across the sunlit limb.
// Profiles across the steepest bright-to-sky edges are fitted with a blurred
// step (an error function); sigma is the median of the fits, in pixels. The
// limb is not a perfect step, so this is an upper bound for a Gaussian PSF.
struct LimbPsfMeasurement
{
    bool ok{false};
    double sigma{0.0};
    double lowerQuartile{0.0};
    double upperQuartile{0.0};
    int profiles{0};
    QString error;
};
[[nodiscard]] LimbPsfMeasurement measureLimbPsf(const FitsImage& unsharpened, const QRect& area = {});

// Feature-87: automatic deconvolution blur size per stack (Gaussian or Moffat).
// A stack is sharpened with the chosen settings and its detail is measured on
// a detail-rich comparison area: mean squared Laplacian of the smoothed
// luminance over the foreground, divided by squared brightness plus a floor
// (the same form as the capture quality score). The highest-quality stack is
// sharpened with the user's settings and sets the target detail.
struct AutoBlurTarget
{
    bool ok{false};
    double detail{0.0};
    QRect outer; // Padded comparison area in stack pixels.
    QRect inner; // Measured area inside outer.
    QString note;
};
// Comfortably fills the comparison area from the reference stack.
[[nodiscard]] AutoBlurTarget prepareAutoBlurTarget(const FitsImage& reference,
    const SharpeningSettings& settings);
// Result of matching one stack's blur size to an AutoBlurTarget.
struct AutoBlurMatch
{
    bool ok{false};
    double sigma{0.0};
    double targetDetail{0.0};
    double baseDetail{0.0}; // Detail at settings.psfSigma before searching.
    double resultDetail{0.0};
    bool reachedTarget{false}; // Within 2% of the target detail.
    QString note;
};
// Searches psfSigma in [0.3, 8.0] px on a geometric grid with local refinement
// so the stack's sharpened detail matches target.detail, starting at
// settings.psfSigma and keeping the closest evaluation. The evaluation uses a
// padded crop of target.outer and ignores dual-region masking. ok is false
// (and the caller keeps settings.psfSigma) when the settings do not use
// Gaussian/Moffat deconvolution or nothing can be measured.
[[nodiscard]] AutoBlurMatch matchDeconvolutionBlurSize(const FitsImage& stack,
    const SharpeningSettings& settings, const AutoBlurTarget& target);

// Builds a translucent RGBA overlay showing the active dual-region target mask
// (cyan inner boundary, amber outer feather boundary) in crop coordinates.
// Returns a null QImage when regionMaskMode is Off or no region is available.
[[nodiscard]] QImage buildRegionMaskOverlayImage(const FitsImage& image,
    const VideoToneSettings& tone, const QRect& crop = {});

// Summary of a stack's luminance contrast inside the valid overlap, used to pick
// a clear reference stack even when sensor noise inflates qualityScore under cloud.
struct StackBrightnessStats
{
    double p05{0.0};
    double p98{0.0};
    [[nodiscard]] double contrastSpan() const { return std::max(0.0, p98 - p05); }
};

// Linear brightness match mapping a stack onto the reference stack's scale:
// matched = input * gain + offset (in linear [0, 1] units before stretch/gamma).
struct BrightnessMatch
{
    double gain{1.0};
    double offset{0.0};
};

// Measures contrast span, clear reference selection, brightness matching, and auto-stretch black/white quantiles.
[[nodiscard]] StackBrightnessStats measureStackBrightnessStats(const FitsImage& image,
    const QRect& crop = {});
[[nodiscard]] int selectClearReferenceStack(const std::vector<double>& qualityScores,
    const std::vector<double>& contrastSpans);
[[nodiscard]] BrightnessMatch computeBrightnessMatch(const FitsImage& image,
    const FitsImage& reference,
    const QRect& crop = {},
    bool alignedPixels = true,
    BrightnessLevellingMode mode = BrightnessLevellingMode::Global);
void computeAutoStretchLevels(const FitsImage& image, double& outBlack, double& outWhite,
    const QRect& crop = {}, std::array<double, 3>* outChannelBlack = nullptr);

// Resolves final black/white and optional per-channel black floors for both auto
// and manual stretch modes. Returns true when per-channel additive background
// neutralization should be passed to toneMapFitsToImage / fitsToSerFrame.
[[nodiscard]] bool resolveStretchLevels(const FitsImage& refImage, const VideoToneSettings& tone,
    const QRect& crop, double& outBlack, double& outWhite, std::array<double, 3>& outChannelBlack);

// Optional framing applied after tone mapping and before conversion to 8 bits.
// The crop is in full FITS coordinates. An encoder can trim the scaled image
// to the output size without changing its magnification.
struct VideoExportFraming
{
    QRect crop;
    QSize scaledSize;
    QSize size;
    bool nearest{false};
};

// Tone-maps a linear float FitsImage into an 8-bit QImage (Format_RGB888 or
// Format_Grayscale8) for live thumbnails or FFmpeg video export.
// When reference is non-null and levelling != Off, equalizes brightness (and
// optionally low-frequency uneven clouds) to reference inside crop before
// applying stretch. When toneOpts is provided, applies its StretchCurve
// (Gamma or colour-preserving Lupton Asinh) and optional dual-region planet /
// background blending. When channelBlack is provided for an RGB image, each
// channel subtracts its own additive black floor while sharing the common
// contrast span (white - black).
[[nodiscard]] QImage toneMapFitsToImage(const FitsImage& image,
    double black, double white, double gamma, double brightnessScale = 1.0,
    const QRect& crop = {}, int maxLongSide = 0,
    const FitsImage* reference = nullptr,
    BrightnessLevellingMode levelling = BrightnessLevellingMode::Off,
    bool alignedPixels = true,
    const std::array<double, 3>* channelBlack = nullptr,
    const VideoToneSettings* toneOpts = nullptr,
    const VideoExportFraming* framing = nullptr);

// Feature-89: tone-maps one raw recording Frame (mono, RGB or Bayer) into an
// 8-bit display image, applying the normalized black/white levels, stretch
// curve (Gamma or colour-preserving Lupton Asinh) and gamma or asinh factor
// from tone. crop is in frame pixels (empty = whole frame); outputSize, when
// valid, scales the cropped result with Lanczos. Returns Grayscale8 for mono
// frames and RGB888 for colour or Bayer frames. Brightness levelling and
// dual-region masking are not used; auto stretch levels are resolved by the
// caller (see resolveFrameAutoStretchLevels).
[[nodiscard]] QImage toneMapFrameToImage(const Frame& frame, const VideoToneSettings& tone,
    const QRect& crop = {}, QSize outputSize = {});

// Feature-89: normalized [0, 1] black and white levels for a recording Frame
// from the robust 0.1–99.9% sample range (the same sampling as the display
// auto-stretch); returns 0 and 1 for an invalid frame.
void resolveFrameAutoStretchLevels(const Frame& frame, double& black, double& white);

// Converts a linear float FitsImage into a lossless Frame for SER export
// (Mono16 16-bit for mono stacks, RGB888 for colour stacks), sharing the same
// crop, brightness levelling, and stretch options as toneMapFitsToImage. When
// stretch is false, preserves unclipped linear [0, 1] values; when true,
// applies the same tone-mapping curve (and dual-region stretch if set in
// toneOpts) as MP4 export.
[[nodiscard]] Frame fitsToSerFrame(const FitsImage& image,
    bool stretch, double black, double white, double gamma,
    const QRect& crop = {},
    const FitsImage* reference = nullptr,
    BrightnessLevellingMode levelling = BrightnessLevellingMode::Off,
    bool alignedPixels = true,
    const std::array<double, 3>* channelBlack = nullptr,
    const VideoToneSettings* toneOpts = nullptr);
