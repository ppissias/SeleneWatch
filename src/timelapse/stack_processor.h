#pragma once

#include "core/frame.h"
#include "timelapse/alignment_points.h"
#include "timelapse/fits_io.h"
#include "timelapse/timelapse_settings.h"

#include <QtCore/QPointF>
#include <QtCore/QRect>
#include <QtGui/QImage>

#include <array>
#include <atomic>
#include <chrono>
#include <functional>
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
    // Feature-96: set when tiles were asked for and used; otherwise why not.
    bool tilesUsed{false};
    QString tilesNotUsed;
    int tilePoints{0};
    double tileUsedShare{0};  // of the points, over all frames
    int singleShiftFrames{0}; // frames in which too much was uncertain, by a bird for example

    // For the log and the FITS header: "tiles", "single shift" or "fixed".
    [[nodiscard]] QString alignmentName() const;
    // The fields of a stack's line in timelapse.txt, from a space on.
    [[nodiscard]] QString logFields() const;
    bool fixed{false};
};

// How the frames of a burst are put onto each other before averaging.
struct BurstAlignment
{
    bool frames{true};          // false: a fixed camera, nothing moves
    std::optional<QRect> area;  // where the one shift of a frame is measured; the whole frame when empty
    bool tiles{false};          // then every part of the frame by itself
    // Asked before every frame with the seconds still needed for tiles and the
    // stack. False gives up the tiles, and the burst keeps its single shifts.
    // Empty: there is always time.
    std::function<bool(double secondsNeeded)> timeForTiles;
};

// One alignment point of the reference stack and what became of it: on the
// reference itself, or in the stack that was aligned to it.
struct AlignmentPoint
{
    QPoint centre;
    AlignmentPointState state{AlignmentPointState::Used};
    // Where the point is in the stack that was aligned, in its own pixels:
    // found there when used, or else where it was looked for.
    QPoint inStack;
    // Tile alignment only, in px: how far the place was from the reference
    // before, and, for some well-separated points, how far it still would be if
    // the correction were made without them (for the shake measurement).
    QPointF movedBefore;
    std::optional<QPointF> leftWithoutIt;
};
// The points of one stack, or of the reference itself.
struct AlignmentPoints
{
    int side{0}; // of the square matched around each point
    std::vector<AlignmentPoint> points;
    [[nodiscard]] int used() const;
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
    // Feature-96: every point with what became of it, in the order of alignmentPoints().
    AlignmentPoints points;
    // Too few usable points: the stack is unchanged, with the alignment it was
    // saved with. Tile alignment and hand-placed points never fall back to the
    // whole image, which could follow a shadow the observer left out.
    bool keptSavedAlignment{false};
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
    const BurstAlignment& alignment = {},
    std::atomic<bool>* cancel = nullptr);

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
// - AutoMultiPoint: tracks alignment points of the reference by sub-pixel patch
//   shifts, rejects moving-shadow or cloud outliers via deterministic 2D rigid
//   RANSAC, and fits a global rigid transform (shift + rotation when
//   allowRotation is true, shift-only when false). With fewer than 4 automatic
//   points it aligns the whole image by ECC with the exclusion zones masked out.
// - Tiles (Feature-96): fits shift, rotation and slight stretch to many points,
//   then bends every part of the stack onto the reference by the movement left
//   at the points around it. The stack is interpolated once.
[[nodiscard]] SessionAlignResult realignStackToReference(const FitsImage& stack,
    const FitsImage& reference,
    const StackAlignment& alignment);

// The alignment points of the reference stack for these choices: placed by hand,
// or chosen automatically. Whole image takes the strongest contrast of each grid
// cell; tiles take an even grid over the lit ground.
[[nodiscard]] AlignmentPoints alignmentPoints(const FitsImage& reference, const StackAlignment& alignment);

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
