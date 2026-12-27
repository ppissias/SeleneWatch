#pragma once

#include "timelapse/fits_io.h"
#include "timelapse/processing_record.h"
#include "timelapse/stack_processor.h"
#include "timelapse/timelapse_settings.h"

#include <QtCore/QRect>
#include <QtCore/QString>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

// Keep/drop outcome for one stack from evaluateStackQualityFilter(), recording
// its comparison reference quality and whether the observer overrode it.
struct StackFilterDecision
{
    bool kept{true};
    double referenceQuality{0.0};
    bool overridden{false};
};

// Pure quality-filter decision shared by Re-sharpen preview and video export.
// Applies tone.qualityFilterMode / minQualityRatio / keepBestPercent /
// minQualityAbsolute (Feature-87), then any manual per-stack overrides,
// guaranteeing at least the single sharpest stack remains kept when qualities
// is non-empty.
[[nodiscard]] std::vector<StackFilterDecision> evaluateStackQualityFilter(
    const std::vector<double>& qualities,
    const VideoToneSettings& tone,
    const std::vector<std::optional<bool>>& manualOverrides = {},
    int localWindowRadius = 5);

// Outcome of exporting or re-sharpening a time-lapse sequence: generated MP4,
// GIF, and SER paths, kept/dropped stack counts, and any failure reason.
struct TimelapseExportResult
{
    bool ok{false};
    QString mp4Path;
    QString gifPath;
    QString serPath;
    int stacksUsed{0};
    int stacksDropped{0};
    QString error;
    // Feature-96, re-aligned runs: kept stacks with too few usable points, which
    // kept their saved alignment, and how much the picture shook before and after.
    QStringList notAligned;
    ShakeMeasurement shake;
    ShakeMeasurement cropShake;
    QStringList keptFiles; // the names of the stacks used, in time order
    // Feature-99, time-lapses of the Moon: report.html, or why it could not be
    // written, which leaves the result as good as it was.
    QString reportPath;
    QString reportProblem;
};

// Processing area shared by the preview, crop checks, and encoders. Pass an
// empty overlap to use the whole frame. A pending overlap uses the full native
// frame for preliminary checks because the final even area's origin can change.
[[nodiscard]] QRect timelapseProcessingArea(QSize frameSize, const QRect& overlap = {}, bool overlapPending = false);

// Resolves the selected crop against the processing area and computes the
// requested output size. An empty size means no usable crop or too large.
[[nodiscard]] VideoExportFraming croppedVideoFraming(const VideoToneSettings& tone,
    const QRect& processingArea, bool mp4);

// The framing of each enabled cropped format. A present framing with an empty
// size failed validation. New alignment overlap can change the final size.
struct CroppedVideoExports
{
    std::optional<VideoExportFraming> gif;
    std::optional<VideoExportFraming> mp4;

    [[nodiscard]] QString error(bool overlapPending = false) const;
};

[[nodiscard]] CroppedVideoExports croppedVideoExports(const VideoToneSettings& tone, const QRect& processingArea);

// Outcome of probing FITS stacks one at a time to choose the sharpest clear
// reference stack via selectClearReferenceStack().
struct ClearReferenceProbeResult
{
    bool ok{false};
    bool cancelled{false};
    int referenceIndex{-1};
    int probedCount{0};
    QString error;
};

// Probes contrast span strictly inside crop, keeping at most one FitsImage in
// memory at a time, and chooses the sharpest clear stack via
// selectClearReferenceStack(). When maxSamples > 0 and paths.size() exceeds
// maxSamples, samples evenly with ceiling stride so at most maxSamples files
// are read; pass maxSamples <= 0 for an exhaustive scan over every path.
// When failOnReadError is true, aborts on the first unreadable FITS file.
[[nodiscard]] ClearReferenceProbeResult probeClearReferenceStack(
    const std::vector<QString>& paths,
    const std::vector<double>& qualities,
    const QRect& crop,
    int maxSamples = 0,
    bool failOnReadError = true,
    std::atomic<bool>* cancel = nullptr);

// Reads the unsharpened copy of a stack, aligned as the sharpened one is, by
// the stack's file name. Returns false when there is none.
using UnsharpenedStackReader = std::function<bool(const QString& fileName, FitsImage& unsharpened, QString& error)>;

// Reads sorted *.fits stacks from fitsDir, applies quality filtering, overlap
// cropping, clear-reference selection, robust affine (or optional patchy-cloud)
// brightness levelling, and session-wide stretch/gamma (for video export only),
// then crops and scales the selected derivative formats before encoding.
// Feature-84: when unsharpenedStack reads the reference stack's unsharpened
// copy, the stretch levels come from it, so the strength of the sharpening
// does not change the video's brightness; otherwise from the reference itself.
// Feature-96: with a record, the valid overlap is that of the stacks kept now,
// which may differ from those kept when commonOverlap was saved.
[[nodiscard]] TimelapseExportResult exportTimelapseFromFits(const QString& fitsDir,
    const QString& outputDir,
    const VideoToneSettings& tone,
    const QRect& commonOverlap = {},
    std::function<void(int done, int total)> progress = {},
    std::atomic<bool>* cancel = nullptr,
    const std::map<QString, bool>& stackOverrides = {},
    const UnsharpenedStackReader& unsharpenedStack = {},
    const ProcessingRecord* record = nullptr);

// Optional post-capture stack re-alignment settings applied non-destructively
// during ResharpenDialog / resharpenTimelapseSession() before sharpening.
struct RealignOptions
{
    StackAlignment alignment;
    QString referenceFileName;
    bool saveAlignedStacks{false};
};

// Re-sharpens (and optionally re-aligns) every stack in <sessionDir>/stacks/ into
// a non-destructive <sessionDir>/sharpened_<profile>_<UTC>/ (or realigned_<profile>_<UTC>/)
// folder and builds its MP4/GIF/SER. Original stacks/ are never modified.
// When rebuildVideoOnly is true (and realign.mode == Off), reads sourceFitsDir
// (default <sessionDir>/sharpened) directly without re-running FITS sharpening and
// writes the rebuilt video into a non-destructive video_<UTC>/ folder.
// A time-lapse of the Moon also gets a report.html in that folder, when it has a video.
[[nodiscard]] TimelapseExportResult resharpenTimelapseSession(const QString& sessionDir,
    const QString& sourceFitsDir,
    const SharpeningSettings& sharpening,
    const VideoToneSettings& tone,
    bool rebuildVideoOnly,
    QString& outTargetDir,
    std::function<void(int done, int total, const QString& stage)> progress = {},
    std::atomic<bool>* cancel = nullptr,
    const std::map<QString, bool>& stackOverrides = {},
    const RealignOptions& realign = {});
