#include "session/blip_injector.h"
#include "session/star_drift_tracker.h"
#include "capture/event_capture.h"
#include "recording/clip_overview.h"
#include "recording/event_writer.h"
#include "recording/ser_reader.h"
#include "recording/nightly_report.h"
#include "sources/synthetic_scene.h"
#include "detection/target_defaults.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTemporaryDir>
#include <QtGui/QGuiApplication>
#include <QtGui/QImageReader>
#include <QtTest/QTest>

#include <cmath>
#include <array>
#include <filesystem>
#include <functional>
#include <optional>
#include <random>
#include <vector>

namespace {

constexpr uint64_t kGiB = uint64_t{1024} * 1024 * 1024;

std::chrono::system_clock::time_point timeOf(uint64_t index, double fps)
{
    return std::chrono::system_clock::time_point{} + std::chrono::seconds{1'790'000'000}
        + std::chrono::microseconds{std::llround(static_cast<double>(index) * 1e6 / fps)};
}

// A Mono8 frame of a dark sky with Gaussian noise. add gives each pixel's
// signal above the sky level.
std::shared_ptr<Frame> skyFrame(int width, int height, uint64_t index, double fps, std::mt19937& random,
    const std::function<double(int x, int y)>& add = {}, double level = 20, double noise = 2)
{
    auto frame = std::make_shared<Frame>();
    frame->width = width; frame->height = height; frame->frameIndex = index;
    frame->timestamp = timeOf(index, fps);
    frame->testSource = true;
    frame->data.resize(static_cast<size_t>(width) * height);
    std::normal_distribution<double> scatter(0, noise);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            frame->data[static_cast<size_t>(y) * width + x] = static_cast<uint8_t>(
                std::clamp(std::lround(level + (add ? add(x, y) : 0.0) + scatter(random)), 0L, 255L));
    return frame;
}

// A capture with the clips and candidates it produces.
struct CaptureWatch
{
    CaptureWatch(CaptureSettings capture, DetectionSettings detection)
        : capture(capture, [this] { ++candidates; }, [this](EventClip clip) { clips.push_back(std::move(clip)); }, detection) {}
    int candidates{0};
    std::vector<EventClip> clips;
    EventCapture capture;
};

// Feature-54: an untracked star field over a flickering foreground below the
// horizon. The image turns about the frame centre c: a star at sky position s
// appears at c + R(rotation t)(s - c) + d(t), where d carries the drift
// through the turn so that the sky at c always moves at the drift speed.
// dx and dy are that movement at c plus the common seeing wobble. Each star
// also wobbles and changes width on its own. The stars lie on an endless
// lattice, so they enter and leave only at the edges.
struct TripodSky
{
    static constexpr int kWidth = 320, kHeight = 240, kHorizon = 195;
    double drift{0};    // pixels per second
    double wobble{0};   // pixels of common seeing wobble
    double rotation{0}; // radians per second

    [[nodiscard]] double dx(double time) const { return drift * time + wobble * std::sin(time * 11); }
    [[nodiscard]] double dy(double time) const { return drift * time * 0.19 + wobble * std::cos(time * 9); }

    [[nodiscard]] std::shared_ptr<Frame> frame(uint64_t index, double fps, std::mt19937& random) const
    {
        const double time = static_cast<double>(index) / fps;
        auto frame = skyFrame(kWidth, kHeight, index, fps, random, [index](int x, int y) {
            return y >= kHorizon ? (index % 17 < 4 && x > 80 ? 160.0 : 75.0) : 0.0;
        }, 22, 1.6);
        const double centreX = kWidth / 2.0, centreY = kHeight / 2.0;
        const double turn = rotation * time, cosTurn = std::cos(turn), sinTurn = std::sin(turn);
        // d = R(turn) * integral of R(-rotation tau) v dtau, for the drift v.
        const double vx = drift, vy = drift * 0.19;
        const double along = rotation != 0 ? sinTurn / rotation : time;
        const double across = rotation != 0 ? (1 - cosTurn) / rotation : 0;
        const double ix = along * vx + across * vy, iy = -across * vx + along * vy;
        const double shiftX = cosTurn * ix - sinTurn * iy + dx(time) - drift * time;
        const double shiftY = sinTurn * ix + cosTurn * iy + dy(time) - drift * time * 0.19;
        // The sky position now at the frame centre, and the lattice cells around it.
        const double skyX = centreX + cosTurn * -shiftX + sinTurn * -shiftY;
        const double skyY = centreY - sinTurn * -shiftX + cosTurn * -shiftY;
        const int firstColumn = static_cast<int>(std::floor((skyX - 25 - 260) / 58)) - 1;
        const int firstRow = static_cast<int>(std::floor((skyY - 24 - 200) / 43)) - 1;
        for (int row = firstRow; row <= firstRow + 12; ++row)
        {
            for (int column = firstColumn; column <= firstColumn + 11; ++column)
            {
                const double phase = 3.7 * row + 8.1 * column;
                const double sx = 25 + 58 * column + 8 * row - centreX;
                const double sy = 24 + 43 * row + 4 * (((column % 3) + 3) % 3) - centreY;
                const double cx = centreX + cosTurn * sx - sinTurn * sy + shiftX + 0.35 * wobble * std::sin(17 * time + phase);
                const double cy = centreY + sinTurn * sx + cosTurn * sy + shiftY + 0.35 * wobble * std::cos(15 * time + phase);
                if (cx < -7 || cx > kWidth + 7 || cy < -7 || cy > kHorizon + 7) continue;
                const double spread = 1.30 + 0.21 * wobble * std::sin(8 * time + phase);
                const double intensity = 170 + 24 * std::cos(phase);
                const int left = std::max(0, static_cast<int>(std::floor(cx)) - 6);
                const int top = std::max(0, static_cast<int>(std::floor(cy)) - 6);
                for (int y = top; y <= std::min(kHorizon - 1, static_cast<int>(cy) + 6); ++y)
                    for (int x = left; x <= std::min(kWidth - 1, static_cast<int>(cx) + 6); ++x)
                    {
                        const double r2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
                        auto& value = frame->data[static_cast<size_t>(y) * kWidth + x];
                        value = static_cast<uint8_t>(std::min(255L, std::lround(value + intensity * std::exp(-r2 / (2 * spread * spread)))));
                    }
            }
        }
        return frame;
    }
};

// Stores a Mono8 frame as a raw RGGB mosaic of an unbalanced sky: the red and
// blue pixels record less light.
void recordAsMosaic(Frame& frame)
{
    frame.bayer = BayerPattern::RGGB;
    for (int y = 0; y < frame.height; ++y)
        for (int x = 0; x < frame.width; ++x)
        {
            const double gain = (x % 2 == 0 && y % 2 == 0) ? 0.55 : (x % 2 == 1 && y % 2 == 1) ? 0.7 : 1.0;
            auto& value = frame.data[static_cast<size_t>(y) * frame.width + x];
            value = static_cast<uint8_t>(std::lround(gain * value));
        }
}

// Stars on a 73 x 60 pixel lattice, all moved dx pixels to the right, or
// none when the sky is covered.
std::shared_ptr<Frame> driftingStars(uint64_t index, double fps, double dx, bool covered, std::mt19937& random)
{
    return skyFrame(240, 180, index, fps, random, [dx, covered](int x, int y) {
        if (covered) return 0.0;
        const double sx = std::fmod(x - dx + 7300.0, 73.0) - 36, sy = y % 60 - 30 + 0.2 * std::floor((x - dx) / 73.0);
        return 175 * std::exp(-(sx * sx + sy * sy) / (2 * 1.4 * 1.4));
    });
}

QString contents(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(file.readAll());
}

// Writes clips and waits for their results.
std::vector<ClipWriteResult> write(const QString& folder, std::vector<EventClip> clips,
    EventWriter::FreeSpace freeSpace = {}, bool sessionLayout = false)
{
    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, folder, 512 * 1024 * 1024, [&](const auto& result) { results.push_back(result); });
    if (sessionLayout) writer.setOutputRoot(folder, true);
    if (freeSpace) writer.setFreeSpace(std::move(freeSpace));
    const size_t count = clips.size();
    for (auto& clip : clips) writer.submit(std::move(clip));
    for (int wait = 0; wait < 1000 && results.size() < count; ++wait) QTest::qWait(10);
    return results;
}

} // namespace

// Feature-11: watching the sky.
class SkyTest : public QObject
{
    Q_OBJECT
private slots:
    void aDiagonalStreakFiresOnlyInSkyMode();
    void lightningIsOneClipOfLargeBrighteningsOnlyInSkyMode();
    void aSlowRampFiresNothing();
    void aDriftingStarIsReleasedAndItsClipEnds();
    void starDriftKeepsTrailsAndReducesFalseCandidates_data();
    void starDriftKeepsTrailsAndReducesFalseCandidates();
    void starDriftFallsBackAndReacquires();
    void starDriftTracksAcrossLongerFrameIntervals();
    void starDriftCoastsThroughABriefLoss_data();
    void starDriftHoldsRegistrationForMinutes_data();
    void starDriftHoldsRegistrationForMinutes();
    void starDriftCoastsThroughABriefLoss();
    void starDriftMatchesHighAndLowAlignedMono16();
    void shiftedSkyKeepsTheMaskAtCameraCoordinates();
    void aSkyPixelLearnsBeforeItMayTrigger();
    void aMovingPointKeepsFiringPastTheReleaseLimit();
    void aMaskedFlashDoesNotFireAndItsPixelsAreSaved();
    void aClipBelowTheDiskReserveIsLoggedButNotWritten();
    void linkedSkyClipsDoNotRepeatTheirHistory();
    void syntheticSkySceneAndExtendedBlips();
};

// Feature-54: fixed tripod, 3.75 µm pixels and near-equatorial drift.
// Each row has the same stars and injected trails with different image
// scales and common plus independent star wobble. The raw colour rows store
// the same scene as an RGGB mosaic with unbalanced channel gains.
void SkyTest::starDriftKeepsTrailsAndReducesFalseCandidates_data()
{
    QTest::addColumn<double>("drift");
    QTest::addColumn<double>("wobble");
    QTest::addColumn<bool>("bayer");
    for (const bool bayer : {false, true})
        for (const auto& [focal, speed] : {std::pair{85, 1.6}, {200, 3.9}, {400, 7.8}, {800, 15.5}})
        {
            for (const auto& [name, amount] : {std::pair{"steady", 0.04}, {"moderate", 0.30}, {"rough", 0.65}})
                QTest::newRow(qPrintable(QString("%1mm-%2%3").arg(focal).arg(name).arg(bayer ? "-rggb" : "")))
                    << speed << amount << bayer;
        }
}

void SkyTest::starDriftKeepsTrailsAndReducesFalseCandidates()
{
    QFETCH(double, drift);
    QFETCH(double, wobble);
    QFETCH(bool, bayer);
    constexpr int width = TripodSky::kWidth, height = TripodSky::kHeight, horizon = TripodSky::kHorizon;
    const TripodSky sky{drift, wobble};
    constexpr double fps = 25;
    constexpr uint64_t frames = 350;
    constexpr std::array<uint64_t, 3> trails{125, 207, 285};
    DetectionSettings settings = defaultDetectionSettings(Watch::Sky);
    settings.mask = DetectionMask({DetectionMask::rectangle(0, horizon, width, height - horizon)});
    FlashDetector baseline(settings);
    settings.compensateStarDrift = true;
    FlashDetector compensated(settings);
    baseline.setWarmupEnabled(true);
    compensated.setWarmupEnabled(true);
    StarDriftTracker tracker;
    std::mt19937 random(54);
    std::array<bool, trails.size()> before{}, after{};
    int falseBefore = 0, falseAfter = 0, locked = 0, recentered = 0;
    double trackerMs = 0, detectorMs = 0;
    // The registration error is the reported shift, with the recentering,
    // less the common star motion. Its spread is what the detector sees.
    double movedX = 0, movedY = 0;
    std::array<double, 2> errorSum{}, errorSquares{};
    int errorFrames = 0;
    for (uint64_t index = 0; index < frames; ++index)
    {
        const double time = index / fps;
        const double dx = sky.dx(time), dy = sky.dy(time);
        auto frame = sky.frame(index, fps, random);
        for (size_t event = 0; event < trails.size(); ++event)
            if (index >= trails[event] && index < trails[event] + 3)
            {
                const int offset = 16 * static_cast<int>(index - trails[event]);
                for (int y = 0; y < 16; ++y)
                    for (int x = 0; x < 3; ++x)
                    {
                        auto& value = frame->data[static_cast<size_t>(45 + 38 * event + y) * width + 110 + offset + y + x];
                        value = static_cast<uint8_t>(std::min(255, value + 27));
                    }
            }
        if (bayer) recordAsMosaic(*frame);
        const auto step = tracker.step(*frame, settings.mask);
        if (step.resetDetector) compensated.reset(false);
        if (step.recenterStepX || step.recenterStepY)
        {
            ++recentered;
            compensated.recenterReference(step.recenterStepX, step.recenterStepY, *frame, step.shift);
        }
        movedX += step.recenterStepX; movedY += step.recenterStepY;
        if (step.shift.state == StabilizationState::Locked)
        {
            ++locked;
            const std::array<double, 2> error{step.shift.dx + movedX - dx, step.shift.dy + movedY - dy};
            for (size_t axis = 0; axis < 2; ++axis)
            {
                errorSum[axis] += error[axis];
                errorSquares[axis] += error[axis] * error[axis];
            }
            ++errorFrames;
        }
        trackerMs += step.shift.estimatorMs;

        const auto score = [&](FlashDetector& detector, FrameShift shift, auto& recovered, int& falseCandidates) {
            detector.analyze(*frame, {}, shift);
            for (const auto& candidate : detector.candidates())
            {
                bool injected = false;
                for (size_t event = 0; event < trails.size(); ++event)
                    if (index >= trails[event] && index < trails[event] + 3
                        && candidate.peakX >= 107 && candidate.peakX <= 167
                        && candidate.peakY >= 42 + 38 * event && candidate.peakY <= 63 + 38 * event)
                    {
                        recovered[event] = true;
                        injected = true;
                    }
                if (!injected) ++falseCandidates;
            }
            detector.updateReference(*frame);
        };
        score(baseline, {}, before, falseBefore);
        score(compensated, step.shift, after, falseAfter);
        detectorMs += compensated.summary().processingMs;
    }
    const auto found = [](const auto& flags) { return std::count(flags.begin(), flags.end(), true); };
    double variance = 0;
    for (size_t axis = 0; axis < 2 && errorFrames; ++axis)
    {
        const double mean = errorSum[axis] / errorFrames;
        variance += std::max(0.0, errorSquares[axis] / errorFrames - mean * mean);
    }
    const double spread = std::sqrt(variance);
    qInfo("%s drift %.1f px/s, wobble %.2f px: false %d -> %d, trails %lld -> %lld, locked %d, recentered %d, registration spread %.3f px, tracker %.2f ms/frame, detector %.2f ms/frame",
        bayer ? "rggb" : "mono", drift, wobble, falseBefore, falseAfter, static_cast<long long>(found(before)), static_cast<long long>(found(after)),
        locked, recentered, spread, trackerMs / frames, detectorMs / frames);
    QVERIFY(locked > static_cast<int>(frames * 0.85));
    QVERIFY(drift < 3 || recentered > 0);
    QVERIFY(falseAfter <= falseBefore);
    QCOMPARE(found(after), static_cast<ptrdiff_t>(trails.size()));
}

void SkyTest::starDriftFallsBackAndReacquires()
{
    StarDriftTracker tracker;
    std::mt19937 random(100);
    bool held = false, fellBack = false, recovered = false;
    for (uint64_t i = 0; i < 60; ++i)
    {
        const bool obscured = i >= 19 && i < 36;
        const auto frame = skyFrame(120, 120, i, 10, random, [obscured](int x, int y) {
            const int dx = x % 40 - 20, dy = y % 40 - 20;
            return obscured ? 0.0 : 180 * std::exp(-(dx * dx + dy * dy) / 4.0);
        });
        const auto step = tracker.step(*frame, {});
        if (i == 10) QCOMPARE(step.shift.state, StabilizationState::Locked);
        if (obscured && step.shift.state == StabilizationState::GraceHold) held = true;
        if (obscured && step.shift.state == StabilizationState::LostFallback && step.resetDetector)
        {
            fellBack = true;
            QCOMPARE(step.shift.mode, ShiftMode::Off);
        }
        if (i >= 36 && step.shift.state == StabilizationState::Locked && step.resetDetector) recovered = true;
    }
    QVERIFY(held);
    QVERIFY(fellBack);
    QVERIFY(recovered);
}

void SkyTest::shiftedSkyKeepsTheMaskAtCameraCoordinates()
{
    DetectionSettings settings = defaultDetectionSettings(Watch::Sky);
    settings.compensateStarDrift = true;
    settings.mask = DetectionMask({DetectionMask::rectangle(0, 28, 80, 32)});
    FlashDetector detector(settings);
    std::mt19937 random(101);
    // Each sky pixel learns for a second (25 frames) before it may trigger.
    for (uint64_t i = 0; i < 43; ++i)
    {
        const auto frame = skyFrame(80, 60, i, 25, random, [i](int x, int y) {
            if (i == 40 && y >= 28) return 200.0;
            if (i == 42 && y >= 22 && y < 27 && x > 25 && x < 42) return 150.0;
            return 0.0;
        });
        FrameShift shift{ShiftMode::Subpixel, 0.5, i >= 38 ? 5.5 : 3.5,
            StabilizationState::Locked, StabilizationMethod::StarField};
        detector.analyze(*frame, {DetectionOverlay::Mask, -1, -1, true}, shift);
        if (i == 40)
        {
            QVERIFY(detector.candidates().empty());
            const auto view = detector.view();
            QVERIFY(view.map && view.map->values[28 * 80 + 40] == 1.0f);
        }
        if (i == 42)
        {
            QVERIFY(!detector.candidates().empty());
            QVERIFY(detector.candidates().front().peakY < 28);
        }
        detector.updateReference(*frame);
    }
}

// A twinkling star drifts out of the camera-fixed mask, two pixels a frame.
// Its pixels are new to the aligned reference, so they learn their own noise
// before they may trigger. A flash on pixels that have learned is found.
void SkyTest::aSkyPixelLearnsBeforeItMayTrigger()
{
    DetectionSettings settings = defaultDetectionSettings(Watch::Sky);
    settings.compensateStarDrift = true;
    settings.mask = DetectionMask({DetectionMask::rectangle(120, 0, 80, 60)});
    FlashDetector detector(settings);
    std::mt19937 random(103);
    std::uniform_real_distribution<double> twinkle(0.7, 1.3);
    bool flashFound = false;
    for (uint64_t i = 0; i <= 50; ++i)
    {
        const double dx = -2.0 * static_cast<double>(i);
        const double brightness = 150 * twinkle(random);
        const auto frame = skyFrame(200, 60, i, 25, random, [&](int x, int y) {
            const double r2 = (x - (160 + dx)) * (x - (160 + dx)) + (y - 40) * (y - 40);
            const double star = brightness * std::exp(-r2 / (2 * 2.0 * 2.0));
            const bool flash = i == 50 && x >= 20 && x < 30 && y >= 10 && y < 15;
            return star + (flash ? 60.0 : 0.0);
        });
        FrameShift shift{ShiftMode::Subpixel, dx, 0.25, StabilizationState::Locked, StabilizationMethod::StarField};
        shift.driftSpeed = 50;
        detector.analyze(*frame, {}, shift);
        for (const auto& candidate : detector.candidates())
        {
            QCOMPARE(candidate.starDriftSpeed, 50.0);
            if (i == 50 && candidate.peakY < 20) flashFound = true;
            else QFAIL(qPrintable(QString("frame %1: candidate at %2, %3").arg(i).arg(candidate.peakX).arg(candidate.peakY)));
        }
        detector.updateReference(*frame);
    }
    QVERIFY(flashFound);
}

void SkyTest::starDriftTracksAcrossLongerFrameIntervals()
{
    StarDriftTracker tracker;
    std::mt19937 random(102);
    int locked = 0;
    for (uint64_t i = 0; i < 16; ++i)
    {
        const auto frame = skyFrame(300, 210, i, 1, random, [i](int x, int y) {
            // The next exposure has moved the stars 15 pixels. The fixed
            // isolated bright pixel in each tile competes for anchor selection.
            if (x % 100 == 24 && y % 70 == 46) return 235.0;
            const int dx = (x + 300 - static_cast<int>(15 * i)) % 73 - 32;
            const int dy = y % 64 - 28;
            return 175 * std::exp(-dx * dx / 9.0 - dy * dy / 4.0);
        });
        const auto step = tracker.step(*frame, {});
        if (step.shift.state == StabilizationState::Locked)
        {
            ++locked;
            if (i >= 10) QVERIFY(std::abs(step.shift.driftSpeed - 15) < 2.0);
        }
    }
    QVERIFY(locked >= 13);
}

// Three minutes of an untracked field at 10 frames a second. The registration
// error at the frame centre should not wander within the Slow & faint sky
// reference time, with or without the slow turn of the field on an
// alt-azimuth tripod: 4e-4 rad/s here moves the corners as 1e-4 rad/s moves
// those of a 1280-pixel frame.
void SkyTest::starDriftHoldsRegistrationForMinutes_data()
{
    QTest::addColumn<double>("drift");
    QTest::addColumn<double>("wobble");
    QTest::addColumn<double>("rotation");
    QTest::newRow("400mm-rough") << 7.8 << 0.65 << 0.0;
    QTest::newRow("400mm-rough-turning") << 7.8 << 0.65 << 4e-4;
    QTest::newRow("85mm-moderate-turning") << 1.6 << 0.30 << 4e-4;
}

void SkyTest::starDriftHoldsRegistrationForMinutes()
{
    QFETCH(double, drift);
    QFETCH(double, wobble);
    QFETCH(double, rotation);
    const TripodSky sky{drift, wobble, rotation};
    constexpr double fps = 10;
    constexpr uint64_t frames = 1800;
    // The error is averaged over each second, so the comparison over 10 s
    // shows how the registration wanders rather than its frame-to-frame jitter.
    constexpr uint64_t block = 10, apart = 10;
    DetectionSettings settings = defaultDetectionSettings(Watch::Sky);
    settings.mask = DetectionMask({DetectionMask::rectangle(0, TripodSky::kHorizon, TripodSky::kWidth,
        TripodSky::kHeight - TripodSky::kHorizon)});
    settings.compensateStarDrift = true;
    FlashDetector detector(settings);
    detector.setWarmupEnabled(true);
    StarDriftTracker tracker;
    std::mt19937 random(105);
    int falseCandidates = 0, locked = 0, references = 0;
    double movedX = 0, movedY = 0, wander = 0;
    std::vector<std::array<double, 3>> blocks(frames / block); // summed x and y errors, and their frames
    for (uint64_t index = 0; index < frames; ++index)
    {
        const double time = index / fps;
        const auto frame = sky.frame(index, fps, random);
        const auto step = tracker.step(*frame, settings.mask);
        if (step.resetDetector)
        {
            detector.reset(false);
            ++references;
        }
        if (step.recenterStepX || step.recenterStepY)
        {
            movedX += step.recenterStepX; movedY += step.recenterStepY;
            detector.recenterReference(step.recenterStepX, step.recenterStepY, *frame, step.shift);
        }
        if (step.shift.state == StabilizationState::Locked)
        {
            ++locked;
            auto& sums = blocks[index / block];
            sums[0] += step.shift.dx + movedX - sky.dx(time);
            sums[1] += step.shift.dy + movedY - sky.dy(time);
            sums[2] += 1;
        }
        detector.analyze(*frame, {}, step.shift);
        falseCandidates += static_cast<int>(detector.candidates().size());
        detector.updateReference(*frame);
    }
    for (size_t k = apart; k < blocks.size(); ++k)
    {
        const auto& now = blocks[k];
        const auto& then = blocks[k - apart];
        if (now[2] < block || then[2] < block) continue;
        wander = std::max(wander, std::hypot(now[0] / now[2] - then[0] / then[2], now[1] / now[2] - then[1] / then[2]));
    }
    qInfo("drift %.1f px/s, wobble %.2f px, rotation %.0e rad/s: false %d, locked %d of %d, references %d, "
          "largest 10 s change of the 1 s mean registration %.3f px",
        drift, wobble, rotation, falseCandidates, locked, static_cast<int>(frames), references, wander);
    QVERIFY(locked > static_cast<int>(frames * 0.95));
    // Replacing every star at once let the registration walk 0.44 px in
    // 10 s without rotation and 0.85 px with it.
    QVERIFY(wander < (rotation > 0 ? 0.35 : 0.15));
}

// The stars move 15 pixels a second and disappear for a moment: 0.4 s of a
// fast watch, or one frame of a slow one. The shift keeps following them at
// their measured speed and the lock continues without a new reference.
void SkyTest::starDriftCoastsThroughABriefLoss_data()
{
    QTest::addColumn<double>("fps");
    QTest::addColumn<int>("frames");
    QTest::addColumn<int>("coveredFrom");
    QTest::addColumn<int>("covered");
    QTest::newRow("fast") << 30.0 << 180 << 150 << 12;
    QTest::newRow("slow") << 1.0 << 20 << 12 << 1;
}

void SkyTest::starDriftCoastsThroughABriefLoss()
{
    QFETCH(double, fps);
    QFETCH(int, frames);
    QFETCH(int, coveredFrom);
    QFETCH(int, covered);
    StarDriftTracker tracker;
    std::mt19937 random(104);
    double moved = 0, before = 0, worst = 0;
    for (int i = 0; i < frames; ++i)
    {
        const double dx = 15.0 * i / fps;
        const bool hidden = i >= coveredFrom && i < coveredFrom + covered;
        const auto frame = driftingStars(static_cast<uint64_t>(i), fps, dx, hidden, random);
        const auto step = tracker.step(*frame, {});
        moved += step.recenterStepX;
        const double error = step.shift.dx + moved - dx;
        if (i == coveredFrom - 1)
        {
            QCOMPARE(step.shift.state, StabilizationState::Locked);
            before = error;
        }
        if (hidden)
        {
            QCOMPARE(step.shift.state, StabilizationState::GraceHold);
            worst = std::max(worst, std::abs(error - before));
        }
        if (i >= coveredFrom + covered)
        {
            QVERIFY(!step.resetDetector);
            QCOMPARE(step.shift.state, StabilizationState::Locked);
        }
    }
    qInfo("largest coasting error %.2f px", worst);
    QVERIFY(worst < 1.0);
}

// Done-when 2 and 8: a 3-pixel-wide streak at 45 degrees, 20 pixels a frame.
void SkyTest::aDiagonalStreakFiresOnlyInSkyMode()
{
    for (const Target target : {Target::Moon, Target::Sky})
    {
        std::mt19937 random(21);
        CaptureWatch watch(defaultCaptureSettings(target), defaultDetectionSettings(target));
        for (uint64_t i = 0; i < 260; ++i)
        {
            const int start = i >= 30 && i < 39 ? 10 + 20 * static_cast<int>(i - 30) : -1000;
            watch.capture.onFrame(skyFrame(200, 200, i, 30, random, [start](int x, int y) {
                return x >= start && x < start + 20 && std::abs(x - y) <= 1 ? 120.0 : 0.0;
            }));
        }
        watch.capture.finishPartial();
        if (target == Target::Moon)
        {
            // Each segment is about seven times as spread out as its pixels.
            QCOMPARE(watch.candidates, 0);
            QVERIFY(watch.clips.empty());
            continue;
        }
        QCOMPARE(watch.candidates, 1);
        QCOMPARE(watch.clips.size(), size_t{1});
        const EventClip& clip = watch.clips[0];
        QCOMPARE(clip.endReason, std::string("post-event interval complete"));
        QVERIFY(clip.frames.front()->frameIndex < 30 && clip.frames.back()->frameIndex > 38);

        OverviewRequest request;
        request.onsetFrameIndex = clip.triggers.front().onsetFrameIndex;
        const ClipOverview overview = makeClipOverview(clip.frames, request);
        QVERIFY2(overview.changedBounds.left() <= 11 && overview.changedBounds.right() >= 188,
            qPrintable(QString("%1 to %2").arg(overview.changedBounds.left()).arg(overview.changedBounds.right())));
        QVERIFY(overview.activity.contains("moved"));
    }
}

// Done-when 3: three strokes over 40% of the frame, 0.3 s apart.
void SkyTest::lightningIsOneClipOfLargeBrighteningsOnlyInSkyMode()
{
    // The mean noise the detector holds for the struck area.
    const auto areaNoise = [](const EventCapture& capture) {
        const auto map = capture.detectionView().map;
        double sum = 0;
        int count = 0;
        for (int y = 0; y < map->height; ++y)
            for (int x = 0; x < 40; ++x) { sum += map->values[static_cast<size_t>(y) * map->width + x]; ++count; }
        return sum / count;
    };
    for (const Target target : {Target::Moon, Target::Sky})
    {
        std::mt19937 random(22);
        CaptureWatch watch(defaultCaptureSettings(target), defaultDetectionSettings(target));
        double before = 0, after = 0;
        int afterFirstStroke = 0;
        for (uint64_t i = 0; i < 320; ++i)
        {
            const bool stroke = i == 100 || i == 109 || i == 118;
            const bool measure = i == 99 || i == 125;
            watch.capture.onFrame(skyFrame(100, 100, i, 30, random, [stroke](int x, int) { return stroke && x < 40 ? 40.0 : 0.0; }),
                {measure ? DetectionOverlay::Noise : DetectionOverlay::None, -1, -1, measure});
            if (i == 99) before = areaNoise(watch.capture);
            if (i == 108) afterFirstStroke = watch.candidates;
            if (i == 125) after = areaNoise(watch.capture);
        }
        watch.capture.finishPartial();
        if (target == Target::Moon)
        {
            // No large brightening on the Moon, and the first stroke is too
            // large to be a patch. The Moon learns each stroke, so its noise
            // rises; by the third, the struck area is near K and breaks into
            // patches small enough to pass. That is the Moon's behaviour
            // before Feature-11, kept as it was.
            QCOMPARE(afterFirstStroke, 0);
            for (const EventClip& clip : watch.clips)
                for (const ClipTrigger& trigger : clip.triggers) QCOMPARE(trigger.change, ChangeKind::Rise);
            continue;
        }
        QCOMPARE(watch.candidates, 3);
        QCOMPARE(watch.clips.size(), size_t{1});
        QCOMPARE(watch.clips[0].triggers.size(), size_t{3});
        for (const ClipTrigger& trigger : watch.clips[0].triggers)
        {
            QCOMPARE(trigger.change, ChangeKind::LargeRise);
            QVERIFY(std::abs(trigger.share - 0.4) < 0.02);
        }
        // The strokes were not learned, so the noise did not rise after them.
        QVERIFY2(std::abs(after / before - 1) < 0.1, qPrintable(QString("%1 then %2").arg(before).arg(after)));

        QTemporaryDir directory;
        const auto results = write(directory.path(), std::move(watch.clips));
        QCOMPARE(results.size(), size_t{1});
        const QDir folder(results[0].folder);
        const QString text = contents(folder.filePath("event.txt"));
        QVERIFY(text.contains("mode: sky\n"));
        QCOMPARE(text.count(" kind=brightening share="), 3);
        QVERIFY(text.contains(" brightening_share=0.02 release_seconds=20"));
        QVERIFY(text.contains("preview_gif: 04_event_preview.gif "));
        QVERIFY(QFile::exists(folder.filePath("04_event_preview.gif")));
        QImageReader gif(folder.filePath("04_event_preview.gif"));
        QVERIFY(gif.imageCount() >= 1 && gif.imageCount() <= 10);
        QVERIFY(QFileInfo(folder.filePath("04_event_preview.gif")).size() <= 512 * 1024);
        QVERIFY(contents(QDir(directory.path()).filePath("candidates.txt")).contains(" mode=sky "));
    }
}

// Done-when 3: a twilight over ten minutes, at two frames a second.
void SkyTest::aSlowRampFiresNothing()
{
    for (const Target target : {Target::Moon, Target::Sky})
    {
        std::mt19937 random(23);
        CaptureWatch watch(defaultCaptureSettings(target), defaultDetectionSettings(target));
        for (uint64_t i = 0; i < 1200; ++i)
            watch.capture.onFrame(skyFrame(64, 64, i, 2, random, {}, 10 + 190.0 * static_cast<double>(i) / 1199));
        watch.capture.finishPartial();
        QCOMPARE(watch.candidates, 0);
    }
}

// Done-when 4: a star drifting past a fixed camera at 0.2 px a second. The
// release limit is 3 s here to keep the test short; the rule is the same at 20 s.
void SkyTest::aDriftingStarIsReleasedAndItsClipEnds()
{
    std::mt19937 random(24);
    DetectionSettings detection = defaultDetectionSettings(Target::Sky);
    detection.releaseSeconds = 3;
    CaptureWatch watch(defaultCaptureSettings(Target::Sky), detection);
    constexpr double fps = 10;
    for (uint64_t i = 0; i < 260; ++i)
    {
        const double seconds = static_cast<double>(i) / fps;
        watch.capture.onFrame(skyFrame(60, 48, i, fps, random, [i, seconds](int x, int y) {
            if (i < 20) return 0.0;
            const double dx = x - (30 + 0.2 * seconds), dy = y - 24.0;
            return 100 * std::exp(-(dx * dx + dy * dy) / (2 * 1.2 * 1.2));
        }));
    }
    QVERIFY(!watch.capture.detectionSummary().firing);
    QCOMPARE(watch.candidates, 1);
    QCOMPARE(watch.clips.size(), size_t{1});
    const EventClip& clip = watch.clips[0];
    QCOMPARE(clip.endReason, std::string("post-event interval complete"));
    QCOMPARE(clip.releases.size(), size_t{1});
    const double releasedAfter = std::chrono::duration<double>(clip.releases[0].time - timeOf(20, fps)).count();
    QVERIFY2(std::abs(releasedAfter - 3) < 0.15, qPrintable(QString::number(releasedAfter)));
    // Learned within a few seconds of the release, then one quiet tail of 5 s.
    const double endedAfter = std::chrono::duration<double>(clip.frames.back()->timestamp - clip.releases[0].time).count();
    QVERIFY2(endedAfter >= 5 && endedAfter < 12, qPrintable(QString::number(endedAfter)));
}

// Done-when 4: a point crossing at 5 px a frame stays on new pixels, so it
// keeps firing after the release limit until it leaves the frame. It is
// smeared over 6 pixels along its motion, as an exposure of a moving light
// is, so each frame's patch touches the one before.
void SkyTest::aMovingPointKeepsFiringPastTheReleaseLimit()
{
    std::mt19937 random(25);
    DetectionSettings detection = defaultDetectionSettings(Target::Sky);
    detection.releaseSeconds = 3;
    CaptureWatch watch(defaultCaptureSettings(Target::Sky), detection);
    constexpr double fps = 10;
    for (uint64_t i = 0; i < 110; ++i)
    {
        const int x0 = i >= 20 ? 5 + 5 * static_cast<int>(i - 20) : -1000;
        watch.capture.onFrame(skyFrame(400, 40, i, fps, random, [x0](int x, int y) {
            return x >= x0 && x < x0 + 6 && y >= 18 && y < 21 ? 100.0 : 0.0;
        }));
        // Fully inside the frame from frame 20 to frame 96; the limit is reached at frame 50.
        if (i >= 20 && i <= 96) QVERIFY2(watch.capture.detectionSummary().firing, qPrintable(QString("frame %1").arg(i)));
    }
    watch.capture.finishPartial();
    QCOMPARE(watch.candidates, 1);
    QCOMPARE(watch.clips.size(), size_t{1});
    QCOMPARE(watch.clips[0].releases.size(), size_t{1});
}

// Done-when 5: the ground is masked. A flash on it does not fire; one in the
// sky does, and the saved frames hold the masked pixels unchanged.
void SkyTest::aMaskedFlashDoesNotFireAndItsPixelsAreSaved()
{
    std::mt19937 random(26);
    DetectionSettings detection = defaultDetectionSettings(Target::Sky);
    detection.mask = DetectionMask({DetectionMask::rectangle(0, 40, 100, 20)});
    CaptureWatch watch(defaultCaptureSettings(Target::Sky), detection);
    std::vector<FramePtr> sent;
    for (uint64_t i = 0; i < 260; ++i)
    {
        const bool ground = i == 30, sky = i == 60;
        sent.push_back(skyFrame(100, 60, i, 30, random, [ground, sky](int x, int y) {
            const bool onGround = ground && x >= 50 && x < 53 && y >= 50 && y < 53;
            const bool inSky = sky && x >= 50 && x < 53 && y >= 10 && y < 13;
            return onGround || inSky ? 80.0 : 0.0;
        }));
        watch.capture.onFrame(sent.back());
    }
    watch.capture.finishPartial();
    QCOMPARE(watch.candidates, 1);
    QCOMPARE(watch.clips.size(), size_t{1});
    const int peakY = watch.clips[0].triggers.front().peakY;
    QVERIFY(peakY >= 10 && peakY < 13);

    QTemporaryDir directory;
    const auto results = write(directory.path(), std::move(watch.clips));
    QCOMPARE(results.size(), size_t{1});
    const QDir folder(results[0].folder);
    QVERIFY(contents(folder.filePath("event.txt")).contains(" mask=0,40_100,40_100,60_0,60"));
    SerReader reader;
    std::string error;
    QVERIFY2(reader.open(std::filesystem::path(folder.filePath("event.ser").toStdWString()), 30, error), error.c_str());
    // The clip starts at frame 0, so position 30 is the masked flash.
    QCOMPARE(reader.frameNumber(30), uint64_t{30});
    Frame read;
    read.data.resize(reader.frameBytes());
    QVERIFY(reader.readFrame(30, read, error));
    QCOMPARE(read.data, sent[30]->data);
}

// Done-when 6: below the disk reserve the clip is not written, and its
// candidate is still on record.
void SkyTest::aClipBelowTheDiskReserveIsLoggedButNotWritten()
{
    const auto clipWithReserve = [](uint64_t reserve) {
        std::mt19937 random(27);
        EventClip clip;
        clip.stream.source = "TEST: constructed disk reserve clip";
        for (uint64_t i = 0; i < 3; ++i) clip.frames.push_back(skyFrame(32, 24, i, 30, random));
        clip.triggers.push_back({1, 1, clip.frames[1]->timestamp, 9, false});
        clip.captureSettings.diskReserveBytes = reserve;
        return clip;
    };
    QTemporaryDir directory;
    std::vector<EventClip> clips;
    clips.push_back(clipWithReserve(10 * kGiB));
    auto results = write(directory.path(), std::move(clips), [](const QString&) { return std::optional<uint64_t>{kGiB}; });
    QCOMPARE(results.size(), size_t{1});
    QCOMPARE(results[0].notSaved, QString("disk reserve"));
    QVERIFY(results[0].diskReserve);
    QCOMPARE(results[0].freeBytes, kGiB);
    QVERIFY(results[0].folder.isEmpty());
    QVERIFY(QDir(directory.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
    const QString log = contents(QDir(directory.path()).filePath("candidates.txt"));
    QVERIFY2(log.contains(" mode=moon ") && log.trimmed().endsWith("not_saved=disk reserve"), qPrintable(log));

    // With room above the reserve the same clip is written.
    clips.clear();
    clips.push_back(clipWithReserve(10 * kGiB));
    results = write(directory.path(), std::move(clips), [](const QString&) { return std::optional<uint64_t>{20 * kGiB}; });
    QCOMPARE(results.size(), size_t{1});
    QVERIFY2(results[0].notSaved.isEmpty(), qPrintable(results[0].notSaved));
    QVERIFY(contents(QDir(results[0].folder).filePath("event.txt")).contains("disk_reserve_bytes: 10737418240\n"));
}

// Done-when 7: an event firing for 5 s with a 2 s maximum. In Sky mode each
// linked clip starts after the one before; on the Moon it repeats the history.
void SkyTest::linkedSkyClipsDoNotRepeatTheirHistory()
{
    for (const Target target : {Target::Moon, Target::Sky})
    {
        std::mt19937 random(28);
        CaptureSettings capture = defaultCaptureSettings(target);
        capture.historySeconds = 1; capture.postSeconds = 1; capture.maxPostSeconds = 2;
        DetectionSettings detection = defaultDetectionSettings(target);
        detection.releaseSeconds = 0;
        CaptureWatch watch(capture, detection);
        for (uint64_t i = 0; i < 300; ++i)
        {
            const bool lit = i >= 30 && i < 180;
            watch.capture.onFrame(skyFrame(60, 40, i, 30, random, [lit](int x, int y) {
                return lit && x >= 30 && x < 33 && y >= 20 && y < 23 ? 80.0 : 0.0;
            }));
        }
        watch.capture.finishPartial();
        QVERIFY(watch.clips.size() >= 3);
        for (size_t c = 1; c < watch.clips.size(); ++c)
        {
            const EventClip& previous = watch.clips[c - 1];
            const EventClip& clip = watch.clips[c];
            QVERIFY(clip.continuesClipTriggeredAt.has_value());
            QVERIFY(*clip.continuesClipTriggeredAt == previous.triggers.front().triggerTime);
            if (target == Target::Sky)
                QCOMPARE(clip.frames.front()->frameIndex, previous.frames.back()->frameIndex + 1);
            else
                QVERIFY(clip.frames.front()->frameIndex <= previous.frames.back()->frameIndex);
            // The frame of its trigger can be in the clip before.
            QCOMPARE(clip.framesBefore, static_cast<int>(std::count_if(clip.frames.begin(), clip.frames.end(),
                [&](const FramePtr& f) { return f->frameIndex < clip.triggers.front().triggerFrameIndex; })));
        }
        if (target == Target::Sky)
        {
            const auto& middle = watch.clips[1];
            const auto& trigger = middle.triggers.front();
            QVERIFY(trigger.track != 0 && trigger.triggerFrameIndex < middle.frames.front()->frameIndex);
            QCOMPARE(trigger.track, middle.patches.front().patches.front().track);
            QTemporaryDir directory;
            const auto results = write(directory.path(), {middle}, {}, true);
            QCOMPARE(results.size(), size_t{1});
            const QString metadata = contents(QDir(results.front().folder).filePath("event.txt"));
            QVERIFY(metadata.contains(QString("patch_track=%1").arg(trigger.track)));
            QVERIFY(metadata.contains("group: other (1 trigger"));
            QString error;
            const QString report = writeNightlyReport(directory.path(), error);
            QVERIFY2(!report.isEmpty(), qPrintable(error));
            QVERIFY(contents(report).contains(QString("followed on %1 frames").arg(middle.patches.size())));
        }
    }
}

void SkyTest::syntheticSkySceneAndExtendedBlips()
{
    // Verify synthetic Sky scene has stars, dark horizon, and does not false-trigger on its own.
    Frame sample;
    paintSyntheticSkyFrame(sample, 320, 240, 0, false);
    QCOMPARE(sample.width, 320);
    QCOMPARE(sample.height, 240);
    int maxUpper = 0;
    double horizonSum = 0;
    int horizonCount = 0;
    for (int y = 0; y < 160; ++y)
        for (int x = 0; x < 320; ++x)
            maxUpper = std::max(maxUpper, static_cast<int>(sample.data[static_cast<size_t>(y) * 320 + x]));
    for (int y = 220; y < 240; ++y)
        for (int x = 0; x < 320; ++x) { horizonSum += sample.data[static_cast<size_t>(y) * 320 + x]; ++horizonCount; }
    QVERIFY2(maxUpper >= 100, qPrintable(QString("Expected stars in synthetic sky, max=%1").arg(maxUpper)));
    QVERIFY2(horizonSum / horizonCount < 14.0, qPrintable(QString("Expected dark horizon, mean=%1").arg(horizonSum / horizonCount)));

    // Moving streak (meteor) and lightning on synthetic sky fire cleanly and classify as expected.
    CaptureWatch watch(defaultCaptureSettings(Target::Sky), defaultDetectionSettings(Target::Sky));
    BlipInjector injector;
    for (uint64_t i = 0; i < 360; ++i)
    {
        auto frame = std::make_shared<Frame>();
        paintSyntheticSkyFrame(*frame, 320, 240, i, false);
        frame->timestamp = timeOf(i, 30);
        frame->testSource = true;
        if (i == 45)
        {
            QVERIFY(injector.request({40, 40, 2.5, 130.0, 6, BlipKind::MovingStreak, 14.0, 8.0}));
        }
        if (i == 230)
        {
            QVERIFY(injector.request({160, 120, 3.0, 50.0, 2, BlipKind::Lightning, 0.0, 0.0}));
        }
        injector.apply(*frame);
        watch.capture.onFrame(std::move(frame));
    }
    watch.capture.finishPartial();
    QVERIFY2(watch.clips.size() >= 2, qPrintable(QString("Expected >= 2 clips (meteor + lightning), got %1").arg(watch.clips.size())));

    bool sawMoving = false;
    bool sawWide = false;
    for (const EventClip& clip : watch.clips)
    {
        OverviewRequest req;
        req.onsetFrameIndex = clip.triggers.front().onsetFrameIndex;
        for (const ClipTrigger& trigger : clip.triggers) req.triggers.push_back(triggerPointOf(trigger));
        const ClipOverview ov = makeClipOverview(clip.frames, req);
        if (ov.description.group == ClipGroup::Moving) sawMoving = true;
        if (ov.description.group == ClipGroup::Wide) sawWide = true;
    }
    QVERIFY2(sawMoving, "Expected the synthetic MovingStreak to be grouped as moving");
    QVERIFY2(sawWide, "Expected the synthetic Lightning to be grouped as wide");

    // DarkTransit subtracts pixels and clamps at 0.
    BlipInjector darkInj;
    QVERIFY(darkInj.request({50, 50, 4.0, 100.0, 2, BlipKind::DarkTransit, 12.0, 0.0}));
    Frame bright;
    bright.width = 100; bright.height = 100; bright.format = PixelFormat::Mono8;
    bright.data.assign(10000, 180);
    bright.frameIndex = 0;
    darkInj.apply(bright);
    QCOMPARE(bright.data[50 * 100 + 50], uint8_t{80});
    QCOMPARE(bright.data[50 * 100 + 62], uint8_t{180});
    bright.data.assign(10000, 180);
    bright.frameIndex = 1;
    darkInj.apply(bright);
    QCOMPARE(bright.data[50 * 100 + 62], uint8_t{80});
}

void SkyTest::starDriftMatchesHighAndLowAlignedMono16()
{
    // Two equivalent 12-bit drifting star streams differing only in bit alignment
    // (Low vs High << 4) must produce identical StarDriftTracker shifts.
    const int w = 240, h = 180;
    const std::vector<std::pair<double, double>> stars{
        {45.0, 40.0}, {120.0, 35.0}, {190.0, 45.0},
        {50.0, 90.0}, {125.0, 95.0}, {195.0, 88.0},
        {48.0, 138.0}, {122.0, 142.0}, {188.0, 135.0},
    };
    auto buildStream = [&](BitAlignment align) {
        StarDriftTracker tracker;
        DetectionMask mask;
        std::vector<FrameShift> shifts;
        for (int n = 0; n < 15; ++n)
        {
            Frame f;
            f.width = w;
            f.height = h;
            f.format = PixelFormat::Mono16;
            f.significantBits = 12;
            f.alignment = align;
            f.frameIndex = static_cast<uint64_t>(n);
            f.timestamp = timeOf(static_cast<uint64_t>(n), 10);
            f.steadyTimestamp = std::chrono::steady_clock::time_point{} + std::chrono::milliseconds{n * 100};
            f.data.resize(static_cast<size_t>(w) * h * 2);
            const double dx = 0.6 * n;
            const double dy = -0.35 * n;
            const int shiftBits = align == BitAlignment::High ? 4 : 0;
            for (int y = 0; y < h; ++y)
            {
                for (int x = 0; x < w; ++x)
                {
                    double adu = 80.0;
                    for (const auto& [sx, sy] : stars)
                    {
                        const double rx = x - (sx + dx);
                        const double ry = y - (sy + dy);
                        const double r2 = rx * rx + ry * ry;
                        if (r2 < 36.0) adu += 1800.0 * std::exp(-r2 / (2.0 * 1.6 * 1.6));
                    }
                    const uint16_t raw = static_cast<uint16_t>(std::clamp(std::lround(adu), 0L, 4095L) << shiftBits);
                    const size_t pos = (static_cast<size_t>(y) * w + x) * 2;
                    f.data[pos] = static_cast<uint8_t>(raw & 0xFF);
                    f.data[pos + 1] = static_cast<uint8_t>(raw >> 8);
                }
            }
            shifts.push_back(tracker.step(f, mask).shift);
        }
        return shifts;
    };

    const auto lowShifts = buildStream(BitAlignment::Low);
    const auto highShifts = buildStream(BitAlignment::High);
    QCOMPARE(lowShifts.size(), highShifts.size());
    QCOMPARE(lowShifts.back().state, StabilizationState::Locked);
    QCOMPARE(highShifts.back().state, StabilizationState::Locked);
    for (size_t i = 0; i < lowShifts.size(); ++i)
    {
        QCOMPARE(highShifts[i].state, lowShifts[i].state);
        QVERIFY2(std::abs(highShifts[i].dx - lowShifts[i].dx) < 1e-6
            && std::abs(highShifts[i].dy - lowShifts[i].dy) < 1e-6,
            qPrintable(QString("frame %1: low=(%2,%3) high=(%4,%5)")
                .arg(i).arg(lowShifts[i].dx).arg(lowShifts[i].dy).arg(highShifts[i].dx).arg(highShifts[i].dy)));
    }
}

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    SkyTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "sky_tests.moc"
