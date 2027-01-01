#include "recording/avi_reader.h"
#include "recording/avi_writer.h"
#include "timelapse/raw_rebuild.h"
#include "timelapse/clip_avi.h"
#include "timelapse/clip_gif.h"
#include "timelapse/clip_ser.h"
#include "timelapse/fits_io.h"
#include "timelapse/sky_timelapse.h"
#include "timelapse/stack_processor.h"
#include "timelapse/timelapse_session.h"
#include "timelapse/timelapse_settings.h"
#include "timelapse/video_exporter.h"
#include "recording/ffmpeg_video.h"
#include "recording/metadata_text.h"

#include "cameras/zwo_source.h"
#include "core/memory_budget.h"
#include "recording/ser_reader.h"
#include "recording/ser_writer.h"
#include "session/session.h"
#include "sources/recording_source.h"
#include "sources/synthetic_frame_source.h"
#include "drawn_planet.h"
#include "fake_zwo_api.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include <fitsio.h>

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QProcess>
#include <QtCore/QRegularExpression>
#include <QtCore/QThread>
#include <QtGui/QColor>
#include <QtGui/QImageReader>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtCore/QTimeZone>
#include <QtGui/QColor>
#include <QtTest/QTest>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <random>
#include <span>
#include <thread>
#include <vector>

namespace {

std::chrono::system_clock::time_point utcPoint(int secOffset, int msOffset = 0)
{
    return std::chrono::system_clock::time_point{}
        + std::chrono::seconds{1'790'000'000 + secOffset}
        + std::chrono::milliseconds{msOffset};
}

double sampleBilinear(const std::vector<float>& img, int w, int h, double x, double y)
{
    if (x < 0.0 || y < 0.0 || x >= w - 1 || y >= h - 1) return 0.0;
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const double fx = x - x0;
    const double fy = y - y0;
    const auto at = [&](int px, int py) -> double {
        return img[static_cast<size_t>(py) * w + px];
    };
    const double top = at(x0, y0) * (1.0 - fx) + at(x0 + 1, y0) * fx;
    const double bot = at(x0, y0 + 1) * (1.0 - fx) + at(x0 + 1, y0 + 1) * fx;
    return top * (1.0 - fy) + bot * fy;
}

std::vector<float> makeLunarCraterField(int w, int h)
{
    std::vector<float> out(static_cast<size_t>(w) * h, 0.0f);
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const double dx = (x - w * 0.5) / (w * 0.42);
            const double dy = (y - h * 0.5) / (h * 0.42);
            const double r2 = dx * dx + dy * dy;
            double v = 0.05 + 0.50 * std::exp(-r2 * 1.4);
            // Deterministic textured crater rims across both quadrants.
            const double c1 = std::exp(-(std::pow(x - w * 0.34, 2) + std::pow(y - h * 0.36, 2)) / 65.0);
            const double c2 = std::exp(-(std::pow(x - w * 0.65, 2) + std::pow(y - h * 0.32, 2)) / 90.0);
            const double c3 = std::exp(-(std::pow(x - w * 0.58, 2) + std::pow(y - h * 0.64, 2)) / 50.0);
            const double c4 = std::exp(-(std::pow(x - w * 0.32, 2) + std::pow(y - h * 0.68, 2)) / 75.0);
            const double ripples = 0.08 * std::sin(x * 0.27 + y * 0.13)
                                 + 0.06 * std::cos(x * 0.11 - y * 0.31)
                                 + 0.05 * std::sin((x - y) * 0.41);
            v += 0.18 * (c1 - 0.6 * c2 + 0.8 * c3 - 0.5 * c4) + ripples * std::exp(-r2 * 0.9);
            out[static_cast<size_t>(y) * w + x] = static_cast<float>(std::clamp(v, 0.0, 0.95));
        }
    }
    return out;
}

// The alignment choices of one test, in the order the tests vary them.
StackAlignment alignWith(StackRealignMode mode, bool allowRotation = true, std::optional<QRect> box = {},
    std::optional<QRect> zone = {}, int spacing = 0, int size = 0)
{
    StackAlignment out;
    out.mode = mode;
    out.allowRotation = allowRotation;
    out.featureBox = box;
    if (zone) out.exclusionZones = {*zone};
    out.pointSpacing = spacing;
    out.rectangleSize = size;
    return out;
}

// The squares matched around the automatic points.
std::vector<QRect> controlSquares(const FitsImage& reference, std::optional<QRect> zone = {}, int spacing = 0, int size = 0)
{
    const AlignmentPoints points = alignmentPoints(reference, alignWith(StackRealignMode::Tiles, true, {}, zone, spacing, size));
    std::vector<QRect> out;
    for (const AlignmentPoint& p : points.points) out.push_back(alignmentSquare(p.centre, points.side));
    return out;
}

// Tests that bypass the session admit every frame.
RawBurstFrame captureRawBurstFrame(const Frame& source, const std::optional<QRect>& crop = {})
{
    auto frame = scoreRawBurstFrame(source, crop);
    frame.copyPixels(source);
    return frame;
}

FramePtr makeMono16Frame(int w, int h, const std::vector<float>& normPixels, uint64_t index,
    std::chrono::system_clock::time_point utc, double scale = 1.0)
{
    auto f = std::make_shared<Frame>();
    f->width = w;
    f->height = h;
    f->format = PixelFormat::Mono16;
    f->significantBits = 16;
    f->alignment = BitAlignment::Low;
    f->frameIndex = index;
    f->timestamp = utc;
    f->testSource = true;
    f->data.resize(frameBytes(w, h, PixelFormat::Mono16));
    uint16_t* dst = reinterpret_cast<uint16_t*>(f->data.data());
    for (size_t i = 0; i < normPixels.size(); ++i)
    {
        const double v = std::clamp(normPixels[i] * scale, 0.0, 1.0);
        dst[i] = static_cast<uint16_t>(std::lround(v * 65535.0));
    }
    return f;
}

FramePtr makeMono8Frame(int w, int h, const std::vector<float>& normPixels, uint64_t index,
    std::chrono::system_clock::time_point utc, double scale = 1.0)
{
    auto f = std::make_shared<Frame>();
    f->width = w;
    f->height = h;
    f->format = PixelFormat::Mono8;
    f->significantBits = 8;
    f->alignment = BitAlignment::Low;
    f->frameIndex = index;
    f->timestamp = utc;
    f->testSource = true;
    f->data.resize(frameBytes(w, h, PixelFormat::Mono8));
    for (size_t i = 0; i < normPixels.size(); ++i)
    {
        const double v = std::clamp(normPixels[i] * scale, 0.0, 1.0);
        f->data[i] = static_cast<uint8_t>(std::lround(v * 255.0));
    }
    return f;
}

std::vector<float> warpFloatField(const std::vector<float>& src, int w, int h,
    double dxForward, double dyForward, double rotDegForward)
{
    // Output pixel (x, y) samples input at inverse transform.
    const double rad = rotDegForward * 3.14159265358979323846 / 180.0;
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    const double cx = w * 0.5;
    const double cy = h * 0.5;

    std::vector<float> dst(static_cast<size_t>(w) * h, 0.0f);
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const double ux = (x - dxForward) - cx;
            const double uy = (y - dyForward) - cy;
            const double sx = c * ux + s * uy + cx;
            const double sy = -s * ux + c * uy + cy;
            dst[static_cast<size_t>(y) * w + x] = static_cast<float>(sampleBilinear(src, w, h, sx, sy));
        }
    }
    return dst;
}

std::vector<float> gaussianBlur3x3(const std::vector<float>& src, int w, int h, int passes)
{
    std::vector<float> a = src;
    std::vector<float> b = src;
    for (int p = 0; p < passes; ++p)
    {
        b = a;
        for (int y = 1; y < h - 1; ++y)
        {
            for (int x = 1; x < w - 1; ++x)
            {
                const size_t i = static_cast<size_t>(y) * w + x;
                b[i] = (a[i - w - 1] + 2 * a[i - w] + a[i - w + 1]
                      + 2 * a[i - 1] + 4 * a[i] + 2 * a[i + 1]
                      + a[i + w - 1] + 2 * a[i + w] + a[i + w + 1]) / 16.0f;
            }
        }
        a.swap(b);
    }
    return a;
}

bool checkFileHasMp4Signature(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray head = f.read(32);
    return head.contains("ftyp");
}

bool checkFileHasGifSignature(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray head = f.read(6);
    return head == "GIF89a" || head == "GIF87a";
}

bool decodeWithFfmpeg(const QString& path)
{
    const QString exe = findFfmpegExecutable();
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({"-v", "error", "-i", path, "-f", "null", "-"});
    proc.start();
    if (!proc.waitForFinished(15000))
    {
        proc.kill();
        return false;
    }
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

QByteArray readBytes(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

QString readTextFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(f.readAll());
}

// Feature-84 test images. A plain separable Gaussian blur (reflected borders)
// that does not share the code under test.
std::vector<float> gaussianBlurred(const std::vector<float>& src, int w, int h, double sigma)
{
    const int radius = std::max(1, static_cast<int>(std::ceil(4.0 * sigma)));
    std::vector<double> k(static_cast<size_t>(2 * radius + 1));
    double sum = 0.0;
    for (int i = -radius; i <= radius; ++i)
    {
        k[static_cast<size_t>(i + radius)] = std::exp(-0.5 * i * i / (sigma * sigma));
        sum += k[static_cast<size_t>(i + radius)];
    }
    for (double& v : k) v /= sum;
    const auto reflect = [](int i, int n) {
        while (i < 0 || i >= n) i = i < 0 ? -i : 2 * n - 2 - i;
        return i;
    };
    std::vector<float> tmp(src.size()), out(src.size());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            double acc = 0.0;
            for (int i = -radius; i <= radius; ++i)
                acc += k[static_cast<size_t>(i + radius)] * src[static_cast<size_t>(y) * w + reflect(x + i, w)];
            tmp[static_cast<size_t>(y) * w + x] = static_cast<float>(acc);
        }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            double acc = 0.0;
            for (int i = -radius; i <= radius; ++i)
                acc += k[static_cast<size_t>(i + radius)] * tmp[static_cast<size_t>(reflect(y + i, h)) * w + x];
            out[static_cast<size_t>(y) * w + x] = static_cast<float>(acc);
        }
    return out;
}

// A lunar-like disc: sunlit surface with craters (dark floors, bright rims),
// fine bright and dark specks, and dark sky. Area-sampled at 4 × 4 points per pixel.
std::vector<float> lunarTestScene(int w, int h, double cx, double cy, double radius, uint32_t seed)
{
    struct Crater { double x, y, r; };
    std::vector<Crater> craters;
    uint32_t state = seed;
    const auto next = [&state] {
        state = state * 1664525u + 1013904223u;
        return (state >> 8) / static_cast<double>(1u << 24);
    };
    for (int i = 0; i < 30; ++i)
    {
        const double a = next() * 6.283185307;
        const double d = std::sqrt(next()) * (radius - 10.0);
        craters.push_back({cx + d * std::cos(a), cy + d * std::sin(a), 2.0 + 6.0 * next()});
    }
    std::vector<float> img(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            double acc = 0.0;
            for (int sy = 0; sy < 4; ++sy)
                for (int sx = 0; sx < 4; ++sx)
                {
                    const double px = x + (sx + 0.5) / 4.0;
                    const double py = y + (sy + 0.5) / 4.0;
                    const double r = std::hypot(px - cx, py - cy);
                    double v = 0.02;
                    if (r < radius)
                    {
                        v = 0.50 + 0.06 * std::sin(px * 0.07) * std::cos(py * 0.05);
                        for (const Crater& c : craters)
                        {
                            const double dc = std::hypot(px - c.x, py - c.y);
                            if (dc < c.r) v -= 0.12;
                            else if (dc < c.r + 1.2 && px > c.x) v += 0.10;
                        }
                    }
                    acc += v;
                }
            img[static_cast<size_t>(y) * w + x] = static_cast<float>(acc / 16.0);
        }
    for (int i = 0; i < 120; ++i)
    {
        const int x = static_cast<int>(cx - radius * 0.6 + next() * radius * 1.2);
        const int y = static_cast<int>(cy - radius * 0.6 + next() * radius * 1.2);
        img[static_cast<size_t>(y) * w + x] += (i % 2 ? 0.05f : -0.05f);
    }
    return img;
}

void addTestNoise(std::vector<float>& img, double readSigma, double shotScale, uint32_t seed)
{
    std::mt19937 rng(seed);
    std::normal_distribution<double> normal(0.0, 1.0);
    for (float& v : img)
        v = static_cast<float>(v + normal(rng) * std::sqrt(readSigma * readSigma + shotScale * std::max(0.0f, v)));
}

FitsImage monoFits(const std::vector<float>& pixels, int w, int h)
{
    FitsImage img;
    img.width = w;
    img.height = h;
    img.channels = 1;
    img.pixels = pixels;
    return img;
}

double rmsDifferenceInside(const std::vector<float>& a, const std::vector<float>& b, int w, int h,
    double cx, double cy, double radius)
{
    double sum = 0.0;
    int n = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            if (std::hypot(x + 0.5 - cx, y + 0.5 - cy) > radius) continue;
            const double d = a[static_cast<size_t>(y) * w + x] - b[static_cast<size_t>(y) * w + x];
            sum += d * d;
            ++n;
        }
    return n > 0 ? std::sqrt(sum / n) : 0.0;
}

} // namespace

class TimelapseTests : public QObject
{
    Q_OBJECT

private slots:
    void fitsRoundTripMonoAndRgbAndExternal16Bit();
    void debayerBayerPatternsAndNormalizedSharpness();
    void twoPassPhaseCorrelationAndSigmaClipping();
    void planetCentroidAndMoonAnchorAlignment();
    void aBrightMoonDoesNotPullThePlanet();
    void theGlowOfAPlanetIsNotLifted();
    void aBrightMoonKeepsItsDetail();
    void olderProfilesKeepTheirDualRegionPicture();
    void fixedCameraPreservesSceneMovementAndBrightness();
    void croppedVideoKeepsFullFrameToneAndEvidence();
    void linearSharpeningPreservesLinearity();
    void perPeriodCapAndParallelOverlapWithoutSkips();
    void overloadPreCaptureSkipGateAndMemoryBound();
    void aTransitCanUseUpOneBurstGraceWithoutMovingTheCadence();
    void diskReserveStopsAndKeepsStacksForProcessing();
    void sessionStartTimeLapseAndResharpenRebuild();
    void unicodeFitsPathsAndHeaderOnlyMetadata();
    void stopMidWindowPreservesBurstAndConcurrentStop();
    void exposureUnitsAndFailedFitsWriteHandling();
    void rawSerRetainsOnlyKeptFramesAndWorkerDebayers();
    void autoStretchNeutralizesAdditiveBlueSkyWithoutWashingOutRedPlanet();
    void moonAlignmentRejectsBogusRotationOnLowContrastSmallAnchor();
    void waveletSharpeningAsinhAndDualRegionSaturnMoons();
    void rotatedMoonInscribedOverlapHasNoBlackCorners();
    void guidingRecoveryCloudBaselineAndMissedWindows();
    void fitsBitpixStrictValidationAndConsistentScaling();
    void bayerGrbgGbrgAnd12BitHighAlignedStacking();
    void multiStackMoonRotationAndPlanetDriftEndToEnd();
    void fakeZwoCameraTimeLapseAndNonBlockingStop();
    void resharpenPreviewMatchesExportedFrame();
    void cloudBrightnessEqualizationAndClearReferenceSelection();
    void realArchiveRecordingsIfPresent();
    void rawSerCopiesFramesWithinRamHeadroom();
    void captureLogNamesTheAreasAndTheRawFiles();
    void burstTilesFallBackAndSaySo();
    void rawRecordingsGiveTheSameStacksAgain();
    void aTestFrameMarksItsStackTheLogAndTheVideo_data();
    void aTestFrameMarksItsStackTheLogAndTheVideo();
    void rejectedBurstReplacementPreservesOldFrame();
    void memoryRefusedBurstsAreLogged_data();
    void memoryRefusedBurstsAreLogged();
    void stackCountTargetDiscardsQueuedBurst();
    void stackingErrorsSkipOrStopTheSessionOnly();
    void closingCaptureSavesStacksAndLog();
    void eventPreviewGifStopsFfmpegAtTimeLimit();
    void skyTimelapseKeepsAFrameEveryIntervalAndItsVideo();
    void skyTimelapseSharesFramesAndKeepsPngsAtRamLimit();
    void skyTimelapseStopsAtTheDiskReserve();
    void skyTimelapseReportsFolderFailureAndStillFinishes();
    void skyTimelapseKeepsFirstPngWhenJournalFailsWithQueuedFrames();
    void skyTimelapseReportsUnwritableFramesLogAndSummaryFailure();
    void atomicOverwritePreservesExistingFitsAndGifOnFailure();
    void qualityFilterModesAndManualOverrides();
    void absoluteQualityFilterAndProfileRoundTrip();
    void serTimelapseExportLinearAndStretchedWithTimestamps();
    void anUnclosedVideoStillPlays();
    void realignStacksWithAFeatureBoxAndAWholeSession();
    void realignExclusionZoneSkipsShadowArea();
    void automaticAlignmentPointOptions();
    void realignUnderHeavyCloudReopenAndCorruptProfile();
    void smallPlanetAutoStretchZeroBorderAndSeamlessDualBlend();
    void clearReferenceProbeSamplingExhaustiveAndCancel();
    void waveletNoiseFloorIsMeasuredPerLayer();
    void deconvolutionRestoresAKnownBlurWithoutRinging();
    void limbPsfMeasurementRecoversAKnownBlur();
    void colourSharpeningKeepsRatiosAndHaloGuardBoundsOvershoot();
    void sharpeningProfilesKeepNewSettingsAndLoadEarlierOnes();
    void exportStretchLevelsComeFromTheUnsharpenedStack();
    void clipViewerToneMappingAndGifExport();
    void aviWriterPartsReadBack();
    void aviExportKeepsPixelsAndTimes_data();
    void aviExportKeepsPixelsAndTimes();
    void aviExportReducesDepthTheSameForEveryFrame_data();
    void aviExportReducesDepthTheSameForEveryFrame();
    void aviExportRangeGapsUndatedAndCancel();
    void aviExportOfARealRecordingIfGiven();
    void serExportCopiesTheAreaUnchanged_data();
    void serExportCopiesTheAreaUnchanged();
    void serExportRefusesAndCancelsCleanly();
    void sharpeningTimesOnARealStackIfGiven();
};

namespace {

// Feature-36: a 12-bit frame in 16-bit words whose samples are all different,
// at a second of source time per index.
std::shared_ptr<Frame> skyFrame(int index, MemoryBudget budget = {})
{
    auto frame = std::make_shared<Frame>(budget);
    frame->width = 64;
    frame->height = 48;
    frame->format = PixelFormat::Mono16;
    frame->significantBits = 12;
    frame->frameIndex = static_cast<uint64_t>(index);
    frame->timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1'790'000'000 + index};
    frame->data.resize(static_cast<size_t>(frame->width) * frame->height * 2);
    for (int i = 0; i < frame->width * frame->height; ++i)
    {
        const uint16_t value = static_cast<uint16_t>((200 + index * 3 + i) % 4096);
        frame->data[2 * static_cast<size_t>(i)] = static_cast<uint8_t>(value & 255);
        frame->data[2 * static_cast<size_t>(i) + 1] = static_cast<uint8_t>(value >> 8);
    }
    return frame;
}

// Queue a whole watch while the writer is still in the previous callback.
// The worker cannot process any of these jobs until the callback returns.
SkyTimelapse::Status runWithDelayedWriter(const QString& firstFolder,
    const std::function<void(SkyTimelapse&)>& queueWatch)
{
    std::function<void()> startNext;
    SkyTimelapse timelapse([&](const SkyTimelapse::Status& status) {
        if (status.endReason == "first watch") startNext();
    });
    startNext = [&] { queueWatch(timelapse); };
    timelapse.start(firstFolder, 1, 0);
    timelapse.finish("first watch");
    timelapse.waitIdle();
    return timelapse.status();
}

} // namespace

// Feature-36: one frame every 30 s of source time, its samples unchanged in a
// 16-bit PNG, its time in frames.txt, and a video that decodes; a recording
// that loops starts the cadence again.
void TimelapseTests::skyTimelapseKeepsAFrameEveryIntervalAndItsVideo()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    std::optional<SkyTimelapse::Status> ended;
    SkyTimelapse timelapse([&ended](const SkyTimelapse::Status& status) { ended = status; });
    timelapse.start(tmp.path(), 30, 0);
    for (int i = 0; i < 200; ++i)
    {
        timelapse.offer(skyFrame(i));
        timelapse.waitIdle();
    }
    QCOMPARE(timelapse.status().frames, 7); // 0, 30, ... 180 s.
    timelapse.offer(skyFrame(0));           // The recording looped.
    timelapse.waitIdle();
    QCOMPARE(timelapse.status().frames, 8);
    timelapse.finish("monitoring stopped");
    timelapse.waitIdle();
    QVERIFY(ended && !ended->active);
    QCOMPARE(ended->frames, 8);
    QCOMPARE(ended->endReason, QString("monitoring stopped"));
    QVERIFY2(ended->problem.isEmpty(), qPrintable(ended->problem));

    const QDir folder(QDir(tmp.path()).filePath("timelapse"));
    // The third frame kept is the one at 60 s, its words unchanged.
    QImage third(folder.filePath("frame_00003.png"));
    QCOMPARE(third.format(), QImage::Format_Grayscale16);
    QCOMPARE(third.size(), QSize(64, 48));
    const auto expected = skyFrame(60);
    for (int y = 0; y < 48; y += 7)
        for (int x = 0; x < 64; x += 5)
        {
            const size_t i = static_cast<size_t>(y) * 64 + x;
            const uint16_t word = static_cast<uint16_t>(expected->data[2 * i] | (expected->data[2 * i + 1] << 8));
            QCOMPARE(reinterpret_cast<const uint16_t*>(third.constScanLine(y))[x], word);
        }
    QFile frames(folder.filePath("frames.txt"));
    QVERIFY(frames.open(QIODevice::ReadOnly | QIODevice::Text));
    const QStringList lines = QString::fromUtf8(frames.readAll()).split('\n', Qt::SkipEmptyParts);
    QCOMPARE(lines.size(), 10); // Two header lines, eight frames.
    QVERIFY2(lines[1].contains("format=Mono16 significant_bits=12"), qPrintable(lines[1]));
    QVERIFY2(lines[4].startsWith("frame_00003.png utc=") && lines[4].endsWith(" frame=60"), qPrintable(lines[4]));
    QVERIFY(decodeWithFfmpeg(folder.filePath("timelapse.mp4")));
    QFile record(folder.filePath("timelapse.txt"));
    QVERIFY(record.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString text = QString::fromUtf8(record.readAll());
    QVERIFY2(text.contains("software: SeleneWatch ") && text.contains("frames: 8")
        && text.contains("end_reason: monitoring stopped") && text.contains("interval_s: 30"),
        qPrintable(text));
    // A second finish changes nothing; a new start begins a new time-lapse.
    timelapse.finish("again");
    timelapse.waitIdle();
    QCOMPARE(ended->endReason, QString("monitoring stopped"));
}

void TimelapseTests::skyTimelapseSharesFramesAndKeepsPngsAtRamLimit()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    constexpr size_t bytes = 64 * 48 * 2;
    MemoryBudget budget(3 * bytes);
    auto a = skyFrame(0, budget);
    auto b = skyFrame(1, budget);
    auto c = skyFrame(2, budget);
    a->sourceDroppedFrames = 7;
    bool shared = false;
    const auto ended = runWithDelayedWriter(tmp.filePath("first"), [&](SkyTimelapse& writer) {
        writer.start(tmp.path(), 1, 0);
        writer.offer(a);
        writer.offer(b);
        writer.offer(c);
        shared = a.use_count() == 2 && b.use_count() == 2 && c.use_count() == 1;
        writer.finish("done");
    });
    QVERIFY(shared);
    QCOMPARE(ended.skipped, 1);
    QCOMPARE(ended.frames, 2);
    QVERIFY2(ended.problem.contains("RAM limit"), qPrintable(ended.problem));
    QVERIFY(ended.videoPath.isEmpty());
    QVERIFY(QFile::exists(tmp.filePath("timelapse/frame_00002.png")));
    a.reset();
    b.reset();
    c.reset();
    QCOMPARE(budget.usage().used, size_t{0});
}

void TimelapseTests::skyTimelapseStopsAtTheDiskReserve()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    SkyTimelapse timelapse;
    timelapse.start(tmp.path(), 1, std::numeric_limits<uint64_t>::max() / 4);
    timelapse.offer(skyFrame(0));
    timelapse.waitIdle();
    timelapse.offer(skyFrame(5));
    timelapse.waitIdle();
    const SkyTimelapse::Status status = timelapse.status();
    QCOMPARE(status.frames, 0);
    QVERIFY2(status.problem.contains("disk reserve"), qPrintable(status.problem));
    timelapse.finish("monitoring stopped");
    timelapse.waitIdle();
    QVERIFY(QFileInfo::exists(QDir(tmp.path()).filePath("timelapse/timelapse.txt")));
}

void TimelapseTests::skyTimelapseReportsFolderFailureAndStillFinishes()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    bool blocked = false;
    const auto ended = runWithDelayedWriter(tmp.filePath("first"), [&](SkyTimelapse& timelapse) {
        timelapse.start(tmp.path(), 1, 0);
        timelapse.offer(skyFrame(0));
        timelapse.finish("monitoring stopped");
        QFile blocker(tmp.filePath("timelapse"));
        blocked = blocker.open(QIODevice::WriteOnly);
    });
    QVERIFY(blocked);
    QVERIFY(!ended.active);
    QCOMPARE(ended.endReason, QString("monitoring stopped"));
    QCOMPARE(ended.frames, 0);
    QVERIFY2(ended.problem.contains("Could not create"), qPrintable(ended.problem));
}

void TimelapseTests::skyTimelapseKeepsFirstPngWhenJournalFailsWithQueuedFrames()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir folder(tmp.filePath("timelapse"));
    QVERIFY(QDir().mkpath(folder.filePath("frames.txt")));
    auto first = skyFrame(0);
    first->testSource = true;
    const auto ended = runWithDelayedWriter(tmp.filePath("first"), [&](SkyTimelapse& timelapse) {
        timelapse.start(tmp.path(), 1, 0);
        timelapse.offer(first);
        timelapse.offer(skyFrame(5));
        timelapse.finish("monitoring stopped");
    });
    QCOMPARE(ended.endReason, QString("monitoring stopped"));
    QCOMPARE(ended.frames, 0);
    const QImage saved(folder.filePath("frame_00001.png"));
    QCOMPARE(saved.format(), QImage::Format_Grayscale16);
    QCOMPARE(saved.size(), QSize(first->width, first->height));
    for (int y = 0; y < first->height; ++y)
        QCOMPARE(std::memcmp(saved.constScanLine(y), first->data.data() + y * first->width * 2,
            static_cast<size_t>(first->width) * 2), 0);
    QVERIFY(!folder.exists("frame_00002.png"));
    QVERIFY(ended.problem.contains("frames.txt"));
    QVERIFY(ended.problem.contains("frame_00001.png utc=" + utcText(first->timestamp) + " frame=0 contains_test_signal=yes"));
    QVERIFY(ended.problem.contains("Unwritten queued frames = 1"));
    QFile summary(folder.filePath("timelapse.txt"));
    QVERIFY(summary.open(QIODevice::ReadOnly));
    QVERIFY(summary.readAll().contains(ended.problem.toUtf8()));
}

void TimelapseTests::skyTimelapseReportsUnwritableFramesLogAndSummaryFailure()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    std::optional<SkyTimelapse::Status> ended;
    SkyTimelapse timelapse([&ended](const SkyTimelapse::Status& status) { ended = status; });
    timelapse.start(tmp.path(), 1, 0);

    timelapse.waitIdle();
    // Block frames.txt by creating a directory at its path before the first frame writes.
    const QDir folder(QDir(tmp.path()).filePath("timelapse"));
    QVERIFY(folder.mkdir("frames.txt"));
    timelapse.offer(skyFrame(0));
    timelapse.waitIdle();
    const SkyTimelapse::Status mid = timelapse.status();
    QCOMPARE(mid.frames, 0);
    QVERIFY2(mid.problem.contains("frames.txt"), qPrintable(mid.problem));

    // Also block timelapse.txt commit by creating a directory at its path before finish().
    QVERIFY(folder.mkdir("timelapse.txt"));
    timelapse.finish("monitoring stopped");
    timelapse.waitIdle();
    QVERIFY(ended.has_value());
    QVERIFY2(ended->problem.contains("frames.txt") && ended->problem.contains("timelapse.txt"),
        qPrintable(ended->problem));
}

void TimelapseTests::atomicOverwritePreservesExistingFitsAndGifOnFailure()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    // 1. FITS atomic overwrite via QSaveFile.
    const QString fitsPath = tmp.filePath("target.fits");
    FitsImage originalFits;
    originalFits.width = 8;
    originalFits.height = 6;
    originalFits.channels = 1;
    originalFits.pixels.assign(48, 0.25f);
    QString err;
    QVERIFY2(writeFitsFloat(fitsPath, originalFits, err), qPrintable(err));
    QFile origFitsFile(fitsPath);
    QVERIFY(origFitsFile.open(QIODevice::ReadOnly));
    const QByteArray origFitsBytes = origFitsFile.readAll();
    origFitsFile.close();
    QVERIFY(!origFitsBytes.isEmpty());

    FitsImage updatedFits = originalFits;
    updatedFits.pixels.assign(48, 0.75f);

    // 2. GIF atomic overwrite via moveTempFileIntoPlace.
    const QString gifPath = tmp.filePath("target.gif");
    std::vector<QImage> origFrames(2, QImage(64, 48, QImage::Format_RGB888));
    origFrames[0].fill(QColor(20, 40, 60));
    origFrames[1].fill(QColor(30, 50, 70));
    EventPreviewGifOptions gifOptions;
    gifOptions.timeoutMs = 30000;
    QVERIFY2(encodeEventPreviewGif(origFrames, gifPath, gifOptions, err), qPrintable(err));
    QFile origGifFile(gifPath);
    QVERIFY(origGifFile.open(QIODevice::ReadOnly));
    const QByteArray origGifBytes = origGifFile.readAll();
    origGifFile.close();
    QVERIFY(checkFileHasGifSignature(gifPath));

    std::vector<QImage> updatedFrames(2, QImage(64, 48, QImage::Format_RGB888));
    updatedFrames[0].fill(QColor(200, 120, 40));
    updatedFrames[1].fill(QColor(210, 130, 50));

#ifdef _WIN32
    // Open each destination without FILE_SHARE_DELETE so atomic replace fails cleanly
    // while leaving the existing bytes intact.
    {
        const std::wstring wFits = QDir::toNativeSeparators(fitsPath).toStdWString();
        HANDLE lock = CreateFileW(wFits.c_str(), GENERIC_READ, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        QVERIFY(lock != INVALID_HANDLE_VALUE);
        QVERIFY(!writeFitsFloat(fitsPath, updatedFits, err));
        QVERIFY(!err.isEmpty());
        CloseHandle(lock);

        QFile after(fitsPath);
        QVERIFY(after.open(QIODevice::ReadOnly));
        QCOMPARE(after.readAll(), origFitsBytes);
    }
    {
        const std::wstring wGif = QDir::toNativeSeparators(gifPath).toStdWString();
        HANDLE lock = CreateFileW(wGif.c_str(), GENERIC_READ, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        QVERIFY(lock != INVALID_HANDLE_VALUE);
        QVERIFY(!encodeEventPreviewGif(updatedFrames, gifPath, gifOptions, err));
        QVERIFY(!err.isEmpty());
        CloseHandle(lock);

        QFile after(gifPath);
        QVERIFY(after.open(QIODevice::ReadOnly));
        QCOMPARE(after.readAll(), origGifBytes);
        QVERIFY(QDir(tmp.path()).entryList({"*.tmp.gif"}, QDir::Files | QDir::Hidden).isEmpty());
    }
#endif

    // Once unlocked, overwriting both targets in place succeeds cleanly.
    QVERIFY2(writeFitsFloat(fitsPath, updatedFits, err), qPrintable(err));
    FitsImage reread;
    QVERIFY2(readFitsFloat(fitsPath, reread, err), qPrintable(err));
    QCOMPARE(reread.pixels.front(), 0.75f);

    QVERIFY2(encodeEventPreviewGif(updatedFrames, gifPath, gifOptions, err), qPrintable(err));
    QVERIFY(checkFileHasGifSignature(gifPath));
    QFile replacedGif(gifPath);
    QVERIFY(replacedGif.open(QIODevice::ReadOnly));
    QVERIFY(replacedGif.readAll() != origGifBytes);
    QVERIFY(QDir(tmp.path()).entryList({"*.tmp.gif"}, QDir::Files | QDir::Hidden).isEmpty());
}

void TimelapseTests::fitsRoundTripMonoAndRgbAndExternal16Bit()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    // 1. 2D Mono BITPIX=-32 with complete metadata headers.
    FitsImage mono;
    mono.width = 48;
    mono.height = 36;
    mono.channels = 1;
    mono.pixels.resize(static_cast<size_t>(mono.width) * mono.height);
    for (size_t i = 0; i < mono.pixels.size(); ++i)
        mono.pixels[i] = static_cast<float>(i) / static_cast<float>(mono.pixels.size() - 1);

    mono.meta.dateObs = utcPoint(10, 125);
    mono.meta.dateAvg = utcPoint(17, 625);
    mono.meta.dateEnd = utcPoint(25, 125);
    mono.meta.exptimeSeconds = 0.015;
    mono.meta.gain = 140.0;
    mono.meta.hasGain = true;
    mono.meta.camera = "ASI178MM";
    mono.meta.telescope = "C11";
    mono.meta.observer = "Tester";
    mono.meta.siteName = "Athens";
    mono.meta.targetPreset = "moon";
    mono.meta.framesCaptured = 240;
    mono.meta.framesKept = 150;
    mono.meta.qualityScore = 0.382;
    mono.meta.shiftX = -1.25;
    mono.meta.shiftY = 2.75;
    mono.meta.rotationDeg = 0.625;
    mono.meta.sharpeningProfile = "Mild";
    mono.meta.softwareVersion = "2026.11-01";
    mono.meta.rawMaxAdu = 65535.0;

    const QString monoPath = tmp.filePath("mono.fits");
    QString err;
    QVERIFY2(writeFitsFloat(monoPath, mono, err), qPrintable(err));

    // Verify raw FITS header keys directly with CFITSIO.
    {
        int status = 0;
        fitsfile* fptr = nullptr;
        const QByteArray enc = QFile::encodeName(monoPath);
        QCOMPARE(fits_open_diskfile(&fptr, enc.constData(), READONLY, &status), 0);
        int bitpix = 0, naxis = 0;
        long naxes[3]{};
        QCOMPARE(fits_get_img_param(fptr, 3, &bitpix, &naxis, naxes, &status), 0);
        QCOMPARE(bitpix, FLOAT_IMG);
        QCOMPARE(naxis, 2);
        QCOMPARE(naxes[0], 48L);
        QCOMPARE(naxes[1], 36L);

        char strVal[FLEN_VALUE]{};
        for (const char* key : {"DATE-OBS", "DATE-AVG", "DATE-END", "SHARPPRO"})
        {
            status = 0;
            QCOMPARE(fits_read_key(fptr, TSTRING, key, strVal, nullptr, &status), 0);
            QVERIFY(std::strlen(strVal) > 0);
        }
        double dVal = 0;
        for (const char* key : {"EXPTIME", "GAIN", "QUALSCOR", "ALIGNDX", "ALIGNDY", "ALIGNROT"})
        {
            status = 0;
            QCOMPARE(fits_read_key(fptr, TDOUBLE, key, &dVal, nullptr, &status), 0);
        }
        long long lVal = 0;
        QCOMPARE(fits_read_key(fptr, TLONGLONG, "RAWCOUNT", &lVal, nullptr, &status), 0);
        QCOMPARE(lVal, 240LL);
        QCOMPARE(fits_read_key(fptr, TLONGLONG, "STACKCNT", &lVal, nullptr, &status), 0);
        QCOMPARE(lVal, 150LL);
        fits_close_file(fptr, &status);
    }

    FitsImage monoBack;
    QVERIFY2(readFitsFloat(monoPath, monoBack, err), qPrintable(err));
    QCOMPARE(monoBack.width, 48);
    QCOMPARE(monoBack.height, 36);
    QCOMPARE(monoBack.channels, 1);
    QCOMPARE(monoBack.meta.framesCaptured, 240ULL);
    QCOMPARE(monoBack.meta.framesKept, 150ULL);
    QCOMPARE(monoBack.meta.sharpeningProfile, std::string("Mild"));
    QCOMPARE(monoBack.meta.camera, std::string("ASI178MM"));
    QVERIFY(std::abs(monoBack.meta.exptimeSeconds - 0.015) < 1e-6);
    QVERIFY(monoBack.meta.hasGain);
    QVERIFY(std::abs(monoBack.meta.gain - 140.0) < 1e-6);
    QVERIFY(std::abs(monoBack.meta.shiftX - (-1.25)) < 1e-6);
    QVERIFY(std::abs(monoBack.meta.rotationDeg - 0.625) < 1e-6);
    QVERIFY(monoBack.meta.dateObs == mono.meta.dateObs);
    QVERIFY(monoBack.meta.dateAvg == mono.meta.dateAvg);
    QVERIFY(monoBack.meta.dateEnd == mono.meta.dateEnd);
    for (size_t i = 0; i < mono.pixels.size(); ++i)
        QVERIFY(std::abs(monoBack.pixels[i] - mono.pixels[i]) < 1e-6f);

    // 2. 3D plane-sequential RGB BITPIX=-32.
    FitsImage rgb;
    rgb.width = 40;
    rgb.height = 30;
    rgb.channels = 3;
    const size_t plane = static_cast<size_t>(rgb.width) * rgb.height;
    rgb.pixels.resize(plane * 3);
    std::fill(rgb.pixels.begin(), rgb.pixels.begin() + static_cast<ptrdiff_t>(plane), 0.25f);
    std::fill(rgb.pixels.begin() + static_cast<ptrdiff_t>(plane), rgb.pixels.begin() + static_cast<ptrdiff_t>(2 * plane), 0.50f);
    std::fill(rgb.pixels.begin() + static_cast<ptrdiff_t>(2 * plane), rgb.pixels.end(), 0.75f);

    const QString rgbPath = tmp.filePath("rgb.fits");
    QVERIFY2(writeFitsFloat(rgbPath, rgb, err), qPrintable(err));

    {
        int status = 0;
        fitsfile* fptr = nullptr;
        const QByteArray enc = QFile::encodeName(rgbPath);
        QCOMPARE(fits_open_diskfile(&fptr, enc.constData(), READONLY, &status), 0);
        int bitpix = 0, naxis = 0;
        long naxes[3]{};
        QCOMPARE(fits_get_img_param(fptr, 3, &bitpix, &naxis, naxes, &status), 0);
        QCOMPARE(bitpix, FLOAT_IMG);
        QCOMPARE(naxis, 3);
        QCOMPARE(naxes[2], 3L);
        fits_close_file(fptr, &status);
    }

    FitsImage rgbBack;
    QVERIFY2(readFitsFloat(rgbPath, rgbBack, err), qPrintable(err));
    QCOMPARE(rgbBack.channels, 3);
    QVERIFY(std::abs(rgbBack.pixels[0] - 0.25f) < 1e-6f);
    QVERIFY(std::abs(rgbBack.pixels[plane] - 0.50f) < 1e-6f);
    QVERIFY(std::abs(rgbBack.pixels[2 * plane] - 0.75f) < 1e-6f);

    // 3. External 16-bit unsigned integer FITS (Siril/SharpCap compatibility).
    const QString int16Path = tmp.filePath("ext16.fits");
    {
        int status = 0;
        fitsfile* fptr = nullptr;
        const QByteArray enc = QFile::encodeName(int16Path);
        QCOMPARE(fits_create_diskfile(&fptr, enc.constData(), &status), 0);
        long naxes[2]{16, 16};
        QCOMPARE(fits_create_img(fptr, USHORT_IMG, 2, naxes, &status), 0);
        std::vector<uint16_t> vals(256, 32768);
        vals[0] = 0;
        vals[255] = 65535;
        QCOMPARE(fits_write_img(fptr, TUSHORT, 1, 256, vals.data(), &status), 0);
        QCOMPARE(fits_close_file(fptr, &status), 0);
    }
    FitsImage intBack;
    QVERIFY2(readFitsFloat(int16Path, intBack, err), qPrintable(err));
    QCOMPARE(intBack.width, 16);
    QCOMPARE(intBack.height, 16);
    QVERIFY(std::abs(intBack.pixels[0] - 0.0f) < 1e-4f);
    QVERIFY(std::abs(intBack.pixels[10] - (32768.0f / 65535.0f)) < 1e-3f);
    QVERIFY(std::abs(intBack.pixels[255] - 1.0f) < 1e-4f);
}

void TimelapseTests::debayerBayerPatternsAndNormalizedSharpness()
{
    auto makeBayerFrame = [](BayerPattern pat, uint8_t r, uint8_t g, uint8_t b) {
        auto f = std::make_shared<Frame>();
        f->width = 32;
        f->height = 32;
        f->format = PixelFormat::Mono8;
        f->bayer = pat;
        f->significantBits = 8;
        f->testSource = true;
        f->data.resize(32 * 32, g);
        for (int y = 0; y < 32; ++y)
        {
            for (int x = 0; x < 32; ++x)
            {
                const bool evenY = (y % 2) == 0;
                const bool evenX = (x % 2) == 0;
                uint8_t val = g;
                if (pat == BayerPattern::RGGB)
                    val = (evenY && evenX) ? r : ((!evenY && !evenX) ? b : g);
                else if (pat == BayerPattern::BGGR)
                    val = (evenY && evenX) ? b : ((!evenY && !evenX) ? r : g);
                f->data[static_cast<size_t>(y) * 32 + x] = val;
            }
        }
        return f;
    };

    const auto red = stackBurst({captureRawBurstFrame(*makeBayerFrame(BayerPattern::RGGB, 220, 20, 45))}, {.frames = false});
    QVERIFY2(red.ok, qPrintable(red.error));
    const auto& rggb = red.stack;
    QCOMPARE(rggb.channels, 3);
    const size_t plane = 32 * 32;
    const size_t mid = 16 * 32 + 16;
    QVERIFY(rggb.pixels[mid] > 0.7f);              // R
    QVERIFY(rggb.pixels[plane + mid] < 0.2f);      // G
    QVERIFY(rggb.pixels[2 * plane + mid] < 0.3f);  // B

    const auto blue = stackBurst({captureRawBurstFrame(*makeBayerFrame(BayerPattern::BGGR, 40, 20, 220))}, {.frames = false});
    QVERIFY2(blue.ok, qPrintable(blue.error));
    const auto& bggr = blue.stack;
    QCOMPARE(bggr.channels, 3);
    QVERIFY(bggr.pixels[mid] < 0.3f);              // R
    QVERIFY(bggr.pixels[plane + mid] < 0.2f);      // G
    QVERIFY(bggr.pixels[2 * plane + mid] > 0.7f);  // B

    // Brightness-normalized sharpness should stay consistent under thin cloud dimming
    // while cleanly rejecting genuinely blurred seeing.
    const auto field = makeLunarCraterField(128, 128);
    const auto blurred = gaussianBlur3x3(field, 128, 128, 8);
    const auto sharpRef = captureRawBurstFrame(*makeMono16Frame(128, 128, field, 1, utcPoint(0), 1.0));
    const auto sharpDim = captureRawBurstFrame(*makeMono16Frame(128, 128, field, 2, utcPoint(0), 0.5));
    const auto blurRef = captureRawBurstFrame(*makeMono16Frame(128, 128, blurred, 3, utcPoint(0), 1.0));

    QVERIFY(sharpRef.sharpness > 0.0);
    const double dimRatio = sharpDim.sharpness / sharpRef.sharpness;
    const double blurRatio = blurRef.sharpness / sharpRef.sharpness;
    QVERIFY2(dimRatio > 0.85 && dimRatio < 1.15, qPrintable(QString("dimRatio=%1").arg(dimRatio)));
    QVERIFY2(blurRatio < 0.65, qPrintable(QString("blurRatio=%1").arg(blurRatio)));
}

void TimelapseTests::twoPassPhaseCorrelationAndSigmaClipping()
{
    const int w = 128, h = 128;
    const auto refField = makeLunarCraterField(w, h);
    std::vector<RawBurstFrame> kept;
    const std::vector<std::pair<double, double>> shifts{
        {0.0, 0.0}, {1.25, -0.75}, {-2.1, 1.4}, {0.8, 2.2}, {-1.6, -1.8},
        {2.4, 0.5}, {-0.9, 1.9}, {1.7, -2.1}, {-2.3, -0.4}, {0.4, -1.1}
    };

    const double refValAtCenter = refField[64 * w + 64];

    for (size_t i = 0; i < shifts.size(); ++i)
    {
        auto warped = warpFloatField(refField, w, h, shifts[i].first, shifts[i].second, 0.0);
        // Inject a strong transient outlier at aligned center coordinate in frame 4 ONLY.
        if (i == 4)
        {
            // Single-pixel cosmic-ray / hot-pixel transient at aligned center in frame 4 only.
            const int hx = static_cast<int>(std::lround(64.0 + shifts[i].first));
            const int hy = static_cast<int>(std::lround(64.0 + shifts[i].second));
            warped[static_cast<size_t>(hy) * w + hx] = 1.0f;
        }
        auto f = makeMono16Frame(w, h, warped, i, utcPoint(static_cast<int>(i)));
        kept.push_back(captureRawBurstFrame(*f));
    }

    const BurstStackResult stacked = stackBurst(kept);
    QVERIFY2(stacked.ok, qPrintable(stacked.error));
    QVERIFY(stacked.stack.valid());
    QVERIFY2(stacked.validOverlap.width() <= w - 3,
        qPrintable(QString("overlap=%1,%2 %3x%4")
            .arg(stacked.validOverlap.x()).arg(stacked.validOverlap.y())
            .arg(stacked.validOverlap.width()).arg(stacked.validOverlap.height())));
    QVERIFY2(stacked.validOverlap.height() <= h - 3,
        qPrintable(QString("overlap=%1,%2 %3x%4").arg(stacked.validOverlap.x()).arg(stacked.validOverlap.y())
            .arg(stacked.validOverlap.width()).arg(stacked.validOverlap.height())));

    // Align stacked output back onto refField to verify alignment accuracy AND that
    // the single-frame hot pixel spike at center was clipped out (not +0.10 or +0.05).
    FitsImage refFits;
    refFits.width = w; refFits.height = h; refFits.channels = 1;
    refFits.pixels = refField;
    const SessionAlignResult alignedBack = alignStackToReference(stacked.stack, refFits, TimelapsePreset::Moon);
    const float stackedCenter = alignedBack.aligned.pixels[64 * w + 64];
    QVERIFY2(std::abs(stackedCenter - refValAtCenter) < 0.03,
        qPrintable(QString("alignedCenter=%1 ref=%2 shift=(%3,%4) rawCenter=%5")
            .arg(stackedCenter).arg(refValAtCenter)
            .arg(alignedBack.shiftX).arg(alignedBack.shiftY)
            .arg(stacked.stack.pixels[64 * w + 64])));
}

// Feature-141: a bright moon in a burnt-out stack must not move the planet
// away from its place in the normal ones.
void TimelapseTests::aBrightMoonDoesNotPullThePlanet()
{
    const std::vector<DrawnMoon> moon{{62.0, 11.0, 0.9}};
    std::vector<DrawnMoon> brighter = moon;
    for (DrawnMoon& m : brighter) m.light *= 30;
    const FitsImage shortStack = drawnPlanet(240, 118.0, 121.0, 16.0, 3.5, 0.6, moon);
    const FitsImage burntOut = drawnPlanet(240, 121.4, 118.7, 16.0, 3.5, 0.6 * 30, brighter);
    const SessionAlignResult res = alignStackToReference(burntOut, shortStack, TimelapsePreset::Planet);
    const double error = std::hypot(res.shiftX + 3.4, res.shiftY - 2.3);
    QVERIFY2(error < 0.1, qPrintable(QString("the planet is %1 px off").arg(error)));
}

namespace {

VideoToneSettings strongMoonTone(bool removeGlow)
{
    VideoToneSettings tone = defaultTimelapseTone(TimelapsePreset::Planet);
    tone.regionMaskMode = RegionMaskMode::AutoBrightTarget;
    tone.maskMarginPx = 4;
    tone.maskFeatherPx = 12;
    tone.outerAsinhStretch = 200.0;
    tone.outerGain = 20.0;
    tone.removePlanetGlow = removeGlow;
    return tone;
}

QImage shownWith(const FitsImage& stack, const VideoToneSettings& tone)
{
    double black = 0, white = 1;
    std::array<double, 3> channelBlack{};
    const bool perChannel = resolveStretchLevels(stack, tone, {}, black, white, channelBlack);
    return toneMapFitsToImage(stack, black, white, tone.gamma, 1.0, {}, 0, nullptr, BrightnessLevellingMode::Off, true,
        perChannel ? &channelBlack : nullptr, &tone);
}

// How much brighter the picture becomes again on the way outwards from the
// planet, in shares of white: the false ring.
double falseRing(const QImage& shown, double cx, double cy, double from, double to)
{
    double darkest = 1.0, ring = 0.0;
    for (double r = from; r <= to; r += 1.0)
    {
        std::vector<int> levels;
        for (int k = 0; k < 90; ++k)
            levels.push_back(shown.pixelColor(static_cast<int>(std::lround(cx + r * std::cos(k * 0.0698))),
                static_cast<int>(std::lround(cy + r * std::sin(k * 0.0698)))).green());
        std::nth_element(levels.begin(), levels.begin() + 45, levels.end());
        const double level = levels[45] / 255.0;
        darkest = std::min(darkest, level);
        ring = std::max(ring, level - darkest);
    }
    return ring;
}

} // namespace

// Feature-141: the outer stretch of Dual-region lifts the moons, not the light
// that the planet itself spreads around it.
void TimelapseTests::theGlowOfAPlanetIsNotLifted()
{
    const FitsImage mono = drawnPlanet(240, 120.0, 118.0, 26.0, 6.0, 0.7, {{74.0, 12.0, 0.25}, {-20.0, -58.0, 0.25}});
    FitsImage colour = mono;
    colour.channels = 3;
    colour.pixels.clear();
    for (const float share : {1.0f, 0.8f, 0.5f})
        for (const float v : mono.pixels) colour.pixels.push_back(v * share);

    for (const FitsImage* stack : {&mono, static_cast<const FitsImage*>(&colour)})
    {
        const QImage before = shownWith(*stack, strongMoonTone(false)), now = shownWith(*stack, strongMoonTone(true));
        QVERIFY(!now.isNull());
        const double ringBefore = falseRing(before, 120, 118, 26, 60), ringNow = falseRing(now, 120, 118, 26, 60);
        QVERIFY2(ringBefore > 0.10, qPrintable(QString("the test shows no ring to remove: %1").arg(ringBefore)));
        QVERIFY2(ringNow < 0.02, qPrintable(QString("a ring of %1% of white is left").arg(100 * ringNow, 0, 'f', 1)));
        for (const QPoint moon : {QPoint(194, 130), QPoint(100, 60)})
            QVERIFY2(now.pixelColor(moon).red() > 90, qPrintable(QString("moon at %1, %2 shows only %3")
                .arg(moon.x()).arg(moon.y()).arg(now.pixelColor(moon).red())));
        // The planet looks as it does without a region, and the far sky stays dark.
        VideoToneSettings plain = strongMoonTone(true);
        plain.regionMaskMode = RegionMaskMode::Off;
        const QImage own = shownWith(*stack, plain);
        for (const QPoint p : {QPoint(120, 118), QPoint(135, 110), QPoint(120, 143)}) QCOMPARE(now.pixel(p), own.pixel(p));
        double sky = 0;
        for (int y = 200; y < 230; ++y)
            for (int x = 10; x < 40; ++x) sky += now.pixelColor(x, y).green() / 900.0;
        QVERIFY2(sky < 8, qPrintable(QString("sky at %1").arg(sky)));
    }
}

// Feature-141: a moon as bright as Ganymede beside Jupiter keeps its dark side.
void TimelapseTests::aBrightMoonKeepsItsDetail()
{
    std::vector<DrawnMoon> parts;
    for (int y = -7; y <= 7; ++y)
        for (int x = -7; x <= 7; ++x)
            if (std::hypot(x, y) <= 7.0) parts.push_back({75.0 + x, 10.0 + y, x < 0 ? 0.33 : 0.53});
    const FitsImage stack = drawnPlanet(240, 100.0, 118.0, 26.0, 4.0, 0.7, parts);
    const QImage now = shownWith(stack, strongMoonTone(true));
    const auto contrast = [](double dark, double bright) { return 1 - dark / bright; };
    const auto inStack = [&](int x) { return stack.pixels[static_cast<size_t>(128) * 240 + x] - 0.02; };
    const auto inPicture = [&](int x) { return now.pixelColor(x, 128).red() / 255.0; };
    const double real = contrast(inStack(171), inStack(179)), shown = contrast(inPicture(171), inPicture(179));
    QVERIFY2(real > 0.25 && shown > 0.85 * real, qPrintable(QString("contrast %1 in the stack, %2 in the picture").arg(real).arg(shown)));
    QVERIFY2(inPicture(179) > 0.8, qPrintable(QString("the moon shows only %1").arg(inPicture(179))));
    QVERIFY2(falseRing(now, 175, 128, 7, 40) < 0.03, "a ring around the moon");
}

void TimelapseTests::olderProfilesKeepTheirDualRegionPicture()
{
    QVERIFY(defaultTimelapseTone(TimelapsePreset::Planet).removePlanetGlow);
    QVERIFY(!defaultTimelapseTone(TimelapsePreset::Moon).removePlanetGlow);
    QTemporaryDir tmp;
    const QString path = tmp.filePath("profile.json");
    for (const bool region : {false, true})
        for (const bool glow : {false, true})
        {
            VideoToneSettings tone = strongMoonTone(glow), read;
            if (!region) tone.regionMaskMode = RegionMaskMode::Off;
            SharpeningSettings sharp;
            QString error;
            QVERIFY2(saveProfileJson(path, sharp, tone, error), qPrintable(error));
            QVERIFY2(loadProfileJson(path, sharp, read, error), qPrintable(error));
            QCOMPARE(read.removePlanetGlow, glow);

            // The same file as an earlier version wrote it.
            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadOnly));
            QByteArray text = file.readAll();
            file.close();
            const QByteArray line = QByteArray("\"removePlanetGlow\": ") + (glow ? "true" : "false");
            QVERIFY(text.contains(line));
            text.replace(line, "\"unknown\": 0");
            QVERIFY(file.open(QIODevice::WriteOnly) && file.write(text) == text.size());
            file.close();
            QVERIFY2(loadProfileJson(path, sharp, read, error), qPrintable(error));
            QCOMPARE(read.removePlanetGlow, !region);
        }
}

void TimelapseTests::planetCentroidAndMoonAnchorAlignment()
{
    // 1. Planet centroid alignment: rotating surface bands shifted by (+14.5, -9.25).
    {
        const int w = 160, h = 160;
        auto makePlanet = [&](double cx, double cy, double phaseDeg) {
            FitsImage img;
            img.width = w; img.height = h; img.channels = 1;
            img.pixels.resize(static_cast<size_t>(w) * h, 0.0f);
            const double rad = phaseDeg * 3.14159265358979323846 / 180.0;
            for (int y = 0; y < h; ++y)
            {
                for (int x = 0; x < w; ++x)
                {
                    const double dx = x - cx;
                    const double dy = y - cy;
                    const double r = std::hypot(dx, dy);
                    const double disc = 1.0 / (1.0 + std::exp((r - 22.0) / 1.8));
                    const double rx = dx * std::cos(rad) - dy * std::sin(rad);
                    const double spot = 0.25 * std::exp(-((rx - 8.0) * (rx - 8.0) + dy * dy) / 28.0);
                    const double bands = 0.72 + 0.14 * std::sin(dy * 0.32) - spot;
                    img.pixels[static_cast<size_t>(y) * w + x] = static_cast<float>(std::clamp(disc * bands, 0.0, 1.0));
                }
            }
            return img;
        };

        const FitsImage ref = makePlanet(80.0, 80.0, 0.0);
        const FitsImage mov = makePlanet(94.5, 70.75, 42.0);
        const SessionAlignResult res = alignStackToReference(mov, ref, TimelapsePreset::Planet);
        QVERIFY(res.aligned.valid());
        QVERIFY2(std::abs(res.shiftX - (-14.5)) < 0.6 && std::abs(res.shiftY - 9.25) < 0.6,
            qPrintable(QString("planet shift=(%1, %2)").arg(res.shiftX).arg(res.shiftY)));
    }

    // 2. Moon translation + rigid rotation alignment with steady sunlit lunarAnchor
    // while unanchored quadrant undergoes severe simulated terminator shadow drift.
    {
        const int w = 256, h = 256;
        const auto refField = makeLunarCraterField(w, h);
        FitsImage ref;
        ref.width = w; ref.height = h; ref.channels = 1;
        ref.pixels = refField;

        auto movField = warpFloatField(refField, w, h, 8.0, -6.0, 3.5);
        // Deepen simulated shadow across the bottom-left area outside the anchor.
        for (int y = 135; y < h; ++y)
            for (int x = 0; x < 120; ++x)
                movField[static_cast<size_t>(y) * w + x] *= 0.18f;

        FitsImage mov;
        mov.width = w; mov.height = h; mov.channels = 1;
        mov.pixels = std::move(movField);

        const QRect sunlitAnchor(128, 32, 96, 96);
        const SessionAlignResult res = alignStackToReference(mov, ref, TimelapsePreset::Moon, sunlitAnchor);
    QVERIFY(!res.usedFallback);
    QVERIFY2(std::abs(res.rotationDeg - (-3.5)) < 0.6,
        qPrintable(QString("recovered rotDeg=%1 shift=(%2,%3)")
            .arg(res.rotationDeg).arg(res.shiftX).arg(res.shiftY)));

    double sqErr = 0.0;
    int n = 0;
    for (int y = sunlitAnchor.top() + 8; y < sunlitAnchor.bottom() - 8; ++y)
    {
        for (int x = sunlitAnchor.left() + 8; x < sunlitAnchor.right() - 8; ++x)
        {
            const double d = res.aligned.pixels[static_cast<size_t>(y) * w + x]
                           - ref.pixels[static_cast<size_t>(y) * w + x];
            sqErr += d * d;
            ++n;
        }
    }
    const double rms = std::sqrt(sqErr / std::max(1, n));
    QVERIFY2(rms < 0.025, qPrintable(QString("anchored moon rms=%1 rot=%2 shift=(%3,%4)")
        .arg(rms).arg(res.rotationDeg).arg(res.shiftX).arg(res.shiftY)));
    }
}

void TimelapseTests::linearSharpeningPreservesLinearity()
{
    FitsImage img;
    img.width = 96;
    img.height = 96;
    img.channels = 1;
    img.pixels.resize(96 * 96, 0.35f);
    // Crisp high-contrast crater circle in right half while left half stays flat 0.35.
    for (int y = 24; y < 72; ++y)
        for (int x = 56; x < 84; ++x)
            if ((x - 70) * (x - 70) + (y - 48) * (y - 48) < 100)
                img.pixels[static_cast<size_t>(y) * 96 + x] = 0.75f;

    const FitsImage sharp = applyLinearSharpening(img, sharpeningForPreset(SharpeningPreset::Medium));
    QCOMPARE(sharp.meta.sharpeningProfile, std::string("Medium"));
    // Uniform linear patch stays strictly at 0.35 (no gamma/stretch applied!).
    for (int y = 20; y < 76; ++y)
        for (int x = 10; x < 35; ++x)
            QVERIFY(std::abs(sharp.pixels[static_cast<size_t>(y) * 96 + x] - 0.35f) < 1e-4f);

    // Edge gradient around crater boundary increases.
    double gradOrig = 0, gradSharp = 0;
    for (int y = 36; y <= 60; ++y)
    {
        for (int x = 56; x <= 84; ++x)
        {
            gradOrig += std::abs(img.pixels[static_cast<size_t>(y) * 96 + x + 1] - img.pixels[static_cast<size_t>(y) * 96 + x]);
            gradSharp += std::abs(sharp.pixels[static_cast<size_t>(y) * 96 + x + 1] - sharp.pixels[static_cast<size_t>(y) * 96 + x]);
        }
    }
    QVERIFY(gradSharp > gradOrig * 1.25);
}

void TimelapseTests::fixedCameraPreservesSceneMovementAndBrightness()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    auto settings = defaultTimelapseSettings(TimelapsePreset::FixedCamera);
    QCOMPARE(settings.maxFramesPerPeriod, 1);
    QCOMPARE(defaultTimelapseTone(settings.preset).brightnessMode, BrightnessLevellingMode::Off);
    settings.maxFramesPerPeriod = 2;
    settings.cropToLock = true; // A saved lock and anchor must have no effect on the stack.
    settings.lunarAnchor = QRect(15, 15, 30, 30);
    settings.saveRawSer = true;
    QVERIFY(settings.valid());

    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.path();
    cfg.settings = settings;
    cfg.lockRegion = LockRegion{15, 15, 30, 30};
    cfg.stream.playback = "synthetic_fixed_camera.ser";
    cfg.memory = MemoryBudget(32ULL * 1024 * 1024);
    TimelapseSession session(&ctx, cfg);
    QVERIFY2(session.valid(), qPrintable(session.initError()));

    constexpr int width = 128;
    constexpr int height = 96;
    const auto scene = makeLunarCraterField(width, height);
    const auto shifted = warpFloatField(scene, width, height, 8, 3, 0);
    const auto rotated = warpFloatField(scene, width, height, 17, -4, 10);
    const auto first = makeMono16Frame(width, height, scene, 0, utcPoint(0));
    const auto second = makeMono16Frame(width, height, shifted, 1, utcPoint(0, 100));
    const auto third = makeMono16Frame(width, height, rotated, 3, utcPoint(5), 0.4);
    session.onFrame(first);
    session.onFrame(second);
    session.onFrame(makeMono16Frame(width, height, scene, 2, utcPoint(2)));
    QTRY_COMPARE_WITH_TIMEOUT(session.status().stacksCompleted, 1, 5000);
    session.onFrame(third);
    session.stop("test done");
    session.waitFinished();

    const QDir output(session.sessionDir());
    const QDir stacks(output.filePath("stacks"));
    const auto files = stacks.entryList({"*.fits"}, QDir::Files, QDir::Name);
    QCOMPARE(files.size(), 2);
    QString error;
    const auto sample = [](const FramePtr& frame, size_t i) {
        return (frame->data[2 * i] | (frame->data[2 * i + 1] << 8)) / 65535.0f;
    };
    for (int i = 0; i < files.size(); ++i)
    {
        FitsImage stack;
        QVERIFY2(readFitsFloat(stacks.filePath(files[i]), stack, error), qPrintable(error));
        QCOMPARE(stack.meta.targetPreset, std::string("fixed_camera"));
        QCOMPARE(stack.meta.sharpeningProfile, std::string("none"));
        QCOMPARE(stack.meta.framesKept, i == 0 ? uint64_t{2} : uint64_t{1});
        QCOMPARE(stack.meta.shiftX, 0.0);
        QCOMPARE(stack.meta.shiftY, 0.0);
        QCOMPARE(stack.meta.rotationDeg, 0.0);
        QCOMPARE(stack.width, width);
        QCOMPARE(stack.height, height);
        for (size_t pixel = 0; pixel < stack.pixels.size(); ++pixel)
        {
            const float expected = i == 0 ? (sample(first, pixel) + sample(second, pixel)) * 0.5f : sample(third, pixel);
            QVERIFY(std::abs(stack.pixels[pixel] - expected) < 1e-6f);
        }
    }
    const QString log = readTextFile(output.filePath("timelapse.txt"));
    QVERIFY(log.contains("preset: fixed_camera\n"));
    QVERIFY(log.contains("lunar_anchor: off (fixed camera)\n"));
    QVERIFY(log.contains("common_overlap: x=0 y=0 width=128 height=96\n"));
    QVERIFY(log.contains("stacks_completed: 2\n"));
    QVERIFY(!QDir(output.filePath("sharpened")).exists());
    QVERIFY(!QFileInfo::exists(output.filePath("timelapse.ser")));

    VideoToneSettings tone = defaultTimelapseTone(settings.preset);
    tone.writeMp4 = false;
    tone.writeSer = true;
    tone.stretchSer = true;
    QString processed;
    const auto rendered = resharpenTimelapseSession(output.path(), {}, sharpeningForPreset(SharpeningPreset::Off),
        tone, false, processed);
    QVERIFY2(rendered.ok, qPrintable(rendered.error));

    std::string serError;
    SerReader exported;
    QVERIFY2(exported.open(std::filesystem::path(rendered.serPath.toStdWString()), 12.0, serError),
        serError.c_str());
    QCOMPARE(exported.frameCount(), 2);
    QCOMPARE(exported.frameTime(1), third->timestamp);
    Frame darker;
    darker.data.resize(exported.frameBytes());
    QVERIFY2(exported.readFrame(1, darker, serError), serError.c_str());
    const size_t centre = static_cast<size_t>(height / 2) * width + width / 2;
    uint16_t code = 0;
    std::memcpy(&code, darker.data.data() + centre * sizeof(code), sizeof(code));
    QVERIFY(std::abs(code / 65535.0 - sample(third, centre)) < 2.0 / 65535.0);

    const QDir raw(output.filePath("raw"));
    const auto bursts = raw.entryList({"*.ser"}, QDir::Files, QDir::Name);
    QCOMPARE(bursts.size(), 2);
    SerReader original;
    QVERIFY2(original.open(std::filesystem::path(raw.filePath(bursts.first()).toStdWString()), 12.0, serError),
        serError.c_str());
    QCOMPARE(original.frameCount(), 2);
    QCOMPARE(original.frameTime(1), second->timestamp);
    Frame keptRaw;
    keptRaw.data.resize(original.frameBytes());
    QVERIFY2(original.readFrame(1, keptRaw, serError), serError.c_str());
    QVERIFY(keptRaw.data == second->data);
}

void TimelapseTests::croppedVideoKeepsFullFrameToneAndEvidence()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(QDir().mkpath(tmp.filePath("sharpened")));
    const QDir fits(tmp.filePath("sharpened"));
    constexpr int width = 320;
    constexpr int height = 240;
    const QRect crop(60, 40, 200, 120);
    const QRect full(0, 0, width, height);

    auto makeStack = [&](float transmission, int second) {
        FitsImage image;
        image.width = width;
        image.height = height;
        image.channels = 1;
        image.meta.targetPreset = "planet";
        image.meta.qualityScore = transmission;
        image.meta.dateObs = utcPoint(second);
        image.meta.dateEnd = image.meta.dateObs;
        image.pixels = makeLunarCraterField(width, height);
        for (auto& sample : image.pixels) sample *= transmission;
        return image;
    };
    const FitsImage reference = makeStack(1.0f, 0);
    const FitsImage dim = makeStack(0.65f, 1);
    QString error;
    QVERIFY2(writeFitsFloat(fits.filePath("01.fits"), reference, error), qPrintable(error));
    QVERIFY2(writeFitsFloat(fits.filePath("02.fits"), dim, error), qPrintable(error));
    const QByteArray originalFits = readBytes(fits.filePath("01.fits"));
    QVERIFY(!originalFits.isEmpty());

    VideoToneSettings tone;
    tone.writeGif = true;
    tone.writeSer = true;
    tone.regionMaskMode = RegionMaskMode::ManualEllipse;
    tone.manualRegion = QRect(128, 85, 67, 55);
    tone.brightnessMode = BrightnessLevellingMode::PlanetTarget;
    const auto unframed = exportTimelapseFromFits(fits.path(), tmp.filePath("original"), tone);
    QVERIFY2(unframed.ok, qPrintable(unframed.error));
    const QByteArray originalSer = readBytes(unframed.serPath);
    QVERIFY(!originalSer.isEmpty());

    tone.exportCrop = TimelapseExportCrop{crop, QSize(600, 360)};
    tone.exportNearest = true;
    const auto framing = croppedVideoFraming(tone, full, false);
    QCOMPARE(framing.crop, crop);
    QCOMPARE(framing.size, QSize(600, 360));
    // At 3× nearest, every output pixel must come from the corresponding
    // already-tone-mapped full-frame pixel, even with levelling and the mask on.
    double black = 0, white = 1;
    std::array<double, 3> channelBlack{};
    (void)resolveStretchLevels(reference, tone, full, black, white, channelBlack);
    const QImage base = toneMapFitsToImage(dim, black, white, tone.gamma, 1.0, full, 0,
        &reference, tone.brightnessMode, false, nullptr, &tone);
    const QImage enlarged = toneMapFitsToImage(dim, black, white, tone.gamma, 1.0, full, 0,
        &reference, tone.brightnessMode, false, nullptr, &tone, &framing);
    QCOMPARE(enlarged, base.copy(crop).scaled(framing.size, Qt::IgnoreAspectRatio, Qt::FastTransformation));

    const QRect oddSelection(60, 40, 199, 119);
    auto oddTone = tone;
    oddTone.exportCrop = TimelapseExportCrop{oddSelection, oddSelection.size()};
    const auto oddFraming = croppedVideoFraming(oddTone, full, true);
    QCOMPARE(oddFraming.size, QSize(198, 118));
    const QImage trimmed = toneMapFitsToImage(dim, black, white, tone.gamma, 1.0, full, 0,
        &reference, tone.brightnessMode, false, nullptr, &oddTone, &oddFraming);
    QCOMPARE(trimmed, base.copy(QRect(oddSelection.topLeft(), oddFraming.size)));

    QString rebuiltDir;
    const auto zoomed = resharpenTimelapseSession(tmp.path(), {}, SharpeningSettings{}, tone, true, rebuiltDir);
    QVERIFY2(zoomed.ok, qPrintable(zoomed.error));
    QCOMPARE(zoomed.stacksUsed, 2);
    QImageReader gif(zoomed.gifPath);
    QCOMPARE(gif.size(), QSize(600, 360));
    QVERIFY(!gif.read().isNull());
    QVERIFY(!gif.read().isNull());
    QCOMPARE(readBytes(zoomed.serPath), originalSer);
    QCOMPARE(readBytes(fits.filePath("01.fits")), originalFits);
    QVERIFY(!QDir(QDir(rebuiltDir).filePath("sharpened")).exists());

    SharpeningSettings savedSharp;
    VideoToneSettings savedTone;
    QVERIFY2(loadProfileJson(QDir(rebuiltDir).filePath("sharpening_profile.json"), savedSharp, savedTone, error),
        qPrintable(error));
    QCOMPARE(savedTone, tone);

    // Saved run profiles from earlier versions can still resolve an export crop.
    auto legacyProfile = QJsonDocument::fromJson(readBytes(QDir(rebuiltDir).filePath("sharpening_profile.json"))).object();
    auto legacyVideo = legacyProfile["video"].toObject();
    auto legacyCrop = legacyVideo["exportCrop"].toObject();
    legacyCrop.remove("displayWidth");
    legacyCrop.remove("displayHeight");
    legacyVideo["exportCrop"] = legacyCrop;
    legacyVideo["exportWidth"] = 640;
    legacyVideo.remove("mp4Quality");
    legacyProfile["video"] = legacyVideo;
    QFile legacyFile(tmp.filePath("legacy.json"));
    QVERIFY(legacyFile.open(QIODevice::WriteOnly));
    QVERIFY(legacyFile.write(QJsonDocument(legacyProfile).toJson()) > 0);
    legacyFile.close();
    VideoToneSettings legacyTone;
    QVERIFY2(loadProfileJson(legacyFile.fileName(), savedSharp, legacyTone, error), qPrintable(error));
    QCOMPARE(croppedVideoFraming(legacyTone, full, false).size, QSize(640, 384));
    QCOMPARE(legacyTone.mp4Quality, Mp4Quality::Medium);

    auto smaller = tone;
    smaller.exportCrop->displaySize = QSize(99, 61);
    QCOMPARE(croppedVideoFraming(smaller, full, false).size, QSize(99, 61));
    QCOMPARE(croppedVideoFraming(smaller, full, true).size, QSize(98, 60));

    tone.cropGifOnly = false;
    tone.exportCrop->displaySize = QSize(643, 427);
    tone.mp4Quality = Mp4Quality::High;
    const QRect overlap(70, 50, 180, 96);
    const auto clipped = croppedVideoFraming(tone, overlap, true);
    QCOMPARE(clipped.crop, overlap);
    QCOMPARE(clipped.size, QSize(578, 342));
    const auto dual = exportTimelapseFromFits(fits.path(), tmp.filePath("cropped-both"), tone, overlap);
    QVERIFY2(dual.ok, qPrintable(dual.error));
    QCOMPARE(QImageReader(dual.gifPath).size(), QSize(579, 342));
    QProcess inspect;
    inspect.start(findFfmpegExecutable(), {"-hide_banner", "-i", dual.mp4Path, "-f", "null", "-"});
    QVERIFY(inspect.waitForFinished(15000));
    QVERIFY(inspect.readAllStandardError().contains("578x342"));

    tone.exportCrop = TimelapseExportCrop{QRect(0, 0, 10, 10), QSize(10, 10)};
    const auto outside = exportTimelapseFromFits(fits.path(), tmp.filePath("outside"), tone, overlap);
    QVERIFY(!outside.ok);
    QVERIFY(outside.error.contains("export crop"));

    QVERIFY(saveProfileJson(tmp.filePath("sharpening_profile.json"), savedSharp, savedTone, error, overlap));
    QVERIFY(QDir().mkpath(tmp.filePath("stacks")));
    QVERIFY(QFile::copy(fits.filePath("01.fits"), tmp.filePath("stacks/01.fits")));
    const QDir session(tmp.path());
    const auto beforeRejection = session.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (bool rebuildOnly : {true, false})
    {
        QString output;
        const auto rejected = resharpenTimelapseSession(session.path(), {}, savedSharp, tone, rebuildOnly, output);
        QVERIFY(!rejected.ok);
        QVERIFY(rejected.error.contains("2 × 2 pixels"));
        QVERIFY(output.isEmpty());
        QCOMPARE(session.entryList(QDir::Dirs | QDir::NoDotAndDotDot), beforeRejection);
    }

    tone.exportCrop = TimelapseExportCrop{QRect(80, 60, 10, 40), QSize(4096, 16384)};
    const auto tooLarge = croppedVideoExports(tone, full);
    QVERIFY(tooLarge.error().contains("4096"));
    QVERIFY(tooLarge.error(/*overlapPending=*/true).isEmpty());
    QString output;
    const auto rejected = resharpenTimelapseSession(session.path(), {}, savedSharp, tone, false, output);
    QVERIFY(!rejected.ok);
    QVERIFY(rejected.error.contains("4096"));
    QVERIFY(output.isEmpty());
    QCOMPARE(session.entryList(QDir::Dirs | QDir::NoDotAndDotDot), beforeRejection);

    const QRect oddFrame = timelapseProcessingArea(QSize(321, 241));
    QCOMPARE(oddFrame, full);
    tone.exportCrop = TimelapseExportCrop{QRect(318, 10, 3, 10), QSize(3, 10)};
    const auto oddEdge = croppedVideoExports(tone, oddFrame);
    QVERIFY(oddEdge.error().isEmpty());
    QCOMPARE(oddEdge.gif->crop, QRect(318, 10, 2, 10));
    QCOMPARE(oddEdge.gif->size, QSize(2, 10));

    // A realigned area may start one pixel to the right, retaining the odd
    // rightmost column that an even full-frame export would trim.
    tone.exportCrop = TimelapseExportCrop{QRect(319, 10, 2, 10), QSize(2, 10)};
    QVERIFY(!croppedVideoExports(tone, oddFrame).error().isEmpty());
    const QRect pending = timelapseProcessingArea(QSize(321, 241), {}, true);
    QVERIFY(croppedVideoExports(tone, pending).error(/*overlapPending=*/true).isEmpty());
    const QRect aligned = timelapseProcessingArea(QSize(321, 241), QRect(1, 0, 320, 240));
    QVERIFY(croppedVideoExports(tone, aligned).error().isEmpty());
}

void TimelapseTests::perPeriodCapAndParallelOverlapWithoutSkips()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Planet);
    s.intervalSeconds = 1.0;
    s.captureWindowSeconds = 0.6;
    s.keepPercent = 100.0;
    s.maxFramesPerPeriod = 250; // Must fail valid() until clamped to <= 200.
    QVERIFY(!s.valid());
    s.maxFramesPerPeriod = TimelapseSettings::kMaxFramesCap; // 200
    QVERIFY(s.valid());

    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.filePath("timelapses");
    cfg.settings = s;
    cfg.stream.playback = "synthetic_cap.ser";
    cfg.stream.camera = "TestCam";
    cfg.memory = MemoryBudget(128ULL * 1024 * 1024);

    TimelapseSession session(&ctx, cfg);
    // Worker takes 300ms on job 0 while period 1 enters the depth-1 pending slot in parallel.
    // Once job 0 finishes and job 1 pops into worker, period 2 enters cleanly with zero skips.
    session.setStackDelay(std::chrono::milliseconds{300});

    const auto field = makeLunarCraterField(48, 48);
    // Period 0: 240 frames (cap must bound kept frames to 200!).
    for (int i = 0; i < 240; ++i)
    {
        const int ms = (i * 580) / 240;
        session.onFrame(makeMono8Frame(48, 48, field, static_cast<uint64_t>(i), utcPoint(0, ms)));
    }
    session.onFrame(makeMono8Frame(48, 48, field, 240, utcPoint(0, 620)));
    QThread::msleep(80); // Let worker pop job 0 and sleep in processBurst.

    // Period 1: enters pendingJob_ while job 0 runs in parallel.
    for (int i = 0; i < 20; ++i)
        session.onFrame(makeMono8Frame(48, 48, field, static_cast<uint64_t>(300 + i), utcPoint(1, i * 25)));
    session.onFrame(makeMono8Frame(48, 48, field, 320, utcPoint(1, 620)));

    // Wait deterministically until job 0 completes and worker pops job 1.
    session.setStackDelay(std::chrono::milliseconds{0});
    QTRY_VERIFY_WITH_TIMEOUT(session.status().stacksCompleted >= 1, 5000);
    QThread::msleep(20);

    // Period 2:
    for (int i = 0; i < 20; ++i)
        session.onFrame(makeMono8Frame(48, 48, field, static_cast<uint64_t>(400 + i), utcPoint(2, i * 25)));
    session.onFrame(makeMono8Frame(48, 48, field, 420, utcPoint(2, 620)));

    session.stop("test done");
    session.waitFinished();

    const TimelapseStatus st = session.status();
    QCOMPARE(st.periodsSkipped, 0);
    QCOMPARE(st.stacksCompleted, 3);
    QCOMPARE(cfg.memory.usage().used, size_t{0});

    FitsImage firstStack;
    QString err;
    const QDir stacksDir(QDir(st.sessionDir).filePath("stacks"));
    const QStringList fitsFiles = stacksDir.entryList({"*.fits"}, QDir::Files, QDir::Name);
    QCOMPARE(fitsFiles.size(), 3);
    QVERIFY2(readFitsFloat(stacksDir.filePath(fitsFiles.first()), firstStack, err), qPrintable(err));
    QCOMPARE(firstStack.meta.framesCaptured, 240ULL);
    QCOMPARE(firstStack.meta.framesKept, 200ULL);
}

void TimelapseTests::overloadPreCaptureSkipGateAndMemoryBound()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Moon);
    s.intervalSeconds = 1.0;
    s.captureWindowSeconds = 0.5;
    s.keepPercent = 50.0;
    s.maxFramesPerPeriod = 100;

    const size_t budgetLimit = 40ULL * 1024 * 1024;
    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.filePath("timelapses");
    cfg.settings = s;
    cfg.stream.playback = "overload.ser";
    cfg.stream.camera = "TestCam";
    cfg.memory = MemoryBudget(budgetLimit);

    TimelapseSession session(&ctx, cfg);
    session.setStackDelay(std::chrono::milliseconds{400});

    const auto field = makeLunarCraterField(64, 64);

    // Period 0 -> worker pops it and sleeps 400ms.
    for (int i = 0; i < 8; ++i)
        session.onFrame(makeMono8Frame(64, 64, field, static_cast<uint64_t>(i), utcPoint(0, i * 50)));
    session.onFrame(makeMono8Frame(64, 64, field, 8, utcPoint(0, 520)));
    QThread::msleep(40);

    // Period 1 -> enters pendingJob_ (depth-1 queue full while worker still busy on job 0).
    for (int i = 0; i < 8; ++i)
        session.onFrame(makeMono8Frame(64, 64, field, static_cast<uint64_t>(20 + i), utcPoint(1, i * 50)));
    session.onFrame(makeMono8Frame(64, 64, field, 28, utcPoint(1, 520)));

    // Period 2 starts immediately -> pre-capture skip gate must skip period 2 cleanly!
    session.onFrame(makeMono8Frame(64, 64, field, 40, utcPoint(2, 10)));
    QVERIFY(cfg.memory.usage().used <= budgetLimit);

    session.stop("overload test complete");
    session.waitFinished();

    const TimelapseStatus st = session.status();
    QVERIFY(st.periodsSkipped >= 1);
    QVERIFY(st.overloadWarning);
    QCOMPARE(st.stacksCompleted, 2);
    QCOMPARE(cfg.memory.usage().used, size_t{0});

    const QString logText = readTextFile(QDir(st.sessionDir).filePath("timelapse.txt"));
    QVERIFY(logText.contains("skip period=2"));
}

void TimelapseTests::diskReserveStopsAndKeepsStacksForProcessing()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    std::atomic<int> spaceQueries{0};
    TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Planet);
    s.intervalSeconds = 1.0;
    s.captureWindowSeconds = 0.5;
    s.keepPercent = 100.0;
    s.maxFramesPerPeriod = 100;

    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.filePath("timelapses");
    cfg.settings = s;
    cfg.stream.playback = "disk.ser";
    cfg.stream.camera = "TestCam";
    cfg.diskReserveBytes = 2ULL * 1024 * 1024 * 1024;
    cfg.freeSpace = [&](const QString&) -> std::optional<uint64_t> {
        const int c = ++spaceQueries;
        return c == 1 ? 10ULL * 1024 * 1024 * 1024 : 200ULL * 1024 * 1024;
    };

    TimelapseSession session(&ctx, cfg);
    const auto field = makeLunarCraterField(64, 64);

    // Period 0 (space check #1 = 10 GiB -> written).
    for (int i = 0; i < 6; ++i)
        session.onFrame(makeMono8Frame(64, 64, field, static_cast<uint64_t>(i), utcPoint(0, i * 60)));
    session.onFrame(makeMono8Frame(64, 64, field, 6, utcPoint(0, 550)));
    QThread::msleep(60);

    // Period 1 (space check #2 = 200 MiB < 2 GiB reserve -> stops capture.).
    for (int i = 0; i < 6; ++i)
        session.onFrame(makeMono8Frame(64, 64, field, static_cast<uint64_t>(20 + i), utcPoint(1, i * 60)));
    session.onFrame(makeMono8Frame(64, 64, field, 26, utcPoint(1, 550)));

    session.waitFinished();
    const TimelapseStatus st = session.status();
    QVERIFY(st.diskLowWarning);
    QCOMPARE(st.stacksCompleted, 1);
    QVERIFY(st.stopReason.contains("disk reserve"));

    const QDir run(st.sessionDir);
    QVERIFY(!QFileInfo::exists(run.filePath("timelapse.mp4")));
    QVERIFY(!QDir(run.filePath("sharpened")).exists());
    QCOMPARE(QDir(run.filePath("stacks")).entryList({"*.fits"}, QDir::Files).size(), 1);
    QVERIFY(readTextFile(run.filePath("timelapse.txt")).contains("disk reserve"));
}

void TimelapseTests::aTransitCanUseUpOneBurstGraceWithoutMovingTheCadence()
{
    QTemporaryDir tmp;
    QObject context;
    TimelapseSession::Config config;
    config.timelapsesRoot = tmp.path();
    config.stream.playback = "controlled test";
    config.settings.watchTransits = true;
    config.settings.intervalSeconds = 10;
    config.settings.captureWindowSeconds = 1;
    TimelapseSession session(&context, std::move(config));
    QVERIFY(session.valid());
    uint64_t index = 0;
    const auto field = makeLunarCraterField(48, 48);
    const auto offer = [&](int seconds, int milliseconds = 0, bool busy = false) {
        return session.onFrame(makeMono8Frame(48, 48, field, index++, utcPoint(seconds, milliseconds)), busy);
    };
    QCOMPARE(offer(0), TimelapseWork::Capturing);
    offer(0, 100);
    offer(1);
    QTRY_COMPARE(session.status().stacksCompleted, 1);
    QCOMPARE(offer(10, 0, true), TimelapseWork::Idle);
    QCOMPARE(offer(14, 900, true), TimelapseWork::Idle);
    QCOMPARE(session.status().periodsSkipped, 0);
    QCOMPARE(offer(15, 0, true), TimelapseWork::Idle);
    QCOMPARE(session.status().periodsSkipped, 1);
    QCOMPARE(offer(16), TimelapseWork::Idle);
    QCOMPARE(offer(20), TimelapseWork::Capturing);
    offer(20, 100);
    offer(21);
    session.stop();
    session.waitFinished();
    QCOMPARE(session.status().stacksCompleted, 2);
    const auto log = readTextFile(QDir(session.status().sessionDir).filePath("timelapse.txt"));
    QVERIFY(log.contains("reason=\"transit clip occupied burst grace\""));
}

void TimelapseTests::sessionStartTimeLapseAndResharpenRebuild()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const QString timelapsesRoot = tmp.filePath("timelapses");
    QObject ctx;
    QString failedMsg;
    bool endedFired = false;
    Session::Notifications notices;
    notices.failed = [&](const QString& r) { failedMsg = r; };
    notices.ended = [&] { endedFired = true; };
    Session session(&ctx, tmp.filePath("output"), std::move(notices));

    auto source = std::make_unique<SyntheticFrameSource>();
    session.setSource(std::move(source));

    QString err;
    QVERIFY2(session.start(err, Session::Mode::Preview), qPrintable(err));

    TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Moon);
    s.intervalSeconds = 0.45;
    s.captureWindowSeconds = 0.25;
    s.keepPercent = 100.0;
    s.maxFramesPerPeriod = 150;
    s.stopKind = StopConditionKind::StackCount;
    s.targetStacks = 2;
    s.saveRawSer = false;

    QVERIFY2(session.startTimeLapse(s, err), qPrintable(err));
    QCOMPARE(session.mode(), Session::Mode::TimeLapse);

    QString observedSessionDir;
    QTRY_VERIFY_WITH_TIMEOUT([&] {
        const auto cur = session.timeLapseStatus();
        if (!cur.sessionDir.isEmpty()) observedSessionDir = cur.sessionDir;
        return !cur.active && session.mode() != Session::Mode::TimeLapse;
    }(), 20000);
    QVERIFY(!endedFired);

    const QString tlRoot = tmp.filePath("output/timelapses");
    const QStringList tlEntries = QDir(tlRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    QVERIFY2(tlEntries.size() == 1, qPrintable(QString("tl=[%1] fail='%2'").arg(tlEntries.join(","), failedMsg)));
    const QString sessionDir = !observedSessionDir.isEmpty() ? observedSessionDir : QDir(tlRoot).filePath(tlEntries.first());

    const QDir sDir(sessionDir);
    QVERIFY(QFileInfo::exists(sDir.filePath("timelapse.txt")));
    const QString tlLog = readTextFile(sDir.filePath("timelapse.txt"));
    QVERIFY2(tlLog.contains("stacks_completed: 2"), qPrintable(tlLog));
    QVERIFY2(tlLog.contains("periods_skipped: 0"), qPrintable(tlLog));
    QVERIFY2(tlLog.contains("lunar_anchor: none (alignment fitted over the whole frame)\n"), qPrintable(tlLog));
    QVERIFY(QFileInfo::exists(sDir.filePath("sharpening_profile.json")));
    QCOMPARE(QDir(sDir.filePath("stacks")).entryList({"*.fits"}, QDir::Files).size(), 2);
    QVERIFY(!QDir(sDir.filePath("sharpened")).exists());
    QVERIFY(!QFileInfo::exists(sDir.filePath("timelapse.mp4")));
    QVERIFY(!QFileInfo::exists(sDir.filePath("timelapse.gif")));
    const QDir originals(sDir.filePath("stacks"));
    const QString originalFitsPath = originals.filePath(originals.entryList({"*.fits"}, QDir::Files).first());
    const QByteArray originalFits = readBytes(originalFitsPath);

    // Non-destructive processing into sharpened_<profile>_<UTC>/.
    SharpeningSettings sharpCustom = sharpeningForPreset(SharpeningPreset::Medium);
    sharpCustom.profileName = "Lunar Crisp";
    sharpCustom.amount = 1.6;
    VideoToneSettings toneCustom;
    toneCustom.fps = 6;
    toneCustom.gamma = 1.2;
    toneCustom.writeMp4 = true;
    toneCustom.writeGif = false;

    QString outDir1;
    const TimelapseExportResult r1 = resharpenTimelapseSession(
        sessionDir, {}, sharpCustom, toneCustom, /*rebuildVideoOnly=*/false, outDir1);
    QVERIFY2(r1.ok, qPrintable(r1.error));
    QVERIFY(outDir1.contains("sharpened_Lunar_Crisp_"));
    QVERIFY(QFileInfo::exists(QDir(outDir1).filePath("timelapse.mp4")));
    QVERIFY(!QFileInfo::exists(QDir(outDir1).filePath("timelapse.gif")));
    QCOMPARE(QDir(QDir(outDir1).filePath("sharpened")).entryList({"*.fits"}, QDir::Files).size(), 2);
    QCOMPARE(readBytes(originalFitsPath), originalFits);
    QVERIFY(!QFileInfo::exists(sDir.filePath("timelapse.mp4")));
    QVERIFY(checkFileHasMp4Signature(r1.mp4Path));
    QVERIFY(decodeWithFfmpeg(r1.mp4Path));

    FitsImage reSharpFits;
    const QStringList reFitsFiles = QDir(QDir(outDir1).filePath("sharpened")).entryList({"*.fits"}, QDir::Files, QDir::Name);
    QVERIFY2(readFitsFloat(QDir(outDir1).filePath("sharpened/" + reFitsFiles.first()), reSharpFits, err), qPrintable(err));
    QCOMPARE(reSharpFits.meta.sharpeningProfile, std::string("Lunar Crisp"));

    // Fast Rebuild video only from already-sharpened folder: must not rewrite FITS
    // AND must write to a new non-destructive video_<UTC>/ folder without touching outDir1/timelapse.mp4.
    const QString reFitsPath = QDir(outDir1).filePath("sharpened/" + reFitsFiles.first());
    const QDateTime reFitsMtime = QFileInfo(reFitsPath).lastModified();
    const QDateTime reMp4Mtime = QFileInfo(QDir(outDir1).filePath("timelapse.mp4")).lastModified();
    QThread::msleep(20);
    VideoToneSettings toneGif = toneCustom;
    toneGif.gamma = 1.4;
    toneGif.writeMp4 = true;
    toneGif.writeGif = true;
    QString outDir2;
    const TimelapseExportResult r2 = resharpenTimelapseSession(
        sessionDir, QDir(outDir1).filePath("sharpened"), sharpCustom, toneGif, /*rebuildVideoOnly=*/true, outDir2);
    QVERIFY2(r2.ok, qPrintable(r2.error));
    QVERIFY(QDir::cleanPath(outDir2) != QDir::cleanPath(outDir1));
    QVERIFY(outDir2.contains("video_"));
    QCOMPARE(QFileInfo(reFitsPath).lastModified(), reFitsMtime);
    QCOMPARE(QFileInfo(QDir(outDir1).filePath("timelapse.mp4")).lastModified(), reMp4Mtime);
    QVERIFY(checkFileHasGifSignature(QDir(outDir2).filePath("timelapse.gif")));
    QVERIFY(decodeWithFfmpeg(QDir(outDir2).filePath("timelapse.mp4")));

    // Verify persisted commonOverlap in sharpening_profile.json actually crops re-sharpened video.
    {
        SharpeningSettings loadedS;
        VideoToneSettings loadedV;
        std::optional<QRect> loadedOverlap;
        QString pErr;
        QVERIFY2(loadProfileJson(sDir.filePath("sharpening_profile.json"), loadedS, loadedV, pErr, &loadedOverlap),
            qPrintable(pErr));
        QVERIFY(loadedOverlap.has_value() && loadedOverlap->isValid());

        // Persist a distinct smaller overlap rect and confirm rebuild honours it
        // in a folder from before Feature-96, which names no area per stack.
        QVERIFY(QFile::remove(QDir(outDir1).filePath("processing.json")));
        const QRect testOverlap(20, 20, 120, 80);
        QVERIFY2(saveProfileJson(QDir(outDir1).filePath("sharpening_profile.json"), loadedS, loadedV, pErr, testOverlap),
            qPrintable(pErr));
        VideoToneSettings cropTone = toneCustom;
        cropTone.cropToOverlap = true;
        cropTone.writeMp4 = true;
        cropTone.writeGif = false;
        QString outDirCrop;
        const TimelapseExportResult rCrop = resharpenTimelapseSession(
            outDir1, {}, sharpCustom, cropTone, /*rebuildVideoOnly=*/true, outDirCrop);
        QVERIFY2(rCrop.ok, qPrintable(rCrop.error));
        // Probe video dimensions via ffmpeg stderr/stream check.
        QProcess probe;
        probe.setProgram(findFfmpegExecutable());
        probe.setArguments({"-hide_banner", "-i", QDir(outDirCrop).filePath("timelapse.mp4")});
        probe.start();
        QVERIFY(probe.waitForFinished(10000));
        const QString probeOut = QString::fromUtf8(probe.readAllStandardError());
        QVERIFY2(probeOut.contains("120x80"), qPrintable(probeOut));
    }

    session.stop();
    session.waitTimeLapseFinished();
}

void TimelapseTests::unicodeFitsPathsAndHeaderOnlyMetadata()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const QString unicodeDir = tmp.filePath(QString::fromUtf8("Πέτρος_Σελήνη"));
    QVERIFY(QDir().mkpath(unicodeDir));

    FitsImage img;
    img.width = 32;
    img.height = 24;
    img.channels = 3;
    img.pixels.resize(32 * 24 * 3, 0.42f);
    img.meta.exptimeSeconds = 0.0125;
    img.meta.qualityScore = 0.77;
    img.meta.camera = "ASI178MC";
    img.meta.sharpeningProfile = "Mild";

    const QString path = QDir(unicodeDir).filePath(QString::fromUtf8("στοίβα_0001.fits"));
    QString err;
    QVERIFY2(writeFitsFloat(path, img, err), qPrintable(err));
    QVERIFY(QFileInfo::exists(path));

    FitsMetadata meta;
    int w = 0, h = 0, ch = 0;
    QVERIFY2(readFitsMetadata(path, meta, w, h, ch, err), qPrintable(err));
    QCOMPARE(w, 32);
    QCOMPARE(h, 24);
    QCOMPARE(ch, 3);
    QVERIFY(std::abs(meta.exptimeSeconds - 0.0125) < 1e-6);
    QVERIFY(std::abs(meta.qualityScore - 0.77) < 1e-6);
    QCOMPARE(meta.camera, std::string("ASI178MC"));

    FitsImage back;
    QVERIFY2(readFitsFloat(path, back, err), qPrintable(err));
    QCOMPARE(back.width, 32);
    QCOMPARE(back.height, 24);
    QCOMPARE(back.channels, 3);
    QVERIFY(std::abs(back.pixels.front() - 0.42f) < 1e-6f);
}

void TimelapseTests::stopMidWindowPreservesBurstAndConcurrentStop()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto field = makeLunarCraterField(48, 48);

    // Part A: Manual stop mid-window must stack and keep the burst already collected.
    {
        TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Moon);
        s.intervalSeconds = 10.0;
        s.captureWindowSeconds = 5.0;
        s.keepPercent = 100.0;
        s.maxFramesPerPeriod = 50;

        QObject ctx;
        TimelapseSession::Config cfg;
        cfg.timelapsesRoot = tmp.filePath("midstop");
        cfg.settings = s;
        cfg.stream.playback = "mid.ser";
        cfg.memory = MemoryBudget(64ULL * 1024 * 1024);

        TimelapseSession session(&ctx, cfg);
        QVERIFY(session.valid());
        for (int i = 0; i < 8; ++i)
            session.onFrame(makeMono8Frame(48, 48, field, static_cast<uint64_t>(i), utcPoint(0, i * 100)));

        // Still inside [0, 5s) capture window when observer presses Stop.
        session.stop("stopped by the observer");
        session.waitFinished();

        const TimelapseStatus st = session.status();
        QCOMPARE(st.stacksCompleted, 1);
        QCOMPARE(cfg.memory.usage().used, size_t{0});
        QCOMPARE(QDir(QDir(st.sessionDir).filePath("stacks")).entryList({"*.fits"}, QDir::Files).size(), 1);
    }

    // Part B: Concurrent source-thread onFrame + GUI-thread status()/stop() race test.
    for (int iter = 0; iter < 5; ++iter)
    {
        TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Moon);
        s.intervalSeconds = 0.2;
        s.captureWindowSeconds = 0.15;
        s.keepPercent = 50.0;
        s.maxFramesPerPeriod = 30;

        QObject ctx;
        TimelapseSession::Config cfg;
        cfg.timelapsesRoot = tmp.filePath(QString("race_%1").arg(iter));
        cfg.settings = s;
        cfg.stream.playback = "race.ser";
        cfg.memory = MemoryBudget(64ULL * 1024 * 1024);

        TimelapseSession session(&ctx, cfg);
        std::atomic<bool> doneFeeding{false};
        std::jthread feeder([&] {
            for (int i = 0; i < 200 && !doneFeeding.load(); ++i)
            {
                session.onFrame(makeMono8Frame(48, 48, field, static_cast<uint64_t>(i), utcPoint(0, i * 5)));
            }
        });
        for (int p = 0; p < 10; ++p)
        {
            const TimelapseStatus snap = session.status();
            Q_UNUSED(snap);
            QThread::msleep(2);
        }
        session.stop("concurrent stop");
        doneFeeding.store(true);
        feeder.join();
        session.waitFinished();
        QCOMPARE(cfg.memory.usage().used, size_t{0});
    }
}

void TimelapseTests::exposureUnitsAndFailedFitsWriteHandling()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto field = makeLunarCraterField(48, 48);

    // Part A: Live-camera microsecond exposure ("10000 us" -> 0.010 s) and non-numeric gain omitted.
    {
        TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Moon);
        s.intervalSeconds = 2.0;
        s.captureWindowSeconds = 1.0;
        s.keepPercent = 100.0;

        QObject ctx;
        TimelapseSession::Config cfg;
        cfg.timelapsesRoot = tmp.filePath("exptime");
        cfg.settings = s;
        cfg.stream.playback = "exp.ser";
        cfg.stream.exposure = "10000 us";
        cfg.stream.gain = "none (painted test image)";

        TimelapseSession session(&ctx, cfg);
        for (int i = 0; i < 5; ++i)
            session.onFrame(makeMono8Frame(48, 48, field, static_cast<uint64_t>(i), utcPoint(0, i * 50)));
        session.stop("done");
        session.waitFinished();

        const QDir stacksDir(QDir(session.status().sessionDir).filePath("stacks"));
        const QStringList files = stacksDir.entryList({"*.fits"}, QDir::Files);
        QCOMPARE(files.size(), 1);
        FitsMetadata meta;
        int w = 0, h = 0, ch = 0;
        QString err;
        QVERIFY2(readFitsMetadata(stacksDir.filePath(files.first()), meta, w, h, ch, err), qPrintable(err));
        QVERIFY2(std::abs(meta.exptimeSeconds - 0.010) < 1e-6,
            qPrintable(QString("exptime=%1").arg(meta.exptimeSeconds)));
        QVERIFY(!meta.hasGain);
    }

    // Part B: Failed FITS write must NOT increment stacksCompleted and must stop with error.
    {
        // Unwritable root (regular file blocking directory creation) marks session invalid.
        const QString blocker = tmp.filePath("blocker_file");
        {
            QFile f(blocker);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("block");
        }
        TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Moon);
        s.intervalSeconds = 2.0;
        s.captureWindowSeconds = 1.0;

        QObject ctx;
        TimelapseSession::Config badCfg;
        badCfg.timelapsesRoot = blocker;
        badCfg.settings = s;
        TimelapseSession badSession(&ctx, badCfg);
        QVERIFY(!badSession.valid());

        // Mid-session FITS write failure: replace stacks/ with a regular file after start.
        TimelapseSession::Config cfg;
        cfg.timelapsesRoot = tmp.filePath("failwrite");
        cfg.settings = s;
        cfg.stream.playback = "fail.ser";
        TimelapseSession session(&ctx, cfg);
        QVERIFY(session.valid());
        const QString sDir = session.status().sessionDir;
        QVERIFY(QDir(sDir).rmdir("stacks"));
        {
            QFile f(QDir(sDir).filePath("stacks"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("not a dir");
        }

        for (int i = 0; i < 5; ++i)
            session.onFrame(makeMono8Frame(48, 48, field, static_cast<uint64_t>(i), utcPoint(0, i * 50)));
        session.onFrame(makeMono8Frame(48, 48, field, 5, utcPoint(1, 50)));
        session.waitFinished();

        const TimelapseStatus st = session.status();
        QCOMPARE(st.stacksCompleted, 0);
        QVERIFY2(st.stopReason.contains("FITS write failed"), qPrintable(st.stopReason));
        const QString logText = readTextFile(QDir(sDir).filePath("timelapse.txt"));
        QVERIFY2(logText.contains("stacks_completed: 0"), qPrintable(logText));
    }
}

void TimelapseTests::rawSerRetainsOnlyKeptFramesAndWorkerDebayers()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const int w = 48, h = 48;
    const auto sharpField = makeLunarCraterField(w, h);
    const auto blurField = gaussianBlur3x3(sharpField, w, h, 8);

    auto makeRggbFrame = [&](const std::vector<float>& lum, uint64_t idx, std::chrono::system_clock::time_point utc) {
        auto f = std::make_shared<Frame>();
        f->width = w;
        f->height = h;
        f->format = PixelFormat::Mono8;
        f->bayer = BayerPattern::RGGB;
        f->significantBits = 8;
        f->frameIndex = idx;
        f->timestamp = utc;
        f->testSource = true;
        f->data.resize(static_cast<size_t>(w) * h);
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                const float v = lum[static_cast<size_t>(y) * w + x];
                const bool evenY = (y % 2) == 0;
                const bool evenX = (x % 2) == 0;
                const float c = (evenY && evenX) ? v * 0.9f : ((!evenY && !evenX) ? v * 0.6f : v);
                f->data[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(std::lround(std::clamp(c, 0.0f, 1.0f) * 255.0f));
            }
        }
        return f;
    };

    TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Moon);
    s.intervalSeconds = 2.0;
    s.captureWindowSeconds = 1.0;
    s.keepPercent = 100.0;
    s.maxFramesPerPeriod = 5;
    s.saveRawSer = true;

    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.filePath("rawser");
    cfg.settings = s;
    cfg.stream.playback = "bayer.ser";
    cfg.memory = MemoryBudget(64ULL * 1024 * 1024);

    TimelapseSession session(&ctx, cfg);
    // Feed 10 blurry frames first (filling the cap=5 heap), then 10 sharper frames
    // that evict them — saveRawSer must retain ONLY the 5 kept frames, not all 15+.
    for (int i = 0; i < 10; ++i)
        session.onFrame(makeRggbFrame(blurField, static_cast<uint64_t>(i), utcPoint(0, i * 20)));
    for (int i = 10; i < 20; ++i)
        session.onFrame(makeRggbFrame(sharpField, static_cast<uint64_t>(i), utcPoint(0, i * 20)));
    session.stop("done");
    session.waitFinished();

    const TimelapseStatus st = session.status();
    QCOMPARE(st.stacksCompleted, 1);
    QCOMPARE(cfg.memory.usage().used, size_t{0});

    // Verify FITS stack was debayered to 3-channel RGB on the worker thread.
    const QDir stacksDir(QDir(st.sessionDir).filePath("stacks"));
    const QStringList fitsFiles = stacksDir.entryList({"*.fits"}, QDir::Files);
    QCOMPARE(fitsFiles.size(), 1);
    FitsImage stackImg;
    QString err;
    QVERIFY2(readFitsFloat(stacksDir.filePath(fitsFiles.first()), stackImg, err), qPrintable(err));
    QCOMPARE(stackImg.channels, 3);

    // Verify raw SER contains strictly the 5 kept frames in chronological order.
    const QDir rawDir(QDir(st.sessionDir).filePath("raw"));
    const QStringList serFiles = rawDir.entryList({"*.ser"}, QDir::Files);
    QCOMPARE(serFiles.size(), 1);
    std::string serErr;
    auto reader = openRecordingReader(std::filesystem::path(rawDir.filePath(serFiles.first()).toStdWString()), 10.0, serErr);
    QVERIFY2(reader != nullptr, serErr.c_str());
    QCOMPARE(reader->frameCount(), 5);
    for (int i = 0; i < reader->frameCount(); ++i)
        QCOMPARE(reader->frameTime(i), utcPoint(0, (10 + i) * 20));
}

void TimelapseTests::rotatedMoonInscribedOverlapHasNoBlackCorners()
{
    const int w = 256, h = 256;
    const auto refField = makeLunarCraterField(w, h);
    FitsImage ref;
    ref.width = w; ref.height = h; ref.channels = 1;
    ref.pixels = refField;

    // Substantial 8-degree Alt-Az rotation + translation: outer boundingRect would
    // include large black corner triangles, while inscribed validOverlap must not.
    FitsImage mov;
    mov.width = w; mov.height = h; mov.channels = 1;
    mov.pixels = warpFloatField(refField, w, h, 8.0, -6.0, 8.0);

    const SessionAlignResult res = alignStackToReference(mov, ref, TimelapsePreset::Moon);
    QVERIFY(!res.usedFallback);
    QVERIFY(res.validOverlap.isValid());
    QVERIFY(res.validOverlap.width() < w - 20);
    QVERIFY(res.validOverlap.height() < h - 20);

    // Every single pixel inside validOverlap—including all four corners—must be non-black.
    const QRect r = res.validOverlap;
    for (int y = r.top(); y <= r.bottom(); ++y)
    {
        for (int x = r.left(); x <= r.right(); ++x)
        {
            const float px = res.aligned.pixels[static_cast<size_t>(y) * w + x];
            QVERIFY2(px > 0.01f, qPrintable(QString("black pixel %1 at (%2,%3) inside overlap (%4,%5 %6x%7)")
                .arg(px).arg(x).arg(y).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())));
        }
    }
}

void TimelapseTests::guidingRecoveryCloudBaselineAndMissedWindows()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const int w = 64, h = 64;
    const auto sharpField = makeLunarCraterField(w, h);
    const auto blurryField = gaussianBlur3x3(sharpField, w, h, 14);

    TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Moon);
    s.intervalSeconds = 1.0;
    s.captureWindowSeconds = 0.4;
    s.keepPercent = 100.0;
    s.maxFramesPerPeriod = 20;

    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.filePath("polish");
    cfg.settings = s;
    cfg.stream.playback = "polish.ser";

    TimelapseSession session(&ctx, cfg);

    // #13: Guiding lock lost sets warning, and recovering clears warningText immediately.
    GuiderStatus gsLost;
    gsLost.lock.state = LockState::Lost;
    session.setGuidingStatus(gsLost, true);
    QVERIFY(session.status().guidingLostWarning);
    QVERIFY(session.status().warningText.contains("Guiding lock lost"));

    GuiderStatus gsOk;
    gsOk.lock.state = LockState::Locked;
    session.setGuidingStatus(gsOk, true);
    QVERIFY(!session.status().guidingLostWarning);
    QVERIFY2(session.status().warningText.isEmpty(), qPrintable(session.status().warningText));

    const auto replayFrame = [&](const std::vector<float>& field, uint64_t index, int seconds, int milliseconds) {
        auto frame = std::make_shared<Frame>(*makeMono8Frame(w, h, field, index,
            std::chrono::system_clock::time_point{} + std::chrono::seconds{seconds} + std::chrono::milliseconds{milliseconds}));
        frame->timestampKnown = false;
        frame->replayed = true;
        session.onFrame(frame);
    };

    // Period 0: blurry/cloudy opening stack.
    for (int i = 0; i < 4; ++i)
        replayFrame(blurryField, static_cast<uint64_t>(i), 0, i * 60);
    replayFrame(blurryField, 4, 0, 450);
    QTRY_VERIFY_WITH_TIMEOUT(session.status().stacksCompleted >= 1, 5000);

    // Jump straight past Period 1 ([1.0, 1.4)) to t = 2.05s (Period 2) -> must log Period 1 missed!
    for (int i = 0; i < 4; ++i)
        replayFrame(sharpField, static_cast<uint64_t>(20 + i), 2, 50 + i * 60);
    replayFrame(sharpField, 24, 2, 450);
    QTRY_VERIFY_WITH_TIMEOUT(session.status().stacksCompleted >= 2, 5000);

    // Period 3: another sharp stack -> running median baseline recovers to sharp level.
    for (int i = 0; i < 4; ++i)
        replayFrame(sharpField, static_cast<uint64_t>(30 + i), 3, 50 + i * 60);
    replayFrame(sharpField, 34, 3, 450);
    QTRY_VERIFY_WITH_TIMEOUT(session.status().stacksCompleted >= 3, 5000);

    // Period 4: cloudy stack -> must trigger cloudWarning against the recovered baseline!
    for (int i = 0; i < 4; ++i)
        replayFrame(blurryField, static_cast<uint64_t>(40 + i), 4, 50 + i * 60);
    replayFrame(blurryField, 44, 4, 450);
    QTRY_VERIFY_WITH_TIMEOUT(session.status().stacksCompleted >= 4, 5000);

    const TimelapseStatus mid = session.status();
    QVERIFY2(mid.cloudWarning, "Cloud warning should fire after running baseline recovers from blurry stack 1");
    QVERIFY(mid.periodsSkipped >= 1);

    session.stop("done");
    session.waitFinished();

    const QString logText = readTextFile(QDir(mid.sessionDir).filePath("timelapse.txt"));
    QVERIFY2(logText.contains("skip period=1 utc=unknown relative_s=2.050000 reason=\"window missed\""), qPrintable(logText));
}

void TimelapseTests::fitsBitpixStrictValidationAndConsistentScaling()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QString err;

    auto writeRaw16Fits = [&](const QString& path, uint16_t fillVal) {
        int status = 0;
        fitsfile* fptr = nullptr;
        const QByteArray enc = QFile::encodeName(path);
        QCOMPARE(fits_create_diskfile(&fptr, enc.constData(), &status), 0);
        long naxes[2]{16, 16};
        QCOMPARE(fits_create_img(fptr, USHORT_IMG, 2, naxes, &status), 0);
        std::vector<uint16_t> vals(256, fillVal);
        QCOMPARE(fits_write_img(fptr, TUSHORT, 1, 256, vals.data(), &status), 0);
        QCOMPARE(fits_close_file(fptr, &status), 0);
    };

    // 16-bit FITS below and above 4095 ADU must use the exact same /65535 scale (no 16x jump!).
    const QString low16 = tmp.filePath("low16.fits");
    const QString high16 = tmp.filePath("high16.fits");
    writeRaw16Fits(low16, 3000);
    writeRaw16Fits(high16, 5000);

    FitsImage lowImg, highImg;
    QVERIFY2(readFitsFloat(low16, lowImg, err), qPrintable(err));
    QVERIFY2(readFitsFloat(high16, highImg, err), qPrintable(err));
    QVERIFY2(std::abs(lowImg.pixels[0] - (3000.0f / 65535.0f)) < 1e-4f,
        qPrintable(QString("low=%1").arg(lowImg.pixels[0])));
    QVERIFY2(std::abs(highImg.pixels[0] - (5000.0f / 65535.0f)) < 1e-4f,
        qPrintable(QString("high=%1").arg(highImg.pixels[0])));
    QVERIFY(highImg.pixels[0] > lowImg.pixels[0]);

    FitsImage physical;
    std::optional<std::chrono::system_clock::time_point> capturedAt;
    QVERIFY2(readFitsStill(high16, physical, capturedAt, err), qPrintable(err));
    QCOMPARE(physical.pixels[0], 5000.0f);
    QVERIFY(!capturedAt);

    // Unsupported BITPIX (-64 double and 32 int) must be strictly rejected.
    for (int badBitpix : {DOUBLE_IMG, LONG_IMG})
    {
        const QString badPath = tmp.filePath(QString("bad_%1.fits").arg(badBitpix));
        int status = 0;
        fitsfile* fptr = nullptr;
        const QByteArray enc = QFile::encodeName(badPath);
        QCOMPARE(fits_create_diskfile(&fptr, enc.constData(), &status), 0);
        long naxes[2]{8, 8};
        QCOMPARE(fits_create_img(fptr, badBitpix, 2, naxes, &status), 0);
        std::vector<double> vals(64, 0.5);
        QCOMPARE(fits_write_img(fptr, TDOUBLE, 1, 64, vals.data(), &status), 0);
        QCOMPARE(fits_close_file(fptr, &status), 0);

        FitsImage badOut;
        QString badErr;
        QVERIFY(!readFitsFloat(badPath, badOut, badErr));
        QVERIFY2(badErr.contains("unsupported FITS BITPIX"), qPrintable(badErr));

        FitsMetadata meta;
        int w = 0, h = 0, ch = 0;
        QVERIFY(!readFitsMetadata(badPath, meta, w, h, ch, badErr));
        QVERIFY2(badErr.contains("unsupported FITS BITPIX"), qPrintable(badErr));
    }

    // 32-bit float with out-of-range (<0, >1) or NaN pixels clamps safely into [0, 1].
    const QString oorPath = tmp.filePath("oor_float.fits");
    {
        int status = 0;
        fitsfile* fptr = nullptr;
        const QByteArray enc = QFile::encodeName(oorPath);
        QCOMPARE(fits_create_diskfile(&fptr, enc.constData(), &status), 0);
        long naxes[2]{8, 8};
        QCOMPARE(fits_create_img(fptr, FLOAT_IMG, 2, naxes, &status), 0);
        QCOMPARE(fits_update_key(fptr, TSTRING, "TIMESYS", const_cast<char*>("TAI"), nullptr, &status), 0);
        QCOMPARE(fits_update_key(fptr, TSTRING, "DATE-OBS",
            const_cast<char*>("2026-01-02T03:04:05"), nullptr, &status), 0);
        std::vector<float> vals(64, 0.5f);
        vals[0] = -0.25f;
        vals[1] = 1.75f;
        vals[2] = std::numeric_limits<float>::quiet_NaN();
        QCOMPARE(fits_write_img(fptr, TFLOAT, 1, 64, vals.data(), &status), 0);
        QCOMPARE(fits_close_file(fptr, &status), 0);
    }
    FitsImage oorImg;
    QVERIFY2(readFitsFloat(oorPath, oorImg, err), qPrintable(err));
    QCOMPARE(oorImg.pixels[0], 0.0f);
    QCOMPARE(oorImg.pixels[1], 1.0f);
    QCOMPARE(oorImg.pixels[2], 0.0f);
    QVERIFY(std::abs(oorImg.pixels[10] - 0.5f) < 1e-5f);
    QVERIFY2(readFitsStill(oorPath, physical, capturedAt, err), qPrintable(err));
    QCOMPARE(physical.pixels[0], -0.25f);
    QCOMPARE(physical.pixels[1], 1.75f);
    QVERIFY(std::isnan(physical.pixels[2]));
    QVERIFY(!capturedAt);
}

void TimelapseTests::bayerGrbgGbrgAnd12BitHighAlignedStacking()
{
    auto makeBayer = [](BayerPattern pat, uint8_t r, uint8_t g, uint8_t b) {
        auto f = std::make_shared<Frame>();
        f->width = 40;
        f->height = 40;
        f->format = PixelFormat::Mono8;
        f->bayer = pat;
        f->significantBits = 8;
        f->testSource = true;
        f->data.resize(40 * 40, g);
        for (int y = 0; y < 40; ++y)
        {
            for (int x = 0; x < 40; ++x)
            {
                const bool evenY = (y % 2) == 0;
                const bool evenX = (x % 2) == 0;
                uint8_t val = g;
                if (pat == BayerPattern::GRBG)
                    val = (evenY && !evenX) ? r : ((!evenY && evenX) ? b : g);
                else if (pat == BayerPattern::GBRG)
                    val = (evenY && !evenX) ? b : ((!evenY && evenX) ? r : g);
                f->data[static_cast<size_t>(y) * 40 + x] = val;
            }
        }
        return f;
    };

    const size_t plane = 40 * 40;
    const size_t mid = 20 * 40 + 20;

    // An odd crop must preserve the sensor's colour phase through padding.
    {
        const auto raw = captureRawBurstFrame(*makeBayer(BayerPattern::GRBG, 230, 30, 50), QRect(5, 7, 17, 15));
        const auto result = stackBurst({raw}, {.frames = false});
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(result.stack.width, 17);
        QCOMPARE(result.stack.height, 15);
        QCOMPARE(result.stack.channels, 3);
        for (size_t i = 0; i < 17 * 15; ++i)
        {
            QVERIFY(result.stack.pixels[i] > 0.75f);
            QVERIFY(result.stack.pixels[17 * 15 + i] < 0.2f);
            QVERIFY(result.stack.pixels[2 * 17 * 15 + i] < 0.25f);
        }
    }

    // Verify GRBG through captureRawBurstFrame -> stackBurst (worker debayer path).
    {
        std::vector<RawBurstFrame> burst;
        for (int i = 0; i < 4; ++i)
            burst.push_back(captureRawBurstFrame(*makeBayer(BayerPattern::GRBG, 230, 30, 50)));
        const BurstStackResult st = stackBurst(burst);
        QVERIFY2(st.ok, qPrintable(st.error));
        QCOMPARE(st.stack.channels, 3);
        QVERIFY2(st.stack.pixels[mid] > 0.75f, qPrintable(QString("GRBG R=%1").arg(st.stack.pixels[mid])));
        QVERIFY2(st.stack.pixels[plane + mid] < 0.25f, qPrintable(QString("GRBG G=%1").arg(st.stack.pixels[plane + mid])));
        QVERIFY2(st.stack.pixels[2 * plane + mid] < 0.30f, qPrintable(QString("GRBG B=%1").arg(st.stack.pixels[2 * plane + mid])));
    }

    // Verify GBRG through captureRawBurstFrame -> stackBurst (worker debayer path).
    {
        std::vector<RawBurstFrame> burst;
        for (int i = 0; i < 4; ++i)
            burst.push_back(captureRawBurstFrame(*makeBayer(BayerPattern::GBRG, 40, 30, 230)));
        const BurstStackResult st = stackBurst(burst);
        QVERIFY2(st.ok, qPrintable(st.error));
        QCOMPARE(st.stack.channels, 3);
        QVERIFY2(st.stack.pixels[mid] < 0.30f, qPrintable(QString("GBRG R=%1").arg(st.stack.pixels[mid])));
        QVERIFY2(st.stack.pixels[plane + mid] < 0.25f, qPrintable(QString("GBRG G=%1").arg(st.stack.pixels[plane + mid])));
        QVERIFY2(st.stack.pixels[2 * plane + mid] > 0.75f, qPrintable(QString("GBRG B=%1").arg(st.stack.pixels[2 * plane + mid])));
    }

    // Verify 12-bit high-aligned Mono16 (values shifted left by 4 bits) through captureRawBurstFrame -> stackBurst.
    {
        std::vector<RawBurstFrame> burst;
        for (int i = 0; i < 4; ++i)
        {
            auto f = std::make_shared<Frame>();
            f->width = 32;
            f->height = 32;
            f->format = PixelFormat::Mono16;
            f->significantBits = 12;
            f->alignment = BitAlignment::High;
            f->testSource = true;
            f->data.resize(frameBytes(32, 32, PixelFormat::Mono16));
            auto* dst = reinterpret_cast<uint16_t*>(f->data.data());
            // 2048 out of 4095 (~0.5001), placed in the upper 12 bits (2048 << 4 = 32768).
            const uint16_t highWord = static_cast<uint16_t>(2048u << 4);
            std::fill(dst, dst + 32 * 32, highWord);
            burst.push_back(captureRawBurstFrame(*f));
        }
        const BurstStackResult st = stackBurst(burst);
        QVERIFY2(st.ok, qPrintable(st.error));
        QCOMPARE(st.stack.channels, 1);
        QCOMPARE(st.stack.meta.rawMaxAdu, 4095.0);
        const float expected = 2048.0f / 4095.0f;
        QVERIFY2(std::abs(st.stack.pixels[16 * 32 + 16] - expected) < 1e-3f,
            qPrintable(QString("got=%1 expected=%2").arg(st.stack.pixels[16 * 32 + 16]).arg(expected)));
    }
}

void TimelapseTests::multiStackMoonRotationAndPlanetDriftEndToEnd()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    // 1. Multi-stack Moon session: progressive Alt-Az rotation (0, 3.5, 7 deg) + drift
    //    + evolving shadow outside sunlit lunarAnchor + cropToLock.
    {
        const int w = 256, h = 256;
        const auto baseField = makeLunarCraterField(w, h);

        TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Moon);
        s.intervalSeconds = 1.0;
        s.captureWindowSeconds = 0.4;
        s.keepPercent = 100.0;
        s.maxFramesPerPeriod = 20;
        s.cropToLock = true;
        s.lunarAnchor = QRect(128, 48, 80, 80);

        QObject ctx;
        TimelapseSession::Config cfg;
        cfg.timelapsesRoot = tmp.filePath("moon_rot");
        cfg.settings = s;
        cfg.stream.playback = "moon_rot.ser";
        cfg.lockRegion = LockRegion{64, 64, 128, 128}; // -> effectiveCropRoi = (0,0,256,256)

        TimelapseSession session(&ctx, cfg);
        const std::vector<std::tuple<double, double, double, float>> periods{
            {0.0, 0.0, 0.0, 1.0f},
            {4.0, -3.0, 3.5, 0.55f},
            {8.0, -6.0, 7.0, 0.25f},
        };
        uint64_t idx = 0;
        for (int p = 0; p < static_cast<int>(periods.size()); ++p)
        {
            auto [dx, dy, rot, shadow] = periods[static_cast<size_t>(p)];
            auto field = warpFloatField(baseField, w, h, dx, dy, rot);
            for (int y = 150; y < h; ++y)
                for (int x = 0; x < 110; ++x)
                    field[static_cast<size_t>(y) * w + x] *= shadow;
            for (int f = 0; f < 4; ++f)
                session.onFrame(makeMono8Frame(w, h, field, idx++, utcPoint(p, f * 70)));
            session.onFrame(makeMono8Frame(w, h, field, idx++, utcPoint(p, 450)));
            QTRY_VERIFY_WITH_TIMEOUT(session.status().stacksCompleted >= p + 1, 10000);
        }
        session.stop("moon multi-stack done");
        session.waitFinished();

        const TimelapseStatus st = session.status();
        QCOMPARE(st.stacksCompleted, 3);
        QVERIFY(!QFileInfo::exists(QDir(st.sessionDir).filePath("timelapse.mp4")));
        QString processed;
        const auto video = resharpenTimelapseSession(st.sessionDir, {}, sharpeningForPreset(SharpeningPreset::Off),
            defaultTimelapseTone(TimelapsePreset::Moon), false, processed);
        QVERIFY2(video.ok, qPrintable(video.error));
        const QString mp4 = video.mp4Path;
        QVERIFY(decodeWithFfmpeg(mp4));
        // The record says where the alignment was fitted.
        const QString moonLog = readTextFile(QDir(st.sessionDir).filePath("timelapse.txt"));
        QVERIFY2(moonLog.contains("lunar_anchor: x=128 y=48 width=80 height=80 in frame pixels\n"), qPrintable(moonLog));

        SharpeningSettings loadedS;
        VideoToneSettings loadedV;
        std::optional<QRect> overlap;
        QString pErr;
        QVERIFY2(loadProfileJson(QDir(st.sessionDir).filePath("sharpening_profile.json"),
            loadedS, loadedV, pErr, &overlap), qPrintable(pErr));
        QVERIFY(overlap.has_value() && overlap->isValid());
        // Overlap must have cropped inward to exclude rotated borders.
        QVERIFY(overlap->width() < w - 16 && overlap->height() < h - 16);

        // Verify exported MP4 dimensions match the even-rounded persisted commonOverlap.
        const int expW = std::max(2, overlap->width() & ~1);
        const int expH = std::max(2, overlap->height() & ~1);
        QProcess probe;
        probe.setProgram(findFfmpegExecutable());
        probe.setArguments({"-hide_banner", "-i", mp4});
        probe.start();
        QVERIFY(probe.waitForFinished(10000));
        const QString probeOut = QString::fromUtf8(probe.readAllStandardError());
        QVERIFY2(probeOut.contains(QString("%1x%2").arg(expW).arg(expH)), qPrintable(probeOut));
    }

    // 2. Multi-stack Planet session: drifting disc with rotating surface spot.
    {
        const int w = 160, h = 160;
        auto makePlanetField = [&](double cx, double cy, double phaseDeg) {
            std::vector<float> pix(static_cast<size_t>(w) * h, 0.0f);
            const double rad = phaseDeg * 3.14159265358979323846 / 180.0;
            for (int y = 0; y < h; ++y)
            {
                for (int x = 0; x < w; ++x)
                {
                    const double dx = x - cx;
                    const double dy = y - cy;
                    const double r = std::hypot(dx, dy);
                    const double disc = 1.0 / (1.0 + std::exp((r - 22.0) / 1.8));
                    const double rx = dx * std::cos(rad) - dy * std::sin(rad);
                    const double spot = 0.25 * std::exp(-((rx - 8.0) * (rx - 8.0) + dy * dy) / 28.0);
                    const double bands = 0.72 + 0.14 * std::sin(dy * 0.32) - spot;
                    pix[static_cast<size_t>(y) * w + x] = static_cast<float>(std::clamp(disc * bands, 0.0, 1.0));
                }
            }
            return pix;
        };

        TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Planet);
        s.intervalSeconds = 1.0;
        s.captureWindowSeconds = 0.4;
        s.keepPercent = 100.0;
        s.maxFramesPerPeriod = 20;

        QObject ctx;
        TimelapseSession::Config cfg;
        cfg.timelapsesRoot = tmp.filePath("planet_drift");
        cfg.settings = s;
        cfg.stream.playback = "planet.ser";

        TimelapseSession session(&ctx, cfg);
        const std::vector<std::tuple<double, double, double>> states{
            {80.0, 80.0, 0.0},
            {92.0, 73.0, 25.0},
            {69.0, 89.0, 50.0},
        };
        uint64_t idx = 0;
        for (int p = 0; p < static_cast<int>(states.size()); ++p)
        {
            auto [cx, cy, phase] = states[static_cast<size_t>(p)];
            const auto field = makePlanetField(cx, cy, phase);
            for (int f = 0; f < 4; ++f)
                session.onFrame(makeMono8Frame(w, h, field, idx++, utcPoint(p, f * 70)));
            session.onFrame(makeMono8Frame(w, h, field, idx++, utcPoint(p, 450)));
            QTRY_VERIFY_WITH_TIMEOUT(session.status().stacksCompleted >= p + 1, 10000);
        }
        session.stop("planet done");
        session.waitFinished();

        const TimelapseStatus st = session.status();
        QCOMPARE(st.stacksCompleted, 3);
        QVERIFY(!QFileInfo::exists(QDir(st.sessionDir).filePath("timelapse.mp4")));
        const QString planetLog = readTextFile(QDir(st.sessionDir).filePath("timelapse.txt"));
        QVERIFY2(planetLog.contains("lunar_anchor: not used (planet)\n"), qPrintable(planetLog));

        // Verify the third aligned stack moved the drifted planet back near (80, 80).
        const QDir stacksDir(QDir(st.sessionDir).filePath("stacks"));
        const QStringList files = stacksDir.entryList({"*.fits"}, QDir::Files, QDir::Name);
        QCOMPARE(files.size(), 3);
        FitsImage lastStack;
        QString err;
        QVERIFY2(readFitsFloat(stacksDir.filePath(files.last()), lastStack, err), qPrintable(err));
        QVERIFY2(std::abs(lastStack.meta.shiftX - 11.0) < 1.5 && std::abs(lastStack.meta.shiftY - (-9.0)) < 1.5,
            qPrintable(QString("planet3 shift=(%1,%2)").arg(lastStack.meta.shiftX).arg(lastStack.meta.shiftY)));
    }
}

void TimelapseTests::fakeZwoCameraTimeLapseAndNonBlockingStop()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    auto api = std::make_shared<FakeZwoApi>();
    for (auto& c : api->caps)
        if (c.kind == ZwoControl::Exposure) c.value = 10000; // 10,000 us = 10 ms -> EXPTIME must be 0.010 s!
    const auto profile = ZwoSource::inspect(api, 0);

    QObject ctx;
    bool finishedCalled = false;
    TimelapseFinishResult finishRes;
    Session::Notifications notices;
    notices.timeLapseFinished = [&](const TimelapseFinishResult& r) {
        finishedCalled = true;
        finishRes = r;
    };

    Session session(&ctx, tmp.filePath("zwo_out"), std::move(notices));
    session.setSource(std::make_unique<ZwoSource>(api, profile, profile.current));

    QString err;
    QVERIFY2(session.start(err, Session::Mode::Preview), qPrintable(err));
    QTRY_VERIFY_WITH_TIMEOUT(session.acquiredFrames() >= 4, 3000);

    TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Moon);
    s.intervalSeconds = 0.4;
    s.captureWindowSeconds = 0.2;
    s.keepPercent = 100.0;
    s.maxFramesPerPeriod = 30;

    // Inject a 600 ms worker delay so we can prove Session::stop() returns promptly
    // instead of freezing the GUI thread while stacking/FFmpeg finishes!
    QVERIFY2(session.startTimeLapse(s, err, {}, std::chrono::milliseconds{600}), qPrintable(err));
    QTRY_VERIFY_WITH_TIMEOUT(session.timeLapseStatus().stacksCompleted >= 1, 5000);
    // Let a second window open so stopping triggers another 600 ms delayed stack + MP4 encode.
    QThread::msleep(250);

    const auto stopStart = std::chrono::steady_clock::now();
    session.stop("user stopped stream");
    const double stopMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - stopStart).count();
    QVERIFY2(stopMs < 400.0, qPrintable(QString("Session::stop blocked for %1 ms").arg(stopMs)));

    session.waitTimeLapseFinished();
    QTRY_VERIFY_WITH_TIMEOUT(finishedCalled, 5000);
    QVERIFY2(finishRes.error.isEmpty(), qPrintable(finishRes.error));
    QVERIFY(finishRes.stacksCompleted >= 1);
    QCOMPARE(session.droppedFrames().value_or(99), uint64_t{0});

    // Verify FITS EXPTIME came from ZwoSource's "10000 us" as 0.010 s (not 10.0 s!).
    const QDir stacksDir(QDir(finishRes.sessionDir).filePath("stacks"));
    const QStringList files = stacksDir.entryList({"*.fits"}, QDir::Files, QDir::Name);
    QVERIFY(!files.isEmpty());
    FitsMetadata meta;
    int w = 0, h = 0, ch = 0;
    QVERIFY2(readFitsMetadata(stacksDir.filePath(files.first()), meta, w, h, ch, err), qPrintable(err));
    QVERIFY2(std::abs(meta.exptimeSeconds - 0.010) < 1e-6,
        qPrintable(QString("ZWO EXPTIME=%1 (expected 0.010)").arg(meta.exptimeSeconds)));
}

void TimelapseTests::resharpenPreviewMatchesExportedFrame()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const int w = 96, h = 96;
    const auto field = makeLunarCraterField(w, h);
    const QString sessionDir = tmp.filePath("parity_session");
    const QString stacksDir = QDir(sessionDir).filePath("stacks");
    QVERIFY(QDir().mkpath(stacksDir));

    // Create two stacks with different brightnesses (stack 1 = bright/high-Q, stack 2 = dimmer/lower-Q).
    FitsImage s1;
    s1.width = w; s1.height = h; s1.channels = 1;
    s1.pixels = field;
    s1.meta.qualityScore = 0.80;

    FitsImage s2 = s1;
    for (float& px : s2.pixels) px *= 0.65f;
    s2.meta.qualityScore = 0.50;

    QString err;
    QVERIFY2(writeFitsFloat(QDir(stacksDir).filePath("0001_a.fits"), s1, err), qPrintable(err));
    QVERIFY2(writeFitsFloat(QDir(stacksDir).filePath("0002_b.fits"), s2, err), qPrintable(err));

    const SharpeningSettings sharp = sharpeningForPreset(SharpeningPreset::Medium);
    VideoToneSettings tone;
    tone.autoStretch = true;
    tone.gamma = 1.15;
    tone.brightnessMode = BrightnessLevellingMode::Global;
    tone.cropToOverlap = true;
    tone.writeMp4 = true;
    tone.writeGif = false;
    tone.fps = 5;
    const QRect overlap(8, 8, 80, 80);
    QVERIFY2(saveProfileJson(QDir(sessionDir).filePath("sharpening_profile.json"), sharp, tone, err, overlap),
        qPrintable(err));

    // Run full re-sharpen + video export.
    QString outDir;
    const TimelapseExportResult res = resharpenTimelapseSession(sessionDir, {}, sharp, tone, false, outDir);
    QVERIFY2(res.ok, qPrintable(res.error));

    // Compute what ResharpenDialog's preview pipeline produces for stack 2 (non-best stack, levelled to best).
    const FitsImage sharp1 = applyLinearSharpening(s1, sharp);
    const FitsImage sharp2 = applyLinearSharpening(s2, sharp);
    double black = 0, white = 1;
    computeAutoStretchLevels(sharp1, black, white, overlap);
    const QImage previewFrame2 = toneMapFitsToImage(sharp2, black, white, tone.gamma, 1.0, overlap, 0,
        &sharp1, tone.brightnessMode, true);
    QCOMPARE(previewFrame2.width(), 80);
    QCOMPARE(previewFrame2.height(), 80);

    // Decode the actual MP4 frames back to raw rgb24 and compare frame 2 against previewFrame2.
    QProcess dec;
    dec.setProgram(findFfmpegExecutable());
    dec.setArguments({
        "-v", "error",
        "-i", QDir(outDir).filePath("timelapse.mp4"),
        "-f", "rawvideo", "-pix_fmt", "rgb24", "pipe:1"
    });
    dec.start();
    QVERIFY(dec.waitForFinished(10000));
    QCOMPARE(dec.exitCode(), 0);
    const QByteArray raw = dec.readAllStandardOutput();
    const int frameSize = 80 * 80 * 3;
    QCOMPARE(raw.size(), frameSize * 2);

    const QImage previewRgb = previewFrame2.convertToFormat(QImage::Format_RGB888);
    const auto* mp4Frame2 = reinterpret_cast<const uint8_t*>(raw.constData() + frameSize);
    double sumAbsDiff = 0.0;
    for (int y = 0; y < 80; ++y)
    {
        const uint8_t* pRow = previewRgb.constScanLine(y);
        const uint8_t* mRow = mp4Frame2 + y * 80 * 3;
        for (int x = 0; x < 80 * 3; ++x)
            sumAbsDiff += std::abs(static_cast<int>(pRow[x]) - static_cast<int>(mRow[x]));
    }
    const double mae = sumAbsDiff / static_cast<double>(frameSize);
    QVERIFY2(mae < 8.0, qPrintable(QString("Preview vs MP4 frame 2 MAE=%1 (expected < 8)").arg(mae)));
}

void TimelapseTests::cloudBrightnessEqualizationAndClearReferenceSelection()
{
    const int w = 160, h = 128;
    const QRect overlap(12, 12, 136, 104);
    const auto base = makeLunarCraterField(w, h);

    // 1. Clear reference selection must ignore a thick-cloud stack whose qualityScore was inflated.
    const std::vector<double> quals{0.0015, 0.00164, 0.0014, 0.00255};
    const std::vector<double> spans{0.40,   0.50,    0.25,   0.045};
    QCOMPARE(selectClearReferenceStack(quals, spans), 1);

    // 2. Build a clear reference stack with a 0.0 rotated border outside overlap, plus:
    //    - heavy uniform cloud (10x dim + 0.020 additive haze)
    //    - patchy cloud (left half 0.35x dim + haze, right half clear 1.0x)
    //    - advancing lunar terminator shadow under 3x cloud + haze
    auto makeMoonFits = [&](const std::vector<float>& pix, double q) {
        FitsImage img;
        img.width = w; img.height = h; img.channels = 1;
        img.pixels = pix;
        img.meta.qualityScore = q;
        img.meta.targetPreset = "moon";
        return img;
    };

    std::vector<float> clearPix(static_cast<size_t>(w) * h, 0.0f);
    for (int y = overlap.top(); y <= overlap.bottom(); ++y)
        for (int x = overlap.left(); x <= overlap.right(); ++x)
            clearPix[static_cast<size_t>(y) * w + x] = 0.02f + 0.70f * base[static_cast<size_t>(y) * w + x];
    const FitsImage clearRef = makeMoonFits(clearPix, 0.00164);

    // Auto-stretch ignores border-connected exact-zero warp margins even without a crop,
    // and cropping restricts stretch levels to the cropped region.
    double bUncropped = 0, wUncropped = 1, bCropped = 0, wCropped = 1;
    computeAutoStretchLevels(clearRef, bUncropped, wUncropped);
    computeAutoStretchLevels(clearRef, bCropped, wCropped, overlap);
    QVERIFY2(bUncropped > 0.05, qPrintable(QString("bUncropped=%1").arg(bUncropped)));
    QVERIFY2(bCropped > 0.05, qPrintable(QString("bCropped=%1").arg(bCropped)));

    // Heavy 10x cloud + 0.020 scattered haze
    std::vector<float> heavyPix = clearPix;
    for (float& px : heavyPix) px = 0.020f + 0.10f * px;
    const FitsImage heavyCloud = makeMoonFits(heavyPix, 0.00255);

    const QImage refImg8 = toneMapFitsToImage(clearRef, bCropped, wCropped, 1.0, 1.0, overlap, 0);
    const QImage eqHeavy8 = toneMapFitsToImage(heavyCloud, bCropped, wCropped, 1.0, 1.0, overlap, 0,
        &clearRef, BrightnessLevellingMode::Global, true);
    double maeHeavy = 0.0;
    int burnedHeavy = 0;
    for (int y = 0; y < refImg8.height(); ++y)
    {
        const uint8_t* r = refImg8.constScanLine(y);
        const uint8_t* e = eqHeavy8.constScanLine(y);
        for (int x = 0; x < refImg8.width(); ++x)
        {
            maeHeavy += std::abs(static_cast<int>(e[x]) - static_cast<int>(r[x]));
            if (e[x] >= 254) ++burnedHeavy;
        }
    }
    maeHeavy /= static_cast<double>(refImg8.width() * refImg8.height());
    const double burnedHeavyPct = 100.0 * burnedHeavy / static_cast<double>(refImg8.width() * refImg8.height());
    QVERIFY2(maeHeavy < 4.0, qPrintable(QString("10x cloud Global MAE=%1").arg(maeHeavy)));
    QVERIFY2(burnedHeavyPct < 1.0, qPrintable(QString("10x cloud burned=%1%").arg(burnedHeavyPct)));

    // Patchy cloud: left half 0.35x + haze, right half clear 1.0x.
    // Global highlight guard must prevent burning the clear right half; GlobalAndPatchy must even both halves!
    std::vector<float> patchyPix = clearPix;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w / 2; ++x)
            patchyPix[static_cast<size_t>(y) * w + x] = 0.015f + 0.35f * clearPix[static_cast<size_t>(y) * w + x];
    const FitsImage patchyCloud = makeMoonFits(patchyPix, 0.0014);

    const QImage eqPatchyGlobal = toneMapFitsToImage(patchyCloud, bCropped, wCropped, 1.0, 1.0, overlap, 0,
        &clearRef, BrightnessLevellingMode::Global, true);
    const QImage eqPatchyLocal = toneMapFitsToImage(patchyCloud, bCropped, wCropped, 1.0, 1.0, overlap, 0,
        &clearRef, BrightnessLevellingMode::GlobalAndPatchy, true);
    int burnedRightGlobal = 0, burnedRightLocal = 0;
    double leftDiffGlobal = 0, rightDiffGlobal = 0, leftDiffLocal = 0, rightDiffLocal = 0;
    const int halfW = refImg8.width() / 2;
    const int halfCount = halfW * refImg8.height();
    for (int y = 0; y < refImg8.height(); ++y)
    {
        const uint8_t* r = refImg8.constScanLine(y);
        const uint8_t* g = eqPatchyGlobal.constScanLine(y);
        const uint8_t* l = eqPatchyLocal.constScanLine(y);
        for (int x = 0; x < refImg8.width(); ++x)
        {
            if (x < halfW)
            {
                leftDiffGlobal += std::abs(static_cast<int>(g[x]) - static_cast<int>(r[x]));
                leftDiffLocal += std::abs(static_cast<int>(l[x]) - static_cast<int>(r[x]));
            }
            else
            {
                if (g[x] >= 254) ++burnedRightGlobal;
                if (l[x] >= 254) ++burnedRightLocal;
                rightDiffGlobal += std::abs(static_cast<int>(g[x]) - static_cast<int>(r[x]));
                rightDiffLocal += std::abs(static_cast<int>(l[x]) - static_cast<int>(r[x]));
            }
        }
    }
    QVERIFY2(100.0 * burnedRightGlobal / halfCount < 2.0,
        qPrintable(QString("Global highlight guard failed: burnedRight=%1%").arg(100.0 * burnedRightGlobal / halfCount)));
    QVERIFY2(100.0 * burnedRightLocal / halfCount < 2.0,
        qPrintable(QString("Local patchy burnedRight=%1%").arg(100.0 * burnedRightLocal / halfCount)));
    QVERIFY2(leftDiffLocal < leftDiffGlobal * 0.65,
        qPrintable(QString("Local patchy should reduce left cloud error: local=%1 global=%2")
            .arg(leftDiffLocal / halfCount).arg(leftDiffGlobal / halfCount)));

    // 3. Planet (rotating small disc on dark sky, alignedPixels=false) under 5x cloud + haze.
    auto makePlanetFits = [&](double spotOffsetX, double cloudScale, double haze) {
        FitsImage img;
        img.width = 160; img.height = 160; img.channels = 1;
        img.pixels.resize(160 * 160);
        img.meta.targetPreset = "planet";
        for (int y = 0; y < 160; ++y)
            for (int x = 0; x < 160; ++x)
            {
                const double r = std::hypot(x - 80.0, y - 80.0);
                const double disc = 1.0 / (1.0 + std::exp((r - 20.0) / 1.4));
                const double spot = 0.25 * std::exp(-((x - (80.0 + spotOffsetX)) * (x - (80.0 + spotOffsetX))
                    + (y - 78.0) * (y - 78.0)) / 24.0);
                const double v = 0.015 + haze + cloudScale * disc * (0.70 - spot);
                img.pixels[static_cast<size_t>(y) * 160 + x] = static_cast<float>(std::clamp(v, 0.0, 1.0));
            }
        return img;
    };
    const FitsImage planetRef = makePlanetFits(-5.0, 1.0, 0.0);
    const FitsImage planetCloud = makePlanetFits(6.0, 0.20, 0.025);
    double pb = 0, pw = 1;
    computeAutoStretchLevels(planetRef, pb, pw);
    const QImage pRef8 = toneMapFitsToImage(planetRef, pb, pw, 1.0, 1.0);
    const QImage pEq8 = toneMapFitsToImage(planetCloud, pb, pw, 1.0, 1.0, {}, 0,
        &planetRef, BrightnessLevellingMode::Global, false);
    double refDisc = 0, eqDisc = 0, eqSky = 0;
    int nDisc = 0, nSky = 0;
    for (int y = 0; y < 160; ++y)
    {
        const uint8_t* r = pRef8.constScanLine(y);
        const uint8_t* e = pEq8.constScanLine(y);
        for (int x = 0; x < 160; ++x)
        {
            const double d = std::hypot(x - 80.0, y - 80.0);
            if (d < 15.0) { refDisc += r[x]; eqDisc += e[x]; ++nDisc; }
            else if (d > 40.0) { eqSky += e[x]; ++nSky; }
        }
    }
    QVERIFY2(std::abs(eqDisc / nDisc - refDisc / nDisc) < 12.0,
        qPrintable(QString("Planet disc mean eq=%1 ref=%2").arg(eqDisc / nDisc).arg(refDisc / nDisc)));
    QVERIFY2(eqSky / nSky < 8.0, qPrintable(QString("Planet hazy sky not removed: %1").arg(eqSky / nSky)));

    // 4. Legacy sharpening_profile.json without "brightnessMode" must still parse "brightnessLevelling" bool.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString legacyPath = tmp.filePath("legacy.json");
    {
        QFile f(legacyPath);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(R"({"version":1,"video":{"brightnessLevelling":false,"fps":12}})");
    }
    SharpeningSettings ls;
    VideoToneSettings lv;
    QString lErr;
    QVERIFY2(loadProfileJson(legacyPath, ls, lv, lErr), qPrintable(lErr));
    QCOMPARE(lv.brightnessMode, BrightnessLevellingMode::Off);

    // 5. Full exportTimelapseFromFits picks clearRef (not inflated-Q heavyCloud) and writes an unburned MP4.
    const QString fitsDir = tmp.filePath("fits");
    const QString outDir = tmp.filePath("out");
    QVERIFY(QDir().mkpath(fitsDir));
    QVERIFY2(writeFitsFloat(QDir(fitsDir).filePath("0001_clear.fits"), clearRef, lErr), qPrintable(lErr));
    QVERIFY2(writeFitsFloat(QDir(fitsDir).filePath("0002_heavy.fits"), heavyCloud, lErr), qPrintable(lErr));
    VideoToneSettings expTone;
    expTone.autoStretch = true;
    expTone.brightnessMode = BrightnessLevellingMode::Global;
    expTone.cropToOverlap = true;
    expTone.writeMp4 = true;
    expTone.writeGif = false;
    expTone.fps = 5;
    const TimelapseExportResult expRes = exportTimelapseFromFits(fitsDir, outDir, expTone, overlap);
    QVERIFY2(expRes.ok, qPrintable(expRes.error));
    QVERIFY(decodeWithFfmpeg(expRes.mp4Path));
}

void TimelapseTests::realArchiveRecordingsIfPresent()
{
    const QDir testDataDir(QStringLiteral(SELENEWATCH_SOURCE_DIR) + "/test_data");
    if (!testDataDir.exists())
        QSKIP("Local gitignored test_data/ folder not present; skipping real-recording integration test.");

    auto runClip = [&](const QString& fileName, TimelapsePreset preset, double intervalSec, double windowSec) {
        const QString clipPath = testDataDir.filePath(fileName);
        if (!QFileInfo::exists(clipPath)) return;

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QObject ctx;
        bool finished = false;
        TimelapseFinishResult finishRes;
        Session::Notifications notices;
        notices.timeLapseFinished = [&](const TimelapseFinishResult& r) {
            finished = true;
            finishRes = r;
        };
        Session session(&ctx, tmp.filePath("out"), std::move(notices));

        auto src = std::make_unique<RecordingSource>(std::filesystem::path(clipPath.toStdWString()));
        src->setSpeed(RecordingSource::Speed::Fast);
        src->setNominalFps(30.0);
        session.setSource(std::move(src));

        QString err;
        QVERIFY2(session.start(err, Session::Mode::Preview), qPrintable(fileName + ": " + err));

        TimelapseSettings s = defaultTimelapseSettings(preset);
        s.intervalSeconds = intervalSec;
        s.captureWindowSeconds = windowSec;
        s.keepPercent = 50.0;
        s.maxFramesPerPeriod = 25;
        s.stopKind = StopConditionKind::StackCount;
        s.targetStacks = 2;

        QVERIFY2(session.startTimeLapse(s, err), qPrintable(fileName + ": " + err));
        QTRY_VERIFY_WITH_TIMEOUT(finished, 45000);
        QVERIFY2(finishRes.error.isEmpty(), qPrintable(fileName + ": " + finishRes.error));
        QVERIFY2(finishRes.stacksCompleted >= 1, qPrintable(fileName));

        const QDir stacksDir(QDir(finishRes.sessionDir).filePath("stacks"));
        const QStringList fitsFiles = stacksDir.entryList({"*.fits"}, QDir::Files, QDir::Name);
        QVERIFY2(!fitsFiles.isEmpty(), qPrintable(fileName));
        FitsMetadata meta;
        int w = 0, h = 0, ch = 0;
        QVERIFY2(readFitsMetadata(stacksDir.filePath(fitsFiles.first()), meta, w, h, ch, err), qPrintable(err));
        QVERIFY(w > 0 && h > 0);
        // FireCapture .txt companion logs supply exposure in ms -> EXPTIME must be positive & < 1 s.
        if (QFileInfo::exists(QFileInfo(clipPath).absolutePath() + "/" + QFileInfo(clipPath).completeBaseName() + ".txt"))
        {
            QVERIFY2(meta.exptimeSeconds > 0.0 && meta.exptimeSeconds < 1.0,
                qPrintable(QString("%1 EXPTIME=%2").arg(fileName).arg(meta.exptimeSeconds)));
        }

        QString processed;
        const auto video = resharpenTimelapseSession(finishRes.sessionDir, {}, sharpeningForPreset(SharpeningPreset::Off),
            defaultTimelapseTone(preset), false, processed);
        QVERIFY2(video.ok, qPrintable(fileName + ": " + video.error));
        QVERIFY2(decodeWithFfmpeg(video.mp4Path), qPrintable(fileName));
        session.stop();
        session.waitTimeLapseFinished();
    };

    runClip("Moon_221449.avi", TimelapsePreset::Moon, 1.5, 0.6);
    runClip("Mars_222831.avi", TimelapsePreset::Planet, 1.5, 0.6);
    runClip("Moon_171311.ser", TimelapsePreset::Moon, 2.0, 0.6);
}

namespace {

TimelapseSettings quickSettings()
{
    TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Moon);
    s.intervalSeconds = 2.0;
    s.captureWindowSeconds = 1.0;
    s.keepPercent = 100.0;
    s.maxFramesPerPeriod = 200;
    return s;
}

} // namespace

void TimelapseTests::memoryRefusedBurstsAreLogged_data()
{
    QTest::addColumn<int>("reserved");
    QTest::addColumn<bool>("rawSer");
    // A 48x48 crop costs 2,304 bytes. Optional raw SER needs a second copy.
    QTest::newRow("crop refused") << 88000 << false;
    QTest::newRow("raw copy refused") << 87000 << true;
    QTest::newRow("skipped before capture") << 90000 << false;
}

void TimelapseTests::memoryRefusedBurstsAreLogged()
{
    QFETCH(int, reserved);
    QFETCH(bool, rawSer);
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.path();
    cfg.settings = quickSettings();
    cfg.settings.saveRawSer = rawSer;
    cfg.stream.playback = "memory.ser";
    cfg.memory = MemoryBudget(100000);
    QVERIFY(cfg.memory.acquire(reserved));
    TimelapseSession session(&ctx, cfg);
    const auto scene = makeLunarCraterField(48, 48);
    for (int i = 0; i < 3; ++i)
    {
        session.onFrame(makeMono8Frame(48, 48, scene, 2 * i, utcPoint(2 * i)));
        session.onFrame(makeMono8Frame(48, 48, scene, 2 * i + 1, utcPoint(2 * i, 100)));
    }
    session.stop("done"); // Flush the last open window as well.
    session.waitFinished();
    QCOMPARE(cfg.memory.usage().used, static_cast<size_t>(reserved));
    cfg.memory.release(reserved);
    const auto st = session.status();
    QCOMPARE(st.stacksCompleted, 0);
    QCOMPARE(st.periodsSkipped, 3);
    QVERIFY(st.overloadWarning);
    const auto log = readTextFile(QDir(st.sessionDir).filePath("timelapse.txt"));
    for (int i = 0; i < 3; ++i)
        QCOMPARE(log.count(QString("skip period=%1 ").arg(i)), 1);
    QCOMPARE(log.count("reason=\"memory limit\""), 3);
    QCOMPARE(log.count("ram_refused=2"), reserved == 90000 ? 0 : 3);
}

void TimelapseTests::rejectedBurstReplacementPreservesOldFrame()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.path();
    cfg.settings = quickSettings();
    cfg.settings.maxFramesPerPeriod = 1;
    cfg.settings.saveRawSer = true;
    cfg.stream.playback = "replacement.ser";
    // Room for the original pair and a new crop, but no second full copy.
    cfg.memory = MemoryBudget(8000);
    const auto scene = makeLunarCraterField(48, 48);
    const auto blurred = gaussianBlur3x3(scene, 48, 48, 6);
    auto first = makeMono8Frame(48, 48, blurred, 0, utcPoint(0));
    auto sharp = makeMono8Frame(48, 48, scene, 2, utcPoint(0, 200));
    const auto candidate = scoreRawBurstFrame(*sharp);
    QVERIFY(candidate.data.empty());
    QCOMPARE(candidate.storageBytes(), size_t{2304});
    QVERIFY(candidate.sharpness > scoreRawBurstFrame(*first).sharpness);
    TimelapseSession session(&ctx, cfg);
    session.onFrame(first);
    session.onFrame(makeMono8Frame(48, 48, blurred, 1, utcPoint(0, 100))); // Tie.
    session.onFrame(sharp);
    QCOMPARE(cfg.memory.usage().used, size_t{4608});
    session.stop("done");
    session.waitFinished();
    QCOMPARE(cfg.memory.usage().used, size_t{0});
    const QDir output(session.sessionDir());
    const QDir raw(output.filePath("raw"));
    const auto files = raw.entryList({"*.ser"}, QDir::Files);
    QCOMPARE(files.size(), 1);
    std::string error;
    auto reader = openRecordingReader(std::filesystem::path(raw.filePath(files.first()).toStdWString()), 10.0, error);
    QVERIFY2(reader != nullptr, error.c_str());
    QCOMPARE(reader->frameCount(), 1);
    QCOMPARE(reader->frameTime(0), first->timestamp);
    QVERIFY(readTextFile(output.filePath("timelapse.txt")).contains("ram_refused=1"));
}

// Issue 1: raw SER keeps its own budgeted copies (the camera's frame goes back
// at once), and a burst stops admitting frames at the RAM headroom instead of
// using the last of the ceiling. The SER holds exactly the stacked frames.
void TimelapseTests::rawSerCopiesFramesWithinRamHeadroom()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const int w = 48, h = 48;
    const auto field = makeLunarCraterField(w, h);

    TimelapseSettings s = quickSettings();
    s.saveRawSer = true;

    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.filePath("headroom");
    cfg.settings = s;
    cfg.stream.playback = "headroom.ser";
    // Each admitted frame costs a 2304-byte raw copy plus a 2304-byte cropped
    // copy. 90 % of 25000 bytes admits four frames; the fifth's cropped copy
    // would pass the headroom, so it and every later frame are refused.
    cfg.memory = MemoryBudget(25000);

    TimelapseSession session(&ctx, cfg);
    std::vector<FramePtr> fed;
    for (int i = 0; i < 8; ++i)
    {
        fed.push_back(makeMono8Frame(w, h, field, static_cast<uint64_t>(i), utcPoint(0, i * 100)));
        session.onFrame(fed.back());
        QCOMPARE(fed.back().use_count(), 1L); // Never holds the source's frame
    }
    QVERIFY(cfg.memory.usage().used <= 22500);
    session.stop("done");
    session.waitFinished();

    const TimelapseStatus st = session.status();
    QCOMPARE(st.stacksCompleted, 1);
    QCOMPARE(cfg.memory.usage().used, size_t{0});

    const QDir stacksDir(QDir(st.sessionDir).filePath("stacks"));
    const QStringList fitsFiles = stacksDir.entryList({"*.fits"}, QDir::Files);
    QCOMPARE(fitsFiles.size(), 1);
    FitsMetadata meta;
    int mw = 0, mh = 0, mc = 0;
    QString err;
    QVERIFY2(readFitsMetadata(stacksDir.filePath(fitsFiles.first()), meta, mw, mh, mc, err), qPrintable(err));
    QCOMPARE(meta.framesKept, uint64_t{4});
    QCOMPARE(meta.framesCaptured, uint64_t{8});

    const QDir rawDir(QDir(st.sessionDir).filePath("raw"));
    const QStringList serFiles = rawDir.entryList({"*.ser"}, QDir::Files);
    QCOMPARE(serFiles.size(), 1);
    std::string serErr;
    auto reader = openRecordingReader(std::filesystem::path(rawDir.filePath(serFiles.first()).toStdWString()), 10.0, serErr);
    QVERIFY2(reader != nullptr, serErr.c_str());
    QCOMPARE(reader->frameCount(), 4);

    const QString logText = readTextFile(QDir(st.sessionDir).filePath("timelapse.txt"));
    QVERIFY2(logText.contains("ram_refused=4"), qPrintable(logText));
}

// Feature-96: a later rebuild from raw/ needs the area that was stacked and which
// recording belongs to which stack. The camera frame clips the area asked for.
void TimelapseTests::captureLogNamesTheAreasAndTheRawFiles()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto field = makeLunarCraterField(64, 64);
    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.path();
    cfg.settings = quickSettings();
    cfg.settings.saveRawSer = true;
    cfg.settings.region = QRect(20, 10, 100, 40);
    cfg.stream.playback = "areas.ser";
    TimelapseSession session(&ctx, cfg);
    for (int i = 0; i < 4; ++i)
        session.onFrame(makeMono8Frame(64, 64, field, static_cast<uint64_t>(i), utcPoint(0, i * 100)));
    session.stop("done");
    session.waitFinished();
    const QDir output(session.sessionDir());
    const QStringList raw = QDir(output.filePath("raw")).entryList({"*.ser"}, QDir::Files);
    QCOMPARE(raw.size(), 1);
    const QString log = readTextFile(output.filePath("timelapse.txt"));
    QVERIFY2(log.contains("crop_roi: x=20 y=10 width=44 height=40 in frame pixels\n"), qPrintable(log));
    QVERIFY2(log.contains("lock_region: none\n"), qPrintable(log));
    // The drawn frames are test frames.
    QVERIFY2(log.contains("period=0 raw_ser=" + raw.first() + " contains_test_signal=yes\n"), qPrintable(log));
}

// Feature-96: too little time or memory costs the tiles, never a frame or a stack.
void TimelapseTests::burstTilesFallBackAndSaySo()
{
    const auto field = makeLunarCraterField(256, 256);
    enum Case { Fits, TooSlow, TooLittleMemory };
    for (const Case c : {Fits, TooSlow, TooLittleMemory})
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QObject ctx;
        TimelapseSession::Config cfg;
        cfg.timelapsesRoot = tmp.path();
        cfg.settings = quickSettings();
        cfg.settings.intervalSeconds = c == TooSlow ? 2.0 : 60.0;
        cfg.settings.alignTiles = true;
        cfg.stream.playback = "tiles.ser";
        cfg.memory = MemoryBudget(c == TooLittleMemory ? 1024ULL * 1024 : 64ULL * 1024 * 1024);
        TimelapseSession session(&ctx, cfg);
        if (c == TooSlow) session.setStackDelay(std::chrono::milliseconds(1700)); // of the 1.6 s it may take
        for (int i = 0; i < 6; ++i)
            session.onFrame(makeMono8Frame(256, 256, field, static_cast<uint64_t>(i), utcPoint(0, i * 100)));
        session.stop("done");
        session.waitFinished();
        const TimelapseStatus st = session.status();
        QCOMPARE(st.stacksCompleted, 1);
        QCOMPARE(st.lastKeptFrames, uint64_t{6});
        QCOMPARE(cfg.memory.usage().used, size_t{0});
        const QString log = readTextFile(QDir(st.sessionDir).filePath("timelapse.txt"));
        QVERIFY2(log.contains("burst_alignment: tiles\n"), qPrintable(log));
        const QString why = c == TooSlow ? "not enough time before the next burst" : "not enough memory";
        QVERIFY2(log.contains(c == Fits ? QString("burst_alignment=\"tiles\" burst_points=")
            : QString("burst_alignment=\"single shift\" tiles_not_used=\"%1\"").arg(why)), qPrintable(log));
        QCOMPARE(st.lastBurstAlignment, c == Fits ? QString("multi-point") : "one shift per frame (" + why + ")");
        FitsMetadata meta;
        int w = 0, h = 0, ch = 0;
        QString error;
        const QDir stacks(QDir(st.sessionDir).filePath("stacks"));
        QVERIFY(readFitsMetadata(stacks.filePath(stacks.entryList({"*.fits"}).value(0)), meta, w, h, ch, error));
        QCOMPARE(meta.burstAlignment, std::string(c == Fits ? "tiles" : "single shift"));
        QCOMPARE(meta.burstPoints > 0, c == Fits);
    }
}

// Feature-146: what was made from test frames still says so when it is opened alone.
void TimelapseTests::aTestFrameMarksItsStackTheLogAndTheVideo_data()
{
    QTest::addColumn<bool>("source");
    QTest::addColumn<bool>("flash");
    QTest::addColumn<bool>("saveRaw");
    QTest::newRow("real") << false << false << true;
    QTest::newRow("a test source") << true << false << true;
    QTest::newRow("a test source, raw frames not saved") << true << false << false;
    QTest::newRow("a flash drawn into one frame of the second stack") << false << true << true;
}

void TimelapseTests::aTestFrameMarksItsStackTheLogAndTheVideo()
{
    QFETCH(bool, source);
    QFETCH(bool, flash);
    QFETCH(bool, saveRaw);
    QTemporaryDir tmp;
    const int w = 240, h = 200;
    const auto field = makeLunarCraterField(w, h);
    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.path();
    cfg.settings = quickSettings();
    cfg.settings.saveRawSer = saveRaw;
    cfg.stream.playback = "marked.ser";
    TimelapseSession session(&ctx, cfg);
    uint64_t index = 0;
    for (const int period : {0, 1})
    {
        for (int i = 0; i < 9; ++i, ++index)
        {
            auto frame = std::make_shared<Frame>(*makeMono8Frame(w, h, field, index, utcPoint(2 * period + (i == 8), i == 8 ? 500 : i * 50)));
            frame->testSource = source;
            frame->syntheticFlash = flash && period == 1 && i == 3;
            session.onFrame(frame);
        }
        QTRY_COMPARE_WITH_TIMEOUT(session.status().stacksCompleted, period + 1, 10000);
    }
    session.stop("done");
    session.waitFinished();

    const auto check = [&](const QString& folder) {
        const QDir made(folder);
        const QStringList stacks = QDir(made.filePath("stacks")).entryList({"*.fits"}, QDir::Files, QDir::Name);
        QCOMPARE(stacks.size(), 2);
        const QStringList lines = readTextFile(made.filePath("timelapse.txt")).split('\n').filter(QRegularExpression("^stack: "));
        QCOMPARE(lines.size(), 2);
        for (int i = 0; i < 2; ++i)
        {
            const bool test = source || (flash && i == 1);
            FitsImage stack;
            QString error;
            QVERIFY2(readFitsFloat(made.filePath("stacks/" + stacks[i]), stack, error), qPrintable(error));
            QCOMPARE(stack.meta.testData, test);
            QCOMPARE(lines[i].contains(" contains_test_signal=yes"), test);
        }
        VideoToneSettings tone = defaultTimelapseTone(cfg.settings.preset);
        tone.writeMp4 = false;
        tone.writeSer = true;
        QString processed;
        const auto rendered = resharpenTimelapseSession(made.path(), {}, sharpeningForPreset(SharpeningPreset::Off), tone, false, processed);
        QVERIFY2(rendered.ok, qPrintable(rendered.error));
        SerReader video;
        std::string error;
        QVERIFY2(video.open(std::filesystem::path(rendered.serPath.toStdWString()), 12.0, error), error.c_str());
        QCOMPARE(video.frameCount(), 2);
        QCOMPARE(video.isTestData(), source || flash);
    };
    check(session.sessionDir());
    if (QTest::currentTestFailed() || !saveRaw) return;
    const RawRebuildResult again = rebuildStacksFromRaw(session.sessionDir(), false);
    QVERIFY2(again.ok, qPrintable(again.error));
    check(again.folder);
}

// Feature-96: the same frames, crop and areas give the same stacks. Stack and
// period numbers differ after a skipped period, and one recording is missing.
void TimelapseTests::rawRecordingsGiveTheSameStacksAgain()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const int w = 240, h = 200;
    const auto field = makeLunarCraterField(w, h);
    const auto bayerFrame = [&](uint64_t index, std::chrono::system_clock::time_point utc) {
        const auto moved = warpFloatField(field, w, h, 0.6 * static_cast<double>(index % 5), -0.4 * static_cast<double>(index % 3), 0);
        auto frame = std::make_shared<Frame>(*makeMono8Frame(w, h, moved, index, utc));
        frame->bayer = BayerPattern::RGGB;
        return frame;
    };
    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.path();
    cfg.settings = quickSettings();
    cfg.settings.keepPercent = 50;
    cfg.settings.saveRawSer = true;
    cfg.settings.region = QRect(21, 13, 181, 151); // an odd corner in the colour pattern
    cfg.settings.lunarAnchor = QRect(60, 50, 90, 80);
    cfg.stream.playback = "again.ser";
    TimelapseSession session(&ctx, cfg);
    uint64_t index = 0;
    for (const int period : {0, 2, 3}) // nothing arrives in period 1
    {
        for (int i = 0; i < 12; ++i, ++index) session.onFrame(bayerFrame(index, utcPoint(2 * period, i * 50)));
        session.onFrame(bayerFrame(index++, utcPoint(2 * period + 1, 500)));
        QTRY_COMPARE_WITH_TIMEOUT(session.status().stacksCompleted, period == 0 ? 1 : period, 10000);
    }
    session.stop("done");
    session.waitFinished();
    const QDir original(session.sessionDir());
    QVERIFY(rawRebuildObstacle(original.path()).isEmpty() && rawRebuildOffersTiles(original.path()));
    const QStringList names = QDir(original.filePath("stacks")).entryList({"*.fits"}, QDir::Files, QDir::Name);
    QCOMPARE(names.size(), 3);
    const QByteArray logBefore = readTextFile(original.filePath("timelapse.txt")).toUtf8();

    const RawRebuildResult again = rebuildStacksFromRaw(original.path(), false);
    QVERIFY2(again.ok, qPrintable(again.error));
    QCOMPARE(again.stacks, 3);
    QVERIFY(again.leftOut.isEmpty() && again.folder != original.path());
    for (const QString& name : names)
    {
        FitsImage live, rebuilt;
        QString error;
        QVERIFY2(readFitsFloat(original.filePath("stacks/" + name), live, error), qPrintable(error));
        QVERIFY2(readFitsFloat(QDir(again.folder).filePath("stacks/" + name), rebuilt, error), qPrintable(error));
        QVERIFY2(live.pixels == rebuilt.pixels, qPrintable(name));
        QCOMPARE(rebuilt.meta.dateObs, live.meta.dateObs);
        QCOMPARE(rebuilt.meta.validArea, live.meta.validArea);
        QCOMPARE(rebuilt.meta.qualityScore, live.meta.qualityScore);
        QCOMPARE(rebuilt.meta.framesCaptured, live.meta.framesCaptured);
    }
    // The new folder has no recordings, and says so.
    QVERIFY(!rawRebuildObstacle(again.folder).isEmpty());

    // With tiles, and one recording gone.
    const QDir raw(original.filePath("raw"));
    const QStringList recordings = raw.entryList({"*.ser"}, QDir::Files, QDir::Name);
    QCOMPARE(recordings.size(), 3);
    QVERIFY(QFile::remove(raw.filePath(recordings[1])));
    const RawRebuildResult tiled = rebuildStacksFromRaw(original.path(), true);
    QVERIFY2(tiled.ok, qPrintable(tiled.error));
    QCOMPARE(tiled.stacks, 2);
    QCOMPARE(tiled.withTiles, 2);
    QCOMPARE(tiled.leftOut, QStringList{names[1] + ": no raw recording"});
    QCOMPARE(QDir(QDir(tiled.folder).filePath("stacks")).entryList({"*.fits"}, QDir::Files, QDir::Name), (QStringList{names[0], names[2]}));
    const QString log = readTextFile(QDir(tiled.folder).filePath("timelapse.txt"));
    QVERIFY2(log.contains("rebuilt_from: " + original.dirName()) && log.contains("not_rebuilt: " + names[1])
        && log.contains("stacks_completed: 2\n") && log.count("burst_alignment=\"tiles\"") == 2, qPrintable(log));
    QCOMPARE(readTextFile(original.filePath("timelapse.txt")).toUtf8(), logBefore);

    // Cancelling leaves no folder behind.
    std::atomic<bool> cancel{true};
    const int folders = static_cast<int>(QDir(tmp.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size());
    QCOMPARE(rebuildStacksFromRaw(original.path(), true, {}, &cancel).error, QString("cancelled"));
    QCOMPARE(static_cast<int>(QDir(tmp.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size()), folders);
}

// Issue 4: a burst queued behind the stack that reaches the target is not stacked.
void TimelapseTests::stackCountTargetDiscardsQueuedBurst()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto field = makeLunarCraterField(48, 48);

    TimelapseSettings s = quickSettings();
    s.stopKind = StopConditionKind::StackCount;
    s.targetStacks = 1;

    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.filePath("target");
    cfg.settings = s;
    cfg.stream.playback = "target.ser";
    cfg.memory = MemoryBudget(64ULL * 1024 * 1024);

    TimelapseSession session(&ctx, cfg);
    session.setStackDelay(std::chrono::milliseconds(1500));
    uint64_t index = 0;
    for (int i = 0; i < 5; ++i)
        session.onFrame(makeMono8Frame(48, 48, field, index++, utcPoint(0, i * 100)));
    // After the window, before period 1: hands period 0 to the (slow) worker.
    session.onFrame(makeMono8Frame(48, 48, field, index++, utcPoint(1, 500)));
    QTest::qWait(200); // The worker takes it, so period 1 is not skipped for overload
    for (int i = 0; i < 5; ++i)
        session.onFrame(makeMono8Frame(48, 48, field, index++, utcPoint(2, i * 100)));
    // Closes period 1 while period 0 is still being stacked: it waits in the queue.
    session.onFrame(makeMono8Frame(48, 48, field, index++, utcPoint(3, 500)));
    session.waitFinished();

    const TimelapseStatus st = session.status();
    QCOMPARE(st.stacksCompleted, 1);
    QCOMPARE(st.periodsSkipped, 0);
    QCOMPARE(st.stopReason, QString("target stack count reached"));
    QCOMPARE(QDir(QDir(st.sessionDir).filePath("stacks")).entryList({"*.fits"}, QDir::Files).size(), 1);
    QCOMPARE(cfg.memory.usage().used, size_t{0});
    const QString logText = readTextFile(QDir(st.sessionDir).filePath("timelapse.txt"));
    QVERIFY2(logText.contains("discarded period=1"), qPrintable(logText));
}

// Issue 2: the worker thread's exception boundary. A RAM refusal costs one
// period; anything else stops the time-lapse (not the program) with a record.
void TimelapseTests::stackingErrorsSkipOrStopTheSessionOnly()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto field = makeLunarCraterField(48, 48);

    // A: RAM refused while stacking period 0 -> skipped; period 1 is stacked.
    {
        QObject ctx;
        TimelapseSession::Config cfg;
        cfg.timelapsesRoot = tmp.filePath("memory");
        cfg.settings = quickSettings();
        cfg.stream.playback = "memory.ser";
        cfg.memory = MemoryBudget(64ULL * 1024 * 1024);
        TimelapseSession session(&ctx, cfg);
        session.setBeforeStackForTests([](int period) {
            if (period == 0) throw MemoryLimitError();
        });
        uint64_t index = 0;
        for (int i = 0; i < 5; ++i)
            session.onFrame(makeMono8Frame(48, 48, field, index++, utcPoint(0, i * 100)));
        session.onFrame(makeMono8Frame(48, 48, field, index++, utcPoint(1, 500)));
        QTRY_COMPARE_WITH_TIMEOUT(session.status().periodsSkipped, 1, 5000);
        for (int i = 0; i < 5; ++i)
            session.onFrame(makeMono8Frame(48, 48, field, index++, utcPoint(2, i * 100)));
        session.stop("done");
        session.waitFinished();

        const TimelapseStatus st = session.status();
        QCOMPARE(st.stacksCompleted, 1);
        QCOMPARE(st.periodsSkipped, 1);
        QCOMPARE(st.stopReason, QString("done"));
        QCOMPARE(cfg.memory.usage().used, size_t{0});
        const QString logText = readTextFile(QDir(st.sessionDir).filePath("timelapse.txt"));
        QVERIFY2(logText.contains("skip period=0") && logText.contains("RAM limit while stacking"), qPrintable(logText));
    }

    // B: an unexpected exception stops the session, records it, and still finishes.
    {
        QObject ctx;
        TimelapseSession::Config cfg;
        cfg.timelapsesRoot = tmp.filePath("fault");
        cfg.settings = quickSettings();
        cfg.stream.playback = "fault.ser";
        cfg.memory = MemoryBudget(64ULL * 1024 * 1024);
        TimelapseSession session(&ctx, cfg);
        session.setBeforeStackForTests([](int) { throw std::runtime_error("injected fault"); });
        uint64_t index = 0;
        for (int i = 0; i < 5; ++i)
            session.onFrame(makeMono8Frame(48, 48, field, index++, utcPoint(0, i * 100)));
        session.onFrame(makeMono8Frame(48, 48, field, index++, utcPoint(1, 500)));
        session.waitFinished(); // Ends on its own: no stop() from the test

        const TimelapseStatus st = session.status();
        QVERIFY(!session.active());
        QCOMPARE(st.stacksCompleted, 0);
        QVERIFY2(st.stopReason.contains("internal error: injected fault"), qPrintable(st.stopReason));
        QVERIFY2(st.warningText.contains("Internal error"), qPrintable(st.warningText));
        QCOMPARE(cfg.memory.usage().used, size_t{0});
        const QString logText = readTextFile(QDir(st.sessionDir).filePath("timelapse.txt"));
        QVERIFY2(logText.contains("error period=0") && logText.contains("what=\"injected fault\""), qPrintable(logText));
        QVERIFY2(logText.contains("stop_reason: internal error: injected fault"), qPrintable(logText));
    }
}

void TimelapseTests::closingCaptureSavesStacksAndLog()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto field = makeLunarCraterField(48, 48);

    TimelapseSettings s = quickSettings();

    QObject ctx;
    TimelapseSession::Config cfg;
    cfg.timelapsesRoot = tmp.filePath("cancel");
    cfg.settings = s;
    cfg.stream.playback = "cancel.ser";
    TimelapseSession session(&ctx, cfg);
    for (int i = 0; i < 5; ++i)
        session.onFrame(makeMono8Frame(48, 48, field, static_cast<uint64_t>(i), utcPoint(0, i * 100)));
    session.stop("the program closed");
    session.waitFinished();

    const TimelapseStatus st = session.status();
    QCOMPARE(st.stacksCompleted, 1);
    QVERIFY(!QFileInfo::exists(QDir(st.sessionDir).filePath("timelapse.mp4")));
    QCOMPARE(QDir(QDir(st.sessionDir).filePath("stacks")).entryList({"*.fits"}, QDir::Files).size(), 1);
    QVERIFY(!QDir(QDir(st.sessionDir).filePath("sharpened")).exists());
    const QString logText = readTextFile(QDir(st.sessionDir).filePath("timelapse.txt"));
    QVERIFY2(logText.contains("stop_reason: the program closed"), qPrintable(logText));
}

// Issue 3: the event preview GIF runs on the evidence writer's thread, so
// FFmpeg is stopped once its time is up.
void TimelapseTests::eventPreviewGifStopsFfmpegAtTimeLimit()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    std::vector<QImage> frames;
    for (int i = 0; i < 10; ++i)
    {
        QImage img(256, 256, QImage::Format_RGB888);
        img.fill(QColor(20 * i, 40, 200 - 10 * i));
        frames.push_back(img);
    }
    const QString gifPath = tmp.filePath("clip/04_event_preview.gif");

    EventPreviewGifOptions options;
    options.timeoutMs = 1; // Already over by the time FFmpeg has started
    QString error;
    QVERIFY(!encodeEventPreviewGif(frames, gifPath, options, error));
    QVERIFY2(error.contains("FFmpeg did not finish within"), qPrintable(error));
    QVERIFY(!QFileInfo::exists(gifPath));
    QVERIFY(QDir(tmp.filePath("clip")).entryList({"*.tmp.gif"}, QDir::Files | QDir::Hidden).isEmpty());

    // The normal limit leaves room for the real encode.
    options.timeoutMs = 30000;
    QVERIFY2(encodeEventPreviewGif(frames, gifPath, options, error), qPrintable(error));
    QVERIFY(checkFileHasGifSignature(gifPath));
}

// Feature-36: the time-lapse's video is fragmented and flushed as it goes, so
// a night cut short by a crash or a power cut still plays up to its last
// fragment (a keyframe every 10 frames).
void TimelapseTests::anUnclosedVideoStillPlays()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    Mp4Stream stream;
    QString error;
    const QString path = QDir(tmp.path()).filePath("open.mp4");
    QVERIFY2(stream.open(path, 320, 240, 25, error), qPrintable(error));
    for (int i = 0; i < 35; ++i)
    {
        QImage image(320, 240, QImage::Format_RGB888);
        image.fill(QColor(i * 7, 100, 200 - i * 5));
        QVERIFY2(stream.write(image, error), qPrintable(error));
    }
    // A copy of the file as it is on disk while FFmpeg still runs.
    const QString copy = QDir(tmp.path()).filePath("copy.mp4");
    int decoded = 0;
    for (int attempt = 0; attempt < 20 && decoded < 30; ++attempt)
    {
        QThread::msleep(250);
        QFile::remove(copy);
        QVERIFY(QFile::copy(path, copy));
        QProcess probe;
        probe.setProgram(findFfmpegExecutable());
        probe.setArguments({"-v", "info", "-i", copy, "-map", "0:v", "-f", "null", "-"});
        probe.start();
        QVERIFY(probe.waitForFinished(10000));
        const QByteArray out = probe.readAllStandardError();
        QRegularExpressionMatchIterator frames = QRegularExpression(R"(frame=\s*(\d+))").globalMatch(QString::fromUtf8(out));
        while (probe.exitCode() == 0 && frames.hasNext()) decoded = frames.next().captured(1).toInt();
    }
    QVERIFY2(decoded >= 30, qPrintable(QString::number(decoded)));
    QVERIFY(stream.close(error));
    QVERIFY(decodeWithFfmpeg(path));
}

void TimelapseTests::qualityFilterModesAndManualOverrides()
{
    // Simulate a 15-stack session whose sharpness drifts down gradually (1.0 -> 0.52)
    // as altitude/shadows change, plus one sudden cloud dip at index 7 (0.15).
    const std::vector<double> qs = {
        1.00, 0.97, 0.94, 0.90, 0.87,
        0.84, 0.80, 0.15, 0.75, 0.72,
        0.68, 0.64, 0.60, 0.56, 0.52
    };

    // 1. Local rolling median at 75%: drops ONLY the sudden cloud dip (index 7),
    // preserving the smoothly drifting late-session stacks.
    VideoToneSettings localTone;
    localTone.qualityFilterMode = QualityFilterMode::LocalMedian;
    localTone.minQualityRatio = 0.75;
    const auto localDec = evaluateStackQualityFilter(qs, localTone);
    QCOMPARE(localDec.size(), qs.size());
    for (size_t i = 0; i < qs.size(); ++i)
        QCOMPARE(localDec[i].kept, i != 7);

    // 2. Global session median at 75% (median = 0.75, cutoff = 0.5625):
    // drops index 7 AND the healthy low-altitude tail (indices 13, 14).
    VideoToneSettings globalTone;
    globalTone.qualityFilterMode = QualityFilterMode::GlobalMedian;
    globalTone.minQualityRatio = 0.75;
    const auto globalDec = evaluateStackQualityFilter(qs, globalTone);
    QVERIFY(!globalDec[7].kept);
    QVERIFY(!globalDec[13].kept);
    QVERIFY(!globalDec[14].kept);
    QVERIFY(globalDec[0].kept);

    // 3. Keep sharpest 60% of 15 stacks -> ceil(9.0) = 9 kept, 6 dropped.
    VideoToneSettings pctTone;
    pctTone.qualityFilterMode = QualityFilterMode::KeepBestPct;
    pctTone.keepBestPercent = 60.0;
    const auto pctDec = evaluateStackQualityFilter(qs, pctTone);
    int pctKept = 0;
    for (const auto& d : pctDec) if (d.kept) ++pctKept;
    QCOMPARE(pctKept, 9);
    QVERIFY(pctDec[0].kept && !pctDec[7].kept && !pctDec[14].kept);

    // 4. Manual overrides: force-keep index 7 and force-drop index 0.
    std::vector<std::optional<bool>> overrides(qs.size());
    overrides[7] = true;
    overrides[0] = false;
    const auto ovDec = evaluateStackQualityFilter(qs, localTone, overrides);
    QVERIFY(ovDec[7].kept && ovDec[7].overridden);
    QVERIFY(!ovDec[0].kept && ovDec[0].overridden);

    // 5. Safety guard: even if every stack is overridden to drop, the single sharpest stays kept.
    std::vector<std::optional<bool>> dropAll(qs.size(), false);
    const auto safeDec = evaluateStackQualityFilter(qs, localTone, dropAll);
    int safeKept = 0;
    for (const auto& d : safeDec) if (d.kept) ++safeKept;
    QCOMPARE(safeKept, 1);
    QVERIFY(safeDec[0].kept);

    // 6. Profile JSON round-trip preserves qualityFilterMode and keepBestPercent.
    QTemporaryDir tmp;
    const QString profPath = tmp.filePath("profile.json");
    QString err;
    QVERIFY(saveProfileJson(profPath, SharpeningSettings{}, pctTone, err));
    SharpeningSettings ls;
    VideoToneSettings lv;
    QVERIFY(loadProfileJson(profPath, ls, lv, err));
    QCOMPARE(lv.qualityFilterMode, QualityFilterMode::KeepBestPct);
    QCOMPARE(lv.keepBestPercent, 60.0);
}

// Feature-87: absolute-minimum quality filter, manual overrides, the safety
// stack and the profile JSON fields of the absolute filter.
void TimelapseTests::absoluteQualityFilterAndProfileRoundTrip()
{
    const std::vector<double> qs = {1.00, 0.97, 0.78, 0.61, 0.55, 0.30};
    VideoToneSettings tone;
    tone.qualityFilterMode = QualityFilterMode::AbsoluteMinimum;
    tone.minQualityAbsolute = 0.60;
    const auto decisions = evaluateStackQualityFilter(qs, tone);
    QCOMPARE(decisions.size(), qs.size());
    for (size_t i = 0; i < qs.size(); ++i)
    {
        QCOMPARE(decisions[i].kept, qs[i] >= 0.60);
        QCOMPARE(decisions[i].referenceQuality, 0.60);
    }
    // The threshold is inclusive.
    tone.minQualityAbsolute = 0.55;
    QVERIFY(evaluateStackQualityFilter(qs, tone)[4].kept);
    tone.minQualityAbsolute = 0.61001;
    QVERIFY(!evaluateStackQualityFilter(qs, tone)[3].kept);
    QVERIFY(evaluateStackQualityFilter(qs, tone)[2].kept);
    // Manual overrides win and set the overridden flag.
    tone.minQualityAbsolute = 0.60;
    std::vector<std::optional<bool>> overrides(qs.size());
    overrides[5] = true;
    overrides[0] = false;
    const auto overridden = evaluateStackQualityFilter(qs, tone, overrides);
    QVERIFY(overridden[5].kept && overridden[5].overridden);
    QVERIFY(!overridden[0].kept && overridden[0].overridden);
    QCOMPARE(overridden[5].referenceQuality, 0.60);
    // If the threshold drops every stack, the single sharpest stays kept.
    tone.minQualityAbsolute = 10.0;
    const auto high = evaluateStackQualityFilter(qs, tone);
    int kept = 0;
    for (const auto& d : high) kept += d.kept ? 1 : 0;
    QCOMPARE(kept, 1);
    QVERIFY(high[0].kept);

    // Profile JSON round trip for the new fields; older profiles default them.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString path = tmp.filePath("profile.json");
    SharpeningSettings sharp;
    sharp.deconvolution = DeconvolutionMethod::LucyRichardson;
    sharp.psfSigma = 1.25;
    VideoToneSettings stored = tone;
    stored.minQualityAbsolute = 0.625;
    QString error;
    QVERIFY2(saveProfileJson(path, sharp, stored, error), qPrintable(error));
    SharpeningSettings loadedSharp;
    VideoToneSettings loadedTone;
    QVERIFY2(loadProfileJson(path, loadedSharp, loadedTone, error), qPrintable(error));
    QCOMPARE(loadedSharp.psfSigma, 1.25);
    QCOMPARE(loadedTone.qualityFilterMode, QualityFilterMode::AbsoluteMinimum);
    QCOMPARE(loadedTone.minQualityAbsolute, 0.625);
    // A profile written before Feature-87 keeps its earlier behaviour.
    QJsonObject root = QJsonDocument::fromJson(readBytes(path)).object();
    QJsonObject video = root["video"].toObject();
    video.remove("minQualityAbsolute");
    video.remove("qualityFilterMode");
    video["minQualityRatio"] = 0.0;
    root["video"] = video;
    QJsonObject sharpening = root["sharpening"].toObject();
    QJsonObject deconv = sharpening["deconvolution"].toObject();
    deconv["matchBestBlurSize"] = true;
    sharpening["deconvolution"] = deconv;
    root["sharpening"] = sharpening;
    { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate)); f.write(QJsonDocument(root).toJson()); }
    QVERIFY2(loadProfileJson(path, loadedSharp, loadedTone, error), qPrintable(error));
    QCOMPARE(loadedTone.qualityFilterMode, QualityFilterMode::LocalMedian);
    QCOMPARE(loadedTone.minQualityAbsolute, 0.0);
    // Negative thresholds are invalid.
    VideoToneSettings bad = stored;
    bad.minQualityAbsolute = -1.0;
    QVERIFY(!bad.valid());
}

void TimelapseTests::serTimelapseExportLinearAndStretchedWithTimestamps()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString fitsDir = tmp.filePath("mono_stacks");
    QVERIFY(QDir().mkpath(fitsDir));

    const auto t0 = std::chrono::system_clock::time_point(std::chrono::seconds{1795300000});
    for (int i = 0; i < 3; ++i)
    {
        FitsImage img;
        img.width = 64;
        img.height = 48;
        img.channels = 1;
        img.pixels.resize(static_cast<size_t>(img.width) * img.height);
        // Unclipped linear range [0.10, 0.50] so stretched vs. linear are cleanly distinct.
        for (int y = 0; y < img.height; ++y)
            for (int x = 0; x < img.width; ++x)
                img.pixels[static_cast<size_t>(y) * img.width + x] =
                    0.10f + 0.40f * static_cast<float>(x) / static_cast<float>(img.width - 1);
        img.meta.dateObs = t0 + std::chrono::seconds{i * 60};
        img.meta.camera = "ASI120MM";
        img.meta.telescope = "C9.25";
        img.meta.qualityScore = 0.01 + 0.001 * i;
        QString err;
        QVERIFY2(writeFitsFloat(QDir(fitsDir).filePath(QString("%1.fits").arg(i + 1, 4, 10, QChar('0'))), img, err),
            qPrintable(err));
    }

    // 1. SER-only export (no FFmpeg needed), linear 16-bit mono default.
    VideoToneSettings linearTone;
    linearTone.writeMp4 = false;
    linearTone.writeGif = false;
    linearTone.writeSer = true;
    linearTone.stretchSer = false;
    linearTone.brightnessMode = BrightnessLevellingMode::Off;
    const QString linOut = tmp.filePath("out_linear");
    const TimelapseExportResult linRes = exportTimelapseFromFits(fitsDir, linOut, linearTone);
    QVERIFY2(linRes.ok, qPrintable(linRes.error));
    QVERIFY(linRes.mp4Path.isEmpty() && linRes.gifPath.isEmpty());
    QVERIFY(QFileInfo::exists(linRes.serPath));
    QCOMPARE(linRes.stacksUsed, 3);

    SerReader linReader;
    std::string serErr;
    QVERIFY2(linReader.open(std::filesystem::path(linRes.serPath.toStdWString()), 12.0, serErr), serErr.c_str());
    QCOMPARE(linReader.frameCount(), 3);
    QVERIFY(linReader.hasFrameTimes());
    QCOMPARE(linReader.instrument(), std::string("ASI120MM"));
    QCOMPARE(linReader.frameTime(0), t0);
    QCOMPARE(linReader.frameTime(2), t0 + std::chrono::seconds{120});
    Frame linFrame;
    linFrame.data.resize(linReader.frameBytes());
    QVERIFY2(linReader.readFrame(0, linFrame, serErr), serErr.c_str());
    QCOMPARE(linFrame.width, 64);
    QCOMPARE(linFrame.height, 48);
    QCOMPARE(linFrame.format, PixelFormat::Mono16);
    QCOMPARE(linFrame.significantBits, 16);
    const uint16_t* linPx = reinterpret_cast<const uint16_t*>(linFrame.data.data());
    // Linear x=0 -> ~0.10 * 65535 (~6554), x=63 -> ~0.50 * 65535 (~32768).
    QVERIFY(linPx[0] > 5500 && linPx[0] < 7500);
    QVERIFY(linPx[63] > 31500 && linPx[63] < 34000);

    // Undated FITS stacks keep playback cadence without acquiring a capture date.
    const QString undatedDir = tmp.filePath("undated");
    QVERIFY(QDir().mkpath(undatedDir));
    for (int i = 1; i <= 3; ++i)
    {
        const auto name = QString("%1.fits").arg(i, 4, 10, QChar('0'));
        FitsImage stack;
        QString error;
        QVERIFY2(readFitsFloat(QDir(fitsDir).filePath(name), stack, error), qPrintable(error));
        stack.meta.dateAvg = stack.meta.dateObs;
        stack.meta.dateObs = {};
        QVERIFY2(writeFitsFloat(QDir(undatedDir).filePath(name), stack, error), qPrintable(error));
    }
    auto undatedTone = linearTone;
    undatedTone.fps = 4;
    const auto undated = exportTimelapseFromFits(undatedDir, tmp.filePath("out_undated"), undatedTone);
    QVERIFY2(undated.ok, qPrintable(undated.error));
    SerReader undatedReader;
    QVERIFY2(undatedReader.open(std::filesystem::path(undated.serPath.toStdWString()), 30, serErr), serErr.c_str());
    QVERIFY(!undatedReader.hasAbsoluteTime());
    QCOMPARE(undatedReader.frameTime(1) - undatedReader.frameTime(0), std::chrono::milliseconds{250});

    // 2. Stretched 16-bit mono SER matching MP4 auto-stretch.
    VideoToneSettings stretchTone = linearTone;
    stretchTone.stretchSer = true;
    stretchTone.autoStretch = true;
    const QString strOut = tmp.filePath("out_stretched");
    const TimelapseExportResult strRes = exportTimelapseFromFits(fitsDir, strOut, stretchTone);
    QVERIFY2(strRes.ok, qPrintable(strRes.error));
    SerReader strReader;
    QVERIFY2(strReader.open(std::filesystem::path(strRes.serPath.toStdWString()), 12.0, serErr), serErr.c_str());
    Frame strFrame;
    strFrame.data.resize(strReader.frameBytes());
    QVERIFY2(strReader.readFrame(0, strFrame, serErr), serErr.c_str());
    const uint16_t* strPx = reinterpret_cast<const uint16_t*>(strFrame.data.data());
    // Auto-stretch maps ~0.10 -> near 0 and ~0.50 -> near 65535.
    QVERIFY(strPx[0] < 1000);
    QVERIFY(strPx[63] > 64000);

    // 3. Colour (3-channel) FITS stacks export as RGB888 SER.
    const QString rgbDir = tmp.filePath("rgb_stacks");
    QVERIFY(QDir().mkpath(rgbDir));
    FitsImage rgb;
    rgb.width = 32;
    rgb.height = 24;
    rgb.channels = 3;
    rgb.pixels.resize(static_cast<size_t>(rgb.width) * rgb.height * 3, 0.5f);
    rgb.meta.dateObs = t0;
    rgb.meta.qualityScore = 0.02;
    QString err;
    QVERIFY(writeFitsFloat(QDir(rgbDir).filePath("0001.fits"), rgb, err));
    const TimelapseExportResult rgbRes = exportTimelapseFromFits(rgbDir, tmp.filePath("out_rgb"), linearTone);
    QVERIFY2(rgbRes.ok, qPrintable(rgbRes.error));
    SerReader rgbReader;
    QVERIFY2(rgbReader.open(std::filesystem::path(rgbRes.serPath.toStdWString()), 12.0, serErr), serErr.c_str());
    QCOMPARE(rgbReader.frameCount(), 1);
    Frame rgbFrame;
    rgbFrame.data.resize(rgbReader.frameBytes());
    QVERIFY2(rgbReader.readFrame(0, rgbFrame, serErr), serErr.c_str());
    QCOMPARE(rgbFrame.format, PixelFormat::RGB888);

    // 4. Profile JSON round-trip preserves writeSer and stretchSer.
    const QString profPath = tmp.filePath("ser_profile.json");
    QVERIFY(saveProfileJson(profPath, SharpeningSettings{}, stretchTone, err));
    SharpeningSettings ls;
    VideoToneSettings lv;
    QVERIFY(loadProfileJson(profPath, ls, lv, err));
    QVERIFY(lv.writeSer && lv.stretchSer && !lv.writeMp4 && !lv.writeGif);
}

void TimelapseTests::realignStacksWithAFeatureBoxAndAWholeSession()
{
    const int w = 256, h = 256;
    const auto refField = makeLunarCraterField(w, h);
    FitsImage ref;
    ref.width = w;
    ref.height = h;
    ref.channels = 1;
    ref.pixels = refField;
    ref.meta.targetPreset = "moon";

    // 1. Feature box with rotation enabled recovers shift + rotation despite heavy moving shadow outside box.
    {
        auto movField = warpFloatField(refField, w, h, 9.5, -7.25, 4.5);
        for (int y = 140; y < h; ++y)
            for (int x = 0; x < 120; ++x)
                movField[static_cast<size_t>(y) * w + x] *= 0.15f;
        FitsImage mov = ref;
        mov.pixels = std::move(movField);

        const QRect box(124, 28, 96, 96);
        const SessionAlignResult res = realignStackToReference(mov, ref, alignWith(StackRealignMode::FeatureBox, /*allowRotation=*/true, box));
        QVERIFY(!res.usedFallback);
        QVERIFY2(std::abs(res.rotationDeg - (-4.5)) < 0.6,
            qPrintable(QString("FeatureBox rot=%1 shift=(%2,%3)").arg(res.rotationDeg).arg(res.shiftX).arg(res.shiftY)));
        QVERIFY(std::abs(res.aligned.meta.rotationDeg - res.rotationDeg) < 1e-6);
        double sqErr = 0.0;
        int n = 0;
        for (int y = box.top() + 8; y < box.bottom() - 8; ++y)
        {
            for (int x = box.left() + 8; x < box.right() - 8; ++x)
            {
                const double d = res.aligned.pixels[static_cast<size_t>(y) * w + x]
                               - ref.pixels[static_cast<size_t>(y) * w + x];
                sqErr += d * d;
                ++n;
            }
        }
        const double rms = std::sqrt(sqErr / std::max(1, n));
        QVERIFY2(rms < 0.025, qPrintable(QString("FeatureBox rms=%1").arg(rms)));
    }

    // 2. Feature box shift-only (allowRotation = false) keeps rotation strictly 0 and recovers sub-pixel shift.
    {
        FitsImage mov = ref;
        mov.pixels = warpFloatField(refField, w, h, 11.25, -6.5, 0.0);
        const QRect box(116, 40, 96, 96);
        const SessionAlignResult res = realignStackToReference(mov, ref, alignWith(StackRealignMode::FeatureBox, /*allowRotation=*/false, box));
        QVERIFY(!res.usedFallback);
        QCOMPARE(res.rotationDeg, 0.0);
        QVERIFY2(std::abs(res.shiftX - (-11.25)) < 0.45 && std::abs(res.shiftY - 6.5) < 0.45,
            qPrintable(QString("FeatureBox shift-only=(%1,%2)").arg(res.shiftX).arg(res.shiftY)));
    }

    // 3. End-to-end resharpenTimelapseSession with RealignOptions:
    //    non-destructive, optional saveAlignedStacks, and dropped stack excluded from commonOverlap.
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString sessionDir = tmp.filePath("session");
        const QString stacksDir = QDir(sessionDir).filePath("stacks");
        QVERIFY(QDir().mkpath(stacksDir));

        auto writeStack = [&](const QString& name, const std::vector<float>& pix, double q) {
            FitsImage img = ref;
            img.pixels = pix;
            img.meta.qualityScore = q;
            QString err;
            QVERIFY2(writeFitsFloat(QDir(stacksDir).filePath(name), img, err), qPrintable(err));
        };
        writeStack("stack_0001.fits", refField, 1.0);
        writeStack("stack_0002.fits", warpFloatField(refField, w, h, 6.0, -5.0, 4.0), 0.95);
        // Dropped low-quality stack shifted far away: must NOT shrink commonOverlap!
        writeStack("stack_0003.fits", warpFloatField(refField, w, h, 42.0, 42.0, 12.0), 0.10);

        const QString origStack2 = QDir(stacksDir).filePath("stack_0002.fits");
        const QDateTime origMtime = QFileInfo(origStack2).lastModified();

        SharpeningSettings sharp = sharpeningForPreset(SharpeningPreset::Mild);
        sharp.profileName = "RealignTest";
        VideoToneSettings tone;
        tone.writeMp4 = false;
        tone.writeGif = false;
        tone.writeSer = true;
        tone.cropToOverlap = true;
        tone.qualityFilterMode = QualityFilterMode::KeepBestPct;
        tone.keepBestPercent = 66.0; // Keeps 2 of 3 (drops stack_0003.fits).

        RealignOptions opts;
        opts.alignment.mode = StackRealignMode::Tiles;
        opts.referenceFileName = "stack_0001.fits";
        opts.saveAlignedStacks = false;

        QString outDir1;
        const TimelapseExportResult r1 = resharpenTimelapseSession(
            sessionDir, {}, sharp, tone, /*rebuildVideoOnly=*/false, outDir1, {}, nullptr, {}, opts);
        QVERIFY2(r1.ok, qPrintable(r1.error));
        QCOMPARE(r1.stacksUsed, 2);
        QCOMPARE(r1.stacksDropped, 1);
        QVERIFY(QFileInfo(outDir1).fileName().startsWith("realigned_"));
        QVERIFY(QDir(QDir(outDir1).filePath("sharpened")).exists());
        QVERIFY(!QDir(QDir(outDir1).filePath("stacks")).exists());
        QCOMPARE(QFileInfo(origStack2).lastModified(), origMtime);

        // Verify persisted overlap excludes the dropped stack's huge 42 px shift.
        SharpeningSettings ls;
        VideoToneSettings lv;
        std::optional<QRect> savedOv;
        QString pErr;
        QVERIFY2(loadProfileJson(QDir(outDir1).filePath("sharpening_profile.json"), ls, lv, pErr, &savedOv),
            qPrintable(pErr));
        QVERIFY(savedOv.has_value() && savedOv->isValid());
        QVERIFY2(savedOv->width() >= 200 && savedOv->height() >= 200,
            qPrintable(QString("overlap unexpectedly shrunk to %1x%2").arg(savedOv->width()).arg(savedOv->height())));

        // Run again with saveAlignedStacks = true and Feature-91 custom point spacing/size
        // and verify unsharpened aligned FITS are saved with updated headers.
        opts.saveAlignedStacks = true;
        opts.alignment.pointSpacing = 32;
        opts.alignment.rectangleSize = 32;
        QString outDir2;
        const TimelapseExportResult r2 = resharpenTimelapseSession(
            sessionDir, {}, sharp, tone, /*rebuildVideoOnly=*/false, outDir2, {}, nullptr, {}, opts);
        QVERIFY2(r2.ok, qPrintable(r2.error));
        const QDir savedStacksDir(QDir(outDir2).filePath("stacks"));
        QCOMPARE(savedStacksDir.entryList({"*.fits"}, QDir::Files).size(), 3);
        FitsImage aligned2;
        QString rErr;
        QVERIFY2(readFitsFloat(savedStacksDir.filePath("stack_0002.fits"), aligned2, rErr), qPrintable(rErr));
        QVERIFY2(std::abs(aligned2.meta.rotationDeg - (-4.0)) < 0.5,
            qPrintable(QString("saved stack_0002 ALIGNROT=%1").arg(aligned2.meta.rotationDeg)));
    }
}

// Feature-87: an exclusion rectangle hides a moving-shadow area from the
// alignment points, while the remaining points still align.
void TimelapseTests::realignExclusionZoneSkipsShadowArea()
{
    const int w = 256, h = 256;
    const auto refField = makeLunarCraterField(w, h);
    FitsImage ref;
    ref.width = w;
    ref.height = h;
    ref.channels = 1;
    ref.pixels = refField;
    ref.meta.targetPreset = "moon";
    FitsImage mov = ref;
    mov.pixels = warpFloatField(refField, w, h, 8.0, -6.0, 4.0);
    const SessionAlignResult full = realignStackToReference(mov, ref, alignWith(StackRealignMode::Tiles));
    QVERIFY2(!full.keptSavedAlignment && full.totalPoints > 0,
        qPrintable(QString("full points=%1 inliers=%2").arg(full.totalPoints).arg(full.inliers)));
    // A zone in the upper-left hides several of the alignment points.
    const QRect zone(24, 24, 96, 96);
    const SessionAlignResult excluded = realignStackToReference(mov, ref, alignWith(StackRealignMode::Tiles, true, {}, zone));
    QVERIFY2(!excluded.keptSavedAlignment && excluded.totalPoints > 0 && excluded.totalPoints < full.totalPoints,
        qPrintable(QString("full=%1 excluded=%2").arg(full.totalPoints).arg(excluded.totalPoints)));
    QVERIFY(excluded.inliers >= excluded.pointsNeeded && excluded.inliers <= excluded.totalPoints);
    QVERIFY2(std::abs(excluded.rotationDeg - (-4.0)) < 0.6
            && std::abs(excluded.shiftX - (-8.0)) < 0.8 && std::abs(excluded.shiftY - 6.0) < 0.8,
        qPrintable(QString("rot=%1 shift=(%2,%3) pts=%4/%5").arg(excluded.rotationDeg)
            .arg(excluded.shiftX).arg(excluded.shiftY).arg(excluded.inliers).arg(excluded.totalPoints)));
    // Hiding the whole frame leaves no points: the stack stays as it was saved.
    const SessionAlignResult none = realignStackToReference(mov, ref, alignWith(StackRealignMode::Tiles, true, {}, QRect(0, 0, w, h)));
    QVERIFY(none.keptSavedAlignment && none.totalPoints == 0 && none.aligned.pixels == mov.pixels);
    // The exclusion zone does not change Feature box or shift-only behaviour.
    const QRect box(116, 40, 96, 96);
    const SessionAlignResult boxed = realignStackToReference(mov, ref, alignWith(StackRealignMode::FeatureBox, /*allowRotation=*/true, box, zone));
    QVERIFY(!boxed.usedFallback);
}

// Feature-91: automatic alignment points expose their spacing and square
// rectangle size, skip the exclusion zone, and return their patches for display.
void TimelapseTests::automaticAlignmentPointOptions()
{
    const int w = 320, h = 320;
    const std::vector<float> field = makeLunarCraterField(w, h);
    FitsImage ref;
    ref.width = w;
    ref.height = h;
    ref.channels = 1;
    ref.pixels = field;
    ref.meta.targetPreset = "moon";

    const std::vector<QRect> automatic = controlSquares(ref);
    QVERIFY2(automatic.size() >= 9, qPrintable(QString("automatic points=%1").arg(automatic.size())));
    const QRect imageRect(0, 0, w, h);
    for (const QRect& r : automatic)
    {
        QCOMPARE(r.width(), r.height());
        QCOMPARE(r.width(), 40);
        QVERIFY(imageRect.contains(r));
    }

    // An explicit rectangle size sets every square patch; an odd size rounds down.
    const std::vector<QRect> small = controlSquares(ref, {}, 0, 24);
    QVERIFY(small.size() >= 4);
    for (const QRect& r : small)
    {
        QCOMPARE(r.width(), 24);
        QCOMPARE(r.height(), 24);
    }
    const std::vector<QRect> odd = controlSquares(ref, {}, 0, 33);
    QVERIFY(!odd.empty());
    for (const QRect& r : odd) QCOMPARE(r.width(), 32);

    // A wider spacing gives fewer points; a very fine spacing is capped.
    const std::vector<QRect> sparse = controlSquares(ref, {}, 48, 32);
    QVERIFY2(sparse.size() >= 4 && sparse.size() < automatic.size(),
        qPrintable(QString("sparse=%1 automatic=%2").arg(sparse.size()).arg(automatic.size())));
    for (const QRect& r : sparse) QCOMPARE(r.width(), 32);
    const std::vector<QRect> dense = controlSquares(ref, {}, 4, 16);
    QVERIFY2(dense.size() > sparse.size() && dense.size() <= static_cast<size_t>(StackAlignment::kMaxPoints),
        qPrintable(QString("dense=%1 sparse=%2").arg(dense.size()).arg(sparse.size())));
    for (const QRect& r : dense) QCOMPARE(r.width(), 16);

    // The exclusion zone removes every patch that overlaps it.
    const QRect zone(24, 24, 112, 112);
    const std::vector<QRect> zoned = controlSquares(ref, zone);
    QVERIFY2(zoned.size() < automatic.size(), qPrintable(QString("zoned=%1 automatic=%2").arg(zoned.size()).arg(automatic.size())));
    for (const QRect& r : zoned) QVERIFY(!r.intersects(zone));

    // Alignment uses the same point layout and reports the matched source patches.
    FitsImage mov = ref;
    mov.pixels = warpFloatField(field, w, h, -3.0, 2.0, -2.0);
    const SessionAlignResult custom = realignStackToReference(mov, ref, alignWith(StackRealignMode::Tiles, true, {}, {}, 32, 32));
    QVERIFY2(!custom.keptSavedAlignment, qPrintable(QString("points=%1 inliers=%2").arg(custom.totalPoints).arg(custom.inliers)));
    QCOMPARE(custom.totalPoints, static_cast<int>(controlSquares(ref, {}, 32, 32).size()));
    QCOMPARE(custom.points.used(), custom.inliers);
    QCOMPARE(custom.points.side, 32);
    QVERIFY2(std::abs(custom.rotationDeg - 2.0) < 0.6
            && std::abs(custom.shiftX - 3.0) < 0.8 && std::abs(custom.shiftY - (-2.0)) < 0.8,
        qPrintable(QString("rot=%1 shift=(%2,%3)").arg(custom.rotationDeg).arg(custom.shiftX).arg(custom.shiftY)));
    const SessionAlignResult zonedAlign = realignStackToReference(mov, ref, alignWith(StackRealignMode::Tiles, true, {}, zone, 32, 32));
    QCOMPARE(zonedAlign.totalPoints, static_cast<int>(controlSquares(ref, zone, 32, 32).size()));
}

void TimelapseTests::realignUnderHeavyCloudReopenAndCorruptProfile()
{
    const int w = 256, h = 256;
    const auto refField = makeLunarCraterField(w, h);
    FitsImage ref;
    ref.width = w;
    ref.height = h;
    ref.channels = 1;
    ref.pixels = refField;
    ref.meta.targetPreset = "moon";

    // 1. Heavy cloud blanking >65% of the frame: the alignment must stay finite
    //    and bounded (never produce NaN or wild rotation spikes).
    {
        auto movField = warpFloatField(refField, w, h, 6.0, -4.0, 2.5);
        for (int y = 0; y < 175; ++y)
            for (int x = 0; x < w; ++x)
                movField[static_cast<size_t>(y) * w + x] = 0.02f;
        FitsImage mov = ref;
        mov.pixels = std::move(movField);

        const SessionAlignResult res = realignStackToReference(mov, ref, alignWith(StackRealignMode::Tiles));
        QVERIFY(std::isfinite(res.shiftX) && std::isfinite(res.shiftY) && std::isfinite(res.rotationDeg));
        QVERIFY2(std::abs(res.rotationDeg) <= 15.0,
            qPrintable(QString("heavy cloud wild rotation=%1").arg(res.rotationDeg)));
        QCOMPARE(res.aligned.pixels.size(), ref.pixels.size());
        for (float px : res.aligned.pixels) QVERIFY(std::isfinite(px));
    }

    // 2. FeatureBox completely covered by flat cloud: degrades cleanly without NaN/crash.
    {
        FitsImage mov = ref;
        std::fill(mov.pixels.begin(), mov.pixels.end(), 0.05f);
        const QRect box(96, 64, 80, 80);
        const SessionAlignResult res = realignStackToReference(mov, ref, alignWith(StackRealignMode::FeatureBox, /*allowRotation=*/true, box));
        QVERIFY(std::isfinite(res.shiftX) && std::isfinite(res.shiftY) && std::isfinite(res.rotationDeg));
        QVERIFY(res.usedFallback || std::abs(res.rotationDeg) <= 15.0);
        QCOMPARE(res.aligned.pixels.size(), ref.pixels.size());
    }

    // 3. Chained Re-sharpen re-open: saveAlignedStacks=true produces a folder whose
    //    stacks/ can be re-opened cleanly in a second Re-sharpen pass without re-aligning.
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString sessionDir = tmp.filePath("session");
        const QString stacksDir = QDir(sessionDir).filePath("stacks");
        QVERIFY(QDir().mkpath(stacksDir));

        auto writeStack = [&](const QString& name, const std::vector<float>& pix) {
            FitsImage img = ref;
            img.pixels = pix;
            img.meta.qualityScore = 0.9;
            QString err;
            QVERIFY2(writeFitsFloat(QDir(stacksDir).filePath(name), img, err), qPrintable(err));
        };
        writeStack("stack_0001.fits", refField);
        writeStack("stack_0002.fits", warpFloatField(refField, w, h, 5.0, -3.5, 3.0));

        SharpeningSettings sharp = sharpeningForPreset(SharpeningPreset::Mild);
        VideoToneSettings tone;
        tone.writeMp4 = false;
        tone.writeGif = false;
        tone.writeSer = true;
        tone.cropToOverlap = true;

        RealignOptions opts;
        opts.alignment.mode = StackRealignMode::Tiles;
        opts.referenceFileName = "stack_0001.fits";
        opts.saveAlignedStacks = true;

        QString alignedRunDir;
        const TimelapseExportResult r1 = resharpenTimelapseSession(
            sessionDir, {}, sharp, tone, /*rebuildVideoOnly=*/false, alignedRunDir, {}, nullptr, {}, opts);
        QVERIFY2(r1.ok, qPrintable(r1.error));
        QCOMPARE(r1.stacksUsed, 2);

        // Second pass directly on alignedRunDir with no re-alignment and stronger sharpening.
        SharpeningSettings stronger = sharp;
        stronger.amount = 0.9;
        QString secondRunDir;
        const TimelapseExportResult r2 = resharpenTimelapseSession(
            alignedRunDir, {}, stronger, tone, /*rebuildVideoOnly=*/false, secondRunDir, {}, nullptr, {}, RealignOptions{});
        QVERIFY2(r2.ok, qPrintable(r2.error));
        QCOMPARE(r2.stacksUsed, 2);
        QVERIFY(QFileInfo::exists(QDir(secondRunDir).filePath("timelapse.ser")));
    }

    // 4. Corrupt / missing sharpening_profile.json fails gracefully without crashing.
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        SharpeningSettings ls;
        VideoToneSettings lv;
        QString err;
        QVERIFY(!loadProfileJson(tmp.filePath("does_not_exist.json"), ls, lv, err));
        QVERIFY(!err.isEmpty());

        for (const QByteArray& bad : {QByteArray(), QByteArray("{truncated"), QByteArray("[1, 2, 3]"), QByteArray("null")})
        {
            const QString p = tmp.filePath("bad.json");
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(bad);
            f.close();
            err.clear();
            QVERIFY(!loadProfileJson(p, ls, lv, err));
            QVERIFY(!err.isEmpty());
        }
    }
}

void TimelapseTests::autoStretchNeutralizesAdditiveBlueSkyWithoutWashingOutRedPlanet()
{
    const int w = 160, h = 120;
    const size_t n = static_cast<size_t>(w) * h;

    // 1. Daytime/twilight neutral Moon over an additive pale-blue sky (R=0.37, G=0.41, B=0.55).
    FitsImage dayMoon;
    dayMoon.width = w;
    dayMoon.height = h;
    dayMoon.channels = 3;
    dayMoon.pixels.resize(3 * n);
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const double r2 = std::pow((x - w * 0.65) / 48.0, 2) + std::pow((y - h * 0.55) / 48.0, 2);
            const float moon = r2 < 1.0 ? static_cast<float>(0.34 * (1.0 - 0.5 * r2)) : 0.0f;
            const size_t idx = static_cast<size_t>(y) * w + x;
            dayMoon.pixels[idx] = 0.37f + moon;
            dayMoon.pixels[n + idx] = 0.41f + moon;
            dayMoon.pixels[2 * n + idx] = 0.55f + moon;
        }
    }

    double black = 0.0, white = 1.0;
    std::array<double, 3> chBlack{0.0, 0.0, 0.0};
    computeAutoStretchLevels(dayMoon, black, white, {}, &chBlack);
    const QImage mappedMoon = toneMapFitsToImage(dayMoon, black, white, 1.0, 1.0, {}, 0,
        nullptr, BrightnessLevellingMode::Off, true, &chBlack);
    QCOMPARE(mappedMoon.format(), QImage::Format_RGB888);

    double sumR = 0.0, sumG = 0.0, sumB = 0.0;
    for (int y = 0; y < h; ++y)
    {
        const uint8_t* row = mappedMoon.constScanLine(y);
        for (int x = 0; x < w; ++x)
        {
            sumR += row[3 * x];
            sumG += row[3 * x + 1];
            sumB += row[3 * x + 2];
        }
    }
    const double meanR = sumR / n, meanG = sumG / n, meanB = sumB / n;
    // Additive blue sky is removed cleanly so R, G, B stay closely balanced (no neon blue cast).
    QVERIFY2(std::abs(meanR - meanB) < 6.0 && std::abs(meanR - meanG) < 6.0,
        qPrintable(QString("Daytime Moon should neutralize blue sky, got RGB=(%1, %2, %3)").arg(meanR).arg(meanG).arg(meanB)));

    // 1b. Manual stretch with neutralizeBackground=true must also keep daytime sky colour-neutral
    // instead of turning blue when the user raises Black level manually.
    VideoToneSettings manualTone;
    manualTone.autoStretch = false;
    manualTone.neutralizeBackground = true;
    manualTone.blackLevel = 0.37;
    manualTone.whiteLevel = 0.72;
    double manB = 0.0, manW = 1.0;
    std::array<double, 3> manChB{0.0, 0.0, 0.0};
    QVERIFY(resolveStretchLevels(dayMoon, manualTone, {}, manB, manW, manChB));
    const QImage manualMoon = toneMapFitsToImage(dayMoon, manB, manW, 1.0, 1.0, {}, 0,
        nullptr, BrightnessLevellingMode::Off, true, &manChB);
    double mR = 0.0, mG = 0.0, mB = 0.0;
    for (int y = 0; y < h; ++y)
    {
        const uint8_t* row = manualMoon.constScanLine(y);
        for (int x = 0; x < w; ++x) { mR += row[3 * x]; mG += row[3 * x + 1]; mB += row[3 * x + 2]; }
    }
    QVERIFY2(std::abs(mR / n - mB / n) < 6.0 && std::abs(mR / n - mG / n) < 6.0,
        qPrintable(QString("Manual stretch with neutralizeBackground should stay neutral, got RGB=(%1,%2,%3)")
            .arg(mR / n).arg(mG / n).arg(mB / n)));

    // With neutralizeBackground=false, raw linked stretch preserves the blue sky cast.
    manualTone.neutralizeBackground = false;
    QVERIFY(!resolveStretchLevels(dayMoon, manualTone, {}, manB, manW, manChB));
    const QImage rawMoon = toneMapFitsToImage(dayMoon, manB, manW, 1.0, 1.0, {}, 0);
    double rawR = 0.0, rawB = 0.0;
    for (int y = 0; y < h; ++y)
    {
        const uint8_t* row = rawMoon.constScanLine(y);
        for (int x = 0; x < w; ++x) { rawR += row[3 * x]; rawB += row[3 * x + 2]; }
    }
    QVERIFY(rawB / n > rawR / n + 40.0);

    // 2. Night-time red Mars disk on black sky must remain vividly red (shared span preserves colour ratios).
    FitsImage mars;
    mars.width = w;
    mars.height = h;
    mars.channels = 3;
    mars.pixels.resize(3 * n);
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const double r2 = std::pow((x - w * 0.5) / 28.0, 2) + std::pow((y - h * 0.5) / 28.0, 2);
            const float disk = r2 < 1.0 ? static_cast<float>(std::sqrt(1.0 - r2)) : 0.0f;
            const size_t idx = static_cast<size_t>(y) * w + x;
            mars.pixels[idx] = 0.01f + 0.85f * disk;
            mars.pixels[n + idx] = 0.01f + 0.42f * disk;
            mars.pixels[2 * n + idx] = 0.01f + 0.22f * disk;
        }
    }
    computeAutoStretchLevels(mars, black, white, {}, &chBlack);
    const QImage mappedMars = toneMapFitsToImage(mars, black, white, 1.0, 1.0, {}, 0,
        nullptr, BrightnessLevellingMode::Off, true, &chBlack);
    const QColor center = mappedMars.pixelColor(w / 2, h / 2);
    QVERIFY2(center.red() > 200 && center.red() > center.blue() * 2.5,
        qPrintable(QString("Mars must stay red, got RGB=(%1, %2, %3)").arg(center.red()).arg(center.green()).arg(center.blue())));
}

void TimelapseTests::moonAlignmentRejectsBogusRotationOnLowContrastSmallAnchor()
{
    // Simulate a low-contrast daytime Moon (640x480) with a small 133x124 anchor and a pure
    // translation of (+18, -12) px plus mild additive sky haze and gradient.
    const int w = 640, h = 480;
    const std::vector<float> base = makeLunarCraterField(w, h);
    auto makeLowContrast = [&](double dx, double dy, float haze) {
        FitsImage f;
        f.width = w;
        f.height = h;
        f.channels = 1;
        f.pixels.resize(static_cast<size_t>(w) * h);
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                const double v = sampleBilinear(base, w, h, x + dx, y + dy);
                // Low-contrast daytime compression (sky ~0.45, bright craters ~0.68).
                const double grad = 0.04 * (1.0 - static_cast<double>(y) / h);
                f.pixels[static_cast<size_t>(y) * w + x] = static_cast<float>(std::clamp(haze + grad + 0.35 * v, 0.0, 1.0));
            }
        }
        return f;
    };

    const FitsImage ref = makeLowContrast(0.0, 0.0, 0.44f);
    const FitsImage shifted = makeLowContrast(18.0, -12.0, 0.42f);
    const QRect smallAnchor(173, 308, 133, 124);

    const SessionAlignResult aligned = alignStackToReference(shifted, ref, TimelapsePreset::Moon, smallAnchor);
    QVERIFY2(std::abs(aligned.rotationDeg) < 1.0,
        qPrintable(QString("Unexpected rotation spin-out: %1 deg").arg(aligned.rotationDeg)));
    QVERIFY2(std::abs(aligned.shiftX - 18.0) < 1.5 && std::abs(aligned.shiftY - (-12.0)) < 1.5,
        qPrintable(QString("Unexpected shift: (%1, %2)").arg(aligned.shiftX).arg(aligned.shiftY)));
}

void TimelapseTests::waveletSharpeningAsinhAndDualRegionSaturnMoons()
{
    // 1. Settings JSON round-trip and backward compatibility with legacy profiles.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    SharpeningSettings s;
    s.preset = SharpeningPreset::Custom;
    s.method = SharpeningMethod::WaveletsAndUsm;
    s.radius = 1.6;
    s.amount = 0.5;
    s.threshold = 0.002;
    s.denoise = 0.1;
    s.waveletStrength = {0.8, 1.5, 0.9, 0.3};
    s.waveletDenoise = {0.35, 0.15, 0.05, 0.0};
    s.sharpenRegionOnly = true;
    s.profileName = "Saturn Moons";

    VideoToneSettings v;
    v.autoStretch = false;
    v.blackLevel = 0.0;
    v.whiteLevel = 0.95;
    v.stretchCurve = StretchCurve::Asinh;
    v.asinhStretch = 12.0;
    v.regionMaskMode = RegionMaskMode::ManualEllipse;
    v.autoMaskThreshold = 0.035;
    v.maskMarginPx = 10;
    v.maskFeatherPx = 18;
    v.manualRegion = QRect(70, 55, 100, 70);
    v.outerAsinhStretch = 220.0;
    v.outerGain = 4.5;
    v.outerBlackOffset = 0.004;
    v.outerDenoise = 0.25;

    QString err;
    const QString profPath = tmp.filePath("saturn_profile.json");
    QVERIFY2(saveProfileJson(profPath, s, v, err), qPrintable(err));
    SharpeningSettings loadedS;
    VideoToneSettings loadedV;
    QVERIFY2(loadProfileJson(profPath, loadedS, loadedV, err), qPrintable(err));
    QCOMPARE(loadedS, s);
    QCOMPARE(loadedV, v);

    // 2. Build a synthetic RGB Saturn (golden globe + rings + faint equatorial band)
    //    with two faint moons (Titan + Enceladus) in dark sky with slight grain.
    const int w = 240, h = 180;
    const size_t n = static_cast<size_t>(w) * h;
    FitsImage saturn;
    saturn.width = w;
    saturn.height = h;
    saturn.channels = 3;
    saturn.meta.targetPreset = "planet";
    saturn.pixels.assign(3 * n, 0.0f);

    const double cx = w * 0.5, cy = h * 0.5;
    const int titanX = 36, titanY = 92;
    const int encX = 204, encY = 86;
    auto addRgb = [&](int x, int y, double r, double g, double b) {
        const size_t idx = static_cast<size_t>(y) * w + x;
        saturn.pixels[idx] = static_cast<float>(std::clamp(saturn.pixels[idx] + r, 0.0, 1.0));
        saturn.pixels[n + idx] = static_cast<float>(std::clamp(saturn.pixels[n + idx] + g, 0.0, 1.0));
        saturn.pixels[2 * n + idx] = static_cast<float>(std::clamp(saturn.pixels[2 * n + idx] + b, 0.0, 1.0));
    };

    uint32_t seed = 1337u;
    auto nextNoise = [&]() -> double {
        seed = seed * 1664525u + 1013904223u;
        return ((seed >> 16) & 0xFFFF) / 65535.0 - 0.5;
    };

    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const double dx = x - cx;
            const double dy = y - cy;
            // Subtle sky grain (0.0005 base +/- 0.0002)
            const double sky = 0.0005 + 0.0003 * nextNoise();
            double r = sky, g = sky, b = sky;

            // Rings ellipse (tilted horizontal wide ellipse, Cassini gap at re=0.72)
            const double re = std::hypot(dx / 38.0, dy / 11.0);
            if (re >= 0.52 && re <= 1.0)
            {
                const double cassini = 1.0 - 0.55 * std::exp(-std::pow((re - 0.74) / 0.04, 2));
                const double ring = 0.62 * cassini;
                r += ring * 0.92; g += ring * 0.80; b += ring * 0.58;
            }
            // Planet globe with subtle equatorial cloud bands
            const double rp = std::hypot(dx / 18.0, dy / 16.0);
            if (rp <= 1.0)
            {
                const double limb = std::sqrt(std::max(0.0, 1.0 - rp * rp));
                const double band = 1.0 + 0.12 * std::cos(dy * 0.95);
                const double globe = 0.85 * limb * band;
                r = sky + globe * 0.95; g = sky + globe * 0.76; b = sky + globe * 0.44;
            }
            // Faint moons outside the planet/rings
            const double dTitan = std::hypot(x - titanX, y - titanY);
            if (dTitan < 5.0)
            {
                const double m = 0.018 * std::exp(-0.5 * dTitan * dTitan / 1.8);
                r += m * 0.95; g += m * 0.82; b += m * 0.55;
            }
            const double dEnc = std::hypot(x - encX, y - encY);
            if (dEnc < 5.0)
            {
                const double m = 0.006 * std::exp(-0.5 * dEnc * dEnc / 1.6);
                r += m; g += m; b += m;
            }
            addRgb(x, y, r, g, b);
        }
    }

    // 3. Wavelet identity check (all 0 strength and 0 denoise -> unchanged).
    SharpeningSettings wavFlat;
    wavFlat.preset = SharpeningPreset::Custom;
    wavFlat.method = SharpeningMethod::Wavelets;
    wavFlat.threshold = 0.0;
    const FitsImage flatOut = applyLinearSharpening(saturn, wavFlat);
    double maxDiff = 0.0;
    for (size_t i = 0; i < saturn.pixels.size(); ++i)
        maxDiff = std::max<double>(maxDiff, std::abs(flatOut.pixels[i] - saturn.pixels[i]));
    QVERIFY2(maxDiff < 1e-4, qPrintable(QString("Wavelet identity drift: %1").arg(maxDiff)));

    // 4. Wavelet sharpening with sharpenRegionOnly boosts Saturn's band contrast
    //    while keeping the outer moon/sky region completely untouched.
    VideoToneSettings autoDual;
    autoDual.autoStretch = false;
    autoDual.blackLevel = 0.0;
    autoDual.whiteLevel = 1.0;
    autoDual.stretchCurve = StretchCurve::Gamma;
    autoDual.gamma = 1.0;
    autoDual.regionMaskMode = RegionMaskMode::AutoBrightTarget;
    autoDual.autoMaskThreshold = 0.04;
    autoDual.maskMarginPx = 6;
    autoDual.maskFeatherPx = 14;
    autoDual.outerAsinhStretch = 250.0;

    SharpeningSettings wavSaturn;
    wavSaturn.preset = SharpeningPreset::Custom;
    wavSaturn.method = SharpeningMethod::Wavelets;
    wavSaturn.threshold = 0.0;
    wavSaturn.waveletStrength = {0.8, 1.5, 0.8, 0.2};
    wavSaturn.waveletDenoise = {0.3, 0.1, 0.0, 0.0};
    wavSaturn.sharpenRegionOnly = true;

    const FitsImage sharpSaturn = applyLinearSharpening(saturn, wavSaturn, &autoDual);
    // Band contrast along globe center column increases.
    auto globeBandStd = [&](const FitsImage& f) {
        double mean = 0.0, m2 = 0.0;
        int cnt = 0;
        for (int dy = -8; dy <= 8; ++dy)
        {
            const float val = f.pixels[static_cast<size_t>(h / 2 + dy) * w + (w / 2)];
            mean += val; ++cnt;
        }
        mean /= cnt;
        for (int dy = -8; dy <= 8; ++dy)
        {
            const double d = f.pixels[static_cast<size_t>(h / 2 + dy) * w + (w / 2)] - mean;
            m2 += d * d;
        }
        return std::sqrt(m2 / cnt);
    };
    QVERIFY2(globeBandStd(sharpSaturn) > globeBandStd(saturn) * 1.15,
        qPrintable(QString("Wavelet band contrast did not rise: raw=%1 sharp=%2")
            .arg(globeBandStd(saturn)).arg(globeBandStd(sharpSaturn))));
    // Outer moon pixel is untouched when sharpenRegionOnly is true.
    const size_t encIdx = static_cast<size_t>(encY) * w + encX;
    QVERIFY2(std::abs(sharpSaturn.pixels[encIdx] - saturn.pixels[encIdx]) < 1e-6,
        "Outer moon should be completely untouched when sharpenRegionOnly is active");

    // 5. Linear baseline vs AutoBrightTarget dual-region stretch:
    //    Saturn stays crisp & golden while Enceladus jumps >10x in brightness!
    VideoToneSettings linearTone = autoDual;
    linearTone.regionMaskMode = RegionMaskMode::Off;
    const QImage linearImg = toneMapFitsToImage(sharpSaturn, 0.0, 1.0, 1.0, 1.0, {}, 0,
        nullptr, BrightnessLevellingMode::Off, true, nullptr, &linearTone);
    const QImage dualImg = toneMapFitsToImage(sharpSaturn, 0.0, 1.0, 1.0, 1.0, {}, 0,
        nullptr, BrightnessLevellingMode::Off, true, nullptr, &autoDual);

    const QColor linSaturn = linearImg.pixelColor(w / 2, h / 2);
    const QColor dualSaturn = dualImg.pixelColor(w / 2, h / 2);
    const QColor linEnc = linearImg.pixelColor(encX, encY);
    const QColor dualEnc = dualImg.pixelColor(encX, encY);
    const QColor dualSky = dualImg.pixelColor(10, 10);

    QCOMPARE(dualSaturn, linSaturn); // Inner planet disc strictly untouched by outer moon boost!
    QVERIFY2(dualSaturn.red() > dualSaturn.green() && dualSaturn.green() > dualSaturn.blue(),
        qPrintable(QString("Saturn must stay warm golden, got RGB(%1,%2,%3)")
            .arg(dualSaturn.red()).arg(dualSaturn.green()).arg(dualSaturn.blue())));
    QVERIFY2(linEnc.red() <= 5 && dualEnc.red() >= 60,
        qPrintable(QString("Enceladus lift failed: linear=%1 dual=%2").arg(linEnc.red()).arg(dualEnc.red())));
    QVERIFY2(dualSky.red() < 30,
        qPrintable(QString("Sky should stay dark, got %1").arg(dualSky.red())));

    // 6. Mask overlay image renders non-transparent inner (cyan) and outer (amber) contours.
    const QImage maskOverlay = buildRegionMaskOverlayImage(sharpSaturn, autoDual);
    QCOMPARE(maskOverlay.size(), QSize(w, h));
    int cyanCount = 0, amberCount = 0;
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const QColor c = maskOverlay.pixelColor(x, y);
            if (c.alpha() > 180 && c.blue() > 200) ++cyanCount;
            else if (c.alpha() > 180 && c.red() > 200 && c.blue() < 150) ++amberCount;
        }
    }
    QVERIFY2(cyanCount > 40 && amberCount > 40,
        qPrintable(QString("Expected cyan & amber mask contours, got cyan=%1 amber=%2").arg(cyanCount).arg(amberCount)));

    // 7. ManualEllipse with crop offset preserves planet and lifts Enceladus cleanly,
    //    and fitsToSerFrame(stretch=true) matches dual-region boost.
    VideoToneSettings manualDual = autoDual;
    manualDual.regionMaskMode = RegionMaskMode::ManualEllipse;
    manualDual.manualRegion = QRect(76, 70, 88, 40);
    const QRect crop(16, 10, 208, 160);
    const QImage manualImg = toneMapFitsToImage(sharpSaturn, 0.0, 1.0, 1.0, 1.0, crop, 0,
        nullptr, BrightnessLevellingMode::Off, true, nullptr, &manualDual);
    const QColor manSaturn = manualImg.pixelColor(w / 2 - crop.x(), h / 2 - crop.y());
    const QColor manEnc = manualImg.pixelColor(encX - crop.x(), encY - crop.y());
    QCOMPARE(manSaturn, linSaturn);
    QVERIFY2(manEnc.red() >= 60, qPrintable(QString("Cropped ManualEllipse Enceladus=%1").arg(manEnc.red())));

    const Frame serFrame = fitsToSerFrame(sharpSaturn, /*stretch=*/true, 0.0, 1.0, 1.0, crop,
        nullptr, BrightnessLevellingMode::Off, true, nullptr, &manualDual);
    QCOMPARE(serFrame.width, crop.width());
    QCOMPARE(serFrame.height, crop.height());
    const size_t serEncOff = (static_cast<size_t>(encY - crop.y()) * crop.width() + (encX - crop.x())) * 3;
    QVERIFY2(serFrame.data[serEncOff] >= 60, qPrintable(QString("Stretched SER Enceladus=%1").arg(serFrame.data[serEncOff])));
}

void TimelapseTests::smallPlanetAutoStretchZeroBorderAndSeamlessDualBlend()
{
    // Realistic mono Saturn stack: 640x480 with non-zero camera sky pedestal
    // (0.030 +/- 0.0005), 3% exact-zero alignment warp borders along top & left,
    // a tiny 24x16 Saturn (~0.06% of frame, peak 0.86), a single hot pixel (1.0),
    // and Titan ~70 px away (+0.0085 above sky, ~17 sigma).
    const int w = 640, h = 480;
    FitsImage img;
    img.width = w;
    img.height = h;
    img.channels = 1;
    img.pixels.resize(static_cast<size_t>(w) * h, 0.0f);

    uint32_t seed = 424242u;
    auto nextGauss = [&]() -> double {
        double s = 0.0;
        for (int k = 0; k < 6; ++k)
        {
            seed = seed * 1664525u + 1013904223u;
            s += ((seed >> 16) & 0xFFFF) / 65535.0;
        }
        return (s - 3.0) * 1.4142; // ~N(0, 1)
    };

    const int cx = 300, cy = 230;
    const int titanX = cx + 72, titanY = cy + 8;
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            // Simulate capture/re-align exact-zero warp border (~4% of pixels).
            if (x < 16 || y < 10)
            {
                img.pixels[static_cast<size_t>(y) * w + x] = 0.0f;
                continue;
            }
            double val = 0.030 + 0.00048 * nextGauss();
            const double dx = x - cx, dy = y - cy;
            const double re = std::hypot(dx / 16.0, dy / 4.0);
            if (re <= 1.0) val += 0.42 * std::sqrt(std::max(0.0, 1.0 - re * re));
            const double rp = std::hypot(dx / 7.5, dy / 6.5);
            if (rp <= 1.0) val = 0.030 + 0.84 * std::sqrt(std::max(0.0, 1.0 - rp * rp));
            const double dT = std::hypot(x - titanX, y - titanY);
            if (dT < 5.0) val += 0.0085 * std::exp(-0.5 * dT * dT / 1.8);
            img.pixels[static_cast<size_t>(y) * w + x] = static_cast<float>(std::clamp(val, 0.0, 1.0));
        }
    }
    // Inject a single 1.0 hot pixel far from Saturn — must be rejected by 3x3 median peak!
    img.pixels[static_cast<size_t>(100) * w + 120] = 1.0f;

    // 1. Auto-stretch must ignore exact-zero borders AND capture tiny Saturn's true peak (~0.85)
    //    without being pulled up to 1.0 by the single hot pixel or down to 0.09 by 99.9% quantile.
    double black = 0.0, white = 1.0;
    computeAutoStretchLevels(img, black, white);
    QVERIFY2(black > 0.025 && black < 0.032,
        qPrintable(QString("Zero warp border poisoned auto black: %1").arg(black)));
    QVERIFY2(white > 0.72 && white < 0.92,
        qPrintable(QString("Tiny-planet auto white failed: %1 (expected ~0.85)").arg(white)));

    // 2. Dual-region stretch with realistic sky pedestal + noise-scaled outer denoise:
    //    inner sky and outer sky must match seamlessly (zero black-hole / bright-patch step),
    //    Saturn stays unclipped on rings, and Titan pops brightly!
    VideoToneSettings dual;
    dual.autoStretch = true;
    dual.stretchCurve = StretchCurve::Gamma;
    dual.gamma = 1.0;
    dual.regionMaskMode = RegionMaskMode::AutoBrightTarget;
    dual.autoMaskThreshold = 0.03;
    dual.maskMarginPx = 8;
    dual.maskFeatherPx = 20;
    dual.outerAsinhStretch = 200.0;
    dual.outerGain = 15.0;
    dual.outerBlackOffset = 0.0;
    dual.outerDenoise = 0.6;

    const QImage out = toneMapFitsToImage(img, black, white, 1.0, 1.0, {}, 0,
        nullptr, BrightnessLevellingMode::Off, false, nullptr, &dual);
    QCOMPARE(out.size(), QSize(w, h));

    auto patchMean = [&](int x0, int y0, int pw, int ph) {
        double sum = 0.0;
        int cnt = 0;
        for (int y = y0; y < y0 + ph; ++y)
            for (int x = x0; x < x0 + pw; ++x)
            {
                sum += out.pixelColor(x, y).red();
                ++cnt;
            }
        return sum / std::max(1, cnt);
    };
    const double innerSky = patchMean(cx - 4, cy + 11, 8, 5); // inside mask margin, off planet
    const double outerSky = patchMean(460, 120, 40, 40);      // far outer sky
    const int titanPx = out.pixelColor(titanX, titanY).red();
    const int ringPx = out.pixelColor(cx + 12, cy).red();

    QVERIFY2(std::abs(outerSky - innerSky) < 4.0,
        qPrintable(QString("Visible patch seam! innerSky=%1 outerSky=%2").arg(innerSky).arg(outerSky)));
    QVERIFY2(outerSky < 8.0, qPrintable(QString("Outer sky lifted too high: %1").arg(outerSky)));
    QVERIFY2(titanPx >= 80, qPrintable(QString("Titan did not lift cleanly with noise-scaled denoise: %1").arg(titanPx)));
    QVERIFY2(ringPx > 60 && ringPx < 220, qPrintable(QString("Saturn ring should not be blown out: %1").arg(ringPx)));

    // 3. Non-zero inner sky floor (e.g. manual black = 0.0 so inner sky is charcoal ~9/255):
    //    outer sky must still match inner sky without a dark or bright seam!
    const QImage lifted = toneMapFitsToImage(img, 0.0, white, 1.0, 1.0, {}, 0,
        nullptr, BrightnessLevellingMode::Off, false, nullptr, &dual);
    auto patchMeanLifted = [&](int x0, int y0, int pw, int ph) {
        double sum = 0.0;
        int cnt = 0;
        for (int y = y0; y < y0 + ph; ++y)
            for (int x = x0; x < x0 + pw; ++x)
            {
                sum += lifted.pixelColor(x, y).red();
                ++cnt;
            }
        return sum / std::max(1, cnt);
    };
    const double liftedInner = patchMeanLifted(cx - 4, cy + 11, 8, 5);
    const double liftedOuter = patchMeanLifted(460, 120, 40, 40);
    QVERIFY2(liftedInner >= 6.0 && std::abs(liftedOuter - liftedInner) < 4.0,
        qPrintable(QString("Lifted sky seam mismatch: inner=%1 outer=%2").arg(liftedInner).arg(liftedOuter)));
    // Exact-zero warp border stays black (0) even when sky floor is lifted.
    QCOMPARE(lifted.pixelColor(4, 4).red(), 0);

    // 4. PlanetTarget brightness levelling: equalizes a hazy, 50%-dimmed tiny Saturn
    //    (shifted slightly with zero warp borders) back to the clear reference's globe
    //    and sky levels, while safely leaving a blank thick-cloud frame at gain 1.0.
    FitsImage hazySaturn = img;
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const size_t idx = static_cast<size_t>(y) * w + x;
            if (x < 16 || y < 10) { hazySaturn.pixels[idx] = 0.0f; continue; }
            const int sx = std::clamp(x - 10, 16, w - 1);
            const int sy = std::clamp(y - 6, 10, h - 1);
            const float v = img.pixels[static_cast<size_t>(sy) * w + sx];
            hazySaturn.pixels[idx] = static_cast<float>(std::clamp(0.018 + 0.50 * v, 0.0, 1.0));
        }
    }
    const BrightnessMatch pMatch = computeBrightnessMatch(hazySaturn, img, {}, false, BrightnessLevellingMode::PlanetTarget);
    QVERIFY2(pMatch.gain > 1.80 && pMatch.gain < 2.20,
        qPrintable(QString("PlanetTarget gain expected ~2.0, got %1").arg(pMatch.gain)));

    const QImage refPlanetImg = toneMapFitsToImage(img, black, white, 1.0, 1.0);
    const QImage eqPlanetImg = toneMapFitsToImage(hazySaturn, black, white, 1.0, 1.0, {}, 0,
        &img, BrightnessLevellingMode::PlanetTarget, false);
    const int refGlobe = refPlanetImg.pixelColor(cx, cy).red();
    const int eqGlobe = eqPlanetImg.pixelColor(cx + 10, cy + 6).red();
    QVERIFY2(std::abs(eqGlobe - refGlobe) <= 8,
        qPrintable(QString("PlanetTarget globe mismatch: ref=%1 eq=%2").arg(refGlobe).arg(eqGlobe)));
    QCOMPARE(eqPlanetImg.pixelColor(4, 4).red(), 0); // Warp border stays exact 0 after levelling!

    // Blank thick-cloud frame (no planet detectable): must not amplify sky noise.
    FitsImage blankCloud = img;
    for (float& px : blankCloud.pixels) px = 0.06f;
    const BrightnessMatch cMatch = computeBrightnessMatch(blankCloud, img, {}, false, BrightnessLevellingMode::PlanetTarget);
    QVERIFY2(std::abs(cMatch.gain - 1.0) < 1e-6, qPrintable(QString("Blank cloud gain=%1").arg(cMatch.gain)));
    QVERIFY2(std::abs(cMatch.offset - (0.030 - 0.060)) < 0.005, qPrintable(QString("Blank cloud offset=%1").arg(cMatch.offset)));

    // 5. Profile JSON round-trip preserves BrightnessLevellingMode::PlanetTarget.
    QTemporaryDir tmpProf;
    QVERIFY(tmpProf.isValid());
    SharpeningSettings sp;
    VideoToneSettings vp = dual;
    vp.brightnessMode = BrightnessLevellingMode::PlanetTarget;
    QString pErr;
    const QString pFile = tmpProf.filePath("planet_profile.json");
    QVERIFY2(saveProfileJson(pFile, sp, vp, pErr), qPrintable(pErr));
    SharpeningSettings sp2;
    VideoToneSettings vp2;
    QVERIFY2(loadProfileJson(pFile, sp2, vp2, pErr), qPrintable(pErr));
    QCOMPARE(vp2.brightnessMode, BrightnessLevellingMode::PlanetTarget);
}

void TimelapseTests::clearReferenceProbeSamplingExhaustiveAndCancel()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    auto writeStack = [&](const QString& name, double quality, float baseVal,
                          float insideHigh, float outsideHigh) -> QString {
        FitsImage img;
        img.width = 64;
        img.height = 48;
        img.channels = 1;
        img.meta.qualityScore = quality;
        img.pixels.assign(static_cast<size_t>(img.width) * img.height, baseVal);
        // Inside crop [16..48, 12..36]: bright feature.
        for (int y = 16; y < 32; ++y)
            for (int x = 24; x < 40; ++x)
                img.pixels[static_cast<size_t>(y) * img.width + x] = insideHigh;
        // Outside crop (left edge [0..12, 0..48]): bright glare strip.
        for (int y = 0; y < img.height; ++y)
            for (int x = 0; x < 12; ++x)
                img.pixels[static_cast<size_t>(y) * img.width + x] = outsideHigh;
        const QString path = tmp.filePath(name);
        QString err;
        if (!writeFitsFloat(path, img, err)) return {};
        return path;
    };

    // 7 stacks:
    //  - 0: cloudy (high quality 10.0, low contrast inside crop, bright glare outside crop)
    //  - 1..6: clear stacks; index 3 (odd!) has the highest clear quality (9.0),
    //          while index 4 (even) has second-highest clear quality (7.5).
    std::vector<QString> paths;
    std::vector<double> qualities{10.0, 4.0, 5.0, 9.0, 7.5, 3.0, 6.0};
    for (int i = 0; i < 7; ++i)
    {
        const float inside = (i == 0) ? 0.12f : 0.85f;
        const float outside = (i == 0) ? 0.95f : 0.10f;
        const QString p = writeStack(QString("stack_%1.fits").arg(i), qualities[static_cast<size_t>(i)],
            0.10f, inside, outside);
        QVERIFY(!p.isEmpty());
        paths.push_back(p);
    }
    const QRect innerCrop(16, 12, 32, 24);

    // 1. Exhaustive scan (maxSamples = 0): probes all 7 files and respects crop,
    //    ignoring cloudy stack 0's glare outside innerCrop and picking stack 3.
    const auto exhaustive = probeClearReferenceStack(paths, qualities, innerCrop, /*maxSamples=*/0);
    QVERIFY2(exhaustive.ok, qPrintable(exhaustive.error));
    QVERIFY(!exhaustive.cancelled);
    QCOMPARE(exhaustive.probedCount, 7);
    QCOMPARE(exhaustive.referenceIndex, 3);

    // Without innerCrop, stack 0's outside glare gives it a high full-frame span so stack 0 wins.
    const auto fullFrame = probeClearReferenceStack(paths, qualities, QRect{}, /*maxSamples=*/0);
    QVERIFY(fullFrame.ok);
    QCOMPARE(fullFrame.referenceIndex, 0);

    // 2. Sampled preview (maxSamples = 4 on 7 files): ceiling stride = 2 probes
    //    indices {0, 2, 4, 6} -> strictly <= maxSamples (unlike floor division 7/4=1 which probed all 7).
    const auto sampled = probeClearReferenceStack(paths, qualities, innerCrop, /*maxSamples=*/4);
    QVERIFY(sampled.ok);
    QCOMPARE(sampled.probedCount, 4);
    QCOMPARE(sampled.referenceIndex, 4);

    // 3. Cancellation stops immediately before reading any FITS file.
    std::atomic<bool> cancel{true};
    const auto cancelled = probeClearReferenceStack(paths, qualities, innerCrop, /*maxSamples=*/0, true, &cancel);
    QVERIFY(!cancelled.ok);
    QVERIFY(cancelled.cancelled);
    QCOMPARE(cancelled.probedCount, 0);

    // 4. Unreadable file: failOnReadError=true aborts; failOnReadError=false skips it.
    std::vector<QString> withMissing = paths;
    withMissing[1] = tmp.filePath("does_not_exist.fits");
    const auto strictFail = probeClearReferenceStack(withMissing, qualities, innerCrop, 0, /*failOnReadError=*/true);
    QVERIFY(!strictFail.ok);
    QVERIFY(!strictFail.cancelled);
    const auto lenient = probeClearReferenceStack(withMissing, qualities, innerCrop, 0, /*failOnReadError=*/false);
    QVERIFY(lenient.ok);
    QCOMPARE(lenient.probedCount, 6);
    QCOMPARE(lenient.referenceIndex, 3);
}

// Feature-84: the measured noise floor uses the B3 à trous layers' white-noise
// ratios (Starck & Murtagh: 0.889, 0.200, 0.086, 0.041, 0.020, 0.010), boosts
// fine detail below the old absolute threshold, and keeps a flat noise field bounded.
void TimelapseTests::waveletNoiseFloorIsMeasuredPerLayer()
{
    const auto dyadic = waveletNoiseRatios(WaveletScales::Dyadic);
    const std::array<double, 6> starck{0.889, 0.200, 0.086, 0.041, 0.020, 0.010};
    for (size_t i = 0; i < starck.size(); ++i)
        QVERIFY2(std::abs(dyadic[i] - starck[i]) < 0.003 + 0.02 * starck[i],
            qPrintable(QString("layer %1: %2").arg(i + 1).arg(dyadic[i])));
    const auto linear = waveletNoiseRatios(WaveletScales::Linear);
    QCOMPARE(linear[0], dyadic[0]);
    for (size_t i = 1; i < linear.size(); ++i) QVERIFY(linear[i] < linear[i - 1]);

    // Fine detail of amplitude 0.002, below the old 0.004 threshold, on noise of 0.0003.
    constexpr int w = 96, h = 96;
    std::vector<float> detail(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            detail[static_cast<size_t>(y) * w + x] = static_cast<float>(
                0.3 + 0.002 * std::sin(2.0 * 3.14159265 * x / 3.0) * std::sin(2.0 * 3.14159265 * y / 3.0));
    addTestNoise(detail, 0.0003, 0.0, 7);
    const FitsImage input = monoFits(detail, w, h);
    const auto spread = [&](const FitsImage& img) {
        double sum = 0.0;
        for (int y = 8; y < h - 8; ++y)
            for (int x = 8; x < w - 8; ++x)
            {
                const double d = img.pixels[static_cast<size_t>(y) * w + x] - 0.3;
                sum += d * d;
            }
        return std::sqrt(sum / ((w - 16) * (h - 16)));
    };
    SharpeningSettings legacy;
    legacy.preset = SharpeningPreset::Custom;
    legacy.method = SharpeningMethod::Wavelets;
    legacy.waveletNoiseFloor = WaveletNoiseFloor::Shared;
    legacy.threshold = 0.004;
    legacy.waveletStrength = {2.0, 2.0, 0.0, 0.0, 0.0, 0.0};
    SharpeningSettings measured = legacy;
    measured.waveletNoiseFloor = WaveletNoiseFloor::Measured;
    const double before = spread(input);
    const double legacyGain = spread(applyLinearSharpening(input, legacy)) / before;
    const double measuredGain = spread(applyLinearSharpening(input, measured)) / before;
    qInfo("Fine-detail gain: shared threshold %.2f, measured noise floor %.2f", legacyGain, measuredGain);
    QVERIFY2(legacyGain < 1.15, qPrintable(QString::number(legacyGain)));
    QVERIFY2(measuredGain > 2.0, qPrintable(QString::number(measuredGain)));

    // A flat noise field: full noise suppression on the boosted layers keeps it near its level.
    std::vector<float> flat(static_cast<size_t>(w) * h, 0.3f);
    addTestNoise(flat, 0.002, 0.0, 11);
    const FitsImage noise = monoFits(flat, w, h);
    SharpeningSettings suppressed = measured;
    suppressed.waveletDenoise = {1.0, 1.0, 0.0, 0.0, 0.0, 0.0};
    const double noiseGain = spread(applyLinearSharpening(noise, suppressed)) / spread(noise);
    QVERIFY2(noiseGain < 1.0, qPrintable(QString::number(noiseGain)));
    const double unsuppressedGain = spread(applyLinearSharpening(noise, measured)) / spread(noise);
    qInfo("Flat noise gain: suppressed %.2f, unsuppressed %.2f", noiseGain, unsuppressedGain);
    QVERIFY2(unsuppressedGain > 1.5, qPrintable(QString::number(unsuppressedGain)));
}

// Feature-84: a lunar-like scene blurred by a Gaussian of known sigma, with read
// and shot noise. Deconvolution with that sigma comes closer to the original,
// and with deringing it leaves no ring beside a step edge.
void TimelapseTests::deconvolutionRestoresAKnownBlurWithoutRinging()
{
    constexpr int w = 192, h = 160;
    constexpr double sigma = 1.6;
    const std::vector<float> truth = lunarTestScene(w, h, 96.0, 80.0, 70.0, 42);
    std::vector<float> observed = gaussianBlurred(truth, w, h, sigma);
    addTestNoise(observed, 0.0015, 0.00002, 3);
    const FitsImage input = monoFits(observed, w, h);
    const double blurredError = rmsDifferenceInside(observed, truth, w, h, 96.0, 80.0, 62.0);

    SharpeningSettings lr;
    lr.preset = SharpeningPreset::Custom;
    lr.method = SharpeningMethod::Wavelets; // No wavelet gain: deconvolution alone.
    lr.deconvolution = DeconvolutionMethod::LucyRichardson;
    lr.psfSigma = sigma;
    lr.deconvIterations = 30;
    lr.deconvRegularization = 0.002;
    QVERIFY(lr.hasDeconvolution() && !lr.hasWavelets() && !lr.hasUsm());
    const double lrError = rmsDifferenceInside(applyLinearSharpening(input, lr).pixels, truth, w, h, 96.0, 80.0, 62.0);
    QVERIFY2(lrError < 0.8 * blurredError, qPrintable(QString("LR %1 vs blurred %2").arg(lrError).arg(blurredError)));

    SharpeningSettings wiener = lr;
    wiener.deconvolution = DeconvolutionMethod::Wiener;
    wiener.deconvRegularization = 0.005;
    const double wienerError = rmsDifferenceInside(applyLinearSharpening(input, wiener).pixels, truth, w, h, 96.0, 80.0, 62.0);
    QVERIFY2(wienerError < 0.9 * blurredError, qPrintable(QString("Wiener %1 vs blurred %2").arg(wienerError).arg(blurredError)));

    SharpeningSettings moffat = lr;
    moffat.psfShape = PsfShape::Moffat;
    moffat.moffatBeta = 6.0;
    const double moffatError = rmsDifferenceInside(applyLinearSharpening(input, moffat).pixels, truth, w, h, 96.0, 80.0, 62.0);
    QVERIFY2(moffatError < blurredError, qPrintable(QString("Moffat %1 vs blurred %2").arg(moffatError).arg(blurredError)));

    // A measured star image of the same blur gives the same restoration as the model.
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    std::vector<float> star(31 * 31, 0.0f);
    star[15 * 31 + 15] = 1.0f;
    star = gaussianBlurred(star, 31, 31, sigma);
    for (float& v : star) v = 0.01f + 0.8f * v;
    const QString starPath = tmp.filePath("star.fits");
    QString error;
    QVERIFY2(writeFitsFloat(starPath, monoFits(star, 31, 31), error), qPrintable(error));
    FitsImage psf;
    QVERIFY2(loadPsfImage(starPath, psf, error), qPrintable(error));
    double psfSum = 0.0;
    for (float v : psf.pixels) psfSum += v;
    QVERIFY(std::abs(psfSum - 1.0) < 1e-4);
    SharpeningSettings measuredPsf = lr;
    measuredPsf.psfShape = PsfShape::Image;
    measuredPsf.psfImagePath = starPath;
    const double imageError = rmsDifferenceInside(applyLinearSharpening(input, measuredPsf).pixels, truth, w, h, 96.0, 80.0, 62.0);
    qInfo("RMS error inside the disc: blurred %.4f, LR %.4f, Wiener %.4f, Moffat %.4f, star image %.4f",
        blurredError, lrError, wienerError, moffatError, imageError);
    QVERIFY2(std::abs(imageError - lrError) < 0.15 * lrError, qPrintable(QString("image %1 vs model %2").arg(imageError).arg(lrError)));
    QVERIFY(!loadPsfImage(tmp.filePath("missing.fits"), psf, error));

    // A step edge (sky to lit surface): no ring beyond 1% of the step with deringing.
    constexpr int sw = 96, sh = 48;
    std::vector<float> step(static_cast<size_t>(sw) * sh);
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) step[static_cast<size_t>(y) * sw + x] = x < sw / 2 ? 0.02f : 0.6f;
    std::vector<float> stepObserved = gaussianBlurred(step, sw, sh, sigma);
    addTestNoise(stepObserved, 0.0005, 0.0, 5);
    const FitsImage stepInput = monoFits(stepObserved, sw, sh);
    const auto ring = [&](const FitsImage& out) {
        double worst = 0.0;
        for (int y = 4; y < sh - 4; ++y)
            for (int x = sw / 2 - 12; x < sw / 2 + 12; ++x)
            {
                const double v = out.pixels[static_cast<size_t>(y) * sw + x];
                worst = std::max({worst, 0.02 - v, v - 0.6});
            }
        return worst;
    };
    SharpeningSettings strong = lr;
    strong.deconvIterations = 60;
    strong.deconvRegularization = 0.0;
    strong.deconvDeringing = false;
    const double ringing = ring(applyLinearSharpening(stepInput, strong));
    strong.deconvDeringing = true;
    const double deringed = ring(applyLinearSharpening(stepInput, strong));
    qInfo("Step-edge ring: without deringing %.4f, with %.4f (step 0.58)", ringing, deringed);
    QVERIFY2(ringing > 0.01, qPrintable(QString::number(ringing)));
    QVERIFY2(deringed < 0.006, qPrintable(QString::number(deringed)));
}

// Feature-84: the blur measured across the limb of a disc blurred by a known
// Gaussian. Area sampling adds 1/12 px² of variance, so the expected value is
// sqrt(sigma² + 1/12).
void TimelapseTests::limbPsfMeasurementRecoversAKnownBlur()
{
    constexpr int w = 200, h = 180;
    for (const double sigma : {1.0, 1.5, 2.2})
    {
        std::vector<float> scene = lunarTestScene(w, h, 100.0, 90.0, 75.0, 9);
        scene = gaussianBlurred(scene, w, h, sigma);
        addTestNoise(scene, 0.002, 0.00002, 13);
        const LimbPsfMeasurement m = measureLimbPsf(monoFits(scene, w, h));
        QVERIFY2(m.ok, qPrintable(m.error));
        const double expected = std::sqrt(sigma * sigma + 1.0 / 12.0);
        qInfo("Limb blur %.2f (expected %.3f): measured %.3f, quartiles %.3f-%.3f, %d profiles",
            sigma, expected, m.sigma, m.lowerQuartile, m.upperQuartile, m.profiles);
        QVERIFY2(std::abs(m.sigma - expected) < 0.12 + 0.05 * expected,
            qPrintable(QString("sigma %1: measured %2 from %3 profiles").arg(sigma).arg(m.sigma).arg(m.profiles)));
        QVERIFY(m.profiles >= 20);
        QVERIFY(m.lowerQuartile <= m.sigma && m.sigma <= m.upperQuartile);
    }
    // No limb: a uniform field.
    const LimbPsfMeasurement none = measureLimbPsf(monoFits(std::vector<float>(64 * 64, 0.3f), 64, 64));
    QVERIFY(!none.ok);
    QVERIFY(!none.error.isEmpty());
}

// Feature-84: luminance-only sharpening keeps each pixel's colour ratios and
// does not amplify colour noise; the halo guard bounds overshoot.
void TimelapseTests::colourSharpeningKeepsRatiosAndHaloGuardBoundsOvershoot()
{
    constexpr int w = 128, h = 112;
    const std::vector<float> scene = lunarTestScene(w, h, 64.0, 56.0, 50.0, 21);
    FitsImage rgb;
    rgb.width = w;
    rgb.height = h;
    rgb.channels = 3;
    const size_t plane = static_cast<size_t>(w) * h;
    rgb.pixels.resize(plane * 3);
    const std::array<float, 3> tint{1.0f, 0.8f, 0.6f};
    for (int c = 0; c < 3; ++c)
    {
        std::vector<float> channel(scene);
        for (float& v : channel) v *= tint[static_cast<size_t>(c)];
        addTestNoise(channel, 0.002, 0.0, 100 + c);
        std::copy(channel.begin(), channel.end(), rgb.pixels.begin() + static_cast<std::ptrdiff_t>(plane * c));
    }
    const auto ratioStats = [&](const FitsImage& img, double& mean, double& spread) {
        double sum = 0.0, sum2 = 0.0;
        int n = 0;
        for (size_t i = 0; i < plane; ++i)
        {
            const double r = img.pixels[i];
            const double g = img.pixels[plane + i];
            if (r < 0.3 || r > 0.95) continue;
            const double q = g / r;
            sum += q;
            sum2 += q * q;
            ++n;
        }
        mean = sum / n;
        spread = std::sqrt(std::max(0.0, sum2 / n - mean * mean));
    };
    SharpeningSettings usm;
    usm.preset = SharpeningPreset::Custom;
    usm.method = SharpeningMethod::UnsharpMask;
    usm.radius = 1.2;
    usm.amount = 2.0;
    usm.threshold = 0.0;
    usm.luminanceOnly = true;
    double inMean = 0, inSpread = 0, lumMean = 0, lumSpread = 0, rgbMean = 0, rgbSpread = 0;
    ratioStats(rgb, inMean, inSpread);
    ratioStats(applyLinearSharpening(rgb, usm), lumMean, lumSpread);
    usm.luminanceOnly = false;
    ratioStats(applyLinearSharpening(rgb, usm), rgbMean, rgbSpread);
    qInfo("G/R ratio spread: input %.4f, luminance only %.4f, per channel %.4f", inSpread, lumSpread, rgbSpread);
    QVERIFY2(std::abs(lumMean - 0.8) < 0.01, qPrintable(QString::number(lumMean)));
    QVERIFY2(lumSpread < 1.15 * inSpread, qPrintable(QString("%1 vs %2").arg(lumSpread).arg(inSpread)));
    QVERIFY2(rgbSpread > 1.5 * inSpread, qPrintable(QString("%1 vs %2").arg(rgbSpread).arg(inSpread)));

    // Halo guard 1: nothing outside the 5 × 5 neighbourhood's range of the input.
    std::vector<float> edge(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) edge[static_cast<size_t>(y) * w + x] = x < w / 2 ? 0.1f : 0.5f;
    edge = gaussianBlurred(edge, w, h, 1.0);
    const FitsImage edgeImg = monoFits(edge, w, h);
    SharpeningSettings strong = usm;
    strong.amount = 3.0;
    const auto overshoot = [&](const FitsImage& out) {
        double worst = 0.0;
        for (int y = 2; y < h - 2; ++y)
            for (int x = 2; x < w - 2; ++x)
            {
                float lo = 1.0f, hi = 0.0f;
                for (int dy = -2; dy <= 2; ++dy)
                    for (int dx = -2; dx <= 2; ++dx)
                    {
                        const float v = edge[static_cast<size_t>(y + dy) * w + x + dx];
                        lo = std::min(lo, v);
                        hi = std::max(hi, v);
                    }
                const float v = out.pixels[static_cast<size_t>(y) * w + x];
                worst = std::max({worst, static_cast<double>(lo - v), static_cast<double>(v - hi)});
            }
        return worst;
    };
    QVERIFY(overshoot(applyLinearSharpening(edgeImg, strong)) > 0.02);
    strong.haloGuard = 1.0;
    QVERIFY(overshoot(applyLinearSharpening(edgeImg, strong)) < 1e-5);
    strong.haloGuard = 0.5;
    const double half = overshoot(applyLinearSharpening(edgeImg, strong));
    QVERIFY(half > 1e-4 && half < 0.2);
}

// Feature-84: every new setting is saved; a profile without the new keys (saved
// before Feature-84) loads with the values that reproduce its earlier output.
void TimelapseTests::sharpeningProfilesKeepNewSettingsAndLoadEarlierOnes()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    SharpeningSettings s;
    s.preset = SharpeningPreset::Custom;
    s.method = SharpeningMethod::WaveletsAndUsm;
    s.waveletStrength = {1.0, 0.5, 0.25, 0.1, 0.05, 0.02};
    s.waveletDenoise = {0.3, 0.2, 0.1, 0.0, 0.0, 0.4};
    s.waveletScales = WaveletScales::Linear;
    s.waveletNoiseFloor = WaveletNoiseFloor::Measured;
    s.luminanceOnly = false;
    s.haloGuard = 0.35;
    s.deconvolution = DeconvolutionMethod::Wiener;
    s.psfShape = PsfShape::Image;
    s.psfSigma = 1.75;
    s.moffatBeta = 2.5;
    s.psfImagePath = "C:/psf/star.fits";
    s.deconvIterations = 42;
    s.deconvRegularization = 0.0125;
    s.deconvDeringing = false;
    s.profileName = "Moon test";
    QVERIFY(s.valid());
    const QString path = tmp.filePath("profile.json");
    QString error;
    QVERIFY2(saveProfileJson(path, s, VideoToneSettings{}, error), qPrintable(error));
    SharpeningSettings loaded;
    VideoToneSettings tone;
    QVERIFY2(loadProfileJson(path, loaded, tone, error), qPrintable(error));
    QCOMPARE(loaded, s);

    // An earlier profile: four wavelet layers and none of the Feature-84 keys.
    QFile legacy(tmp.filePath("legacy.json"));
    QVERIFY(legacy.open(QIODevice::WriteOnly));
    legacy.write(R"({"version":1,"sharpening":{"preset":"custom","method":"wavelets","profileName":"Old",
        "radius":1.4,"amount":0.6,"threshold":0.004,"denoise":0.0,
        "waveletStrength":[1.2,1.0,0.5,0.2],"waveletDenoise":[0.15,0.05,0.0,0.0],"sharpenRegionOnly":false},
        "video":{}})");
    legacy.close();
    QVERIFY2(loadProfileJson(legacy.fileName(), loaded, tone, error), qPrintable(error));
    QCOMPARE(loaded.waveletNoiseFloor, WaveletNoiseFloor::Shared);
    QCOMPARE(loaded.waveletScales, WaveletScales::Dyadic);
    QVERIFY(!loaded.luminanceOnly);
    QCOMPARE(loaded.haloGuard, 0.0);
    QCOMPARE(loaded.deconvolution, DeconvolutionMethod::Off);
    QVERIFY(!loaded.hasDeconvolution());
    const std::array<double, 6> strength{1.2, 1.0, 0.5, 0.2, 0.0, 0.0};
    QCOMPARE(loaded.waveletStrength, strength);

    // It keeps the shared threshold: its output differs from the measured noise floor's.
    constexpr int w = 64, h = 64;
    std::vector<float> scene = lunarTestScene(w, h, 32.0, 32.0, 26.0, 4);
    addTestNoise(scene, 0.002, 0.0, 8);
    const FitsImage input = monoFits(scene, w, h);
    SharpeningSettings measured = loaded;
    measured.waveletNoiseFloor = WaveletNoiseFloor::Measured;
    const FitsImage legacyOut = applyLinearSharpening(input, loaded);
    const FitsImage measuredOut = applyLinearSharpening(input, measured);
    QVERIFY(legacyOut.pixels != measuredOut.pixels);
}

// Feature-84: the stretch levels come from the unsharpened reference stack, so a
// stronger sharpening's overshoot does not darken the video.
void TimelapseTests::exportStretchLevelsComeFromTheUnsharpenedStack()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString sharpDir = tmp.filePath("sharpened");
    const QString plainDir = tmp.filePath("stacks");
    QVERIFY(QDir().mkpath(sharpDir) && QDir().mkpath(plainDir));
    constexpr int w = 64, h = 48;
    for (int i = 0; i < 2; ++i)
    {
        FitsImage plain;
        plain.width = w;
        plain.height = h;
        plain.channels = 1;
        plain.pixels.resize(static_cast<size_t>(w) * h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                plain.pixels[static_cast<size_t>(y) * w + x] = 0.10f + 0.40f * x / static_cast<float>(w - 1);
        plain.meta.qualityScore = 0.01 + 0.001 * i;
        FitsImage sharp = plain;
        // Sharpening overshoot: a bright 4 × 4 patch above the unsharpened maximum.
        for (int y = 20; y < 24; ++y)
            for (int x = 10; x < 14; ++x) sharp.pixels[static_cast<size_t>(y) * w + x] = 0.9f;
        const QString name = QString("%1.fits").arg(i + 1, 4, 10, QChar('0'));
        QString error;
        QVERIFY2(writeFitsFloat(QDir(plainDir).filePath(name), plain, error), qPrintable(error));
        QVERIFY2(writeFitsFloat(QDir(sharpDir).filePath(name), sharp, error), qPrintable(error));
    }
    VideoToneSettings tone;
    tone.writeMp4 = false;
    tone.writeSer = true;
    tone.stretchSer = true;
    tone.autoStretch = true;
    tone.brightnessMode = BrightnessLevellingMode::Off;
    const auto brightEnd = [&](const UnsharpenedStackReader& reader, const QString& out) -> int {
        const TimelapseExportResult res = exportTimelapseFromFits(sharpDir, tmp.filePath(out), tone, {}, {}, nullptr, {}, reader);
        if (!res.ok) return -1;
        SerReader ser;
        std::string err;
        if (!ser.open(std::filesystem::path(res.serPath.toStdWString()), 12.0, err)) return -1;
        Frame frame;
        frame.data.resize(ser.frameBytes());
        if (!ser.readFrame(0, frame, err)) return -1;
        return reinterpret_cast<const uint16_t*>(frame.data.data())[5 * w + (w - 1)];
    };
    // Levels from the sharpened stack: its 0.9 overshoot sets white, so 0.5 is mid-grey.
    const int fromSharpened = brightEnd({}, "from_sharpened");
    QVERIFY2(fromSharpened > 25000 && fromSharpened < 40000, qPrintable(QString::number(fromSharpened)));
    // Levels from the unsharpened copy: 0.5 is white, as it is before sharpening.
    const UnsharpenedStackReader reader = [&](const QString& name, FitsImage& image, QString& error) {
        return readFitsFloat(QDir(plainDir).filePath(name), image, error);
    };
    const int fromPlain = brightEnd(reader, "from_unsharpened");
    QVERIFY2(fromPlain > 64000, qPrintable(QString::number(fromPlain)));
    // A reader that has no copy falls back to the sharpened reference.
    const UnsharpenedStackReader none = [](const QString&, FitsImage&, QString&) { return false; };
    QCOMPARE(brightEnd(none, "no_copy"), fromSharpened);
}

void TimelapseTests::clipViewerToneMappingAndGifExport()
{
    Frame gradient;
    gradient.width = 16;
    gradient.height = 8;
    gradient.format = PixelFormat::Mono8;
    gradient.significantBits = 8;
    gradient.data.resize(static_cast<size_t>(gradient.width) * gradient.height);
    for (int y = 0; y < gradient.height; ++y)
        for (int x = 0; x < gradient.width; ++x)
            gradient.data[static_cast<size_t>(y) * gradient.width + x] = static_cast<uint8_t>(x * 17);
    VideoToneSettings tone;
    tone.autoStretch = false;
    tone.blackLevel = 0.2;
    tone.whiteLevel = 0.8;
    tone.stretchCurve = StretchCurve::Gamma;
    tone.gamma = 1.0;
    const QImage mapped = toneMapFrameToImage(gradient, tone);
    QCOMPARE(mapped.size(), QSize(16, 8));
    QCOMPARE(mapped.format(), QImage::Format_Grayscale8);
    QVERIFY(std::abs(mapped.constScanLine(0)[0] - 0) <= 1);
    QVERIFY(std::abs(mapped.constScanLine(0)[15] - 255) <= 1);
    const int midGamma = mapped.constScanLine(0)[8];
    tone.gamma = 2.0;
    const QImage brighter = toneMapFrameToImage(gradient, tone);
    QVERIFY(brighter.constScanLine(0)[8] > midGamma);
    tone.stretchCurve = StretchCurve::Asinh;
    tone.asinhStretch = 10.0;
    tone.gamma = 1.0;
    const QImage asinh = toneMapFrameToImage(gradient, tone);
    QCOMPARE(asinh.size(), mapped.size());
    QVERIFY(asinh != mapped);
    // Crop in frame coordinates and scale to the requested display size.
    tone.blackLevel = 0.0;
    tone.whiteLevel = 1.0;
    const QImage cropped = toneMapFrameToImage(gradient, tone, QRect(4, 2, 8, 4), QSize(32, 16));
    QCOMPARE(cropped.size(), QSize(32, 16));
    QVERIFY(cropped.constScanLine(0)[0] > 0);
    double autoBlack = 0.0, autoWhite = 0.0;
    resolveFrameAutoStretchLevels(gradient, autoBlack, autoWhite);
    QVERIFY(autoWhite > autoBlack);
    QVERIFY(autoBlack >= 0.0 && autoWhite <= 1.0);

    // RGB frames use the colour-preserving asinh stretch.
    Frame rgb;
    rgb.width = 2;
    rgb.height = 1;
    rgb.format = PixelFormat::RGB888;
    rgb.significantBits = 8;
    rgb.data.resize(6);
    rgb.data[0] = 255;
    rgb.data[1] = 0;
    rgb.data[2] = 0;
    rgb.data[3] = 128;
    rgb.data[4] = 128;
    rgb.data[5] = 128;
    VideoToneSettings rgbTone;
    rgbTone.blackLevel = 0.0;
    rgbTone.whiteLevel = 1.0;
    rgbTone.stretchCurve = StretchCurve::Asinh;
    rgbTone.asinhStretch = 20.0;
    const QImage rgbMapped = toneMapFrameToImage(rgb, rgbTone);
    QCOMPARE(rgbMapped.size(), QSize(2, 1));
    QCOMPARE(rgbMapped.format(), QImage::Format_RGB888);
    const uchar* rgbPixels = rgbMapped.constScanLine(0);
    QVERIFY(rgbPixels[0] > rgbPixels[1] && rgbPixels[0] > rgbPixels[2]);

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString serPath = tmp.filePath("event.ser");
    {
        QFile file(serPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        Frame frame;
        frame.width = 96;
        frame.height = 64;
        frame.format = PixelFormat::Mono8;
        frame.significantBits = 8;
        frame.data.resize(static_cast<size_t>(frame.width) * frame.height);
        SerWriter writer(file);
        QString writerError;
        QVERIFY2(writer.start(frame, "TestCam", writerError, true), qPrintable(writerError));
        const auto t0 = std::chrono::system_clock::time_point(std::chrono::seconds{1796200000});
        for (int f = 0; f < 4; ++f)
        {
            frame.frameIndex = static_cast<uint64_t>(f);
            frame.timestamp = t0 + std::chrono::seconds{f} / 5;
            for (int y = 0; y < frame.height; ++y)
                for (int x = 0; x < frame.width; ++x)
                    frame.data[static_cast<size_t>(y) * frame.width + x] =
                        static_cast<uint8_t>(std::clamp(30 + x * 2, 0, 255));
            QVERIFY2(writer.append(frame, writerError), qPrintable(writerError));
        }
        QVERIFY2(writer.finish(writerError), qPrintable(writerError));
    }
    QFile original(serPath);
    QVERIFY(original.open(QIODevice::ReadOnly));
    const QByteArray originalBytes = original.readAll();
    original.close();

    const QString gifPath = tmp.filePath("clip.gif");
    ClipGifExportOptions options;
    options.startFrame = 1;
    options.endFrame = 2;
    options.fps = 5;
    options.tone = rgbTone; // asinh curve, black 0, white 1
    options.crop = QRect(8, 8, 40, 24);
    options.outputSize = QSize(80, 48);
    ClipGifExportResult result;
    QVERIFY2(exportSerClipGif(serPath, gifPath, options, result), qPrintable(result.error));
    QVERIFY(result.ok);
    QCOMPARE(result.frames, 2);
    QCOMPARE(result.size, QSize(80, 48));
    QVERIFY(checkFileHasGifSignature(gifPath));
    QImageReader gif(gifPath);
    QVERIFY(gif.canRead());
    QCOMPARE(gif.size(), QSize(80, 48));
    QFile after(serPath);
    QVERIFY(after.open(QIODevice::ReadOnly));
    QCOMPARE(after.readAll(), originalBytes);

    result = {};
    QVERIFY(!exportSerClipGif(serPath, serPath, options, result));
    QVERIFY(result.error.contains("replace the source"));
    options.endFrame = 99;
    result = {};
    QVERIFY(!exportSerClipGif(serPath, tmp.filePath("bad.gif"), options, result));
    QVERIFY(!result.error.isEmpty());
    QVERIFY(!QFileInfo::exists(tmp.filePath("bad.gif")));
}

namespace {

// Writes frames 100 ms apart, with frame `gapAt` and those after it 300 ms late.
void writeAviTestSer(const QString& path, Frame frame, int frames, const std::function<void(Frame&, int)>& fill,
    int gapAt = -1, bool dated = true)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    frame.data.resize(frameBytes(frame.width, frame.height, frame.format));
    frame.timestampKnown = dated;
    SerWriter writer(file);
    QString error;
    const auto t0 = std::chrono::system_clock::time_point(std::chrono::seconds{dated ? 1796200000 : 0});
    QVERIFY2(writer.start(frame, "TestCam", error), qPrintable(error));
    for (int f = 0; f < frames; ++f)
    {
        frame.timestamp = t0 + std::chrono::milliseconds{f * 100 + (gapAt >= 0 && f >= gapAt ? 300 : 0)};
        fill(frame, f);
        QVERIFY2(writer.append(frame, error), qPrintable(error));
    }
    QVERIFY2(writer.finish(error), qPrintable(error));
}

QByteArray fileBytes(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A grey picture as 24-bit colour holds it.
std::vector<uint8_t> threeTimes(std::span<const uint8_t> grey)
{
    std::vector<uint8_t> out;
    for (const uint8_t value : grey) out.insert(out.end(), 3, value);
    return out;
}

void fillBytes(Frame& frame, int f)
{
    for (size_t i = 0; i < frame.data.size(); ++i) frame.data[i] = static_cast<uint8_t>(i * 7 + i / 31 + f * 13);
}

} // namespace

// Feature-94: one RIFF part is AVI 1.0 with idx1; more parts use the OpenDML
// index. Both read back with the same pixels, for widths that need padding.
void TimelapseTests::aviWriterPartsReadBack()
{
    QTemporaryDir tmp;
    for (const auto pixels : {AviWriter::Pixels::Grey8, AviWriter::Pixels::GreyAsRgb24, AviWriter::Pixels::Rgb888})
        for (const uint64_t partBytes : {AviWriter::kRiffPartBytes, uint64_t{40'000}})
        {
            const int channels = pixels == AviWriter::Pixels::Rgb888 ? 3 : 1;
            const QSize size(61, 33);
            const auto pixelsOf = [&](int f) {
                std::vector<uint8_t> out(static_cast<size_t>(size.width() * size.height() * channels));
                for (size_t i = 0; i < out.size(); ++i) out[i] = static_cast<uint8_t>(i * 5 + i / 17 + f);
                return out;
            };
            const QString path = tmp.filePath(QString("parts-%1-%2.avi").arg(int(pixels)).arg(partBytes));
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            AviWriter writer(file, partBytes);
            QString error;
            QVERIFY2(writer.start(size, pixels, 29.97, "test", error), qPrintable(error));
            constexpr int frames = 50;
            for (int f = 0; f < frames; ++f) QVERIFY2(writer.append(pixelsOf(f), error), qPrintable(error));
            QVERIFY(!writer.append(std::vector<uint8_t>(5), error));
            error.clear();
            QVERIFY2(writer.finish(error), qPrintable(error));
            file.close();

            AviReader reader;
            std::string readError;
            QVERIFY2(reader.open(std::filesystem::path(path.toStdWString()), 1.0, readError), readError.c_str());
            QCOMPARE(reader.frameCount(), frames);
            QCOMPARE(QString::fromStdString(reader.indexUsed()),
                partBytes == AviWriter::kRiffPartBytes ? QString("idx1") : QString("OpenDML index"));
            QVERIFY(QString::fromStdString(reader.describe().frameRate).startsWith("29.970 fps"));
            Frame frame;
            frame.data.resize(reader.frameBytes());
            for (int f = 0; f < frames; ++f)
            {
                QVERIFY2(reader.readFrame(f, frame, readError), readError.c_str());
                std::vector<uint8_t> expected = pixelsOf(f);
                if (pixels == AviWriter::Pixels::GreyAsRgb24) expected = threeTimes(expected);
                QVERIFY(std::ranges::equal(frame.data, expected));
            }
            QVERIFY(static_cast<uint64_t>(QFileInfo(path).size())
                <= AviWriter::estimatedBytes(size, pixels, frames) + 3000);
            // The parts and their sizes tile the file exactly.
            const QByteArray bytes = fileBytes(path);
            qsizetype at = 0;
            int parts = 0;
            while (at + 12 <= bytes.size())
            {
                QCOMPARE(bytes.mid(at, 4), QByteArray("RIFF"));
                QCOMPARE(bytes.mid(at + 8, 4), QByteArray(parts == 0 ? "AVI " : "AVIX"));
                at += 8 + qFromLittleEndian<quint32>(bytes.constData() + at + 4);
                ++parts;
            }
            QCOMPARE(at, bytes.size());
            QVERIFY(partBytes == AviWriter::kRiffPartBytes ? parts == 1 : parts > 2);
        }
}

void TimelapseTests::aviExportKeepsPixelsAndTimes_data()
{
    QTest::addColumn<int>("format");
    QTest::addColumn<int>("bayer");
    QTest::newRow("mono") << int(PixelFormat::Mono8) << int(BayerPattern::None);
    QTest::newRow("raw mosaic") << int(PixelFormat::Mono8) << int(BayerPattern::GRBG);
    QTest::newRow("rgb") << int(PixelFormat::RGB888) << int(BayerPattern::None);
}

void TimelapseTests::aviExportKeepsPixelsAndTimes()
{
    QFETCH(int, format);
    QFETCH(int, bayer);
    QTemporaryDir tmp;
    const QString ser = tmp.filePath("clip.ser");
    const QString avi = tmp.filePath("clip_export.avi");
    Frame layout;
    layout.width = 61;
    layout.height = 34;
    layout.format = static_cast<PixelFormat>(format);
    layout.bayer = static_cast<BayerPattern>(bayer);
    writeAviTestSer(ser, layout, 5, fillBytes);
    const QByteArray before = fileBytes(ser);
    ClipAviExportOptions options;
    options.rawMosaic = true;
    options.compactGrey = true;
    options.blackLevel = 0.2; // Not used for 8-bit recordings.
    ClipAviExportResult result;
    QVERIFY2(exportSerClipAvi(ser, avi, options, result), qPrintable(result.error));
    QVERIFY(result.plan.identical);
    QVERIFY(result.plan.conversion.startsWith("identical"));
    QCOMPARE(result.plan.framesPerSecond, 10.0);
    QCOMPARE(fileBytes(ser), before);

    AviReader reader;
    std::string error;
    QVERIFY2(reader.open(std::filesystem::path(avi.toStdWString()), 1.0, error), error.c_str());
    QCOMPARE(reader.frameCount(), 5);
    Frame read, expected;
    read.data.resize(reader.frameBytes());
    expected.data.resize(reader.frameBytes());
    for (int f = 0; f < 5; ++f)
    {
        QVERIFY2(reader.readFrame(f, read, error), error.c_str());
        fillBytes(expected, f);
        QVERIFY(read.data == expected.data);
    }

    // Grey as 24-bit, the default: the same values three times.
    if (result.plan.pixels == AviWriter::Pixels::Grey8)
    {
        const QString wide = tmp.filePath("wide.avi");
        options.compactGrey = false;
        QVERIFY2(exportSerClipAvi(ser, wide, options, result), qPrintable(result.error));
        QVERIFY(result.plan.identical);
        AviReader wideReader;
        QVERIFY2(wideReader.open(std::filesystem::path(wide.toStdWString()), 1.0, error), error.c_str());
        Frame three;
        three.data.resize(wideReader.frameBytes());
        QVERIFY2(wideReader.readFrame(4, three, error), error.c_str());
        QVERIFY(std::ranges::equal(three.data, threeTimes(expected.data)));
    }

    // Colour from the mosaic: calculated, and called so.
    if (layout.bayer == BayerPattern::None) return;
    writeAviTestSer(ser, layout, 2, [](Frame& frame, int) {
        // GRBG: red at odd columns of even rows.
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x)
                frame.data[static_cast<size_t>(y * frame.width + x)] = y % 2 == 0 && x % 2 == 1 ? 200 : 40;
    });
    // The reader above still holds the first AVI, which is then kept.
    const QByteArray kept = fileBytes(avi);
    QVERIFY(!exportSerClipAvi(ser, avi, {}, result));
    QVERIFY2(result.error.contains("open in another program"), qPrintable(result.error));
    QCOMPARE(fileBytes(avi), kept);
    const QString colourAvi = tmp.filePath("colour_export.avi");
    QVERIFY2(exportSerClipAvi(ser, colourAvi, {}, result), qPrintable(result.error));
    QVERIFY(!result.plan.identical);
    QVERIFY(result.plan.conversion.contains("GRBG"));
    AviReader colour;
    QVERIFY2(colour.open(std::filesystem::path(colourAvi.toStdWString()), 1.0, error), error.c_str());
    read.data.resize(colour.frameBytes());
    QVERIFY2(colour.readFrame(0, read, error), error.c_str());
    QCOMPARE(int(read.format), int(PixelFormat::RGB888));
    const size_t centre = static_cast<size_t>(16 * layout.width + 30) * 3;
    QCOMPARE(int(read.data[centre]), 200);
    QCOMPARE(int(read.data[centre + 1]), 40);
    QCOMPARE(int(read.data[centre + 2]), 40);
}

void TimelapseTests::aviExportReducesDepthTheSameForEveryFrame_data()
{
    QTest::addColumn<int>("bits");
    QTest::addColumn<bool>("high");
    QTest::newRow("10 low") << 10 << false;
    QTest::newRow("12 low") << 12 << false;
    QTest::newRow("12 high") << 12 << true;
    QTest::newRow("14 high") << 14 << true;
    QTest::newRow("16") << 16 << false;
}

void TimelapseTests::aviExportReducesDepthTheSameForEveryFrame()
{
    QFETCH(int, bits);
    QFETCH(bool, high);
    QTemporaryDir tmp;
    const QString ser = tmp.filePath("deep.ser");
    const QString avi = tmp.filePath("deep_export.avi");
    const int maxCode = (1 << bits) - 1;
    Frame layout;
    layout.width = 63;
    layout.height = 20;
    layout.format = PixelFormat::Mono16;
    layout.significantBits = bits;
    layout.alignment = high ? BitAlignment::High : BitAlignment::Low;
    // The second frame is ten times fainter: a stretch per frame would hide it.
    const auto codeAt = [&](int i, int f) { return static_cast<int>(int64_t{i} * maxCode / 1259) / (f == 0 ? 1 : 10); };
    writeAviTestSer(ser, layout, 2, [&](Frame& frame, int f) {
        for (int i = 0; i < 1260; ++i)
        {
            const auto code = static_cast<uint16_t>(codeAt(i, f) << (high ? 16 - bits : 0));
            std::memcpy(frame.data.data() + 2 * i, &code, 2);
        }
    });
    for (const auto& [black, white] : {std::pair{0.0, 1.0}, std::pair{0.05, 0.25}})
    {
        ClipAviExportOptions options;
        options.compactGrey = true;
        options.blackLevel = black;
        options.whiteLevel = white;
        ClipAviExportResult result;
        QVERIFY2(exportSerClipAvi(ser, avi, options, result), qPrintable(result.error));
        QVERIFY(!result.plan.identical);
        QVERIFY(result.plan.conversion.contains(QString("from %1 to 8 bits").arg(bits)));
        AviReader reader;
        std::string error;
        QVERIFY2(reader.open(std::filesystem::path(avi.toStdWString()), 1.0, error), error.c_str());
        Frame read;
        read.data.resize(reader.frameBytes());
        for (int f = 0; f < 2; ++f)
        {
            QVERIFY2(reader.readFrame(f, read, error), error.c_str());
            for (int i = 0; i < 1260; ++i)
            {
                const double exact = 255.0 * std::clamp((double(codeAt(i, f)) / maxCode - black) / (white - black), 0.0, 1.0);
                QVERIFY2(std::abs(read.data[static_cast<size_t>(i)] - exact) <= 0.501,
                    qPrintable(QString("frame %1 sample %2").arg(f).arg(i)));
            }
        }
    }
    ClipAviExportOptions inverted;
    inverted.blackLevel = 0.5;
    inverted.whiteLevel = 0.5;
    ClipAviExportResult result;
    QVERIFY(!exportSerClipAvi(ser, avi, inverted, result));
}

void TimelapseTests::aviExportRangeGapsUndatedAndCancel()
{
    QTemporaryDir tmp;
    const QString ser = tmp.filePath("clip.ser");
    const QString avi = tmp.filePath("clip_export.avi");
    Frame layout;
    layout.width = 32;
    layout.height = 16;
    layout.format = PixelFormat::Mono8;
    writeAviTestSer(ser, layout, 12, fillBytes, 6);
    ClipAviExportOptions options;
    options.startFrame = 2;
    options.endFrame = 9;
    ClipAviExportResult result;
    QVERIFY2(exportSerClipAvi(ser, avi, options, result), qPrintable(result.error));
    QCOMPARE(result.plan.frames(), 8);
    QCOMPARE(result.gaps, 1);
    QCOMPARE(result.timesPath, tmp.filePath("clip_export_times.csv"));
    const QStringList lines = QString::fromUtf8(fileBytes(result.timesPath)).split('\n', Qt::SkipEmptyParts);
    const qsizetype head = lines.indexOf("avi_frame,ser_frame,utc,seconds_from_first,interval_seconds,gap");
    QVERIFY(head > 0);
    QCOMPARE(lines.size() - head - 1, 8);
    const QStringList first = lines[head + 1].split(',');
    QCOMPARE(first[0] + "/" + first[1], QString("1/3"));
    const QString utc = QDateTime::fromSecsSinceEpoch(1796200000, QTimeZone::UTC).toString("yyyy-MM-ddTHH:mm:ss");
    QCOMPARE(first[2], utc + ".2000000Z");
    QVERIFY(lines[head + 5].startsWith("5,7,") && lines[head + 5].endsWith("0.4000000,yes"));
    AviReader reader;
    std::string error;
    QVERIFY2(reader.open(std::filesystem::path(avi.toStdWString()), 1.0, error), error.c_str());
    QCOMPARE(reader.frameCount(), 8);

    // Cancelling, and a range outside the recording, leave the files as they were.
    const QByteArray kept = fileBytes(avi);
    std::atomic<bool> cancel{false};
    QVERIFY(!exportSerClipAvi(ser, avi, {}, result, [&](int done, int) { if (done == 3) cancel = true; }, &cancel));
    QVERIFY(result.cancelled);
    QCOMPARE(fileBytes(avi), kept);
    options.endFrame = 12;
    QVERIFY(!exportSerClipAvi(ser, tmp.filePath("none.avi"), options, result));
    QVERIFY(!exportSerClipAvi(ser, ser, {}, result));
    QCOMPARE(QDir(tmp.path()).entryList(QDir::Files).size(), 3);

    writeAviTestSer(ser, layout, 3, fillBytes, -1, false);
    QVERIFY2(exportSerClipAvi(ser, tmp.filePath("undated.avi"), {}, result), qPrintable(result.error));
    const QString undated = QString::fromUtf8(fileBytes(result.timesPath));
    QVERIFY(undated.contains("capture UTC unknown"));
    QVERIFY2(undated.contains("\n2,2,,0.1000000,0.1000000,\n"), qPrintable(undated));
}

// Feature-107: the samples of the area and the frame times are the recording's own.
void TimelapseTests::serExportCopiesTheAreaUnchanged_data()
{
    QTest::addColumn<int>("format");
    QTest::addColumn<int>("bits");
    QTest::addColumn<int>("alignment");
    QTest::addColumn<int>("bayer");
    QTest::addColumn<QRect>("area");
    const auto row = [](const char* name, PixelFormat format, int bits, BitAlignment alignment, BayerPattern bayer, QRect area) {
        QTest::newRow(name) << int(format) << bits << int(alignment) << int(bayer) << area;
    };
    row("mono 8", PixelFormat::Mono8, 8, BitAlignment::Low, BayerPattern::None, QRect(5, 3, 7, 6));
    row("mono 12 high", PixelFormat::Mono16, 12, BitAlignment::High, BayerPattern::None, QRect(5, 3, 7, 6));
    row("mono 12 low", PixelFormat::Mono16, 12, BitAlignment::Low, BayerPattern::None, QRect(5, 3, 7, 6));
    row("rgb", PixelFormat::RGB888, 8, BitAlignment::Low, BayerPattern::None, QRect(5, 3, 7, 6));
    // Grown to whole colour cells, so that the pattern in the header stays right.
    row("raw colour", PixelFormat::Mono8, 8, BitAlignment::Low, BayerPattern::GRBG, QRect(4, 2, 8, 8));
}

void TimelapseTests::serExportCopiesTheAreaUnchanged()
{
    QFETCH(int, format);
    QFETCH(int, bits);
    QFETCH(int, alignment);
    QFETCH(int, bayer);
    QFETCH(QRect, area);
    Frame layout;
    layout.width = 24;
    layout.height = 16;
    layout.format = static_cast<PixelFormat>(format);
    layout.significantBits = bits;
    layout.alignment = static_cast<BitAlignment>(alignment);
    layout.bayer = static_cast<BayerPattern>(bayer);
    const auto fill = [&](Frame& f, int index) {
        if (f.format != PixelFormat::Mono16)
        {
            for (size_t i = 0; i < f.data.size(); ++i) f.data[i] = static_cast<uint8_t>(i * 7 + static_cast<size_t>(index) * 31);
            return;
        }
        for (size_t i = 0; i < f.data.size() / 2; ++i)
        {
            const auto code = static_cast<uint16_t>(((i * 131 + static_cast<size_t>(index) * 977) & 0xfff) << (alignment == int(BitAlignment::High) ? 4 : 0));
            f.data[2 * i] = static_cast<uint8_t>(code & 0xff);
            f.data[2 * i + 1] = static_cast<uint8_t>(code >> 8);
        }
    };
    QTemporaryDir tmp;
    const QString ser = tmp.filePath("clip.ser"), copy = tmp.filePath("clip_part.ser");
    writeAviTestSer(ser, layout, 8, fill, 4);
    const QByteArray before = fileBytes(ser);
    ClipSerExportOptions options;
    options.startFrame = 2;
    options.endFrame = 5;
    options.crop = QRect(5, 3, 7, 6);
    ClipSerExportResult result;
    QVERIFY2(exportSerClipSer(ser, copy, options, result), qPrintable(result.error));
    QCOMPARE(result.area, area);
    QCOMPARE(result.frames, 4);
    QVERIFY(!result.nominalTimes);
    QCOMPARE(fileBytes(ser), before);
    QCOMPARE(static_cast<uint64_t>(QFileInfo(copy).size()), clipSerBytes(layout, area, 4));

    SerReader source, part;
    std::string error;
    QVERIFY2(source.open(std::filesystem::path(ser.toStdWString()), 30.0, error), error.c_str());
    QVERIFY2(part.open(std::filesystem::path(copy.toStdWString()), 30.0, error), error.c_str());
    QCOMPARE(part.frameCount(), 4);
    QVERIFY(part.hasFrameTimes() && part.hasAbsoluteTime());
    QCOMPARE(part.instrument(), source.instrument());
    Frame from, to;
    from.data.resize(source.frameBytes());
    to.data.resize(part.frameBytes());
    const auto pixel = static_cast<size_t>(bytesPerPixel(layout.format));
    for (int f = 0; f < 4; ++f)
    {
        QVERIFY2(source.readFrame(f + 2, from, error) && part.readFrame(f, to, error), error.c_str());
        QCOMPARE(part.frameTime(f), source.frameTime(f + 2));
        QCOMPARE(QSize(to.width, to.height), area.size());
        QCOMPARE(to.significantBits, from.significantBits);
        QCOMPARE(to.alignment, from.alignment);
        QCOMPARE(to.bayer, from.bayer);
        for (int y = 0; y < to.height; ++y)
        {
            const size_t row = static_cast<size_t>(to.width) * pixel;
            const auto* expected = from.data.data() + (static_cast<size_t>(area.y() + y) * static_cast<size_t>(from.width) + static_cast<size_t>(area.x())) * pixel;
            QVERIFY(std::equal(expected, expected + row, to.data.data() + static_cast<size_t>(y) * row));
        }
    }
}

void TimelapseTests::serExportRefusesAndCancelsCleanly()
{
    QTemporaryDir tmp;
    const QString ser = tmp.filePath("clip.ser"), copy = tmp.filePath("clip_part.ser");
    Frame layout;
    layout.width = 24;
    layout.height = 16;
    layout.significantBits = 8;
    const auto fill = [](Frame& f, int index) { std::fill(f.data.begin(), f.data.end(), static_cast<uint8_t>(index)); };
    writeAviTestSer(ser, layout, 6, fill, -1, false);
    const QByteArray before = fileBytes(ser);
    ClipSerExportResult result;
    // The whole recording without a crop. Its times stay relative to an unknown start.
    QVERIFY2(exportSerClipSer(ser, copy, {}, result), qPrintable(result.error));
    QCOMPARE(result.area, QRect(0, 0, 24, 16));
    SerReader part;
    std::string error;
    QVERIFY2(part.open(std::filesystem::path(copy.toStdWString()), 30.0, error), error.c_str());
    QVERIFY(part.hasFrameTimes() && !part.hasAbsoluteTime());
    QCOMPARE(part.frameTime(5) - part.frameTime(0), std::chrono::system_clock::duration(std::chrono::milliseconds{500}));
    part = SerReader(); // Closes the file.

    const QByteArray kept = fileBytes(copy);
    std::atomic<bool> cancel{false};
    QVERIFY(!exportSerClipSer(ser, copy, {}, result, [&](int done, int) { if (done == 3) cancel = true; }, &cancel));
    QVERIFY(result.cancelled);
    QCOMPARE(fileBytes(copy), kept);
    ClipSerExportOptions outside;
    outside.endFrame = 6;
    QVERIFY(!exportSerClipSer(ser, tmp.filePath("none.ser"), outside, result));
    outside = {};
    outside.crop = QRect(30, 30, 5, 5);
    QVERIFY(!exportSerClipSer(ser, tmp.filePath("none.ser"), outside, result));
    QVERIFY(!exportSerClipSer(ser, tmp.filePath("none.avi"), {}, result));
    // Never over the recording itself, however its name is written.
    QVERIFY(!exportSerClipSer(ser, tmp.path() + "/./CLIP.SER", {}, result));
    QCOMPARE(fileBytes(ser), before);
    QCOMPARE(QDir(tmp.path()).entryList(QDir::Files).size(), 2);
}

// Feature-94, opt-in: set SELENEWATCH_AVI_SER to a recording and
// SELENEWATCH_AVI_OUT to a new AVI in a scratch folder. Exports the whole
// recording, compares every frame when the pixels are meant to be identical,
// and keeps the AVI for trying in other programs. Only reads the SER.
void TimelapseTests::aviExportOfARealRecordingIfGiven()
{
    const QString ser = qEnvironmentVariable("SELENEWATCH_AVI_SER");
    const QString avi = qEnvironmentVariable("SELENEWATCH_AVI_OUT");
    if (ser.isEmpty() || avi.isEmpty()) QSKIP("Set SELENEWATCH_AVI_SER and SELENEWATCH_AVI_OUT.");
    ClipAviExportResult result;
    QElapsedTimer timer;
    timer.start();
    QVERIFY2(exportSerClipAvi(ser, avi, {}, result), qPrintable(result.error));
    qInfo().noquote() << result.plan.conversion << result.plan.frames() << "frames," << QFileInfo(avi).size()
                      << "bytes in" << timer.elapsed() << "ms," << result.gaps << "gaps";
    SerReader source;
    AviReader copy;
    std::string error;
    QVERIFY2(source.open(std::filesystem::path(ser.toStdWString()), 30.0, error), error.c_str());
    QVERIFY2(copy.open(std::filesystem::path(avi.toStdWString()), 30.0, error), error.c_str());
    QCOMPARE(copy.frameCount(), source.frameCount());
    qInfo().noquote() << QString::fromStdString(copy.indexUsed()) << QString::fromStdString(copy.describe().frameRate);
    if (!result.plan.identical) return;
    Frame from, to;
    from.data.resize(source.frameBytes());
    to.data.resize(copy.frameBytes());
    for (int f = 0; f < source.frameCount(); ++f)
    {
        QVERIFY2(source.readFrame(f, from, error), error.c_str());
        QVERIFY2(copy.readFrame(f, to, error), error.c_str());
        const bool tripled = result.plan.pixels == AviWriter::Pixels::GreyAsRgb24;
        QVERIFY2(tripled ? std::ranges::equal(threeTimes(from.data), to.data) : from.data == to.data, qPrintable(QString("frame %1").arg(f)));
    }
}

// Feature-84, opt-in: set SELENEWATCH_SHARPEN_FITS to an unsharpened stack to
// report its limb blur and how long each step takes on it and on a 12 MP copy
// (the stack tiled). Reads the file only. SELENEWATCH_SHARPEN_OUT can name a
// scratch folder for PNG comparisons, all stretched with the unsharpened levels.
void TimelapseTests::sharpeningTimesOnARealStackIfGiven()
{
    const QString path = qEnvironmentVariable("SELENEWATCH_SHARPEN_FITS");
    if (path.isEmpty()) QSKIP("Set SELENEWATCH_SHARPEN_FITS to an unsharpened FITS stack.");
    FitsImage stack;
    QString error;
    QVERIFY2(readFitsFloat(path, stack, error), qPrintable(error));
    const LimbPsfMeasurement limb = measureLimbPsf(stack);
    if (limb.ok)
        qInfo("Limb blur: %.2f px (quartiles %.2f-%.2f, %d profiles)", limb.sigma, limb.lowerQuartile, limb.upperQuartile, limb.profiles);
    else
        qInfo("Limb blur not measured: %s", qPrintable(limb.error));
    const double sigma = limb.ok ? limb.sigma : 1.5;

    FitsImage large;
    large.channels = stack.channels;
    const int tiles = std::max(1, static_cast<int>(std::ceil(std::sqrt(12.0e6 / (static_cast<double>(stack.width) * stack.height)))));
    large.width = stack.width * tiles;
    large.height = static_cast<int>(std::ceil(12.0e6 / large.width));
    large.pixels.resize(static_cast<size_t>(large.width) * large.height * large.channels);
    for (int c = 0; c < large.channels; ++c)
        for (int y = 0; y < large.height; ++y)
            for (int x = 0; x < large.width; ++x)
                large.pixels[(static_cast<size_t>(c) * large.height + y) * large.width + x] = stack.pixels[
                    (static_cast<size_t>(c) * stack.height + y % stack.height) * stack.width + x % stack.width];

    struct Step { const char* name; SharpeningSettings settings; };
    SharpeningSettings base;
    base.preset = SharpeningPreset::Custom;
    base.method = SharpeningMethod::Wavelets;
    base.psfSigma = sigma;
    std::vector<Step> steps;
    SharpeningSettings lr = base;
    lr.deconvolution = DeconvolutionMethod::LucyRichardson;
    lr.deconvIterations = 30;
    lr.deconvRegularization = 0.0;
    steps.push_back({"Lucy-Richardson, 30 iterations", lr});
    lr.deconvRegularization = 0.002;
    steps.push_back({"Lucy-Richardson, 30 iterations, TV 0.002", lr});
    SharpeningSettings wiener = base;
    wiener.deconvolution = DeconvolutionMethod::Wiener;
    wiener.deconvRegularization = 0.005;
    steps.push_back({"Wiener", wiener});
    SharpeningSettings wavelets = base;
    wavelets.waveletStrength = {1.0, 0.8, 0.5, 0.3, 0.2, 0.1};
    steps.push_back({"Wavelets, 6 layers", wavelets});
    const QString outDir = qEnvironmentVariable("SELENEWATCH_SHARPEN_OUT");
    if (!outDir.isEmpty())
    {
        VideoToneSettings tone;
        double black = 0, white = 1;
        std::array<double, 3> channelBlack{};
        const bool useChannelBlack = resolveStretchLevels(stack, tone, {}, black, white, channelBlack);
        const auto save = [&](const FitsImage& image, const QString& name) {
            const QImage png = toneMapFitsToImage(image, black, white, tone.gamma, 1.0, {}, 0, nullptr,
                BrightnessLevellingMode::Off, true, useChannelBlack ? &channelBlack : nullptr, &tone);
            QVERIFY(png.save(QDir(outDir).filePath(name)));
        };
        save(stack, "0_unsharpened.png");
        SharpeningSettings deconv = base;
        deconv.deconvolution = DeconvolutionMethod::LucyRichardson;
        deconv.psfSigma = std::max(0.5, sigma * 0.85);
        deconv.deconvIterations = 30;
        deconv.deconvRegularization = 0.002;
        save(applyLinearSharpening(stack, deconv), "1_lucy_richardson.png");
        SharpeningSettings both = deconv;
        both.waveletStrength = {0.6, 0.4, 0.0, 0.0, 0.0, 0.0};
        both.waveletDenoise = {0.5, 0.2, 0.0, 0.0, 0.0, 0.0};
        save(applyLinearSharpening(stack, both), "2_lucy_richardson_and_wavelets.png");
        SharpeningSettings old = base;
        old.waveletNoiseFloor = WaveletNoiseFloor::Shared;
        old.waveletStrength = {1.2, 1.0, 0.5, 0.2, 0.0, 0.0};
        old.waveletDenoise = {0.15, 0.05, 0.0, 0.0, 0.0, 0.0};
        save(applyLinearSharpening(stack, old), "3_earlier_moon_fine_wavelets.png");
        qInfo("Comparison PNGs written; deconvolution blur %.2f px", deconv.psfSigma);
    }
    for (const FitsImage* image : {&stack, &large})
    {
        for (const Step& step : steps)
        {
            QElapsedTimer timer;
            timer.start();
            const FitsImage out = applyLinearSharpening(*image, step.settings);
            QVERIFY(out.valid());
            qInfo("%d x %d (%.1f MP): %s took %lld ms", image->width, image->height,
                image->width * static_cast<double>(image->height) / 1e6, step.name, timer.elapsed());
        }
    }
}

QTEST_MAIN(TimelapseTests)
#include "timelapse_tests.moc"
