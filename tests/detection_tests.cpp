#include "detector_observation.h"
#include "session/blip_injector.h"
#include "capture/event_capture.h"
#include "core/row_bands.h"
#include "detection/flash_detector.h"
#include "detection/lunar_limb.h"
#include "detection/target_defaults.h"
#include "recording/event_writer.h"
#include "recording/recording_reader.h"
#include "recording/ser_reader.h"
#include "recording/ser_writer.h"
#include "session/frame_stabilizer.h"
#include "session/session.h"
#include "sources/recording_source.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QScopeGuard>
#include <QtCore/QTemporaryDir>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtTest/QTest>

#include <algorithm>
#include <map>
#include <random>
#include <stdexcept>

namespace {

Frame flat(uint64_t index, int value = 100)
{
    Frame frame;
    frame.width = 64; frame.height = 48;
    frame.frameIndex = index;
    frame.timestamp = std::chrono::system_clock::time_point{} + std::chrono::milliseconds{static_cast<int64_t>(index) * 33};
    frame.data.assign(64 * 48, static_cast<uint8_t>(value));
    frame.testSource = true;
    return frame;
}

void patch(Frame& frame, int x, int y, int side, int addition)
{
    for (int row = y; row < y + side; ++row)
        for (int col = x; col < x + side; ++col)
            frame.data[static_cast<size_t>(row) * frame.width + col] += static_cast<uint8_t>(addition);
}

Frame noisy(uint64_t index, std::mt19937& random)
{
    Frame frame = flat(index);
    std::normal_distribution<double> noise(0, 1);
    for (int y = 0; y < frame.height; ++y)
        for (int x = 0; x < frame.width; ++x)
            frame.data[static_cast<size_t>(y) * frame.width + x] = static_cast<uint8_t>(
                std::clamp(static_cast<int>(std::round(100 + noise(random) * (x < 32 ? 1 : 5))), 0, 255));
    return frame;
}

QString contents(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(file.readAll());
}

} // namespace

// Checks detector decisions, background learning and recorded settings with known test signals.
class DetectionTest : public QObject
{
    Q_OBJECT
private slots:
    void glareEstimateMatchesTheAdditionalAllocation()
    {
        const auto charged = [](DetectionSettings settings) {
            MemoryBudget budget(8 * 1024 * 1024);
            FlashDetector detector(settings, budget);
            for (int i = 0; i < 2; ++i)
            {
                const auto frame = flat(i, 30);
                detector.analyze(frame);
                detector.updateReference(frame);
            }
            return budget.usage().used;
        };
        auto masked = defaultDetectionSettings(Watch::MoonFlashes);
        masked.mask = DetectionMask{}.with(DetectionMask::rectangle(20, 10, 4, 6));
        auto plain = masked;
        plain.ignoreMarginPixels = 0;
        constexpr size_t pixels = 64 * 48;
        const auto bytes = [](const DetectionSettings& s) { return FlashDetector::workingBytes(pixels, s); };
        QCOMPARE(bytes(masked) - bytes(plain), pixels);
        QCOMPARE(charged(masked) - charged(plain), pixels);
        masked.ignoreAboveShare = 0;
        QCOMPARE(bytes(masked), bytes(plain));
        QCOMPARE(charged(masked), charged(plain));
    }
    void severalCoresFindTheSame_data();
    void severalCoresFindTheSame();
    void oneFrameAndExactThreshold();
    void rejectsHotPixelsLargeAndScatteredChanges();
    void anIsolatedPixelCannotVetoACompactFlash();
    void twoFrameReferenceIsHeld();
    void nativeMono16AndBayerKeepSubPreviewSignals();
    void localNoiseNormalizesTwoDifferentHalves();
    void settingsAffectTheNextFrame();
    void adjustableModelSettingsReachTheDetector();
    void overlaysChangeNoPixelsOrDecisions();
    void maskOverlayMarksIgnoredPixelsAndMatchesDecisions();
    void aMaskStaysOnItsCameraPixelsWhenStabilized();
    void maskedSamplesNeverBecomeTerrain();
    void rearmingStartsANewWideEpisode();
    void overflowKeepsOnlyCompletePatches();
    void bothLimbPathsBoundTheirFits();
    void noiseGridCoversAllBayerPhases();
    void capturedSettingsAndPeakRemainAtTheirOriginalValues();
    void aOneFrameBlipThroughSessionIsSaved();
    void aLoopFlushesTheClipAtItsBoundary();
    void aLaterPatchTriggersWhileAnotherStaysActive();
    void unrelatedPatchesCannotConfirmEachOther();
    void patchRecordsFollowEachLightInTheStabilizedFrame();
    void aClipTailDoesNotFreezeQuietBackgroundLearning();
    void repeatedFlashesRemainIndependentDuringSixMinutesOfActivity();
    void simultaneousCandidatesAreAllRetained();
    void everyFrameOfAFlashIsCounted();
    void differencesAreCopiedBeforeLearning();
    void patchMergesAndSplitsDoNotDuplicateEvents();
    void aDroppedFrameBreaksPendingConfirmation();
    void aNewWeakerCandidateDoesNotReplaceTheStrongestPeak();
    void aFullyProtectedFieldDoesNotAdvanceLearning();
    void theSunlitSideIsLeftOutForFlashes();
    void theIgnoredAreaGrowsByTheMargin();
    void stabilizedDetectionRecoversShiftedFlashesShadowsAndBayer();
    void frameStabilizerHandlesOcclusionCloudsAndRecenter();
    void faintGroundIsHeldByNearlyTheWholePicture();
    void aWholeMoonIsHeldByItsSurface();
    void aMoonOnALargeSensorIsNoPlanet();
    void anOverexposedMoonIsLockedAsSoonAsItsSurfaceShows();
    void automaticTrackingKeepsTheShortFlashSearchable();
    void enhancedFlashAdmissionAndCapture();
    void enhancedShadowAdmissionAndCapture();
    void flashesWithinHalfASecondAreOneMoment();
    void shadowMotionNeedsContinuousCoverage();
    void matchedFlashesSupplementOnlyCompactSignals();
    void matchedFlashesRespectCoverageAndBudget();
    void stabilizedSessionPreservesRawSerAndLogsMetadata();
    void detectorLearningPeriodSuppressesStartupSpikesAndRearmPreservesState();
    void detectorLearningPeriodSlowRateFloorAndSessionFlow();
    void stabilizedDetectionWithActiveFeatureLockAndGuidePulse();
    void nonDiskStationarySceneUsesFeatureLockWithoutJumping();
    void lunarArtifactFilterKeepsOtherTriggersOnTheFrame();
    void theViewsEdgeIsKnownOnlyAfterEnoughFrames();
    void groundMovedByTheSeeingIsNotAShadow();
    void largeDarkeningExcludesRejectedLunarPixels();
    void lunarLimbMotionLeavesAnUnexplainedShadow();
    void unfilteredLargeDarkeningSkipsPatchesAndKeepsLimbLabels();
};

void DetectionTest::severalCoresFindTheSame_data()
{
    QTest::addColumn<QString>("kind");
    for (const char* kind : {"flashes", "shadows", "overflow", "sky"}) QTest::newRow(kind) << kind;
}

// Feature-130: a large picture is searched in bands of rows, each on its own core. Whatever
// the bands, every measurement, map and learned value must be the one of a single pass.
void DetectionTest::severalCoresFindTheSame()
{
    QFETCH(QString, kind);
    const auto reset = qScopeGuard([] { rowBandsForTests = 0; });
    constexpr int width = 210, height = 150;
    DetectionSettings settings;
    settings.sigma = kind == "overflow" ? 0.6 : 4;
    settings.minPixels = 3;
    if (kind == "flashes") { settings.enhancedFlashes = true; settings.stabilizeDetection = true; settings.ignoreAboveShare = 0.5; settings.ignoreMarginPixels = 9; }
    if (kind == "shadows") { settings.darkening = true; settings.enhancedShadows = true; settings.stabilizeDetection = true; settings.darkeningShare = 0.5; }
    if (kind == "sky") { settings.brighteningShare = 0.3; settings.releaseSeconds = 0.4; settings.mask = DetectionMask{}.with(DetectionMask::rectangle(20, 30, 60, 50)); }

    // Everything the detector gives, as numbers, over 40 frames.
    int found = 0;
    const auto run = [&](int bands) {
        rowBandsForTests = bands;
        FlashDetector detector(settings);
        std::vector<double> all;
        const auto add = [&](const DetectionSummary& s) {
            for (const double value : {static_cast<double>(s.change), s.share, s.medianDifferenceAdu, s.noiseFloor, s.peakSigma, s.peakAdu, s.patchLength,
                     s.patchElongation, s.probeNoise, s.probeBackgroundShare, s.flash.score, s.motionSpeed}) all.push_back(value);
            for (const int value : {s.peakX, s.peakY, s.brightPixels, s.boxX, s.boxY, s.boxWidth, s.boxHeight, static_cast<int>(s.track), int{s.triggered},
                     int{s.firing}, int{s.passed}, int{s.patchSearchLimited}, int{s.motionOnly}, int{s.probeAboveCeiling}, static_cast<int>(s.protectedPixels)}) all.push_back(value);
        };
        found = 0;
        for (int i = 0; i < 40; ++i)
        {
            auto frame = std::make_shared<Frame>();
            frame->width = width; frame->height = height; frame->frameIndex = static_cast<uint64_t>(i);
            frame->timestamp = std::chrono::system_clock::time_point{} + std::chrono::milliseconds(33 * i);
            frame->data.resize(width * height);
            std::mt19937 random(static_cast<unsigned>(i) + 5);
            std::normal_distribution<double> noise(0, 2);
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                    // A bright side, and later a patch across the middle, where two bands meet.
                    frame->data[static_cast<size_t>(y) * width + x] = static_cast<uint8_t>(std::clamp(std::round((x < 40 ? 170 : 90) + noise(random)
                        + (i >= 25 && i < 34 && std::abs(x - 100 - 3 * (i - 25)) < 3 && std::abs(y - 75) < 3 ? (settings.darkening ? -40 : 40) : 0)
                        + (i == 36 ? (settings.darkening ? -30 : 30) : 0)), 0.0, 255.0));
            FrameShift shift;
            if (settings.stabilizeDetection)
            {
                shift.mode = i % 3 ? ShiftMode::Subpixel : ShiftMode::Integer;
                shift.dx = 0.13 * i; shift.dy = -0.21 * i;
                shift.state = StabilizationState::Locked; shift.method = StabilizationMethod::FeatureLock;
            }
            DetectionDisplayRequest display;
            display.overlay = static_cast<DetectionOverlay>(i % 4); display.makeMap = i % 4 != 0;
            display.probeX = 5 * i; display.probeY = 3 * i;
            detector.analyze(frame, display, shift);
            add(detector.summary());
            for (const DetectionSummary& candidate : detector.candidates()) add(candidate);
            for (const PatchRecord& patch : detector.framePatches())
                for (const double value : {patch.centreX, patch.centreY, patch.peakSigma, patch.length, static_cast<double>(patch.pixels), static_cast<double>(patch.track)}) all.push_back(value);
            found += static_cast<int>(detector.framePatches().size());
            const DetectionView view = detector.view();
            if (view.map) all.insert(all.end(), view.map->values.begin(), view.map->values.end());
            BudgetVector<float> difference;
            detector.difference(*frame, difference);
            all.insert(all.end(), difference.begin(), difference.end());
            for (size_t pixel = 0; pixel < difference.size(); ++pixel) all.push_back(detector.pixelNoise(pixel));
            detector.updateReference(*frame);
        }
        return all;
    };
    const std::vector<double> one = run(1);
    QVERIFY(found > 0);
    for (const int bands : {2, 5, kMostRowBands})
    {
        const std::vector<double> several = run(bands);
        QCOMPARE(several.size(), one.size());
        const auto differs = std::mismatch(one.begin(), one.end(), several.begin()).first;
        QVERIFY2(differs == one.end(), qPrintable(QString("%1 bands: value %2 differs").arg(bands).arg(differs - one.begin())));
    }
}

void DetectionTest::enhancedShadowAdmissionAndCapture()
{
    auto settings = defaultDetectionSettings(Watch::MoonShadows);
    QVERIFY(!settings.enhancedShadows);
    settings.minNoiseAdu = 1;
    settings.stabilizeDetection = true;
    FrameShift shift;
    shift.state = StabilizationState::Locked;
    shift.mode = ShiftMode::Integer;
    const auto shadow = [](int i, int x, int side = 3, int depth = 9) {
        auto frame = flat(i);
        patch(frame, x, 20, side, -depth);
        return std::make_shared<Frame>(frame);
    };
    const auto step = [&](FlashDetector& detector, FramePtr frame) {
        const bool triggered = detector.analyze(frame, {}, shift);
        detector.updateReference(*frame);
        return triggered;
    };
    FlashDetector standard(settings);
    for (int i = 0; i < 10; ++i) step(standard, std::make_shared<Frame>(flat(i)));
    FlashDetector enhanced = standard;
    settings.enhancedShadows = true;
    enhanced.setSettings(settings);
    for (int i = 10; i <= 12; ++i)
    {
        const auto frame = shadow(i, 6 + 20 * (i - 10));
        QVERIFY(!step(standard, frame));
        QCOMPARE(step(enhanced, frame), i == 12);
        QCOMPARE(enhanced.summary().protectedPixels, standard.summary().protectedPixels);
    }
    QCOMPARE(enhanced.candidates().size(), size_t{1});
    QVERIFY(enhanced.summary().motionOnly);
    QCOMPARE(enhanced.summary().onsetFrameIndex, uint64_t{10});
    QCOMPARE(enhanced.summary().frameIndex, uint64_t{12});
    QCOMPARE(enhanced.summary().brightPixels, 9);
    QCOMPARE(enhanced.summary().peakX, 46);
    QCOMPARE(enhanced.summary().protectedPixels, size_t{0});

    // A real one-frame candidate needs no motion. If the third patch also
    // passes the standard test there is still only one trigger at that site.
    FlashDetector both(settings);
    step(both, std::make_shared<Frame>(flat(0)));
    QVERIFY(step(both, shadow(1, 6, 5, 28)));
    QVERIFY(step(both, shadow(2, 26, 5, 28)));
    QVERIFY(step(both, shadow(3, 46, 5, 28)));
    QCOMPARE(both.candidates().size(), size_t{1});
    QVERIFY(!both.summary().motionOnly);
    QCOMPARE(both.summary().onsetFrameIndex, uint64_t{3});

    std::vector<EventClip> clips;
    EventCapture capture({}, {}, [&](EventClip clip) { clips.push_back(std::move(clip)); }, settings);
    capture.onFrame(std::make_shared<Frame>(flat(0)), {}, shift);
    capture.setMonitoring(true);
    capture.onFrame(shadow(1, 6), {}, shift);
    capture.onFrame(shadow(2, 26), {}, shift);
    const auto end = shadow(3, 46);
    const auto raw = end->data;
    capture.onFrame(end, {}, shift);
    capture.setMonitoring(false);
    QCOMPARE(clips.size(), size_t{1});
    QCOMPARE(clips.front().triggers.size(), size_t{1});
    const auto& trigger = clips.front().triggers.front();
    QVERIFY(trigger.settings.enhancedShadows && trigger.motionOnly);
    QCOMPARE(trigger.onsetFrameIndex, uint64_t{1});
    QCOMPARE(trigger.triggerFrameIndex, uint64_t{3});
    QCOMPARE(trigger.triggerTime, end->timestamp);
    QVERIFY(clips.front().frames.back()->data == raw);
}

void DetectionTest::shadowMotionNeedsContinuousCoverage()
{
    auto settings = defaultDetectionSettings(Watch::MoonShadows);
    settings.enhancedShadows = settings.stabilizeDetection = true;
    settings.minNoiseAdu = 1;
    FrameShift shift;
    shift.mode = ShiftMode::Integer;
    shift.state = StabilizationState::Locked;
    const auto step = [&](FlashDetector& detector, Frame frame) {
        const auto input = std::make_shared<Frame>(frame);
        const bool triggered = detector.analyze(input, {}, shift);
        detector.updateReference(*input);
        return triggered;
    };
    FlashDetector first(settings);
    step(first, flat(0));
    Frame a = flat(1), b = flat(2), c = flat(3);
    patch(a, 4, 20, 3, -9);
    patch(b, 18, 20, 3, -9);
    patch(c, 46, 20, 3, -9);
    QVERIFY(!step(first, a));
    FlashDetector two = first;
    QVERIFY(!step(two, b));
    FlashDetector test = two;
    QVERIFY(step(test, c)); // Equal cadence, seven pixels from the middle.
    test = two;
    c.timestamp += std::chrono::milliseconds(33);
    QVERIFY(step(test, c)); // Twice the interval and twice the distance.
    test = two;
    c.timestamp = b.timestamp;
    QVERIFY(!step(test, c));
    QVERIFY(test.summary().motionSkipped);
    c.timestamp = flat(3).timestamp;
    test = two;
    test.rearm();
    QVERIFY(!step(test, c));
    test = two;
    settings.sigma = 14;
    test.setSettings(settings);
    QVERIFY(!step(test, c));
    test = two;
    Frame gap = c;
    gap.frameIndex++;
    QVERIFY(!step(test, gap));
    QVERIFY(test.summary().motionSkipped);
    test = two;
    gap = c;
    gap.sourceDroppedFrames = 1;
    QVERIFY(!step(test, gap));
    test = first;
    shift.state = StabilizationState::GraceHold;
    QVERIFY(!step(test, b));
    QVERIFY(test.summary().motionSkipped);
    shift.state = StabilizationState::Locked;
    QVERIFY(!step(test, c));
    test = two;
    Frame turn = flat(3);
    patch(turn, 36, 36, 3, -9);
    QVERIFY(!step(test, turn));
    test = two;
    Frame uneven = flat(3);
    patch(uneven, 52, 20, 3, -9);
    QVERIFY(!step(test, uneven)); // Ten pixels away despite a valid step ratio.

    // A crowded weak search cannot prevent an independent standard trigger.
    test = two;
    Frame crowded = flat(3);
    for (int y = 2; y < 32; y += 5)
        for (int x = 2; x < 42; x += 5) patch(crowded, x, y, 3, -9);
    patch(crowded, 53, 24, 5, -28);
    QVERIFY(step(test, crowded));
    QVERIFY(test.summary().motionSkipped);
    QVERIFY(!test.summary().motionOnly);
    QCOMPARE(test.candidates().size(), size_t{1});
    QCOMPARE(test.candidates().front().peakX, 53);
    QVERIFY(test.candidates().front().motionSkipped);

    // Dense weak pixels can reach the limit even with no pixels at standard K.
    const auto dense = [](int index, int depth) {
        Frame frame = flat(index);
        frame.width = 128;
        frame.height = 96;
        frame.data.assign(128 * 96, 100);
        for (int y = 8; y < 72; ++y)
            for (int x = 10; x < 80; ++x) frame.data[y * 128 + x] -= depth;
        return frame;
    };
    FlashDetector pixels(settings);
    step(pixels, dense(0, 0));
    QVERIFY(!step(pixels, dense(1, 9)));
    QVERIFY(pixels.summary().motionSkipped);
    QVERIFY(!pixels.summary().patchSearchLimited);
}

void DetectionTest::enhancedFlashAdmissionAndCapture()
{
    DetectionSettings settings;
    settings.minNoiseAdu = 2;
    const auto spot = [](int i, int width = 2, int amplitude = 32) {
        Frame f = flat(i);
        BlipInjector injector;
        injector.request({30, 20, static_cast<double>(width), static_cast<double>(amplitude), 1});
        injector.apply(f);
        return f;
    };
    FlashDetector learned(settings);
    for (int i = 0; i < 10; ++i) observe(learned, flat(i));
    FlashDetector standard = learned;
    QVERIFY(!observe(standard, spot(10)));
    QVERIFY(observe(standard, spot(11, 3, 60)));
    settings.enhancedFlashes = true;
    FlashDetector enhanced = learned;
    enhanced.setSettings(settings);
    QVERIFY(observe(enhanced, spot(10)));
    QCOMPARE(enhanced.candidates().size(), size_t{1});
    QVERIFY(enhanced.summary().flash.enhancedOnly);
    QVERIFY(enhanced.summary().flash.score >= 20);
    QCOMPARE(enhanced.summary().flash.width, 2);
    QVERIFY(enhanced.summary().protectedPixels > 0);
    QCOMPARE(enhanced.pixelNoise(20 * 64 + 30), 2.0);
    // A widening flash remains one event, and a quiet frame rearms it.
    QVERIFY(!observe(enhanced, spot(11, 3, 60)));
    QVERIFY(enhanced.firing());
    QVERIFY(!observe(enhanced, flat(12)));
    Frame both = spot(13, 3, 60);
    patch(both, 45, 25, 4, 40);
    QVERIFY(observe(enhanced, both));
    QCOMPARE(enhanced.candidates().size(), size_t{2});
    const auto& agreement = enhanced.candidates().front();
    QVERIFY(agreement.flash.score >= 20 && !agreement.flash.enhancedOnly);
    QCOMPARE(agreement.flash.width, 3);
    QCOMPARE(enhanced.candidates().back().flash.score, 0.0);

    FlashDetector strict = learned;
    settings.minFlashScore = 200;
    strict.setSettings(settings);
    QVERIFY(!observe(strict, spot(10)));
    QVERIFY(observe(strict, spot(11, 3, 60)));
    QVERIFY(!strict.summary().flash.enhancedOnly);

    settings.minFlashScore = 20;
    settings.oneFrame = false;
    FlashDetector two = learned;
    two.setSettings(settings);
    QVERIFY(!observe(two, spot(10)));
    QVERIFY(!observe(two, spot(12))); // Missing frame cannot confirm.
    QVERIFY(observe(two, spot(13)));
    QCOMPARE(two.summary().onsetFrameIndex, uint64_t{12});
    QVERIFY(!observe(two, spot(14)));
    two.rearm();
    QVERIFY(!observe(two, spot(15)));
    QVERIFY(observe(two, spot(16)));

    settings.oneFrame = true;
    FlashDetector bayer(settings);
    for (int i = 0; i <= 10; ++i)
    {
        Frame frame = i == 10 ? spot(i, 3, 60) : flat(i);
        frame.bayer = BayerPattern::RGGB;
        observe(bayer, frame);
    }
    QVERIFY(bayer.summary().flash.unsupported);
    QVERIFY(bayer.summary().triggered);

    std::vector<EventClip> clips;
    EventCapture capture({}, {}, [&](EventClip clip) { clips.push_back(std::move(clip)); }, settings);
    for (int i = 0; i < 10; ++i) capture.onFrame(std::make_shared<Frame>(flat(i)));
    capture.setMonitoring(true);
    Frame input = spot(10);
    capture.onFrame(std::make_shared<Frame>(input));
    capture.setMonitoring(false);
    QCOMPARE(clips.size(), size_t{1});
    QCOMPARE(clips.front().triggers.size(), size_t{1});
    const auto& trigger = clips.front().triggers.front();
    QVERIFY(trigger.flash.enhancedOnly && trigger.flash.score >= 20);
    QCOMPARE(trigger.triggerTime, input.timestamp);
    QVERIFY(clips.front().frames.back()->data == input.data);
}

void DetectionTest::flashesWithinHalfASecondAreOneMoment()
{
    DetectionSettings settings;
    settings.minNoiseAdu = 2;
    std::vector<EventClip> clips;
    EventCapture capture({}, {}, [&](EventClip clip) { clips.push_back(std::move(clip)); }, settings);
    capture.setMonitoring(true);
    std::vector<FlashMoment> live;
    // 33 ms for each frame. The gaps are 0.33 s twice, which is one moment
    // of more than half a second, and then 0.66 s. The one at 52 is a test.
    const std::map<uint64_t, int> flashes{{20, 6}, {30, 20}, {40, 34}, {52, 48}, {60, 6}};
    for (uint64_t i = 0; i < 80; ++i)
    {
        auto frame = std::make_shared<Frame>(flat(i));
        frame->testSource = false;
        if (const auto flash = flashes.find(i); flash != flashes.end())
        {
            if (i == 52)
            {
                BlipInjector injector;
                injector.request({50, 30, 5, 100, 1});
                injector.apply(*frame);
            }
            else patch(*frame, flash->second, 10, 5, 100);
        }
        capture.onFrame(frame);
        if (std::any_of(capture.detectionCandidates().begin(), capture.detectionCandidates().end(), isRealFlash))
            live.push_back(capture.flashMoment());
    }
    capture.finishPartial();
    QCOMPARE(clips.size(), size_t{1});
    QCOMPARE(live, (std::vector<FlashMoment>{{1, 20}, {1, 20}, {1, 20}, {1, 60}}));
    std::vector<uint64_t> kept;
    for (const auto& trigger : clips.front().triggers)
        if (!trigger.testFlash) kept.push_back(trigger.momentFrame);
    QCOMPARE(kept, (std::vector<uint64_t>{20, 20, 20, 60}));
}

void DetectionTest::matchedFlashesSupplementOnlyCompactSignals()
{
    DetectionSettings settings;
    settings.minNoiseAdu = 2;
    settings.stabilizeDetection = true;
    const FrameShift shift{ShiftMode::Subpixel, 0.35, -0.25, StabilizationState::Locked, StabilizationMethod::FeatureLock};
    FlashDetector learned(settings);
    for (uint64_t i = 0; i < 10; ++i) observe(learned, flat(i));

    Frame flash = flat(10);
    BlipInjector injector;
    QVERIFY(injector.request({30, 20, 2, 22, 1}));
    injector.apply(flash);
    const auto pixels = flash.data;
    // The 9x9 fit starts at x=26. Its fractional shift also reads x=25,
    // where only the margin of the bright pixel at x=24 reaches the fit.
    const auto fitsNearGlare = [&](int brightX) {
        auto masked = settings;
        masked.ignoreAboveShare = 0.8;
        masked.ignoreMarginPixels = 1;
        FlashDetector detector(masked);
        for (int i = 0; i < 10; ++i)
        {
            auto f = flat(i);
            f.data[20 * 64 + brightX] = 255;
            observe(detector, f);
        }
        auto input = flash;
        input.data[20 * 64 + brightX] = 255;
        detector.analyze(input, {}, shift);
        return detector.matchedFlashes(input, 14).peaks.size();
    };
    QCOMPARE(fitsNearGlare(23), size_t{1});
    QCOMPARE(fitsNearGlare(24), size_t{0});

    FlashDetector experiment = learned;
    QVERIFY(!experiment.analyze(flash, {}, shift));
    const auto fits = experiment.matchedFlashes(flash, 14);
    QCOMPARE(fits.peaks.size(), size_t{1});
    QCOMPARE(fits.peaks.front().x, 30);
    QCOMPARE(fits.peaks.front().y, 20);
    QCOMPARE(fits.peaks.front().width, 2);
    QVERIFY(fits.peaks.front().support >= 4);
    QVERIFY(experiment.matchedFlashes(flash, fits.peaks.front().score + 1).peaks.empty());
    QVERIFY(experiment.candidates().empty());
    QVERIFY(flash.data == pixels);
    experiment.updateReference(flash);
    QVERIFY_THROWS_EXCEPTION(std::logic_error, (void)experiment.matchedFlashes(flash, 14));
    FlashDetector control = learned;
    control.analyze(flash, {}, shift);
    control.updateReference(flash);
    QCOMPARE(control.pixelNoise(20 * 64 + 30), experiment.pixelNoise(20 * 64 + 30));

    // Some cameras store a monochrome recording in three identical channels.
    // Treating the channels as independent measurements would inflate the score.
    const auto rgb = [](Frame frame) {
        const auto mono = frame.data;
        frame.format = PixelFormat::RGB888;
        frame.data.resize(3 * mono.size());
        for (size_t i = 0; i < mono.size(); ++i)
            std::fill_n(frame.data.begin() + 3 * i, 3, mono[i]);
        return frame;
    };
    FlashDetector colour(settings);
    for (uint64_t i = 0; i < 10; ++i) observe(colour, rgb(flat(i)));
    const Frame encoded = rgb(flash);
    colour.analyze(encoded, {}, shift);
    const auto rgbFits = colour.matchedFlashes(encoded, 14);
    QCOMPARE(rgbFits.peaks.size(), size_t{1});
    QCOMPARE(rgbFits.peaks.front().score, fits.peaks.front().score);
    colour.updateReference(encoded);

    // Fractional alignment spreads a single raw spike over several samples.
    // A long thin edge and an already admitted patch must also add no peak.
    for (int kind = 0; kind < 3; ++kind)
    {
        FlashDetector detector = learned;
        Frame frame = flat(10);
        if (kind == 0) patch(frame, 30, 20, 1, 150);
        if (kind == 1) for (int y = 16; y <= 22; ++y) patch(frame, 30, y, 1, 30);
        if (kind == 2) patch(frame, 30, 20, 4, 50);
        detector.analyze(frame, {}, shift);
        if (kind == 2) QVERIFY(!detector.candidates().empty());
        QVERIFY(detector.matchedFlashes(frame, 14).peaks.empty());
        detector.updateReference(frame);
    }
}

void DetectionTest::matchedFlashesRespectCoverageAndBudget()
{
    DetectionSettings settings;
    settings.minNoiseAdu = 2;
    settings.mask = DetectionMask{}.with(DetectionMask::rectangle(31, 18, 3, 5));
    FlashDetector detector(settings);
    detector.setWarmupEnabled(true);
    Frame frame = flat(0);
    detector.analyze(frame);
    QVERIFY(detector.matchedFlashes(frame, 14).peaks.empty());
    detector.updateReference(frame);
    for (int i = 1; i < 75; ++i) observe(detector, flat(i));
    frame = flat(75);
    BlipInjector injector;
    QVERIFY(injector.request({30, 20, 2, 22, 1}));
    injector.apply(frame);
    detector.analyze(frame);
    QVERIFY(detector.summary().ready);
    QVERIFY(detector.matchedFlashes(frame, 14).peaks.empty());
    detector.updateReference(frame);
    frame = flat(76);
    for (int y = 1; y < frame.height; y += 3)
        for (int x = 1; x < frame.width; x += 3) patch(frame, x, y, 1, 60);
    detector.analyze(frame);
    const auto fits = detector.matchedFlashes(frame, 14);
    QVERIFY(fits.limited);
    QVERIFY(fits.evaluated <= 128);
    QVERIFY(fits.peaks.empty());
    detector.updateReference(frame);

    // The fit budget must not truncate the ordinary component search.
    settings.enhancedFlashes = true;
    FlashDetector busy(settings);
    observe(busy, flat(0));
    frame = flat(1);
    for (int y = 1; y < 28; y += 3)
        for (int x = 1; x < frame.width; x += 3) patch(frame, x, y, 1, 60);
    patch(frame, 42, 37, 4, 20);
    QVERIFY(observe(busy, frame));
    QVERIFY(busy.summary().flash.limited);
    QVERIFY(!busy.summary().patchSearchLimited);
    QCOMPARE(busy.candidates().size(), size_t{1});
    QCOMPARE(busy.candidates().front().brightPixels, 16);

    // A compact signal rejected by the upper area limit stays rejected.
    settings.mask = {};
    settings.minPixels = 2;
    settings.maxPixels = 3;
    FlashDetector restricted(settings);
    for (int i = 0; i < 10; ++i) observe(restricted, flat(i));
    frame = flat(10);
    QVERIFY(injector.request({30, 20, 2, 50, 1}));
    injector.apply(frame);
    QVERIFY(!restricted.analyze(frame));
    QVERIFY(restricted.matchedFlashes(frame, 14).peaks.empty());
    restricted.updateReference(frame);
}

void DetectionTest::automaticTrackingKeepsTheShortFlashSearchable()
{
    const QString path = QFINDTESTDATA("../test_data/neliota/FDS_moon_2.avi");
    if (path.isEmpty()) QSKIP("Optional short NELIOTA recording missing");
    std::string error;
    auto reader = openRecordingReader(std::filesystem::path(path.toStdWString()), 30, error);
    QVERIFY2(reader, error.c_str());
    DetectionSettings settings;
    settings.sigma = 8;
    settings.stabilizeDetection = true;
    FlashDetector detector(settings);
    detector.setWarmupEnabled(true);
    FrameStabilizer tracker;
    Frame frame;
    frame.data.resize(reader->frameBytes());
    int triggers = 0;
    for (int i = 0; i < reader->frameCount(); ++i)
    {
        QVERIFY2(reader->readFrame(i, frame, error), error.c_str());
        frame.frameIndex = reader->frameNumber(i);
        frame.timestamp = reader->frameTime(i);
        frame.replayed = true;
        const double dt = i ? std::chrono::duration<double>(frame.timestamp - reader->frameTime(i - 1)).count() : 1.0 / 30;
        const auto step = tracker.step(frame, dt);
        QVERIFY(!step.resetDetector);
        detector.analyze(frame, {}, step.shift);
        for (const auto& candidate : detector.candidates())
        {
            QCOMPARE(i, 81);
            QCOMPARE(candidate.stabilizationState, StabilizationState::Locked);
            QVERIFY(std::hypot(candidate.peakX - 163, candidate.peakY - 946) < 5);
            ++triggers;
        }
        detector.updateReference(frame);
    }
    QCOMPARE(triggers, 1);
}

void DetectionTest::maskedSamplesNeverBecomeTerrain()
{
    for (const int defect : {-95, 140})
    {
        DetectionSettings settings;
        settings.stabilizeDetection = true;
        settings.mask = DetectionMask{}.with(DetectionMask::rectangle(30, 20, 6, 6));
        FlashDetector detector(settings);
        for (int i = 0; i < 30; ++i)
        {
            Frame frame = flat(i);
            patch(frame, 30, 20, 6, defect);
            // Terrain around x=20 moves behind the defect, then back.
            const double dx = i >= 10 && i < 22 ? 10.5 : 0;
            FrameShift shift{ShiftMode::Subpixel, dx, 0, StabilizationState::Locked, StabilizationMethod::FeatureLock};
            if (i == 29) patch(frame, 20, 21, 4, 12);
            const bool hit = detector.analyze(frame, {DetectionOverlay::None, 20, 22, false}, shift);
            QCOMPARE(hit, i == 29);
            if (i >= 6)
            {
                QCOMPARE(detector.pixelNoise(22 * 64 + 31), 0.0);
                QCOMPARE(detector.pixelNoise(22 * 64 + 20), detector.summary().probeNoise);
                if (dx) QCOMPARE(detector.pixelNoise(22 * 64 + 4), 0.0);
            }
            detector.updateReference(frame);
        }
    }
}

void DetectionTest::rearmingStartsANewWideEpisode()
{
    for (const bool falls : {false, true})
    {
        DetectionSettings settings;
        settings.darkening = falls;
        if (falls) settings.darkeningShare = 0.2;
        else settings.brighteningShare = 0.2;
        FlashDetector detector(settings);
        const int value = falls ? 50 : 150;
        QVERIFY(!observe(detector, flat(0)));
        QVERIFY(observe(detector, flat(1, value)));
        QVERIFY(!observe(detector, flat(2, value)));
        detector.rearm();
        QVERIFY(observe(detector, flat(3, value)));
        QCOMPARE(detector.summary().onsetFrameIndex, uint64_t{3});
        QVERIFY(!observe(detector, flat(4, value)));
    }
}

void DetectionTest::overflowKeepsOnlyCompletePatches()
{
    for (const bool falls : {false, true})
    {
        DetectionSettings settings;
        settings.darkening = falls;
        settings.maxDarkPixels = settings.maxPixels;
        FlashDetector detector(settings);
        Frame frame = flat(0);
        frame.width = frame.height = 256;
        frame.data.assign(256 * 256, 100);
        QVERIFY(!observe(detector, frame));
        ++frame.frameIndex;
        const int change = falls ? -40 : 40;
        patch(frame, 0, 0, 80, change);
        patch(frame, 80, 48, 4, change); // A fragment attached across the tile boundary.
        patch(frame, 192, 192, 4, change);
        QVERIFY(observe(detector, frame));
        QVERIFY(detector.summary().patchSearchLimited);
        QCOMPARE(detector.candidates().size(), size_t{1});
        QCOMPARE(detector.candidates().front().boxX, 192);
        QCOMPARE(detector.candidates().front().boxY, 192);
    }
}

void DetectionTest::bothLimbPathsBoundTheirFits()
{
    for (const bool filter : {false, true})
    {
        DetectionSettings settings;
        settings.darkening = true;
        settings.filterLunarArtifacts = filter;
        FlashDetector detector(settings);
        auto first = std::make_shared<Frame>(flat(0));
        detector.analyze(first);
        detector.updateReference(*first);
        auto next = std::make_shared<Frame>(flat(1));
        for (int y = 4; y <= 36; y += 8)
            for (int x = 4; x <= 60; x += 8) patch(*next, x, y, 3, -50);
        QVERIFY(detector.analyze(next));
        QCOMPARE(detector.summary().limbChecks, 32);
        const auto& hits = detector.candidates();
        QCOMPARE(std::count_if(hits.begin(), hits.end(), [](const auto& c) { return c.limbUnchecked; }), 8);
        detector.updateReference(*next);
    }
}

void DetectionTest::noiseGridCoversAllBayerPhases()
{
    Frame frame = flat(0);
    frame.width = frame.height = 512;
    frame.data.assign(512 * 512, 100);
    frame.bayer = BayerPattern::RGGB;
    FlashDetector detector;
    QVERIFY(!observe(detector, frame));
    ++frame.frameIndex;
    for (int y = 0; y < 512; ++y)
        for (int x = 0; x < 512; ++x)
            frame.data[y * 512 + x] = static_cast<uint8_t>(90 + (x % 2) * 20 + (y % 2) * 4);
    QVERIFY(!observe(detector, frame));
    QVERIFY(detector.summary().noiseFloor > 5);
}

void DetectionTest::lunarArtifactFilterKeepsOtherTriggersOnTheFrame()
{
    const FrameShift shift{ShiftMode::Integer, 0, 0, StabilizationState::Locked, StabilizationMethod::FeatureLock};
    for (const bool filter : {false, true})
    {
        for (const bool interior : {false, true})
        {
            DetectionSettings settings = defaultDetectionSettings(Watch::MoonShadows);
            settings.stabilizeDetection = true;
            settings.filterLunarArtifacts = filter;
            settings.minPixels = 4;
            const auto captureSettings = defaultCaptureSettings(Watch::MoonShadows);
            std::vector<EventClip> clips;
            int candidates = 0;
            EventCapture capture(captureSettings, [&] { ++candidates; },
                [&](EventClip clip) { clips.push_back(std::move(clip)); }, settings);
            capture.setMonitoring(true);
            // The strip that the recentring uncovers is judged from its fifth
            // view on (Feature-85), and is still new then.
            for (uint64_t i = 0; i < 20; ++i)
            {
                auto frame = std::make_shared<Frame>(flat(i, 160));
                if (i == 12) capture.recenterDetector(8, 0, *frame, shift);
                if (i == 17)
                {
                    patch(*frame, 2, 20, 3, -95);
                    if (interior) patch(*frame, 32, 20, 3, -70);
                }
                capture.onFrame(frame, {}, shift);
            }
            capture.finishPartial();
            QCOMPARE(candidates, int(!filter) + int(interior));
            QCOMPARE(clips.size(), size_t(!filter || interior));
            if (clips.empty()) continue;
            const auto& triggers = clips.front().triggers;
            QCOMPARE(triggers.size(), static_cast<size_t>(candidates));
            if (!filter) QVERIFY(triggers.front().freshReference);
            if (interior)
            {
                QCOMPARE(triggers.back().boxX, 32);
                QVERIFY(!triggers.back().freshReference);
                QVERIFY(!triggers.back().limbMotion);
            }
        }
    }
}

// Feature-85, from 16 December 2026: the outermost rows and columns came into
// view only now and then, their noise was never learned, and an ordinary change
// of brightness there was 20 to 40 sigma.
void DetectionTest::theViewsEdgeIsKnownOnlyAfterEnoughFrames()
{
    // Lit ground in an image that is shifted by one pixel until frame 60. Column
    // 0 of the reference comes into view only with the shift gone.
    const auto shiftOf = [](uint64_t i) {
        FrameShift shift{ShiftMode::Integer, 0, 0, StabilizationState::Locked, StabilizationMethod::FeatureLock};
        shift.dx = i < 60 ? -1 : 0;
        return shift;
    };
    const auto scene = [&](uint64_t i) {
        std::mt19937 random(static_cast<unsigned>(i));
        std::normal_distribution<double> noise(0, 3);
        Frame frame = flat(i, 150);
        for (auto& pixel : frame.data) pixel = static_cast<uint8_t>(std::lround(150 + noise(random)));
        return frame;
    };
    // A darker patch in the column that has just appeared: after two views its
    // noise is not known, after fifteen it is, but not well.
    constexpr uint64_t barelySeen = 62, seldomSeen = 75, wellSeen = 120;
    for (const bool filter : {true, false})
        for (const uint64_t when : {barelySeen, seldomSeen, wellSeen})
        {
            auto settings = defaultDetectionSettings(Watch::MoonShadows);
            settings.stabilizeDetection = true;
            settings.filterLunarArtifacts = filter;
            settings.minPixels = 8;
            FlashDetector detector(settings);
            for (uint64_t i = 0; i <= when; ++i)
            {
                Frame frame = scene(i);
                if (i == when) for (int y = 10; y < 30; ++y) frame.data[static_cast<size_t>(y) * frame.width] -= 90;
                // A shadow just inside the edge is found all the time.
                const bool inside = i == 58;
                if (inside) patch(frame, 3, 20, 4, -90);
                const bool triggered = detector.analyze(frame, {}, shiftOf(i));
                const bool expected = inside || (i == when && (when == wellSeen || (when == seldomSeen && !filter)));
                QVERIFY2(triggered == expected, qPrintable(QStringLiteral("frame %1 of %2").arg(i).arg(when)));
                if (triggered)
                {
                    QCOMPARE(detector.candidates().size(), size_t{1});
                    QCOMPARE(detector.candidates().front().freshReference, i == seldomSeen);
                }
                detector.updateReference(frame);
            }
        }

    // What was away for long is learned again: in view for one frame in twenty,
    // the column is never judged.
    {
        auto settings = defaultDetectionSettings(Watch::MoonShadows);
        settings.stabilizeDetection = true;
        settings.filterLunarArtifacts = false;
        settings.minPixels = 8;
        FlashDetector detector(settings);
        for (uint64_t i = 0; i < 130; ++i)
        {
            Frame frame = scene(i);
            const bool inView = i % 20 == 7;
            if (inView && i > 60) for (int y = 10; y < 30; ++y) frame.data[static_cast<size_t>(y) * frame.width] -= 90;
            FrameShift shift = shiftOf(0);
            if (inView) shift.dx = 0;
            QVERIFY2(!detector.analyze(frame, {}, shift), qPrintable(QString::number(i)));
            detector.updateReference(frame);
        }
    }

    // Watched without a break, the same column is as good as any other.
    auto settings = defaultDetectionSettings(Watch::MoonShadows);
    settings.stabilizeDetection = true;
    settings.minPixels = 8;
    FlashDetector detector(settings);
    const FrameShift still{ShiftMode::Integer, 0, 0, StabilizationState::Locked, StabilizationMethod::FeatureLock};
    for (uint64_t i = 0; i < 60; ++i)
    {
        const Frame frame = scene(i);
        QVERIFY(!detector.analyze(frame, {}, still));
        detector.updateReference(frame);
    }
    Frame frame = scene(60);
    for (int y = 10; y < 30; ++y) frame.data[static_cast<size_t>(y) * frame.width] -= 90;
    QVERIFY(detector.analyze(frame, {}, still));
    QVERIFY(!detector.candidates().front().freshReference);
}

// Feature-85, from 16 December 2026: all 46 triggers on the ground were the edge
// of a crater's shadow, moved by a pixel or two for one frame.
void DetectionTest::groundMovedByTheSeeingIsNotAShadow()
{
    // A crater's shadow in lit ground, its edge at the given column.
    const auto crater = [](uint64_t i, int edge) {
        std::mt19937 random(static_cast<unsigned>(i));
        std::normal_distribution<double> noise(0, 2);
        Frame frame = flat(i);
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x)
                frame.data[static_cast<size_t>(y) * frame.width + x] = static_cast<uint8_t>(
                    std::lround((x < edge && y > 8 && y < 40 ? 40 : 160) + noise(random)));
        return frame;
    };
    const FrameShift shift{ShiftMode::Integer, 0, 0, StabilizationState::Locked, StabilizationMethod::FeatureLock};
    for (const bool filter : {true, false})
    {
        auto settings = defaultDetectionSettings(Watch::MoonShadows);
        settings.stabilizeDetection = true;
        settings.filterLunarArtifacts = filter;
        FlashDetector learned(settings);
        for (uint64_t i = 0; i < 40; ++i)
        {
            const Frame frame = crater(i, 24);
            QVERIFY(!learned.analyze(frame, {}, shift));
            learned.updateReference(frame);
        }
        // The shadow's edge moves over two columns of lit ground.
        FlashDetector detector = learned;
        QCOMPARE(detector.analyze(crater(40, 26), {}, shift), !filter);
        if (!filter)
        {
            QCOMPARE(detector.candidates().size(), size_t{1});
            QVERIFY(detector.candidates().front().groundMotion);
            QCOMPARE(detector.candidates().front().boxWidth, 2);
        }
        // Something in front of the lit ground, no darker than the crater's
        // shadow, and touching it.
        for (const int x : {40, 24})
        {
            detector = learned;
            Frame crossing = crater(40, 24);
            patch(crossing, x, 18, 8, -110);
            QVERIFY(detector.analyze(crossing, {}, shift));
            QCOMPARE(detector.candidates().size(), size_t{1});
            QVERIFY(!detector.candidates().front().groundMotion);
            QCOMPARE(detector.candidates().front().boxX, x);
        }
    }

    // A raw colour camera with a weak red channel. Each pixel is compared with
    // the ground of its own colour beside it.
    const auto mosaic = [&](uint64_t i, int edge) {
        Frame frame = crater(i, edge);
        frame.bayer = BayerPattern::RGGB;
        std::mt19937 random(static_cast<unsigned>(i) + 7);
        std::normal_distribution<double> noise(0, 2);
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x)
            {
                const double gain = x % 2 == 0 && y % 2 == 0 ? 0.5 : x % 2 == 1 && y % 2 == 1 ? 0.75 : 1.0;
                frame.data[static_cast<size_t>(y) * frame.width + x] = static_cast<uint8_t>(
                    std::lround((x < edge && y > 8 && y < 40 ? 100 : 160) * gain + noise(random)));
            }
        return frame;
    };
    for (uint64_t run = 0; run < 10; ++run)
    {
        auto colour = defaultDetectionSettings(Watch::MoonShadows);
        colour.stabilizeDetection = true;
        FlashDetector learned(colour);
        for (uint64_t i = 0; i < 40; ++i)
        {
            const Frame frame = mosaic(run * 100 + i, 24);
            (void)learned.analyze(frame, {}, shift);
            learned.updateReference(frame);
        }
        for (const int moved : {1, 2, 3})
        {
            FlashDetector detector = learned;
            QVERIFY2(!detector.analyze(mosaic(run * 100 + 40, 24 + moved), {}, shift), qPrintable(QString("run %1, %2 px").arg(run).arg(moved)));
        }
        FlashDetector detector = learned;
        Frame crossing = mosaic(run * 100 + 40, 24);
        patch(crossing, 40, 18, 8, -50);
        QVERIFY(detector.analyze(crossing, {}, shift));
    }

    // Three such edges on one line pass for a path, but are none. The three-frame
    // check never takes moved ground, whatever the filter.
    auto settings = defaultDetectionSettings(Watch::MoonShadows);
    settings.stabilizeDetection = settings.enhancedShadows = true;
    settings.filterLunarArtifacts = false;
    settings.sigma = 40;
    for (const bool moved : {true, false})
    {
        FlashDetector detector(settings);
        const auto pits = [&](uint64_t i, int which) {
            Frame frame = flat(i, 150);
            for (int k = 0; k < 3; ++k) patch(frame, 6 + 20 * k, 20, 6, -30);
            // One pit's edge moves over a strip beside it, or a small shadow
            // crosses the ground at the same place.
            if (which >= 0)
                for (int y = 20; y < 26; ++y)
                    for (int x = 12; x < 14; ++x)
                        frame.data[static_cast<size_t>(y + (moved ? 0 : 10)) * frame.width + x + 20 * which] = 120;
            return std::make_shared<Frame>(std::move(frame));
        };
        bool triggered = false;
        for (uint64_t i = 0; i < 23; ++i)
        {
            const auto frame = pits(i, i < 20 ? -1 : static_cast<int>(i) - 20);
            triggered |= detector.analyze(frame, {}, shift);
            detector.updateReference(*frame);
        }
        QCOMPARE(triggered, !moved);
        if (moved) continue;
        QVERIFY(detector.summary().motionOnly);
        // 20 px per frame of 33 ms.
        QVERIFY(std::abs(detector.summary().motionSpeed - 20 / 0.033) < 1);
    }
}

void DetectionTest::largeDarkeningExcludesRejectedLunarPixels()
{
    auto settings = defaultDetectionSettings(Watch::MoonShadows);
    settings.stabilizeDetection = settings.filterLunarArtifacts = true;
    settings.minPixels = 4;
    settings.darkeningShare = 0.002;
    FlashDetector detector(settings);
    const FrameShift shift{ShiftMode::Integer, 0, 0, StabilizationState::Locked, StabilizationMethod::FeatureLock};
    for (uint64_t i = 0; i < 7; ++i)
    {
        const Frame frame = flat(i, 160);
        if (i == 6) detector.recenterReference(8, 0, frame, shift);
        detector.analyze(frame, {}, shift);
        detector.updateReference(frame);
    }
    Frame frame = flat(7, 160);
    patch(frame, 2, 20, 3, -95);
    patch(frame, 32, 20, 3, -70);
    QVERIFY(detector.analyze(frame, {}, shift));
    QCOMPARE(detector.candidates().size(), size_t{2});
    const auto& large = detector.candidates().back();
    QCOMPARE(large.change, ChangeKind::LargeFall);
    QCOMPARE(large.brightPixels, 9);
    QCOMPARE(large.boxX, 32);
    QCOMPARE(large.boxWidth, 3);
    QVERIFY(large.peakX >= 32 && large.peakX <= 34);
}

void DetectionTest::lunarLimbMotionLeavesAnUnexplainedShadow()
{
    const auto limb = [](uint64_t index, int boundary) {
        Frame frame = flat(index);
        frame.width = 180; frame.height = 160;
        frame.data.resize(static_cast<size_t>(frame.width) * frame.height);
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x)
                frame.data[static_cast<size_t>(y) * frame.width + x] =
                    static_cast<uint8_t>(12 + std::clamp(48 * (y - boundary), 0, 180));
        return frame;
    };
    const Frame previous = limb(50, 70);
    Frame current = limb(51, 74);
    DetectionSummary measured;
    measured.boxX = 84; measured.boxY = 72; measured.boxWidth = 12; measured.boxHeight = 8;
    measured.peakX = 90; measured.peakY = 76;
    QVERIFY(followsLunarLimb(previous, current, measured));
    for (int y = 76; y < 80; ++y)
        for (int x = 86; x < 94; ++x)
            current.data[static_cast<size_t>(y) * current.width + x] = 15;
    QVERIFY(!followsLunarLimb(previous, current, measured));
}

void DetectionTest::unfilteredLargeDarkeningSkipsPatchesAndKeepsLimbLabels()
{
    // 1. With filterLunarArtifacts off, a frame already exceeding darkeningShare
    // skips compact patch search even when maxDarkPixels is huge.
    {
        DetectionSettings settings = defaultDetectionSettings(Watch::MoonShadows);
        settings.filterLunarArtifacts = false;
        settings.minPixels = 4;
        settings.maxDarkPixels = 10000;
        settings.darkeningShare = 0.05;
        FlashDetector detector(settings);
        for (uint64_t i = 0; i < 6; ++i) observe(detector, flat(i, 160));
        Frame frame = flat(6, 160);
        // 64x48 = 3072 px -> 320 darkened px (~10.4%) split into 80 small patches,
        // all well below sparseLimit (4 * 10000 = 40000), and inside the frame.
        for (int y = 2; y < frame.height - 2; y += 6)
            for (int x = 2; x < 60; x += 6)
                patch(frame, x, y, 2, -80);
        QVERIFY(detector.analyze(frame));
        QCOMPARE(detector.candidates().size(), size_t{1});
        QCOMPARE(detector.candidates().front().change, ChangeKind::LargeFall);
        QCOMPARE(detector.summary().change, ChangeKind::LargeFall);
        QVERIFY(!detector.summary().patchSearchLimited);
    }

    // 2. With filterLunarArtifacts off and no LargeFall, limbMotion is still
    // labeled on triggered candidates (1-frame) and on the reported summary
    // patch before triggering (2-frame).
    const auto limb = [](uint64_t index, int boundary) {
        Frame frame = flat(index);
        frame.width = 180; frame.height = 160;
        frame.data.resize(static_cast<size_t>(frame.width) * frame.height);
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x)
                frame.data[static_cast<size_t>(y) * frame.width + x] =
                    static_cast<uint8_t>(12 + std::clamp(48 * (y - boundary), 0, 180));
        return frame;
    };
    for (const bool oneFrame : {true, false})
    {
        DetectionSettings settings = defaultDetectionSettings(Watch::MoonShadows);
        settings.filterLunarArtifacts = false;
        settings.sigma = 15;
        settings.oneFrame = oneFrame;
        settings.minPixels = 4;
        settings.maxDarkBoxRatio = 20;
        FlashDetector detector(settings);
        const int flankOffsets[] = {0, 6, -6, 6, -6, 0};
        for (uint64_t i = 0; i < 6; ++i)
        {
            Frame f = limb(i, 70);
            // Raise learned variance on the flanks without triggering so the
            // full limb retreats cleanly by 1 px between frames 5 and 6 while
            // only the quiet central 12 px segment crosses K=15.
            const int delta = flankOffsets[i];
            if (delta != 0)
            {
                for (int y = 70; y < 76; ++y)
                    for (int x = 0; x < f.width; ++x)
                        if (x < 84 || x >= 96)
                        {
                            auto& px = f.data[static_cast<size_t>(y) * f.width + x];
                            px = static_cast<uint8_t>(std::clamp(static_cast<int>(px) + delta, 0, 255));
                        }
            }
            auto ptr = std::make_shared<Frame>(std::move(f));
            detector.analyze(ptr);
            detector.updateReference(*ptr);
        }
        const auto retreated = std::make_shared<Frame>(limb(6, 71));
        const bool triggered = detector.analyze(retreated);
        QCOMPARE(triggered, oneFrame);
        QVERIFY(detector.summary().passed);
        QVERIFY(detector.summary().limbMotion);
        if (oneFrame)
        {
            QCOMPARE(detector.candidates().size(), size_t{1});
            QVERIFY(detector.candidates().front().limbMotion);
        }
    }
}

// Feature-31: for flashes on the earthlit side, pixels whose learned
// brightness is above the ceiling are not tested, and the left-out area
// follows the learned background as the Moon drifts.
void DetectionTest::theSunlitSideIsLeftOutForFlashes()
{
    // The left half sunlit at 200 (78 % of full scale), the right half earthshine at 20.
    const auto moon = [](uint64_t index, int sunlitUpTo) {
        Frame frame = flat(index, 20);
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < sunlitUpTo; ++x) frame.data[static_cast<size_t>(y) * frame.width + x] = 200;
        return frame;
    };
    DetectionSettings settings;
    settings.ignoreAboveShare = 0.30;
    for (const bool sunlit : {true, false})
    {
        FlashDetector detector(settings);
        for (uint64_t i = 0; i < 3; ++i) observe(detector, moon(i, 32));
        Frame frame = moon(3, 32);
        patch(frame, sunlit ? 10 : 44, 20, 3, 20);
        QCOMPARE(observe(detector, frame), !sunlit);
    }
    // Without the ceiling the same flash on the sunlit side triggers.
    FlashDetector everywhere;
    for (uint64_t i = 0; i < 3; ++i) observe(everywhere, moon(i, 32));
    Frame frame = moon(3, 32);
    patch(frame, 10, 20, 3, 20);
    QVERIFY(observe(everywhere, frame));
    // The terminator moves right: once learned, the newly sunlit pixels are left out too.
    FlashDetector drifting(settings);
    for (uint64_t i = 0; i < 3; ++i) observe(drifting, moon(i, 32));
    for (uint64_t i = 3; i < 200; ++i) observe(drifting, moon(i, 48));
    Frame later = moon(200, 48);
    patch(later, 40, 20, 3, 20);
    QVERIFY(!observe(drifting, later));
    QCOMPARE(drifting.summary().settings.ignoreAboveShare, 0.30);
}

// Feature-79: the area above the ceiling grows by the margin, along rows,
// columns and diagonals (a square), shown in the mask overlay. Drawn mask
// shapes are not grown, and a flash beyond the margin still triggers.
void DetectionTest::theIgnoredAreaGrowsByTheMargin()
{
    // A sunlit block x 0-19, y 0-15 at 200 (78 % of full scale), earthshine at 20.
    const auto moon = [](uint64_t index) {
        Frame frame = flat(index, 20);
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 20; ++x) frame.data[static_cast<size_t>(y) * frame.width + x] = 200;
        return frame;
    };
    DetectionSettings settings;
    settings.ignoreAboveShare = 0.30;
    settings.mask = DetectionMask{}.with(DetectionMask::rectangle(40, 10, 12, 12));
    const std::pair<int, int> nearEdge[] = {{21, 5}, {5, 17}, {21, 17}};
    for (const int margin : {0, 4})
    {
        settings.ignoreMarginPixels = margin;
        for (const auto& [x, y] : nearEdge)
        {
            FlashDetector detector(settings);
            for (uint64_t i = 0; i < 3; ++i) observe(detector, moon(i));
            Frame frame = moon(3);
            patch(frame, x, y, 3, 20);
            QCOMPARE(observe(detector, frame), margin == 0);
        }
        FlashDetector beyond(settings);
        for (uint64_t i = 0; i < 3; ++i) observe(beyond, moon(i));
        Frame frame = moon(3);
        patch(frame, 26, 30, 3, 20);
        QVERIFY(observe(beyond, frame));
    }
    FlashDetector shown(settings);
    for (uint64_t i = 0; i < 4; ++i) observe(shown, moon(i), {DetectionOverlay::Mask, -1, -1, true});
    const auto map = shown.view().map;
    QVERIFY(map);
    const auto at = [&](int x, int y) { return map->values[static_cast<size_t>(y) * map->width + x]; };
    QCOMPARE(at(23, 5), 1.0f);  // 4 px right of the block
    QCOMPARE(at(24, 5), 0.0f);
    QCOMPARE(at(5, 19), 1.0f);  // 4 px below
    QCOMPARE(at(5, 20), 0.0f);
    QCOMPARE(at(23, 19), 1.0f); // diagonal corner of the square
    QCOMPARE(at(38, 14), 0.0f); // 2 px left of the drawn mask: not grown
    QCOMPARE(at(44, 14), 1.0f);
}

void DetectionTest::aLaterPatchTriggersWhileAnotherStaysActive()
{
    FlashDetector detector;
    observe(detector,flat(0));
    Frame first=flat(1); patch(first,5,5,3,50);
    QVERIFY(observe(detector,first));
    Frame later=flat(2); patch(later,5,5,3,50); patch(later,40,25,3,20);
    QVERIFY(observe(detector,later));
    QCOMPARE(detector.summary().peakX,40);
    QCOMPARE(detector.summary().onsetFrameIndex,uint64_t{2});
    QVERIFY(!observe(detector,later));
}

void DetectionTest::unrelatedPatchesCannotConfirmEachOther()
{
    FlashDetector detector({6,8,400,false});
    observe(detector,flat(0));
    Frame first=flat(1); patch(first,5,5,3,20);
    QVERIFY(!observe(detector,first));
    Frame next=flat(2); patch(next,40,25,3,20);
    QVERIFY(!observe(detector,next));
    next.frameIndex=3;
    QVERIFY(observe(detector,next));
    QCOMPARE(detector.summary().onsetFrameIndex,uint64_t{2});
}

// Feature-75: the detector lists each frame's passing patches. A patch that
// continues one on the frame before keeps its track; a separate one has its
// own. With stabilization the centre is in the reference frame, so a light
// fixed to the scene keeps its centre while it drifts on the sensor.
void DetectionTest::patchRecordsFollowEachLightInTheStabilizedFrame()
{
    DetectionSettings settings;
    settings.oneFrame = true;
    settings.stabilizeDetection = true;
    FlashDetector detector(settings);
    const auto shiftFor = [](uint64_t i) {
        FrameShift shift;
        shift.mode = ShiftMode::Integer;
        shift.dx = static_cast<double>(i % 20);
        shift.state = StabilizationState::Locked;
        shift.method = StabilizationMethod::DiskCentroid;
        return shift;
    };
    for (uint64_t i = 0; i < 12; ++i)
    {
        const Frame frame = flat(i);
        detector.analyze(frame, {}, shiftFor(i));
        detector.updateReference(frame);
        QVERIFY(detector.framePatches().empty());
    }
    uint32_t drifting = 0;
    for (uint64_t i = 12; i < 18; ++i)
    {
        // Fixed to the scene at reference x 10..12, so on the sensor at 10 + dx.
        Frame frame = flat(i);
        patch(frame, 10 + static_cast<int>(i % 20), 20, 3, 60);
        // A second light, far away, on two frames only.
        if (i == 14 || i == 15) patch(frame, 50, 40, 3, 60);
        detector.analyze(frame, {}, shiftFor(i));
        const auto& records = detector.framePatches();
        QCOMPARE(records.size(), size_t{i == 14 || i == 15 ? 2u : 1u});
        const auto light = std::find_if(records.begin(), records.end(), [](const PatchRecord& r) { return r.boxY == 20; });
        QVERIFY(light != records.end());
        QCOMPARE(light->boxX, 10 + static_cast<int>(i % 20));
        QCOMPARE(light->centreX, 11.0);
        QCOMPARE(light->centreY, 21.0);
        QCOMPARE(light->pixels, 9);
        QVERIFY(std::abs(light->length - 3) < 1e-9 && std::abs(light->elongation - 1) < 1e-9);
        QCOMPARE(light->triggered, i == 12);
        if (i == 12) drifting = light->track;
        QCOMPARE(light->track, drifting);
        for (const PatchRecord& other : records)
            if (other.boxY != 20) QVERIFY(other.track != drifting);
        detector.updateReference(frame);
    }

    // A line of light on one frame: 12 px long, one wide.
    Frame line = flat(18);
    for (int x = 20; x < 32; ++x) line.data[static_cast<size_t>(5) * line.width + x + 18] += 60;
    detector.analyze(line, {}, shiftFor(18));
    const auto& records = detector.framePatches();
    const auto streak = std::find_if(records.begin(), records.end(), [](const PatchRecord& r) { return r.boxY == 5; });
    QVERIFY(streak != records.end());
    QVERIFY2(std::abs(streak->length - 12) < 1e-9 && std::abs(streak->elongation - 12) < 1e-9,
        qPrintable(QString("%1 %2").arg(streak->length).arg(streak->elongation)));
    detector.updateReference(line);

    // EventCapture can keep the earlier track in an open clip across a
    // reference reset. Even the first patch after relearning needs a new id.
    detector.reset(false);
    for (int i = 19; i <= 31; ++i)
    {
        Frame f = flat(i);
        if (i == 31) patch(f, 32, 20, 3, 60);
        detector.analyze(f);
        detector.updateReference(f);
    }
    QCOMPARE(detector.framePatches().size(), size_t{1});
    QVERIFY(detector.framePatches().front().track != drifting);
    QCOMPARE(detector.summary().track, detector.framePatches().front().track);
}

void DetectionTest::aClipTailDoesNotFreezeQuietBackgroundLearning()
{
    EventCapture capture(CaptureSettings{},[]{},[](EventClip){});
    capture.onFrame(std::make_shared<const Frame>(flat(0)));
    Frame first=flat(1); patch(first,5,5,3,20);
    capture.onFrame(std::make_shared<const Frame>(first));
    for (int i=2;i<50;++i)
    {
        Frame frame=flat(i);
        patch(frame,40,25,8,i%2?2:0);
        capture.onFrame(std::make_shared<const Frame>(frame),{DetectionOverlay::None,42,27,false});
    }
    QVERIFY(capture.detectionSummary().probeNoise>0.8);
}

void DetectionTest::repeatedFlashesRemainIndependentDuringSixMinutesOfActivity()
{
    int candidates=0, clips=0;
    EventCapture capture({.5,.3,1},[&]{++candidates;},[&](EventClip){++clips;});
    capture.onFrame(std::make_shared<const Frame>(flat(0)));
    for (int i=1;i<3600;++i)
    {
        Frame f=flat(i); f.timestamp=std::chrono::system_clock::time_point{}+std::chrono::milliseconds{i*100};
        patch(f,5,5,3,50);
        const bool injected=i==1 || i%37==0;
        if (injected) patch(f,40,25,3,20);
        const auto bytes=f.data;
        capture.onFrame(std::make_shared<const Frame>(f));
        QCOMPARE(f.data,bytes);
        const auto& s=capture.detectionSummary();
        QCOMPARE(s.newCandidates,static_cast<size_t>((i==1?1:0)+(injected?1:0)));
        QVERIFY(s.protectedPixels<=50);
        if (injected && i>1) QCOMPARE(s.peakX,40);
    }
    capture.finishPartial();
    QCOMPARE(candidates,99); QVERIFY(clips>300);
    QCOMPARE(capture.detectionSummary().learningFrames,size_t{3599});
    QVERIFY(capture.detectionSummary().longestActiveSeconds>359);
}

void DetectionTest::simultaneousCandidatesAreAllRetained()
{
    EventClip saved; int candidates=0;
    EventCapture capture(CaptureSettings{},[&]{++candidates;},[&](EventClip clip){saved=std::move(clip);});
    capture.onFrame(std::make_shared<const Frame>(flat(0)));
    Frame f=flat(1); patch(f,5,5,3,20); patch(f,40,25,3,30);
    capture.onFrame(std::make_shared<const Frame>(f)); capture.finishPartial();
    QCOMPARE(candidates,2); QCOMPARE(saved.triggers.size(),size_t{2});
    QCOMPARE(saved.triggers[0].peakX,5); QCOMPARE(saved.triggers[1].peakX,40);
    QCOMPARE(saved.frames.size(),size_t{2});
    QCOMPARE(saved.peakDifference[25*64+40],30.0f);
}

// Feature-97. A flash triggers on its first frame. A second one beside it,
// which lasts longer, does not add to its length.
void DetectionTest::everyFrameOfAFlashIsCounted()
{
    EventClip saved;
    EventCapture capture(CaptureSettings{},[]{},[&](EventClip clip){saved=std::move(clip);});
    capture.onFrame(std::make_shared<const Frame>(flat(0)));
    for (int i=1;i<=8;++i)
    {
        Frame f=flat(i);
        if (i<=3) patch(f,5,5,3,20);
        if (i<=5) patch(f,40,25,3,30);
        capture.onFrame(std::make_shared<const Frame>(f));
    }
    capture.finishPartial();
    QCOMPARE(saved.triggers.size(),size_t{2});
    QCOMPARE(framesFollowed(saved.patches,saved.triggers[0]),3);
    QCOMPARE(framesFollowed(saved.patches,saved.triggers[1]),5);
    QCOMPARE(framesFollowed({},saved.triggers[0]),1); // Without a record, the trigger's own frame.
}

void DetectionTest::differencesAreCopiedBeforeLearning()
{
    FlashDetector detector;
    observe(detector,flat(0));
    Frame f=flat(1,101);
    detector.analyze(f);
    BudgetVector<float> difference;
    detector.difference(f,difference); QCOMPARE(difference.front(),1.0f);
    QVERIFY_THROWS_EXCEPTION(std::logic_error,static_cast<void>(detector.analyze(f)));
    detector.updateReference(f);
    QVERIFY_THROWS_EXCEPTION(std::logic_error,detector.difference(f,difference));
}

void DetectionTest::patchMergesAndSplitsDoNotDuplicateEvents()
{
    FlashDetector detector; observe(detector,flat(0));
    Frame split=flat(1); patch(split,5,5,3,20); patch(split,10,5,3,20);
    QVERIFY(observe(detector,split)); QCOMPARE(detector.candidates().size(),size_t{2});
    Frame merged=split; merged.frameIndex=2;
    merged.data[6*64+8]=120; merged.data[6*64+9]=120;
    QVERIFY(!observe(detector,merged)); QVERIFY(detector.firing());
    split.frameIndex=3;
    QVERIFY(!observe(detector,split)); QVERIFY(detector.firing());
    QCOMPARE(detector.summary().activePatches,size_t{2});
}

void DetectionTest::aDroppedFrameBreaksPendingConfirmation()
{
    FlashDetector detector({6,8,400,false}); observe(detector,flat(0));
    Frame f=flat(1); patch(f,5,5,3,20); QVERIFY(!observe(detector,f));
    f.frameIndex=3; QVERIFY(!observe(detector,f));
    f.frameIndex=4; QVERIFY(observe(detector,f));
    QCOMPARE(detector.summary().onsetFrameIndex,uint64_t{3});
}

void DetectionTest::aNewWeakerCandidateDoesNotReplaceTheStrongestPeak()
{
    EventClip saved;
    EventCapture capture(CaptureSettings{},[]{},[&](EventClip clip){saved=std::move(clip);});
    capture.onFrame(std::make_shared<const Frame>(flat(0)));
    Frame first=flat(1); patch(first,5,5,3,20);
    capture.onFrame(std::make_shared<const Frame>(first));
    Frame second=flat(2); patch(second,5,5,3,40); patch(second,40,25,3,10);
    capture.onFrame(std::make_shared<const Frame>(second));
    QCOMPARE(capture.detectionSummary().peakX,40); // The new candidate is displayed.
    capture.finishPartial();
    QCOMPARE(saved.triggers.size(),size_t{2}); QCOMPARE(saved.triggers[1].peakX,40);
    QCOMPARE(saved.peak.frameIndex,uint64_t{2}); QCOMPARE(saved.peak.peakX,5);
    QCOMPARE(saved.peak.activePatches,size_t{2});
    QCOMPARE(saved.peakDifference[5*64+5],40.0f);
}

void DetectionTest::aFullyProtectedFieldDoesNotAdvanceLearning()
{
    FlashDetector detector({6,8,4000,true});
    observe(detector,flat(0));
    QVERIFY(observe(detector,flat(1,120)));
    observe(detector,flat(2,120));
    QCOMPARE(detector.summary().protectedPixels,size_t{64*48});
    QCOMPARE(detector.summary().learningFrames,size_t{1});
    observe(detector,flat(3)); observe(detector,flat(4));
    QCOMPARE(detector.summary().learningFrames,size_t{2});
}

void DetectionTest::oneFrameAndExactThreshold()
{
    for (int addition : {2, 3})
    {
        FlashDetector detector;
        observe(detector,flat(0));
        Frame frame = flat(1);
        patch(frame, 20, 20, 3, addition);
        QCOMPARE(observe(detector,frame), addition == 3); // 3 / 0.5 = exactly 6 sigma.
        QCOMPARE(detector.summary().settings.sigma, 6.0);
        QCOMPARE(detector.summary().peakSigma, addition * 2.0);
        if (addition == 3)
        {
            QCOMPARE(detector.summary().brightPixels, 9);
            QVERIFY(!observe(detector,frame));
            QVERIFY(detector.firing());
            QVERIFY(!observe(detector,flat(2)));
            QVERIFY(observe(detector,frame));
        }
    }
}

void DetectionTest::rejectsHotPixelsLargeAndScatteredChanges()
{
    FlashDetector detector;
    observe(detector,flat(0));
    Frame hot = flat(1); patch(hot, 4, 4, 1, 100);
    QVERIFY(!observe(detector,hot));
    Frame broad = flat(2, 200);
    QVERIFY(!observe(detector,broad));
    detector.reset(); observe(detector,flat(0));
    Frame scattered = flat(1);
    for (int y : {2, 20, 40}) for (int x : {2, 30, 60}) patch(scattered, x, y, 1, 100);
    QVERIFY(!observe(detector,scattered));
    QCOMPARE(detector.summary().brightPixels, 1);
    QVERIFY(!detector.summary().passed);
}

void DetectionTest::twoFrameReferenceIsHeld()
{
    FlashDetector detector({6, 8, 400, false});
    observe(detector,flat(0));
    Frame first = flat(1); patch(first, 20, 20, 3, 20);
    QVERIFY(!observe(detector,first));
    const double peak = detector.summary().peakSigma;
    first.frameIndex = 2;
    QVERIFY(observe(detector,first));
    QCOMPARE(detector.summary().peakSigma, peak);
    Frame shifted = flat(3, 101);
    BudgetVector<float> differences;
    QVERIFY(!detector.analyze(shifted));
    QCOMPARE((detector.difference(shifted, differences), differences.front()), 1.0f);
    detector.updateReference(shifted);
    for (int i = 0; i < 20; ++i) observe(detector,shifted);
    QVERIFY(detector.summary().peakAdu<1); // Background learns while no patch passes.
}

void DetectionTest::anIsolatedPixelCannotVetoACompactFlash()
{
    FlashDetector detector;
    observe(detector,flat(0));
    Frame frame = flat(1);
    patch(frame, 20, 20, 3, 20);
    patch(frame, 1, 1, 1, 50);
    QVERIFY(observe(detector,frame));
    QCOMPARE(detector.summary().brightPixels, 9);
    QCOMPARE(detector.summary().peakSigma, 40.0);
    QCOMPARE(detector.summary().boxX, 20);
    QCOMPARE(detector.summary().boxY, 20);
}

void DetectionTest::nativeMono16AndBayerKeepSubPreviewSignals()
{
    for (const auto alignment : {BitAlignment::Low, BitAlignment::High})
    {
        Frame frame = flat(0);
        frame.format = PixelFormat::Mono16; frame.significantBits = 12;
        frame.alignment = alignment; frame.bayer = BayerPattern::BGGR;
        const int shift = alignment == BitAlignment::High ? 4 : 0;
        frame.data.clear();
        for (int i = 0; i < 64 * 48; ++i)
        {
            const int sample = 1000 << shift;
            frame.data.push_back(static_cast<uint8_t>(sample & 255));
            frame.data.push_back(static_cast<uint8_t>(sample >> 8));
        }
        FlashDetector detector;
        observe(detector,frame);
        for (int y = 20; y < 23; ++y) for (int x = 20; x < 23; ++x)
        {
            const size_t at = static_cast<size_t>(y * 64 + x) * 2;
            const int sample = 1003 << shift;
            frame.data[at] = static_cast<uint8_t>(sample & 255);
            frame.data[at + 1] = static_cast<uint8_t>(sample >> 8);
        }
        const Frame before = frame;
        QVERIFY(observe(detector,frame));
        QCOMPARE(detector.summary().peakAdu, 3.0);
        QCOMPARE(detector.summary().peakSigma, 6.0);
        QCOMPARE(frame.data, before.data);
        QVERIFY(frame.bayer == BayerPattern::BGGR);
    }
}

void DetectionTest::localNoiseNormalizesTwoDifferentHalves()
{
    for (const bool inNoiseUnits : {false, true})
    {
        for (const int x : {10, 44})
        {
            FlashDetector detector;
            std::mt19937 random(47);
            for (int i = 0; i < 180; ++i) observe(detector,noisy(static_cast<uint64_t>(i), random));
            Frame probe = flat(180);
            observe(detector,probe, {DetectionOverlay::None, x, 20, false});
            const double localNoise = detector.summary().probeNoise;
            QVERIFY(localNoise > 0);
            Frame flash = flat(181);
            patch(flash, x, 20, 4, inNoiseUnits ? static_cast<int>(std::ceil(8 * localNoise)) : 18);
            QCOMPARE(observe(detector,flash), inNoiseUnits || x < 32);
        }
    }
}

void DetectionTest::settingsAffectTheNextFrame()
{
    FlashDetector detector;
    for (uint64_t i=0;i<32;++i) observe(detector,flat(i));
    Frame flash = flat(1); patch(flash, 20, 20, 3, 3);
    detector.setSettings({8, 8, 400, true});
    QVERIFY(!observe(detector,flash));
    detector.setSettings({5, 8, 400, true});
    patch(flash,20,20,3,1);
    QVERIFY(observe(detector,flash));
    QCOMPARE(detector.summary().settings.sigma, 5.0);
    observe(detector,flat(2));
    detector.setSettings({5, 12, 400, true});
    QVERIFY(!observe(detector,flash));

    // Two-frame confirmation cannot combine frames tested at different K.
    flash=flat(1); patch(flash,20,20,3,3);
    FlashDetector persistent({6, 8, 400, false});
    observe(persistent,flat(0));
    QVERIFY(!observe(persistent,flash));
    persistent.setSettings({5, 8, 400, false});
    flash.frameIndex = 2;
    QVERIFY(!observe(persistent,flash));
    flash.frameIndex = 3;
    QVERIFY(observe(persistent,flash));
    QCOMPARE(persistent.summary().onsetFrameIndex, uint64_t{2});
    persistent.setSettings({4, 8, 400, true});
    flash.frameIndex = 4;
    QVERIFY(!observe(persistent,flash));
    QVERIFY(persistent.firing());
}

void DetectionTest::adjustableModelSettingsReachTheDetector()
{
    FlashDetector defaultShape, relaxedShape;
    observe(defaultShape, flat(0));
    observe(relaxedShape, flat(0));
    Frame diagonal = flat(1);
    for (size_t i = 0; i < 10; ++i) diagonal.data[(5 + i) * 64 + 10 + i] += 20;
    DetectionSettings settings;
    settings.maxPatchBoxRatio = 10;
    relaxedShape.setSettings(settings);
    QVERIFY(!observe(defaultShape, diagonal));
    QCOMPARE(defaultShape.summary().brightPixels, 10);
    QVERIFY(observe(relaxedShape, diagonal));

    FlashDetector defaultNoise, lowerNoise;
    observe(defaultNoise, flat(0));
    observe(lowerNoise, flat(0));
    Frame faint = flat(1);
    patch(faint, 20, 20, 3, 1);
    settings = {};
    settings.minNoiseAdu = 0.125;
    lowerNoise.setSettings(settings);
    QVERIFY(!observe(defaultNoise, faint));
    QVERIFY(observe(lowerNoise, faint));
    QCOMPARE(lowerNoise.summary().noiseFloor, 0.125);

    settings = {};
    settings.sigma = 1000;
    FlashDetector slow(settings);
    settings.referenceTimeConstantSeconds = 0.5;
    FlashDetector fast(settings);
    observe(slow, flat(0));
    observe(fast, flat(0));
    Frame step = flat(1, 110);
    step.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{1};
    for (auto* detector : {&slow, &fast}) QVERIFY(!observe(*detector, step));
    step.frameIndex = 2;
    step.timestamp += std::chrono::seconds{1};
    for (auto* detector : {&slow, &fast}) QVERIFY(!observe(*detector, step));
    QCOMPARE(slow.summary().peakAdu, 5.0);
    QVERIFY(fast.summary().peakAdu < 2.0);
}

void DetectionTest::overlaysChangeNoPixelsOrDecisions()
{
    FlashDetector plain, decorated;
    std::mt19937 random(79);
    for (int i = 0; i < 60; ++i)
    {
        Frame frame = noisy(static_cast<uint64_t>(i), random);
        if (i == 40) patch(frame, 10, 20, 4, 50);
        const auto bytes = frame.data;
        const bool expected = observe(plain,frame);
        const bool actual = observe(decorated,frame,
            {i % 2 ? DetectionOverlay::Sigma : DetectionOverlay::Noise, 10, 20, true});
        QCOMPARE(actual, expected);
        QCOMPARE(decorated.summary().brightPixels, plain.summary().brightPixels);
        QCOMPARE(decorated.summary().noiseFloor, plain.summary().noiseFloor);
        QCOMPARE(decorated.summary().peakSigma, plain.summary().peakSigma);
        QCOMPARE(frame.data, bytes);
        if (i > 0) QVERIFY(decorated.view().map);
    }
}

void DetectionTest::maskOverlayMarksIgnoredPixelsAndMatchesDecisions()
{
    // Build a frame with a bright left half (200 ADU, > 50% ceiling) and dark right half (40 ADU),
    // plus a drawn polygon mask in the dark right half.
    DetectionSettings settings;
    settings.ignoreAboveShare = 0.5;
    settings.mask = DetectionMask{}.with(DetectionMask::rectangle(40, 10, 12, 12));

    FlashDetector plain(settings), decorated(settings);
    plain.setWarmupEnabled(true);
    decorated.setWarmupEnabled(true);

    for (int i = 0; i < 12; ++i)
    {
        Frame frame = flat(static_cast<uint64_t>(i), 40);
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < 32; ++x)
                frame.data[static_cast<size_t>(y) * frame.width + x] = 200;
        if (i == 9) patch(frame, 48, 30, 4, 80); // dark unmasked region

        const bool expected = observe(plain, frame);
        const bool actual = observe(decorated, frame, {DetectionOverlay::Mask, -1, -1, true});
        QCOMPARE(actual, expected);
        QCOMPARE(decorated.summary().brightPixels, plain.summary().brightPixels);

        const auto map = decorated.view().map;
        QVERIFY(map != nullptr); // Available immediately, including frame 1 and warmup.
        QCOMPARE(map->kind, DetectionOverlay::Mask);
        QCOMPARE(map->width, frame.width);
        QCOMPARE(map->height, frame.height);
        // Bright sunlit pixel (x=10, y=20) -> excluded (1.0).
        QCOMPARE(map->values[20 * frame.width + 10], 1.0f);
        // Polygon-masked dark pixel (x=44, y=14) -> excluded (1.0).
        QCOMPARE(map->values[14 * frame.width + 44], 1.0f);
        // Unmasked dark pixel (x=50, y=30) -> watched (0.0).
        QCOMPARE(map->values[30 * frame.width + 50], 0.0f);
    }

    // With a stabilization shift of (+4, 0), native x=0..3 are outside valid overlap -> border (0.5).
    Frame shifted = flat(12, 40);
    for (int y = 0; y < shifted.height; ++y)
        for (int x = 0; x < 32; ++x)
            shifted.data[static_cast<size_t>(y) * shifted.width + x] = 200;
    FrameShift shift;
    shift.mode = ShiftMode::Integer;
    shift.dx = 4.0;
    shift.dy = 0.0;
    decorated.analyze(shifted, {DetectionOverlay::Mask, -1, -1, true}, shift);
    decorated.updateReference(shifted);
    const auto shiftedMap = decorated.view().map;
    QVERIFY(shiftedMap != nullptr);
    QCOMPARE(shiftedMap->values[20 * shifted.width + 1], 0.5f);
    QCOMPARE(shiftedMap->values[20 * shifted.width + 10], 1.0f);
    QCOMPARE(shiftedMap->values[30 * shifted.width + 50], 0.0f);
}

void DetectionTest::capturedSettingsAndPeakRemainAtTheirOriginalValues()
{
    std::vector<EventClip> clips;
    const DetectionSettings original{6, 8, 400, true, 2.5, 4, 0.75};
    EventCapture capture(CaptureSettings{5, 0.99, 10}, [] {}, [&](EventClip clip) { clips.push_back(std::move(clip)); }, original);
    capture.onFrame(std::make_shared<const Frame>(flat(0)));
    Frame flash = flat(1); patch(flash, 20, 20, 3, 20);
    capture.onFrame(std::make_shared<const Frame>(flash));
    capture.setDetectionSettings({100, 64, 900, false, 8, 1, 0.125});
    for (int i = 2; i < 34; ++i) capture.onFrame(std::make_shared<const Frame>(flat(static_cast<uint64_t>(i))));
    QCOMPARE(clips.size(), size_t{1});
    QCOMPARE(clips[0].triggers.size(), size_t{1});
    QCOMPARE(clips[0].triggers[0].settings, original);
    QCOMPARE(clips[0].peak.settings, original);
    QCOMPARE(clips[0].peak.frameIndex, uint64_t{1});
    QCOMPARE(clips[0].peakDifference[20 * 64 + 20], 20.0f);

    QTemporaryDir directory;
    QObject context;
    std::vector<ClipWriteResult> results;
    EventWriter writer(&context, directory.path(), 128 * 1024 * 1024, [&](const auto& result) { results.push_back(result); });
    writer.submit(std::move(clips[0]));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), size_t{1}, 5000);
    QVERIFY(results[0].notSaved.isEmpty());
    const QString text = contents(QDir(results[0].folder).filePath("event.txt"));
    QVERIFY(text.contains("sigma=6 min_pixels=8 max_pixels=400 one_frame=yes"));
    QVERIFY(text.contains("peak_preview_frame_index: 1\n"));
    QVERIFY(text.contains("peak_settings: sigma=6 min_pixels=8 max_pixels=400 one_frame=yes"));
    QVERIFY(text.contains("detector_settings_scope: first trigger\nreference_time_constant_seconds: 4\nmax_patch_box_ratio: 2.5\nmin_noise_adu: 0.75\n"));
    QCOMPARE(text.count("max_patch_box_ratio=2.5 reference_time_constant_seconds=4 min_noise_adu=0.75"), 2);
    QVERIFY(QFile::exists(QDir(results[0].folder).filePath("03_diff_annotated.png")));
}

void DetectionTest::aOneFrameBlipThroughSessionIsSaved()
{
    QTemporaryDir directory;
    const QString input = QDir(directory.path()).filePath("quiet.ser");
    QFile file(input);
    QVERIFY(file.open(QIODevice::WriteOnly));
    SerWriter ser(file);
    QString error;
    Frame frame = flat(0);
    QVERIFY(ser.start(frame, "test", error));
    for (int i = 0; i < 40; ++i) { frame = flat(static_cast<uint64_t>(i)); QVERIFY(ser.append(frame, error)); }
    QVERIFY(ser.finish(error)); file.close();
    QObject context;
    bool requested = false, ended = false;
    std::vector<ClipWriteResult> results;
    Session* running = nullptr;
    Session::Notifications notices;
    notices.previewReady = [&] {
        const auto preview = running->takePreview();
        if (preview.frame && preview.detection && preview.detection->summary.ready && !requested)
            requested = running->requestBlip({20, 20, 4, 50, 1});
    };
    notices.ended = [&] { ended = true; };
    notices.clipWritten = [&](const auto& result) { results.push_back(result); };
    Session session(&context, QDir(directory.path()).filePath("events"), std::move(notices));
    DetectionSettings fastRef;
    fastRef.referenceTimeConstantSeconds = 0.25;
    session.setDetectionSettings(fastRef);
    running = &session;
    session.setSource(std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString())));
    QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(ended, 5000);
    QVERIFY(requested);
    session.stop();
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), size_t{1}, 5000);
    const QString text = contents(QDir(results[0].folder).filePath("event.txt"));
    QVERIFY(text.contains("one_frame=yes"));
    QCOMPARE(text.count(" test_blip="), 1);
}

void DetectionTest::aLoopFlushesTheClipAtItsBoundary()
{
    QTemporaryDir directory;
    const QString input = QDir(directory.path()).filePath("late-flash.ser");
    QFile file(input);
    QVERIFY(file.open(QIODevice::WriteOnly));
    SerWriter ser(file);
    QString error;
    Frame frame = flat(0);
    QVERIFY(ser.start(frame, "test", error));
    for (int i = 0; i < 10; ++i)
    {
        frame = flat(static_cast<uint64_t>(i));
        if (i >= 8) patch(frame, 20, 20, 3, 20);
        QVERIFY(ser.append(frame, error));
    }
    QVERIFY(ser.finish(error)); file.close();
    QObject context;
    std::vector<ClipWriteResult> results;
    int candidates = 0;
    Session::Notifications notices;
    notices.candidateStarted = [&] { ++candidates; };
    notices.clipWritten = [&](const auto& result) { results.push_back(result); };
    Session session(&context, QDir(directory.path()).filePath("events"), std::move(notices));
    session.setDetectorWarmupEnabled(false);
    auto source = std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString()));
    source->setLoopSeconds(1);
    session.setSource(std::move(source));
    QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(candidates >= 3, 5000);
    session.stop();
    QTRY_VERIFY_WITH_TIMEOUT(results.size() >= 3, 5000);
    for (const auto& result : results)
    {
        QVERIFY(result.notSaved.isEmpty());
        const QString metadata = contents(QDir(result.folder).filePath("event.txt"));
        uint64_t first = 0, last = 0;
        bool haveFirst = false;
        for (const QString& line : metadata.split('\n'))
        {
            bool isFrame = false;
            line.section(' ', 0, 0).toInt(&isFrame);
            if (!isFrame) continue;
            const auto index = line.section(' ', 1, 1).toULongLong();
            if (!haveFirst) { first = index; haveFirst = true; }
            last = index;
        }
        QVERIFY(haveFirst);
        QCOMPARE(first / 10, last / 10);
    }
}

namespace {

// Renders a textured bright lunar disk shifted by exact continuous (dx, dy)
// with optional Bayer RGGB per-channel gains so cross-channel bleeding would show.
Frame shiftedLunarDisk(uint64_t idx, int w, int h, double dx, double dy,
    BayerPattern bayer = BayerPattern::None, double brightness = 1.0)
{
    Frame frame;
    frame.width = w; frame.height = h;
    frame.format = PixelFormat::Mono8;
    frame.significantBits = 8;
    frame.bayer = bayer;
    frame.frameIndex = idx;
    frame.timestamp = std::chrono::system_clock::time_point{} + std::chrono::milliseconds{static_cast<int64_t>(idx) * 33};
    frame.testSource = true;
    frame.data.resize(static_cast<size_t>(w) * h);

    const double cx0 = w * 0.5, cy0 = h * 0.5;
    const double limbR = 0.36 * std::min(w, h);
    const double bayerGain[2][2] = {{1.00, 0.80}, {0.80, 0.62}};
    struct Crater { double x, y, r, d; };
    static const Crater craters[] = {{-28, -20, 12, 42}, {22, -16, 10, 38}, {-10, 22, 14, 46}, {32, 20, 11, 36}};

    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const double sx = x - cx0 - dx;
            const double sy = y - cy0 - dy;
            const double limb = 1.0 / (1.0 + std::exp((std::hypot(sx, sy) - limbR) / 1.4));
            double surf = 120.0 + 16.0 * std::sin(sx * 0.09) * std::cos(sy * 0.08);
            for (const auto& c : craters)
            {
                const double d = std::hypot(sx - c.x, sy - c.y);
                surf += c.d * (0.85 * std::exp(-((d - c.r) * (d - c.r)) / 7.0) - (d < c.r ? 0.5 * (1.0 - (d / c.r) * (d / c.r)) : 0.0));
            }
            double v = (8.0 + limb * std::max(0.0, surf)) * brightness;
            if (bayer != BayerPattern::None) v *= bayerGain[y & 1][x & 1];
            // Small deterministic noise so variance_ learns cleanly without random flakiness.
            v += (((x * 17 + y * 31 + static_cast<int>(idx) * 13) % 5) - 2) * 0.4;
            frame.data[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(std::clamp(std::lround(v), 0L, 255L));
        }
    }
    return frame;
}

} // namespace

// Feature-50: known fractional (dx, dy) shifts suppress limb false triggers,
// recover both rising flashes and falling shadows in native frame coordinates,
// and keep raw Bayer RGGB colour sub-planes uncorrupted.
// Feature-72: on the Moon the mask covers sensor defects, so it stays on the
// same camera pixels while stabilization shifts the detector's reference. A
// defect flaring inside it does not fire; a flash beside it does.
void DetectionTest::aMaskStaysOnItsCameraPixelsWhenStabilized()
{
    for (const double dx : {6.0, 6.5})
    {
        DetectionSettings settings = settingsForWatch(defaultDetectionSettings(Watch::MoonFlashes), Watch::MoonFlashes);
        settings.ignoreAboveShare = 0;
        settings.stabilizeDetection = true;
        settings.mask = DetectionMask{}.with(DetectionMask::rectangle(40, 20, 6, 6));
        QCOMPARE(settingsForWatch(settings, Watch::MoonFlashes).mask, settings.mask);
        QCOMPARE(settingsForWatch(settings, Watch::MoonShadows).mask, settings.mask);
        FlashDetector detector(settings);

        FrameShift shift;
        shift.mode = dx == std::round(dx) ? ShiftMode::Integer : ShiftMode::Subpixel;
        shift.dx = dx;
        shift.state = StabilizationState::Locked;
        shift.method = StabilizationMethod::DiskCentroid;
        for (uint64_t i = 0; i < 12; ++i)
        {
            const Frame frame = flat(i);
            QVERIFY(!detector.analyze(frame, {}, shift));
            detector.updateReference(frame);
        }

        // The defect flares on camera pixels (41..44, 21..24), inside the mask.
        Frame defect = flat(12);
        patch(defect, 41, 21, 4, 80);
        QVERIFY2(!detector.analyze(defect, {DetectionOverlay::Mask, -1, -1, true}, shift),
            qPrintable(QString("a masked defect fired at shift %1").arg(dx)));
        const auto map = detector.view().map;
        QVERIFY(map != nullptr);
        QCOMPARE(map->values[22 * defect.width + 42], 1.0f);
        QCOMPARE(map->values[22 * defect.width + 36], 0.0f);
        detector.updateReference(defect);

        // A flash beside the mask fires where it is on the camera.
        Frame flash = flat(13);
        patch(flash, 20, 30, 4, 80);
        QVERIFY(detector.analyze(flash, {}, shift));
        QCOMPARE(detector.candidates().size(), size_t{1});
        const auto& found = detector.candidates().front();
        QVERIFY2(found.peakX >= 20 && found.peakX <= 24 && found.peakY >= 30 && found.peakY <= 33,
            qPrintable(QString("peak=(%1,%2)").arg(found.peakX).arg(found.peakY)));
        detector.updateReference(flash);
    }
}

void DetectionTest::stabilizedDetectionRecoversShiftedFlashesShadowsAndBayer()
{
    for (const BayerPattern bayer : {BayerPattern::None, BayerPattern::RGGB})
    {
        for (const bool darkening : {false, true})
        {
            DetectionSettings s;
            s.sigma = 8.0;
            s.minPixels = 4;
            s.maxPixels = 400;
            s.darkening = darkening;
            s.oneFrame = true;
            s.stabilizeDetection = true;
            FlashDetector det(s);

            const int W = 160, H = 120;
            // Learn reference across fractional sub-pixel jitter with zero false triggers.
            for (uint64_t f = 0; f < 30; ++f)
            {
                const double dx = f == 0 ? 0.0 : 0.35 * std::sin(f * 0.7) + 0.08 * static_cast<double>(f);
                const double dy = f == 0 ? 0.0 : -0.45 * std::cos(f * 0.5) - 0.05 * static_cast<double>(f);
                const Frame frame = shiftedLunarDisk(f, W, H, dx, dy, bayer);
                const bool trig = det.analyze(frame, {}, {ShiftMode::Subpixel, dx, dy,
                    StabilizationState::Locked, StabilizationMethod::DiskCentroid, StabilizationSource::IsolatedDisk, 0.1});
                det.updateReference(frame);
                if (f >= 10) QVERIFY2(!trig, "stabilized quiet shifted frame should not false-trigger");
            }

            // Inject a flash or shadow on frame 30 at a known shifted native coordinate.
            const double dx = 3.4, dy = -2.3;
            Frame eventFrame = shiftedLunarDisk(30, W, H, dx, dy, bayer);
            const int targetNatX = static_cast<int>(std::lround(80.0 + 12.0 + dx));
            const int targetNatY = static_cast<int>(std::lround(60.0 - 8.0 + dy));
            for (int y = targetNatY - 2; y <= targetNatY + 2; ++y)
                for (int x = targetNatX - 2; x <= targetNatX + 2; ++x)
                {
                    const size_t i = static_cast<size_t>(y) * W + x;
                    const int delta = darkening ? -70 : 75;
                    eventFrame.data[i] = static_cast<uint8_t>(std::clamp(static_cast<int>(eventFrame.data[i]) + delta, 0, 255));
                }

            const bool triggered = det.analyze(eventFrame, {}, {ShiftMode::Subpixel, dx, dy,
                StabilizationState::Locked, StabilizationMethod::DiskCentroid, StabilizationSource::IsolatedDisk, 0.1});
            QVERIFY(triggered);
            QCOMPARE(det.candidates().size(), size_t{1});
            const auto& c = det.candidates().front();
            QCOMPARE(c.change, darkening ? ChangeKind::Fall : ChangeKind::Rise);
            QVERIFY2(std::abs(c.peakX - targetNatX) <= 3 && std::abs(c.peakY - targetNatY) <= 3,
                qPrintable(QString("peak=(%1,%2) expected near (%3,%4)").arg(c.peakX).arg(c.peakY).arg(targetNatX).arg(targetNatY)));
            QCOMPARE(c.stabilizationState, StabilizationState::Locked);
            QCOMPARE(c.stabilizationMethod, StabilizationMethod::DiskCentroid);
            det.updateReference(eventFrame);
        }
    }
}

// Feature-50: FrameStabilizer handles auto-selection, preferred lock region,
// transient grace-hold, sustained cloud fallback + re-lock, and large-drift recentering.
void DetectionTest::frameStabilizerHandlesOcclusionCloudsAndRecenter()
{
    // 1. Isolated disk auto-selects DiskCentroid; large 48 px drift recenters cleanly with 0 false triggers.
    {
        FrameStabilizer stab;
        DetectionSettings s;
        s.sigma = 8.0; s.minPixels = 4; s.oneFrame = true; s.stabilizeDetection = true;
        FlashDetector det(s);
        int recenters = 0;
        for (uint64_t f = 0; f < 100; ++f)
        {
            const double dx = -24.0 + 0.50 * static_cast<double>(f);
            const Frame frame = shiftedLunarDisk(f, 240, 160, dx, 0.0);
            const auto step = stab.step(frame, 1.0 / 30.0);
            if (f == 0) QCOMPARE(stab.method(), StabilizationMethod::DiskCentroid);
            QCOMPARE(step.shift.state, StabilizationState::Locked);
            if (step.recenterStepX != 0 || step.recenterStepY != 0)
            {
                ++recenters;
                det.recenterReference(step.recenterStepX, step.recenterStepY, frame, step.shift);
            }
            const bool trig = det.analyze(frame, {}, step.shift);
            det.updateReference(frame);
            if (f >= 20) QVERIFY2(!trig, qPrintable(QString("unexpected trigger after recenter at frame %1").arg(f)));
        }
        QVERIFY(recenters >= 1);
    }

    // 2. Transient occlusion -> GraceHold; sustained opaque clouds -> LostFallback + clean re-lock.
    {
        FrameStabilizer stab;
        DetectionSettings s;
        s.sigma = 8.0; s.minPixels = 4; s.oneFrame = false; s.stabilizeDetection = true;
        FlashDetector det(s);

        // 2a. A guiding box drawn *around* an isolated planet/disk (dark sky border inside the box)
        // keeps DiskCentroid so planetary rotation never degrades stabilization.
        {
            FrameStabilizer planetStab;
            const Frame planetFrame = shiftedLunarDisk(0, 240, 180, 0.0, 0.0);
            const LockRegion aroundPlanet{36, 10, 168, 160};
            planetStab.step(planetFrame, 1.0 / 30.0, aroundPlanet);
            QCOMPARE(planetStab.method(), StabilizationMethod::DiskCentroid);
        }

        // 2b. A guiding box placed *inside* lunar terrain (surface touching its borders)
        // honours FeatureLock on the observer's chosen crater patch.
        const LockRegion preferred{64, 48, 96, 96};
        int graceCount = 0, lostCount = 0;
        bool sawLostEvent = false, sawRelockedEvent = false;
        for (uint64_t f = 0; f < 130; ++f)
        {
            const bool briefOcclusion = (f >= 30 && f < 35);
            const bool clouds = (f >= 50 && f < 85);
            Frame frame = shiftedLunarDisk(f, 240, 180, 0.05 * static_cast<double>(f), 0.0,
                BayerPattern::None, clouds ? 0.0 : 1.0);
            if (briefOcclusion)
            {
                for (int y = preferred.y - 8; y < preferred.y + preferred.height + 8; ++y)
                    for (int x = preferred.x - 8; x < preferred.x + preferred.width + 8; ++x)
                        frame.data[static_cast<size_t>(y) * 240 + x] = 5;
            }
            const auto step = stab.step(frame, 1.0 / 30.0, preferred);
            if (f == 0) QCOMPARE(stab.method(), StabilizationMethod::FeatureLock);
            if (step.shift.state == StabilizationState::GraceHold) ++graceCount;
            if (step.shift.state == StabilizationState::LostFallback) ++lostCount;
            if (step.logEvent.find("registration_lost") != std::string::npos) sawLostEvent = true;
            if (f >= 85 && step.logEvent.find("registration_locked") != std::string::npos) sawRelockedEvent = true;
            if (step.resetDetector) det.reset(false);
            const bool trig = det.analyze(frame, {}, step.shift);
            det.updateReference(frame);
            if (f >= 50) QVERIFY2(!trig, "no false-trigger burst during cloud fallback or re-lock");
        }
        QVERIFY(graceCount >= 5);
        QVERIFY(lostCount >= 10);
        QVERIFY(sawLostEvent);
        QVERIFY(sawRelockedEvent);
        QCOMPARE(stab.state(), StabilizationState::Locked);

        // 2c. Clearing the guiding lock (preferred -> nullopt) switches stabilization cleanly
        // to an automatic feature instead of holding the cleared guiding box.
        const Frame afterClear = shiftedLunarDisk(130, 240, 180, 0.05 * 130.0, 0.0);
        const auto clearedStep = stab.step(afterClear, 1.0 / 30.0, std::nullopt);
        QCOMPARE(clearedStep.shift.state, StabilizationState::Locked);
        QVERIFY(clearedStep.shift.source == StabilizationSource::AutoPatch
            || clearedStep.shift.source == StabilizationSource::IsolatedDisk);
    }
}

// Feature-50: end-to-end Session with stabilizeDetection=true records metadata in
// event.txt and leaves raw event.ser frames byte-for-byte identical to input frames.
void DetectionTest::stabilizedSessionPreservesRawSerAndLogsMetadata()
{
    QTemporaryDir dir;
    const QString input = QDir(dir.path()).filePath("drifting.ser");
    std::vector<std::vector<uint8_t>> rawBytes;
    {
        QFile file(input);
        QVERIFY(file.open(QIODevice::ReadWrite));
        SerWriter ser(file);
        QString error;
        for (uint64_t i = 0; i < 45; ++i)
        {
            const double dx = 0.15 * static_cast<double>(i);
            Frame frame = shiftedLunarDisk(i, 160, 120, dx, -0.08 * static_cast<double>(i));
            if (i == 30)
            {
                const int fx = static_cast<int>(std::lround(80.0 + dx));
                const int fy = static_cast<int>(std::lround(60.0 - 0.08 * 30.0));
                patch(frame, fx - 1, fy - 1, 3, 90);
            }
            rawBytes.push_back(std::vector<uint8_t>(frame.data.begin(), frame.data.end()));
            if (i == 0) QVERIFY2(ser.start(frame, "TEST: stabilized session", error), qPrintable(error));
            QVERIFY2(ser.append(frame, error), qPrintable(error));
        }
        QVERIFY2(ser.finish(error), qPrintable(error));
    }

    QObject context;
    std::vector<ClipWriteResult> results;
    bool ended = false;
    Session::Notifications notices;
    notices.clipWritten = [&](const auto& r) { results.push_back(r); };
    notices.ended = [&] { ended = true; };

    Session session(&context, dir.path(), std::move(notices));
    DetectionSettings settings = defaultDetectionSettings(Watch::MoonFlashes);
    settings.ignoreAboveShare = 0.0;
    settings.sigma = 8.0;
    settings.minPixels = 4;
    settings.oneFrame = true;
    settings.referenceTimeConstantSeconds = 0.3;
    settings.stabilizeDetection = true;
    session.setWatch(Watch::MoonFlashes);
    session.setDetectionSettings(settings);
    CaptureSettings capture = defaultCaptureSettings(Watch::MoonFlashes);
    capture.postSeconds = 0.2;
    session.setCaptureSettings(capture);

    auto source = std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString()));
    source->setSpeed(RecordingSource::Speed::Fast);
    session.setSource(std::move(source));
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(ended, 5000);
    session.stop();
    QTRY_VERIFY_WITH_TIMEOUT(!results.empty(), 5000);

    const ClipWriteResult& clip = results.front();
    QVERIFY2(clip.notSaved.isEmpty(), qPrintable(clip.notSaved));
    const QString eventTxt = contents(QDir(clip.folder).filePath("event.txt"));
    QVERIFY2(eventTxt.contains("stabilize_detection=yes"), qPrintable(eventTxt));
    QVERIFY2(eventTxt.contains("stabilization_state=locked"), qPrintable(eventTxt));
    QVERIFY2(eventTxt.contains("stabilization_method=disk_centroid"), qPrintable(eventTxt));
    QVERIFY2(eventTxt.contains("shift=("), qPrintable(eventTxt));
    QVERIFY(!QImage(QDir(clip.folder).filePath("comparison-30.png")).isNull());

    // Verify raw event.ser frames are byte-for-byte untouched evidence.
    std::string serErr;
    SerReader reader;
    QVERIFY2(reader.open(std::filesystem::path(QDir(clip.folder).filePath("event.ser").toStdWString()), 30.0, serErr), serErr.c_str());
    QVERIFY(reader.frameCount() > 0);
    Frame saved;
    saved.data.resize(reader.frameBytes());
    for (int i = 0; i < reader.frameCount(); ++i)
    {
        QVERIFY(reader.readFrame(i, saved, serErr));
        const uint64_t origIdx = reader.frameNumber(i);
        QVERIFY(origIdx < rawBytes.size());
        QCOMPARE(saved.data.size(), rawBytes[origIdx].size());
        QVERIFY(std::equal(saved.data.begin(), saved.data.end(), rawBytes[origIdx].begin()));
    }
}

void DetectionTest::detectorLearningPeriodSuppressesStartupSpikesAndRearmPreservesState()
{
    DetectionSettings settings;
    settings.sigma = 6.0;
    settings.minPixels = 8;
    settings.oneFrame = true;
    settings.referenceTimeConstantSeconds = 1.0;

    FlashDetector detector(settings);
    detector.setWarmupEnabled(true);

    // First frame initializes mean and reports warmingUp for 1 x Reference time.
    QVERIFY(!observe(detector, flat(0, 100)));
    QVERIFY(!detector.summary().ready);
    QVERIFY(detector.summary().warmingUp);
    QCOMPARE(detector.summary().warmupTotalSeconds, 1.0);
    QVERIFY(detector.view().history.empty());

    // A bright flash during the 1.0 s learning period must NOT trigger or pollute history.
    for (uint64_t i = 1; i < 20; ++i)
    {
        Frame f = flat(i, 100);
        if (i == 5) patch(f, 20, 20, 4, 80);
        QVERIFY(!observe(detector, f));
        QVERIFY(detector.summary().warmingUp);
        QVERIFY(!detector.summary().ready);
        QVERIFY(detector.view().history.empty());
    }

    // Advance past 1.0 s of stream time (33 ms/frame -> 32+ frames > 1.0 s).
    for (uint64_t i = 20; i <= 35; ++i)
        QVERIFY(!observe(detector, flat(i, 100)));
    QVERIFY(detector.summary().ready);
    QVERIFY(!detector.summary().warmingUp);
    QVERIFY(!detector.view().history.empty());

    // After adapting, a real flash on settled pixels triggers cleanly.
    Frame realFlash = flat(36, 100);
    patch(realFlash, 40, 20, 4, 60);
    QVERIFY(observe(detector, realFlash));

    // rearm() (Preview -> Monitoring handover) preserves the adapted state with zero wait.
    detector.rearm();
    Frame afterRearm = flat(37, 100);
    patch(afterRearm, 30, 15, 4, 60);
    QVERIFY(observe(detector, afterRearm));
    QVERIFY(detector.summary().ready);
    QVERIFY(!detector.summary().warmingUp);

    // Very long Reference time is capped at kMaxWarmupSeconds (15 s).
    DetectionSettings slow = settings;
    slow.referenceTimeConstantSeconds = 60.0;
    FlashDetector slowDet(slow);
    slowDet.setWarmupEnabled(true);
    observe(slowDet, flat(0, 100));
    QCOMPARE(slowDet.summary().warmupTotalSeconds, FlashDetector::kMaxWarmupSeconds);
}

void DetectionTest::detectorLearningPeriodSlowRateFloorAndSessionFlow()
{
    // 1. Slow frame rate (0.5 fps / 2.0 s per frame) with 2.0 s Reference time:
    //    even after >2.0 s of stream time has elapsed, warmup must enforce the
    //    kMinWarmupFrames (5 frames) floor so background noise is not estimated
    //    from 1-2 frames.
    DetectionSettings slowSettings;
    slowSettings.sigma = 6.0;
    slowSettings.minPixels = 8;
    slowSettings.oneFrame = true;
    slowSettings.referenceTimeConstantSeconds = 2.0;

    FlashDetector slowDet(slowSettings);
    slowDet.setWarmupEnabled(true);
    for (uint64_t i = 0; i < FlashDetector::kMinWarmupFrames; ++i)
    {
        Frame f = flat(i, 100);
        f.timestamp = std::chrono::system_clock::time_point{} + std::chrono::seconds{static_cast<int64_t>(i) * 2};
        if (i == 2) patch(f, 20, 20, 4, 80); // > 2 s elapsed, but still < 5 frames!
        QVERIFY(!observe(slowDet, f));
        QVERIFY(slowDet.summary().warmingUp);
        QVERIFY(!slowDet.summary().ready);
    }
    // Frame 5 (6th frame, 5 learned intervals >= kMinWarmupFrames and >= 2 s) completes warmup.
    {
        Frame f = flat(FlashDetector::kMinWarmupFrames, 100);
        f.timestamp = std::chrono::system_clock::time_point{}
            + std::chrono::seconds{static_cast<int64_t>(FlashDetector::kMinWarmupFrames) * 2};
        QVERIFY(!observe(slowDet, f));
        QVERIFY(!slowDet.summary().warmingUp);
        QVERIFY(slowDet.summary().ready);
    }

    // 2. End-to-end Session Preview -> Monitoring flow with warmup enabled:
    //    a flash during Preview warmup must not fire; once adapted, entering
    //    Monitoring preserves adapted state and saves a subsequent flash cleanly.
    QTemporaryDir dir;
    const QString input = QDir(dir.path()).filePath("warmup_flow.ser");
    {
        QFile file(input);
        QVERIFY(file.open(QIODevice::ReadWrite));
        SerWriter ser(file);
        QString err;
        for (uint64_t i = 0; i < 120; ++i)
        {
            Frame f = flat(i, 100);
            if (i == 4) patch(f, 16, 16, 4, 90);  // During 0.5 s Preview warmup -> suppressed
            if (i == 75) patch(f, 36, 20, 4, 90); // During Monitoring -> must trigger & save
            if (i == 0) QVERIFY2(ser.start(f, "TEST: warmup session flow", err), qPrintable(err));
            QVERIFY2(ser.append(f, err), qPrintable(err));
        }
        QVERIFY2(ser.finish(err), qPrintable(err));
    }

    QObject context;
    std::vector<ClipWriteResult> results;
    bool ended = false;
    bool sawWarmingUp = false;
    bool sawAdaptedInPreview = false;
    bool sawWarmupInMonitoring = false;
    Session::Notifications notices;
    notices.clipWritten = [&](const auto& r) { results.push_back(r); };
    notices.ended = [&] { ended = true; };

    Session session(&context, dir.path(), std::move(notices));
    DetectionSettings settings = defaultDetectionSettings(Watch::MoonFlashes);
    settings.ignoreAboveShare = 0.0;
    settings.sigma = 6.0;
    settings.minPixels = 8;
    settings.oneFrame = true;
    settings.referenceTimeConstantSeconds = 0.4;
    session.setWatch(Watch::MoonFlashes);
    session.setDetectionSettings(settings);
    CaptureSettings capture = defaultCaptureSettings(Watch::MoonFlashes);
    capture.postSeconds = 0.2;
    session.setCaptureSettings(capture);

    auto source = std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString()));
    source->setSpeed(RecordingSource::Speed::RealTime);
    session.setSource(std::move(source));

    QString err;
    QVERIFY2(session.start(err, Session::Mode::Preview), qPrintable(err));
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        const auto pkt = session.takePreview();
        if (pkt.detection)
        {
            if (pkt.detection->summary.warmingUp) sawWarmingUp = true;
            if (!pkt.detection->summary.warmingUp && pkt.detection->summary.ready) sawAdaptedInPreview = true;
        }
        return sawAdaptedInPreview;
    }()), 5000);
    QVERIFY(sawWarmingUp);
    QVERIFY(results.empty());

    // Hand off from Preview to Monitoring: detector stays adapted (no second warmup).
    QVERIFY(session.requestMonitoring(true));
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        const auto pkt = session.takePreview();
        if (pkt.detection && session.mode() == Session::Mode::Monitoring && pkt.detection->summary.warmingUp)
            sawWarmupInMonitoring = true;
        return ended;
    }()), 8000);
    session.stop();
    QTRY_VERIFY_WITH_TIMEOUT(!results.empty(), 5000);
    QVERIFY(!sawWarmupInMonitoring);
    QCOMPARE(static_cast<int>(results.size()), 1);
}

void DetectionTest::stabilizedDetectionWithActiveFeatureLockAndGuidePulse()
{
    // Build a textured lunar crater field that drifts smoothly and undergoes a
    // sharp simulated mount guide-pulse step at frames 40..42, followed by a
    // real bright flash on frame 64. With active Feature Lock + Stabilize
    // detection enabled, the guide-pulse step must produce zero false triggers,
    // and the real flash must be captured with stabilization_method=feature_lock.
    auto makeCraterFrame = [](uint64_t idx, double shiftX, double shiftY) {
        Frame f;
        f.width = 160;
        f.height = 120;
        f.frameIndex = idx;
        f.timestamp = std::chrono::system_clock::time_point{}
            + std::chrono::milliseconds{static_cast<int64_t>(idx) * 33};
        f.testSource = true;
        f.data.resize(static_cast<size_t>(f.width) * f.height);
        for (int y = 0; y < f.height; ++y)
        {
            for (int x = 0; x < f.width; ++x)
            {
                const double sx = x - shiftX;
                const double sy = y - shiftY;
                // Edge-to-edge sunlit lunar surface (not an isolated planetary disk)
                // with high-contrast craters inside the lock box for NCC Feature Lock.
                double v = 115.0 + 18.0 * std::sin(sx * 0.08 + sy * 0.05) + 14.0 * std::cos(sx * 0.17 - sy * 0.13);
                const double r1 = std::hypot(sx - 76.0, sy - 58.0);
                const double r2 = std::hypot(sx - 92.0, sy - 68.0);
                const double r3 = std::hypot(sx - 64.0, sy - 70.0);
                v += 45.0 * std::exp(-std::pow((r1 - 12.0) / 3.0, 2)) - 30.0 * std::exp(-(r1 * r1) / 70.0);
                v += 38.0 * std::exp(-std::pow((r2 - 8.0) / 2.5, 2)) - 24.0 * std::exp(-(r2 * r2) / 35.0);
                v += 32.0 * std::exp(-std::pow((r3 - 9.0) / 2.8, 2));
                v += 12.0 * std::sin(sx * 0.25) * std::cos(sy * 0.25);
                f.data[static_cast<size_t>(y) * f.width + x] = static_cast<uint8_t>(std::clamp(std::lround(v), 10L, 215L));
            }
        }
        return f;
    };

    QTemporaryDir dir;
    const QString input = QDir(dir.path()).filePath("lock_and_pulse.ser");
    {
        QFile file(input);
        QVERIFY(file.open(QIODevice::ReadWrite));
        SerWriter ser(file);
        QString err;
        for (uint64_t i = 0; i < 90; ++i)
        {
            double dx = 0.08 * static_cast<double>(i);
            double dy = -0.05 * static_cast<double>(i);
            // Simulate a mount guide correction pulse stepping the field cleanly.
            if (i >= 40) { dx -= 3.5; dy += 2.2; }
            Frame f = makeCraterFrame(i, dx, dy);
            if (i == 64)
            {
                const int fx = static_cast<int>(std::lround(115.0 + dx));
                const int fy = static_cast<int>(std::lround(45.0 + dy));
                patch(f, fx - 1, fy - 1, 4, 85);
            }
            if (i == 0) QVERIFY2(ser.start(f, "TEST: feature lock + stabilized detection", err), qPrintable(err));
            QVERIFY2(ser.append(f, err), qPrintable(err));
        }
        QVERIFY2(ser.finish(err), qPrintable(err));
    }

    QObject context;
    std::vector<ClipWriteResult> results;
    bool ended = false;
    Session::Notifications notices;
    notices.clipWritten = [&](const auto& r) { results.push_back(r); };
    notices.ended = [&] { ended = true; };

    Session session(&context, dir.path(), std::move(notices));
    DetectionSettings settings = defaultDetectionSettings(Watch::MoonFlashes);
    settings.ignoreAboveShare = 0.0;
    settings.sigma = 9.0;
    settings.minPixels = 4;
    settings.oneFrame = true;
    settings.referenceTimeConstantSeconds = 0.3;
    settings.stabilizeDetection = true;
    session.setWatch(Watch::MoonFlashes);
    session.setDetectionSettings(settings);
    CaptureSettings capture = defaultCaptureSettings(Watch::MoonFlashes);
    capture.postSeconds = 0.2;
    session.setCaptureSettings(capture);

    auto source = std::make_unique<RecordingSource>(std::filesystem::path(input.toStdWString()));
    source->setSpeed(RecordingSource::Speed::RealTime);
    session.setSource(std::move(source));

    QString err;
    QVERIFY2(session.start(err, Session::Mode::Preview), qPrintable(err));
    // Lock Feature Lock onto the textured crater region in Preview.
    session.guider().requestLock(LockRegion{48, 32, 64, 64});
    bool adapted = false;
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        const auto pkt = session.takePreview();
        if (pkt.detection && !pkt.detection->summary.warmingUp && pkt.detection->summary.ready)
            adapted = true;
        const bool locked = session.guider().status().lock.state == LockState::Locked;
        return locked && adapted;
    }()), 5000);

    QVERIFY(session.requestMonitoring(true));
    QTRY_VERIFY_WITH_TIMEOUT(ended, 8000);
    session.stop();
    QTRY_VERIFY_WITH_TIMEOUT(!results.empty(), 5000);

    // Exactly one clip (the real flash at frame 64; zero false triggers from the guide-pulse step).
    QCOMPARE(static_cast<int>(results.size()), 1);
    const QString eventTxt = contents(QDir(results.front().folder).filePath("event.txt"));
    QVERIFY2(eventTxt.contains("stabilize_detection=yes"), qPrintable(eventTxt));
    QVERIFY2(eventTxt.contains("stabilization_state=locked"), qPrintable(eventTxt));
    QVERIFY2(eventTxt.contains("stabilization_method=feature_lock"), qPrintable(eventTxt));
}

namespace {

// Feature-115: the Moon as a camera sees it, moved by (dx, dy). Its dark part has
// only broad, faint shades, under noise; lit is how much the crescent shines.
Frame faintMoon(uint64_t index, int width, int height, double centreX, double centreY, double radius, double lit, double dx, double dy)
{
    static const std::vector<float> grain = [] {
        std::mt19937 rng(77);
        std::normal_distribution<float> noise(0.0F, 3.0F);
        std::vector<float> values(1'000'003);
        for (float& value : values) value = noise(rng);
        return values;
    }();
    Frame f;
    f.width = width;
    f.height = height;
    f.frameIndex = index;
    f.timestamp = std::chrono::system_clock::time_point{} + std::chrono::milliseconds{static_cast<int64_t>(index) * 33};
    f.data.resize(static_cast<size_t>(width) * height);
    size_t i = 0, g = static_cast<size_t>(index * 611'953 % grain.size());
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x, ++i)
        {
            const double u = (x - centreX - dx) / radius, v = (y - centreY - dy) / radius, r = std::hypot(u, v);
            double light = 6;
            if (r < 1.02)
            {
                const double shade = 20 + 3 * std::sin(7 * u + 2 * v) + 3 * std::cos(6 * v - 3 * u);
                light += std::clamp((1.0 - r) * radius / 2 + 0.5, 0.0, 1.0) * (shade + lit * std::clamp(3 * (u - 0.45), 0.0, 1.0));
            }
            f.data[i] = static_cast<uint8_t>(std::clamp(std::lround(light + grain[g]), 0L, 255L));
            if (++g == grain.size()) g = 0;
        }
    return f;
}

} // namespace

// No small patch of this ground has enough detail, but the whole picture has.
// The Moon drifts much further than the region's rim, so it is taken anew on the way.
void DetectionTest::faintGroundIsHeldByNearlyTheWholePicture()
{
    FrameStabilizer stabilizer;
    double recentredX = 0, recentredY = 0, worst = 0, beforeX = 0, beforeY = 0, step = 0;
    for (uint64_t i = 0; i < 160; ++i)
    {
        const double dx = 0.9 * i, dy = -0.5 * i;
        const auto r = stabilizer.step(faintMoon(i, 1280, 960, 300, 1500, 1100, 0, dx, dy), 1.0 / 30.0);
        QCOMPARE(r.shift.state, StabilizationState::Locked);
        QCOMPARE(r.shift.source, StabilizationSource::AutoPatch);
        QVERIFY(!r.resetDetector);
        QVERIFY2(r.shift.lockWidth > 960 && r.shift.lockHeight > 640, qPrintable(QString("the lock is %1 x %2").arg(r.shift.lockWidth).arg(r.shift.lockHeight)));
        recentredX += r.recenterStepX;
        recentredY += r.recenterStepY;
        const double offX = recentredX + r.shift.dx - dx, offY = recentredY + r.shift.dy - dy;
        worst = std::max(worst, std::hypot(offX, offY));
        step = std::max(step, std::hypot(offX - beforeX, offY - beforeY));
        beforeX = offX;
        beforeY = offY;
    }
    QVERIFY2(step < 1.0 && worst < 1.5, qPrintable(QString("off by %1 px, a wrong step of %2").arg(worst).arg(step)));
}

// The bright disk's middle would move whenever the edge of its lit part does.
void DetectionTest::aWholeMoonIsHeldByItsSurface()
{
    FrameStabilizer stabilizer;
    double worst = 0;
    for (uint64_t i = 0; i < 40; ++i)
    {
        const auto r = stabilizer.step(faintMoon(i, 960, 960, 480, 480, 420, 60 + 6.0 * (i % 3), 0, 0), 1.0 / 30.0);
        QCOMPARE(r.shift.state, StabilizationState::Locked);
        QCOMPARE(r.shift.method, StabilizationMethod::FeatureLock);
        worst = std::max(worst, std::hypot(r.shift.dx, r.shift.dy));
    }
    QVERIFY2(worst < 0.4, qPrintable(QString("a Moon that stands still moved by %1 px").arg(worst)));

    // A planet turns, and stays with its middle. The box shown is as large as the planet.
    for (const int radius : {150, 280})
    {
        Frame frame = faintMoon(0, 960, 960, 480, 480, radius, 0, 0, 0);
        for (int y = 0; y < 960; ++y)
            for (int x = 0; x < 960; ++x)
                if (std::hypot(x - 480, y - 480) < radius) frame.data[static_cast<size_t>(y) * 960 + x] = 185;
        FrameStabilizer planet;
        const auto r = planet.step(frame, 1.0 / 30.0);
        QCOMPARE(r.shift.method, StabilizationMethod::DiskCentroid);
        QVERIFY2(std::abs(r.shift.lockWidth - 2.3 * radius) < 8, qPrintable(QString("a planet of %1 px has a box of %2").arg(2 * radius).arg(r.shift.lockWidth)));
    }
}

// Feature-140: half of a large sensor is more than the whole Moon. A crescent there counted
// as a planet, or did not, as it stood a few pixels higher or lower.
void DetectionTest::aMoonOnALargeSensorIsNoPlanet()
{
    for (const double y : {1504.0, 1528.0})
    {
        FrameStabilizer stabilizer;
        for (uint64_t i = 0; i < 4; ++i)
        {
            const Frame frame = faintMoon(i, 3008, 3008, 1504, y, 742, 60 + 6.0 * (i % 3), 0, 0);
            if (i == 0) QVERIFY(FeatureLock::isIsolatedDisk(frame) && !FeatureLock::isPlanet(frame));
            const auto r = stabilizer.step(frame, 1.0 / 30.0);
            QCOMPARE(r.shift.state, StabilizationState::Locked);
            QCOMPARE(r.shift.method, StabilizationMethod::FeatureLock);
            QVERIFY(r.shift.lockWidth > 2600 && r.shift.lockHeight > 2600);
            QVERIFY2(std::hypot(r.shift.dx, r.shift.dy) < 1, qPrintable(QString("a Moon that stands still moved by %1, %2 px").arg(r.shift.dx).arg(r.shift.dy)));
        }
    }
    // Smaller than half of the shorter side, and the Moon all the same. A planet in a small region stays one.
    QVERIFY(!FeatureLock::isPlanet(faintMoon(0, 3096, 2080, 1548, 1040, 420, 60, 0, 0)));
    QVERIFY(FeatureLock::isPlanet(faintMoon(0, 400, 400, 200, 200, 110, 60, 0, 0)));
}

void DetectionTest::anOverexposedMoonIsLockedAsSoonAsItsSurfaceShows()
{
    const auto moon = [](uint64_t index, bool burnt) {
        Frame frame = faintMoon(index, 960, 960, 480, 480, 425, 60, 0, 0);
        if (burnt)
            for (int y = 0; y < 960; ++y)
                for (int x = 0; x < 960; ++x)
                    if (std::hypot(x - 480, y - 480) < 425) frame.data[static_cast<size_t>(y) * 960 + x] = 255;
        return frame;
    };
    FrameStabilizer stabilizer;
    uint64_t index = 0;
    for (; index < 5; ++index)
    {
        const auto r = stabilizer.step(moon(index, true), 1.0 / 30.0);
        QCOMPARE(r.shift.state, StabilizationState::LostFallback);
        QCOMPARE(r.shift.mode, ShiftMode::Off);
        QCOMPARE(r.shift.method, StabilizationMethod::None);
    }
    int locked = -1;
    for (int i = 0; i < 10; ++i)
    {
        const auto r = stabilizer.step(moon(index++, false), 1.0 / 30.0);
        if (locked < 0 && r.shift.state == StabilizationState::Locked)
        {
            locked = i;
            QVERIFY(r.resetDetector);
            QCOMPARE(r.logEvent, std::string("registration_locked method=feature_lock"));
        }
        if (locked < 0) continue;
        QCOMPARE(r.shift.method, StabilizationMethod::FeatureLock);
        QVERIFY(r.shift.lockWidth > 800 && std::hypot(r.shift.dx, r.shift.dy) < 1);
    }
    QVERIFY2(locked >= 0 && locked <= 5, qPrintable(QString("locked after %1 frames").arg(locked)));
}

void DetectionTest::nonDiskStationarySceneUsesFeatureLockWithoutJumping()
{
    // Regression test for stationary dim scene with vertical low-contrast stripes
    // spanning the frame edges plus a small bright glint (e.g. indoor/glare test):
    // isIsolatedDisk() must reject sparse/edge-touching brightness so FrameStabilizer
    // does NOT run noisy DiskCentroid and instead locks stably via FeatureLock.
    std::mt19937 rng(42);
    std::normal_distribution<double> noise(0.0, 1.8);
    auto makeFrame = [&](uint64_t idx) {
        Frame f;
        f.width = 320;
        f.height = 240;
        f.frameIndex = idx;
        f.timestamp = std::chrono::system_clock::time_point{}
            + std::chrono::milliseconds{static_cast<int64_t>(idx) * 33};
        f.data.resize(static_cast<size_t>(f.width) * f.height);
        for (int y = 0; y < f.height; ++y)
        {
            for (int x = 0; x < f.width; ++x)
            {
                double v = 24.0;
                // Dim vertical stripe spanning top-to-bottom plus a faint wall gradient.
                if (x >= 95 && x <= 118) v += 16.0;
                if (x >= 260) v += 10.0;
                // One small bright 2D textured reflection spot inside the stripe.
                const double r = std::hypot(x - 108.0, y - 140.0);
                if (r < 12.0) v += 65.0 * std::exp(-(r * r) / 30.0) + 12.0 * std::sin(x * 0.7) * std::cos(y * 0.7);
                v += noise(rng);
                f.data[static_cast<size_t>(y) * f.width + x] = static_cast<uint8_t>(std::clamp(std::lround(v), 0L, 255L));
            }
        }
        return f;
    };

    const Frame f0 = makeFrame(0);
    QVERIFY(!FeatureLock::isIsolatedDisk(f0));

    FrameStabilizer stabilizer;
    const auto r0 = stabilizer.step(f0, 1.0 / 30.0);
    QCOMPARE(r0.shift.state, StabilizationState::Locked);
    QCOMPARE(r0.shift.method, StabilizationMethod::FeatureLock);
    QCOMPARE(r0.shift.source, StabilizationSource::AutoPatch);
    QVERIFY(r0.shift.lockWidth >= 64 && r0.shift.lockHeight >= 64);

    double maxJump = 0.0;
    for (uint64_t i = 1; i < 30; ++i)
    {
        const auto r = stabilizer.step(makeFrame(i), 1.0 / 30.0);
        QCOMPARE(r.shift.state, StabilizationState::Locked);
        QCOMPARE(r.shift.method, StabilizationMethod::FeatureLock);
        maxJump = std::max(maxJump, std::hypot(r.shift.dx, r.shift.dy));
    }
    QVERIFY2(maxJump < 0.75, qPrintable(QString("stationary scene jumped by %1 px").arg(maxJump)));
}

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    DetectionTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "detection_tests.moc"
