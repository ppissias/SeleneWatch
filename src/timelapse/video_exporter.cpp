#include "timelapse/video_exporter.h"

#include "timelapse/timelapse_report.h"
#include "recording/output_paths.h"
#include "recording/ffmpeg_video.h"
#include "recording/metadata_text.h"
#include "recording/ser_writer.h"
#include "timelapse/stack_processor.h"

#include "selenewatch_version.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QSaveFile>
#include <QtCore/QStringList>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numeric>

namespace {

double medianOf(std::vector<double> values)
{
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

QStringList sortedFitsFiles(const QString& dirPath)
{
    const QDir dir(dirPath);
    QStringList files = dir.entryList({"*.fits", "*.fit"}, QDir::Files | QDir::Readable, QDir::Name);
    for (QString& f : files) f = dir.filePath(f);
    return files;
}

} // namespace

std::vector<StackFilterDecision> evaluateStackQualityFilter(
    const std::vector<double>& qualities,
    const VideoToneSettings& tone,
    const std::vector<std::optional<bool>>& manualOverrides,
    int localWindowRadius)
{
    const size_t n = qualities.size();
    std::vector<StackFilterDecision> out(n);
    if (n == 0) return out;

    const int radius = std::max(1, localWindowRadius);

    if (tone.qualityFilterMode == QualityFilterMode::KeepBestPct)
    {
        const double pct = std::clamp(tone.keepBestPercent, 1.0, 100.0);
        if (pct >= 100.0)
        {
            const double minQ = *std::min_element(qualities.begin(), qualities.end());
            for (auto& d : out) { d.kept = true; d.referenceQuality = minQ; }
        }
        else
        {
            std::vector<size_t> order(n);
            std::iota(order.begin(), order.end(), size_t{0});
            std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
                return qualities[a] > qualities[b];
            });
            const size_t keepCount = std::clamp(
                static_cast<size_t>(std::ceil(static_cast<double>(n) * pct / 100.0)),
                size_t{1}, n);
            const double cutoff = qualities[order[keepCount - 1]];
            for (size_t rank = 0; rank < n; ++rank)
            {
                const size_t idx = order[rank];
                out[idx].kept = (rank < keepCount);
                out[idx].referenceQuality = cutoff;
            }
        }
    }
    else if (tone.qualityFilterMode == QualityFilterMode::GlobalMedian)
    {
        const double globalMedian = medianOf(qualities);
        const double minAllowed = tone.minQualityRatio > 0.0 ? tone.minQualityRatio * globalMedian : -1.0;
        for (size_t i = 0; i < n; ++i)
        {
            out[i].referenceQuality = globalMedian;
            out[i].kept = (qualities[i] >= minAllowed);
        }
    }
    else if (tone.qualityFilterMode == QualityFilterMode::AbsoluteMinimum)
    {
        const double threshold = tone.minQualityAbsolute;
        for (size_t i = 0; i < n; ++i)
        {
            out[i].referenceQuality = threshold;
            out[i].kept = (qualities[i] >= threshold);
        }
    }
    else // QualityFilterMode::LocalMedian
    {
        std::vector<double> window;
        window.reserve(static_cast<size_t>(2 * radius + 1));
        for (size_t i = 0; i < n; ++i)
        {
            const size_t lo = i > static_cast<size_t>(radius) ? i - static_cast<size_t>(radius) : 0;
            const size_t hi = std::min(n - 1, i + static_cast<size_t>(radius));
            window.clear();
            for (size_t j = lo; j <= hi; ++j) window.push_back(qualities[j]);
            const double localMed = medianOf(window);
            out[i].referenceQuality = localMed;
            out[i].kept = (tone.minQualityRatio <= 0.0) || (qualities[i] >= tone.minQualityRatio * localMed);
        }
    }

    for (size_t i = 0; i < std::min(n, manualOverrides.size()); ++i)
    {
        if (manualOverrides[i].has_value())
        {
            out[i].kept = *manualOverrides[i];
            out[i].overridden = true;
        }
    }

    const bool anyKept = std::any_of(out.begin(), out.end(), [](const StackFilterDecision& d) { return d.kept; });
    if (!anyKept)
    {
        const auto bestIt = std::max_element(qualities.begin(), qualities.end());
        const size_t bestIdx = static_cast<size_t>(bestIt - qualities.begin());
        out[bestIdx].kept = true;
    }
    return out;
}

QRect timelapseProcessingArea(QSize frameSize, const QRect& overlap, bool overlapPending)
{
    if (frameSize.isEmpty()) return {};
    const QRect full(QPoint{}, frameSize);
    if (overlapPending) return full;
    QRect crop = full.intersected(overlap);
    if (crop.width() < 2 || crop.height() < 2) crop = full;
    crop.setWidth(std::max(2, crop.width() & ~1));
    crop.setHeight(std::max(2, crop.height() & ~1));
    return crop;
}

VideoExportFraming croppedVideoFraming(const VideoToneSettings& tone, const QRect& processingArea, bool mp4)
{
    VideoExportFraming out;
    if (!tone.exportCrop) return out;
    const auto& selection = *tone.exportCrop;
    out.crop = selection.region.intersected(processingArea);
    out.nearest = tone.exportNearest;
    if (out.crop.width() < 2 || out.crop.height() < 2 || selection.displaySize.isEmpty()) return out;

    // Keep the captured magnification when valid overlap trims either axis.
    const double scaledW = selection.displaySize.width() * (out.crop.width() / double(selection.region.width()));
    const double scaledH = selection.displaySize.height() * (out.crop.height() / double(selection.region.height()));
    const int limit = VideoToneSettings::kMaxCroppedExportSide;
    if (scaledW > limit || scaledH > limit) return out;
    int w = std::max(1, qRound(scaledW));
    int h = std::max(1, qRound(scaledH));
    out.scaledSize = QSize(w, h);
    if (mp4)
    {
        w &= ~1;
        h &= ~1;
        if (w == 0 || h == 0) return out;
    }
    out.size = QSize(w, h);
    return out;
}

CroppedVideoExports croppedVideoExports(const VideoToneSettings& tone, const QRect& processingArea)
{
    CroppedVideoExports plan;
    if (tone.cropsGif()) plan.gif = croppedVideoFraming(tone, processingArea, false);
    if (tone.cropsMp4()) plan.mp4 = croppedVideoFraming(tone, processingArea, true);
    return plan;
}

QString CroppedVideoExports::error(bool overlapPending) const
{
    for (const auto* framing : {&gif, &mp4})
    {
        if (!*framing) continue;
        if ((*framing)->crop.width() < 2 || (*framing)->crop.height() < 2)
            return "Draw an export crop of at least 2 × 2 pixels within the image or valid overlap.";
        if (!overlapPending && (*framing)->size.isEmpty())
            return QString("Draw a crop that displays between %1 and %2 px per side.")
                .arg(framing == &mp4 ? 2 : 1).arg(VideoToneSettings::kMaxCroppedExportSide);
    }
    return {};
}

namespace {

bool checkCropBeforeWriting(const VideoToneSettings& tone, const QString& firstStack,
    const QRect& savedOverlap, bool overlapPending, QString& error)
{
    if (!tone.cropsGif() && !tone.cropsMp4()) return true;
    if (firstStack.isEmpty())
    {
        error = "No FITS stacks found for the cropped export.";
        return false;
    }
    FitsMetadata metadata;
    int width = 0, height = 0, channels = 0;
    if (!readFitsMetadata(firstStack, metadata, width, height, channels, error)) return false;
    // The full frame can rule out a selection outside the image. A new
    // overlap may make an otherwise oversized crop fit the limit.
    const QRect area = timelapseProcessingArea(QSize(width, height),
        tone.cropToOverlap ? savedOverlap : QRect{}, overlapPending);
    error = croppedVideoExports(tone, area).error(overlapPending);
    return error.isEmpty();
}

} // namespace

ClearReferenceProbeResult probeClearReferenceStack(
    const std::vector<QString>& paths,
    const std::vector<double>& qualities,
    const QRect& crop,
    int maxSamples,
    bool failOnReadError,
    std::atomic<bool>* cancel)
{
    ClearReferenceProbeResult out;
    if (paths.size() != qualities.size())
    {
        out.error = "quality count mismatch";
        return out;
    }
    if (paths.empty())
    {
        out.ok = true;
        return out;
    }
    if (paths.size() == 1)
    {
        out.ok = true;
        out.referenceIndex = 0;
        return out;
    }

    const int n = static_cast<int>(paths.size());
    const int stride = (maxSamples > 0 && n > maxSamples)
        ? ((n + maxSamples - 1) / maxSamples)
        : 1;
    const size_t expectedSamples = static_cast<size_t>((n + stride - 1) / stride);

    std::vector<int> sampledIndices;
    std::vector<double> sampledQualities;
    std::vector<double> sampledSpans;
    sampledIndices.reserve(expectedSamples);
    sampledQualities.reserve(expectedSamples);
    sampledSpans.reserve(expectedSamples);

    for (int i = 0; i < n; i += stride)
    {
        if (cancel && cancel->load(std::memory_order_relaxed))
        {
            out.cancelled = true;
            out.error = "cancelled";
            return out;
        }
        double span = 0.0;
        {
            FitsImage probe;
            QString readErr;
            if (!readFitsFloat(paths[static_cast<size_t>(i)], probe, readErr))
            {
                if (failOnReadError)
                {
                    out.error = readErr;
                    return out;
                }
            }
            else
            {
                span = measureStackBrightnessStats(probe, crop).contrastSpan();
                ++out.probedCount;
            }
        }
        sampledIndices.push_back(i);
        sampledQualities.push_back(qualities[static_cast<size_t>(i)]);
        sampledSpans.push_back(span);
    }

    if (cancel && cancel->load(std::memory_order_relaxed))
    {
        out.cancelled = true;
        out.error = "cancelled";
        return out;
    }

    const int picked = std::max(0, selectClearReferenceStack(sampledQualities, sampledSpans));
    out.referenceIndex = sampledIndices[static_cast<size_t>(picked)];
    out.ok = true;
    return out;
}

TimelapseExportResult exportTimelapseFromFits(const QString& fitsDir,
    const QString& outputDir,
    const VideoToneSettings& tone,
    const QRect& commonOverlap,
    std::function<void(int done, int total)> progress,
    std::atomic<bool>* cancel,
    const std::map<QString, bool>& stackOverrides,
    const UnsharpenedStackReader& unsharpenedStack,
    const ProcessingRecord* record)
{
    TimelapseExportResult res;
    if (!tone.writeMp4 && !tone.writeGif && !tone.writeSer)
    {
        res.ok = true;
        return res;
    }

    const QStringList files = sortedFitsFiles(fitsDir);
    if (files.isEmpty())
    {
        res.error = QString("No FITS stacks found in %1").arg(fitsDir);
        return res;
    }

    struct Entry
    {
        QString path;
        double quality{0};
        bool dated{false};
        std::optional<double> relativeSeconds;
    };
    std::vector<Entry> entries;
    entries.reserve(files.size());
    std::vector<double> qualities;
    qualities.reserve(files.size());

    // First pass: inspect FITS headers only to apply quality filtering and read frame size.
    int frameW = 0, frameH = 0;
    for (const QString& f : files)
    {
        if (cancel && cancel->load()) { res.error = "cancelled"; return res; }
        FitsMetadata meta;
        int w = 0, h = 0, ch = 0;
        QString err;
        if (!readFitsMetadata(f, meta, w, h, ch, err))
        {
            res.error = err;
            return res;
        }
        if (frameW == 0 && w > 0 && h > 0) { frameW = w; frameH = h; }
        entries.push_back({f, meta.qualityScore, meta.dateObs != std::chrono::system_clock::time_point{}, meta.sourceRelativeSeconds});
        qualities.push_back(meta.qualityScore);
    }

    std::vector<std::optional<bool>> manualOverrides;
    if (!stackOverrides.empty())
    {
        manualOverrides.resize(entries.size());
        for (size_t i = 0; i < entries.size(); ++i)
        {
            const auto it = stackOverrides.find(QFileInfo(entries[i].path).fileName());
            if (it != stackOverrides.end()) manualOverrides[i] = it->second;
        }
    }
    const std::vector<StackFilterDecision> decisions = evaluateStackQualityFilter(qualities, tone, manualOverrides);

    std::vector<QString> keptPaths;
    std::vector<double> keptQualities;
    std::vector<double> offsets;
    std::optional<bool> dated;
    for (size_t i = 0; i < entries.size(); ++i)
    {
        if (decisions[i].kept)
        {
            keptPaths.push_back(entries[i].path);
            res.keptFiles.push_back(QFileInfo(entries[i].path).fileName());
            keptQualities.push_back(entries[i].quality);
            if (tone.writeSer && dated && entries[i].dated != *dated)
            {
                res.error = "SER export requires all selected stacks to have capture UTC or all to be undated.";
                return res;
            }
            dated = entries[i].dated;
            if (const auto offset = entries[i].relativeSeconds; offset && (offsets.empty() || *offset > offsets.back()))
                offsets.push_back(*offset);
        }
        else ++res.stacksDropped;
    }

    QRect overlap = commonOverlap;
    if (record && tone.cropToOverlap && !record->stacks.empty())
    {
        std::vector<QString> names;
        for (const QString& path : keptPaths) names.push_back(QFileInfo(path).fileName());
        overlap = record->commonArea(names);
        if (overlap.width() < 2 || overlap.height() < 2)
        {
            res.error = "The kept stacks have no valid area in common. Drop the stacks that are far off, "
                "or turn off Crop to valid overlap.";
            return res;
        }
    }
    const QRect crop = timelapseProcessingArea(QSize(frameW, frameH), tone.cropToOverlap ? overlap : QRect{});
    const auto framing = croppedVideoExports(tone, crop);
    res.error = framing.error();
    if (!res.error.isEmpty()) return res;

    // Pick the sharpest clear stack by measuring contrast span strictly inside crop
    // (one stack in RAM at a time), so heavy-cloud frames whose sensor noise inflated
    // qualityScore never steal the reference levels.
    int refIdx = 0;
    if (keptPaths.size() > 1)
    {
        const ClearReferenceProbeResult probe = probeClearReferenceStack(
            keptPaths, keptQualities, crop, /*maxSamples=*/0, /*failOnReadError=*/true, cancel);
        if (!probe.ok)
        {
            res.error = probe.error;
            return res;
        }
        refIdx = std::max(0, probe.referenceIndex);
    }

    FitsImage refImg;
    if (!readFitsFloat(keptPaths[static_cast<size_t>(refIdx)], refImg, res.error)) return res;

    FitsImage levelsImg;
    if (unsharpenedStack)
    {
        QString levelsError;
        if (!unsharpenedStack(QFileInfo(keptPaths[static_cast<size_t>(refIdx)]).fileName(), levelsImg, levelsError)
            || levelsImg.width != refImg.width || levelsImg.height != refImg.height || levelsImg.channels != refImg.channels)
            levelsImg = {};
    }
    double black = tone.blackLevel;
    double white = tone.whiteLevel;
    std::array<double, 3> channelBlack{black, black, black};
    const bool useChBlack = resolveStretchLevels(levelsImg.valid() ? levelsImg : refImg, tone, crop, black, white, channelBlack);
    levelsImg = {};
    const std::array<double, 3>* chBlackPtr = useChBlack ? &channelBlack : nullptr;
    const bool alignedPixels = refImg.meta.targetPreset != "planet";

    QDir().mkpath(outputDir);
    const QString mp4 = tone.writeMp4 ? QDir(outputDir).filePath("timelapse.mp4") : QString();
    const QString gif = tone.writeGif ? QDir(outputDir).filePath("timelapse.gif") : QString();
    const QString ser = tone.writeSer ? QDir(outputDir).filePath("timelapse.ser") : QString();

    const int total = static_cast<int>(keptPaths.size());
    const int passes = (tone.writeMp4 ? 1 : 0) + (tone.writeGif ? 1 : 0) + (tone.writeSer ? 1 : 0);
    int emitted = 0;

    const auto encode = [&](const QString& mp4Path, const QString& gifPath,
                            const std::optional<VideoExportFraming>& outputCrop) {
        // Stream one stack at a time into FFmpeg stdin so multi-hour sessions stay O(1) RAM.
        const auto produceFrame = [&](int i, QString& err) -> QImage {
            FitsImage img;
            if (!readFitsFloat(keptPaths[static_cast<size_t>(i)], img, err)) return {};
            const FitsImage* refPtr = (i == refIdx) ? &img : &refImg;
            QImage mapped = toneMapFitsToImage(img, black, white, tone.gamma, 1.0, crop, 0,
                refPtr, tone.brightnessMode, alignedPixels, chBlackPtr, &tone, outputCrop ? &*outputCrop : nullptr);
            if (mapped.isNull())
            {
                err = "could not tone-map FITS stack";
                return {};
            }
            ++emitted;
            if (progress) progress(emitted, total * std::max(1, passes));
            return mapped;
        };

        const QSize size = outputCrop ? outputCrop->size : crop.size();
        return encodeStreamWithFfmpeg(total, produceFrame, size.width(), size.height(), mp4Path, gifPath,
            tone.fps, res.error, cancel, outputCrop && !gifPath.isEmpty(), tone.mp4Quality);
    };
    if (tone.writeMp4 && !encode(mp4, {}, framing.mp4)) return res;
    if (tone.writeGif && !encode({}, gif, framing.gif)) return res;

    if (tone.writeSer)
    {
        QSaveFile serFile(ser);
        if (!serFile.open(QIODevice::WriteOnly))
        {
            res.error = QString("Could not open %1 for writing: %2").arg(ser, serFile.errorString());
            return res;
        }
        SerWriter writer(serFile);
        const bool sourceOffsets = offsets.size() == keptPaths.size();
        for (int i = 0; i < total; ++i)
        {
            if (cancel && cancel->load())
            {
                res.error = "cancelled";
                return res;
            }
            FitsImage img;
            if (!readFitsFloat(keptPaths[static_cast<size_t>(i)], img, res.error))
            {
                return res;
            }
            const FitsImage* refPtr = (i == refIdx) ? &img : &refImg;
            Frame frame = fitsToSerFrame(img, tone.stretchSer, black, white, tone.gamma, crop,
                refPtr, tone.brightnessMode, alignedPixels, chBlackPtr, &tone);
            frame.frameIndex = static_cast<uint64_t>(i);
            if (!frame.timestampKnown)
            {
                const double relative = sourceOffsets ? offsets[static_cast<size_t>(i)]
                    : i / std::max(1.0, static_cast<double>(tone.fps));
                frame.timestamp += std::chrono::duration_cast<std::chrono::system_clock::duration>(
                    std::chrono::duration<double>(relative));
            }
            if (i == 0)
            {
                const std::string camera = !img.meta.camera.empty() ? img.meta.camera : refImg.meta.camera;
                const std::string telescope = !img.meta.telescope.empty() ? img.meta.telescope : refImg.meta.telescope;
                if (!writer.start(frame, camera, res.error, false, telescope))
                {
                    return res;
                }
            }
            if (!writer.append(frame, res.error))
            {
                return res;
            }
            ++emitted;
            if (progress) progress(emitted, total * std::max(1, passes));
        }
        if (!writer.finish(res.error) || !serFile.commit())
        {
            if (res.error.isEmpty()) res.error = QString("Could not flush %1").arg(ser);
            return res;
        }
    }

    res.ok = true;
    res.mp4Path = mp4;
    res.gifPath = gif;
    res.serPath = ser;
    res.stacksUsed = total;
    return res;
}

namespace {

// The report describes a video, so a run without one gets none. A report that
// fails takes nothing away from the finished time-lapse.
void addReport(TimelapseExportResult& result, const TimelapseReportRequest& request,
    const std::function<void(int done, int total, const QString& stage)>& progress, const std::atomic<bool>* cancel)
{
    if (!result.ok || (cancel && cancel->load())) return;
    if (!request.tone.writeMp4 && !request.tone.writeGif && !request.tone.writeSer) return;
    TimelapseReportRequest full = request;
    full.keptFiles = result.keptFiles;
    full.dropped = result.stacksDropped;
    full.shake = result.shake;
    try
    {
        result.reportPath = writeTimelapseReport(full, result.reportProblem, [&](int done, int total) {
            if (progress) progress(done, total, "Measuring the Moon for the report…");
        }, cancel);
    }
    catch (const std::exception& ex)
    {
        result.reportProblem = QString::fromUtf8(ex.what()).trimmed();
    }
}

} // namespace

TimelapseExportResult resharpenTimelapseSession(const QString& sessionDir,
    const QString& sourceFitsDir,
    const SharpeningSettings& sharpening,
    const VideoToneSettings& tone,
    bool rebuildVideoOnly,
    QString& outTargetDir,
    std::function<void(int done, int total, const QString& stage)> progress,
    std::atomic<bool>* cancel,
    const std::map<QString, bool>& stackOverrides,
    const RealignOptions& realign)
{
    TimelapseExportResult res;

    const bool doRealign = (realign.alignment.mode != StackRealignMode::Off);
    if (doRealign) rebuildVideoOnly = false;

    // Load persisted commonOverlap from the session profile (if present) so
    // "Crop to valid overlap" works identically on re-sharpen and rebuild runs.
    std::optional<QRect> savedOverlap;
    {
        SharpeningSettings dummySharp;
        VideoToneSettings dummyTone;
        QString dummyErr;
        const QString sessionProfile = QDir(sessionDir).filePath("sharpening_profile.json");
        if (QFileInfo::exists(sessionProfile))
            (void)loadProfileJson(sessionProfile, dummySharp, dummyTone, dummyErr, &savedOverlap);
    }
    const QRect overlapRect = savedOverlap.value_or(QRect{});

    if (rebuildVideoOnly)
    {
        const QString fitsDir = sourceFitsDir.isEmpty() ? QDir(sessionDir).filePath("sharpened") : sourceFitsDir;
        if ((tone.cropsGif() || tone.cropsMp4())
            && !checkCropBeforeWriting(tone, sortedFitsFiles(fitsDir).value(0), overlapRect, false, res.error))
            return res;
        const QString parentBase = (QDir::cleanPath(fitsDir) == QDir::cleanPath(QDir(sessionDir).filePath("sharpened")))
            ? sessionDir
            : QFileInfo(fitsDir).absolutePath();
        const QString stamp = utcStamp(std::chrono::system_clock::now());
        outTargetDir = createUniqueOutputFolder(parentBase, QString("video_%1").arg(stamp), res.error);
        if (outTargetDir.isEmpty())
        {
            res.error = QString("Could not create video rebuild folder under %1").arg(parentBase);
            return res;
        }
        if (!saveProfileJson(QDir(outTargetDir).filePath("sharpening_profile.json"),
                sharpening, tone, res.error, savedOverlap))
            return res;
        const std::optional<ProcessingRecord> record = loadProcessingRecord(parentBase);
        if (progress) progress(0, 1, "Encoding video…");
        // The unsharpened stacks beside the sharpened ones, when their names match.
        const QDir unsharpenedDir(QDir(parentBase).filePath("stacks"));
        const UnsharpenedStackReader unsharpened = [&](const QString& name, FitsImage& image, QString& error) {
            const QString path = unsharpenedDir.filePath(name);
            return QFileInfo::exists(path) && readFitsFloat(path, image, error);
        };
        res = exportTimelapseFromFits(fitsDir, outTargetDir, tone, overlapRect, [&](int d, int t) {
            if (progress) progress(d, t, "Encoding video…");
        }, cancel, stackOverrides, unsharpened, record ? &*record : nullptr);
        addReport(res, {parentBase, outTargetDir, sharpening, tone, record}, progress, cancel);
        return res;
    }

    const QString stacksDir = QDir(sessionDir).filePath("stacks");
    const QStringList files = sortedFitsFiles(stacksDir);
    if (files.isEmpty())
    {
        res.error = QString("No unsharpened stacks found in %1").arg(stacksDir);
        return res;
    }
    if (!checkCropBeforeWriting(tone, files.first(), overlapRect, doRealign && tone.cropToOverlap, res.error))
        return res;
    if (sharpening.hasDeconvolution() && sharpening.psfShape == PsfShape::Image)
    {
        FitsImage psf;
        if (!loadPsfImage(sharpening.psfImagePath, psf, res.error)) return res;
    }

    const int total = static_cast<int>(files.size());
    std::vector<StackFilterDecision> decisions;
    int refIdx = 0;
    FitsImage refStack;

    std::vector<double> qualities;
    std::vector<std::optional<bool>> manualOverrides;
    if (doRealign)
    {
        qualities.reserve(static_cast<size_t>(total));
        if (!stackOverrides.empty()) manualOverrides.resize(static_cast<size_t>(total));
        for (int i = 0; i < total; ++i)
        {
            if (cancel && cancel->load()) { res.error = "cancelled"; return res; }
            FitsMetadata meta;
            int w = 0, h = 0, ch = 0;
            if (!readFitsMetadata(files[static_cast<size_t>(i)], meta, w, h, ch, res.error))
                return res;
            qualities.push_back(meta.qualityScore);
            if (doRealign && !stackOverrides.empty())
            {
                const auto it = stackOverrides.find(QFileInfo(files[static_cast<size_t>(i)]).fileName());
                if (it != stackOverrides.end()) manualOverrides[static_cast<size_t>(i)] = it->second;
            }
        }
    }

    if (doRealign)
    {
        // Pre-evaluate quality filtering so the new commonOverlap is intersected
        // strictly across kept stacks (dropped cloudy frames never shrink the crop).
        decisions = evaluateStackQualityFilter(qualities, tone, manualOverrides);

        int foundRef = -1;
        if (!realign.referenceFileName.isEmpty())
        {
            for (int i = 0; i < total; ++i)
            {
                if (QFileInfo(files[static_cast<size_t>(i)]).fileName() == realign.referenceFileName)
                {
                    foundRef = i;
                    break;
                }
            }
        }
        if (foundRef < 0)
        {
            double bestQ = -1.0;
            for (int i = 0; i < total; ++i)
            {
                if (decisions[static_cast<size_t>(i)].kept && qualities[static_cast<size_t>(i)] > bestQ)
                {
                    bestQ = qualities[static_cast<size_t>(i)];
                    foundRef = i;
                }
            }
        }
        refIdx = std::max(0, foundRef);
        if (!readFitsFloat(files[static_cast<size_t>(refIdx)], refStack, res.error))
            return res;
    }

    const QString stamp = utcStamp(std::chrono::system_clock::now());
    const QString prof = sanitizeProfileName(sharpening.profileName);
    const QString prefix = doRealign ? QString("realigned") : QString("sharpened");
    outTargetDir = createUniqueOutputFolder(sessionDir, QString("%1_%2_%3").arg(prefix, prof, stamp), res.error);
    if (outTargetDir.isEmpty())
    {
        res.error = QString("Could not create output folder under %1").arg(sessionDir);
        return res;
    }
    const QString sharpOut = QDir(outTargetDir).filePath("sharpened");
    if (!QDir().mkpath(sharpOut))
    {
        res.error = QString("Could not create %1").arg(sharpOut);
        return res;
    }
    QString alignedStacksOut;
    if (doRealign && realign.saveAlignedStacks)
    {
        alignedStacksOut = QDir(outTargetDir).filePath("stacks");
        if (!QDir().mkpath(alignedStacksOut))
        {
            res.error = QString("Could not create %1").arg(alignedStacksOut);
            return res;
        }
    }

    // What reopening the output needs. A run that only sharpens an already
    // processed folder passes on what is known about its stacks.
    ProcessingRecord record;
    std::optional<ProcessingRecord> earlier;
    if (doRealign)
    {
        record.alignment = realign.alignment;
        record.referenceFile = QFileInfo(files[refIdx]).fileName();
    }
    else if ((earlier = loadProcessingRecord(sessionDir)))
    {
        record = *earlier;
        record.alignment = {}; // its points belong to the stacks before that alignment
        record.referenceFile.clear();
    }
    record.software = QStringLiteral("SeleneWatch " SELENEWATCH_VERSION);
    record.chosenByHand = stackOverrides;
    std::vector<std::vector<ShakeSample>> shakeSamples;

    std::optional<QRect> newOverlap;
    for (int i = 0; i < total; ++i)
    {
        if (cancel && cancel->load()) { res.error = "cancelled"; return res; }
        FitsImage work;
        if (!readFitsFloat(files[static_cast<size_t>(i)], work, res.error)) return res;

        if (doRealign)
        {
            QRect stackValid;
            const QString name = QFileInfo(files[i]).fileName();
            ProcessedStack done{name, decisions[static_cast<size_t>(i)].kept, {}, 0, 0, false};
            if (i == refIdx)
            {
                stackValid = fitsValidOverlapRect(work);
                work.meta.shiftX = 0.0;
                work.meta.shiftY = 0.0;
                work.meta.rotationDeg = 0.0;
            }
            else
            {
                SessionAlignResult aligned = realignStackToReference(
                    work, refStack, realign.alignment);
                work = std::move(aligned.aligned);
                // An unchanged stack still has the borders of its saved alignment.
                stackValid = aligned.keptSavedAlignment ? fitsValidOverlapRect(work) : aligned.validOverlap;
                done.points = aligned.totalPoints;
                done.pointsUsed = aligned.inliers;
                done.keptSavedAlignment = aligned.keptSavedAlignment;
                if (done.kept && done.keptSavedAlignment) res.notAligned.push_back(name);
                if (done.kept && realign.alignment.mode == StackRealignMode::Tiles)
                {
                    std::vector<ShakeSample>& samples = shakeSamples.emplace_back();
                    for (const AlignmentPoint& p : aligned.points.points)
                        if (p.leftWithoutIt) samples.push_back({p.centre, p.movedBefore, *p.leftWithoutIt});
                }
            }
            done.valid = stackValid;
            record.stacks.push_back(done);
            if (decisions[static_cast<size_t>(i)].kept && stackValid.isValid() && !stackValid.isEmpty())
            {
                newOverlap = newOverlap ? newOverlap->intersected(stackValid) : stackValid;
            }
            if (!alignedStacksOut.isEmpty())
            {
                const QString alignedFile = QDir(alignedStacksOut).filePath(QFileInfo(files[static_cast<size_t>(i)]).fileName());
                if (!writeFitsFloat(alignedFile, work, res.error)) return res;
            }
        }

        const QString fileName = QFileInfo(files[static_cast<size_t>(i)]).fileName();
        if (!doRealign && !earlier && work.meta.validArea)
            record.stacks.push_back({fileName, true, *work.meta.validArea, 0, 0, false});
        const FitsImage sharpened = applyLinearSharpening(work, sharpening, &tone);
        const QString outFile = QDir(sharpOut).filePath(fileName);
        if (!writeFitsFloat(outFile, sharpened, res.error)) return res;
        if (progress)
            progress(i + 1, total, doRealign ? QString("Re-aligning & sharpening stacks…")
                : QString("Sharpening FITS stacks…"));
    }

    std::optional<QRect> finalOverlap = savedOverlap;
    if (doRealign)
    {
        if (newOverlap && newOverlap->width() >= 2 && newOverlap->height() >= 2)
            finalOverlap = newOverlap;
        else
            finalOverlap = QRect(0, 0, refStack.width, refStack.height);
        record.shake = measureShake(shakeSamples);
        if (tone.exportCrop) record.cropShake = measureShake(shakeSamples, tone.exportCrop->region);
    }
    // Stacks written before Feature-96 name no valid area, and an area for only
    // some of them says nothing about the rest.
    if (record.stacks.size() != static_cast<size_t>(total)) record.stacks.clear();
    if (!saveProcessingRecord(outTargetDir, record, res.error)) return res;

    if (!saveProfileJson(QDir(outTargetDir).filePath("sharpening_profile.json"),
            sharpening, tone, res.error, finalOverlap))
        return res;

    // The unsharpened reference for the stretch levels: the saved re-aligned
    // stack, or the original re-aligned again, or the original itself.
    const UnsharpenedStackReader unsharpened = [&](const QString& name, FitsImage& image, QString& error) {
        if (!alignedStacksOut.isEmpty())
            return readFitsFloat(QDir(alignedStacksOut).filePath(name), image, error);
        if (!readFitsFloat(QDir(stacksDir).filePath(name), image, error)) return false;
        if (doRealign && name != QFileInfo(files[static_cast<size_t>(refIdx)]).fileName())
            image = realignStackToReference(image, refStack, realign.alignment).aligned;
        return true;
    };
    const QStringList notAligned = res.notAligned;
    res = exportTimelapseFromFits(sharpOut, outTargetDir, tone, finalOverlap.value_or(QRect{}), [&](int d, int t) {
        if (progress) progress(d, t, "Encoding video…");
    }, cancel, stackOverrides, unsharpened, &record);
    res.notAligned = notAligned;
    res.shake = record.shake;
    res.cropShake = record.cropShake;
    if (res.ok && !tone.writeMp4 && !tone.writeGif && !tone.writeSer) res.stacksUsed = total;
    addReport(res, {sessionDir, outTargetDir, sharpening, tone, record}, progress, cancel);
    return res;
}
