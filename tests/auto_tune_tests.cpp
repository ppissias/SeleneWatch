#include "autotune/auto_tune.h"
#include "guiding/feature_lock.h"
#include "sky/sky_exposure.h"
#include "autotune/auto_tune_watch.h"
#include "session/blip_injector.h"
#include "detection/flash_detector.h"
#include "detection/noise_level.h"

#include <QtCore/QFile>
#include <QtCore/QtEndian>
#include <QtTest/QTest>

#include <cmath>
#include <functional>
#include <random>

namespace {

using namespace std::chrono;

constexpr int kWidth = 128, kHeight = 96;

// A Mono8 frame at 30 fps: a level, Gaussian noise of 2 ADU, and what draw adds.
std::shared_ptr<Frame> frame(uint64_t index, std::mt19937& random, const std::function<double(int x, int y)>& draw = {},
    double level = 50)
{
    auto made = std::make_shared<Frame>();
    made->width = kWidth; made->height = kHeight; made->frameIndex = index;
    made->timestamp = system_clock::time_point{} + seconds{1'790'000'000} + microseconds{static_cast<int64_t>(index) * 33'333};
    std::normal_distribution<double> noise(0, 2);
    made->data.resize(static_cast<size_t>(kWidth) * kHeight);
    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x)
            made->data[static_cast<size_t>(y) * kWidth + x] = static_cast<uint8_t>(std::clamp(
                std::lround(level + (draw ? draw(x, y) : 0.0) + noise(random)), 0L, 255L));
    return made;
}

// A frame of one value everywhere a draw does not say otherwise, without noise.
std::shared_ptr<Frame> flat(const std::function<double(int x, int y)>& draw)
{
    auto made = std::make_shared<Frame>();
    made->width = kWidth; made->height = kHeight;
    made->data.resize(static_cast<size_t>(kWidth) * kHeight);
    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x)
            made->data[static_cast<size_t>(y) * kWidth + x] = static_cast<uint8_t>(std::clamp(std::lround(draw(x, y)), 0L, 255L));
    return made;
}

DetectionSettings quickSettings()
{
    DetectionSettings settings;
    settings.sigma = 6;
    settings.minPixels = 8;
    settings.maxPixels = 20;
    settings.referenceTimeConstantSeconds = 0.5;
    return settings;
}

// Drives a watch as the session does: the live detector analyses and learns
// from each frame first. Frames with a draw for their index get it.
struct Replay
{
    FlashDetector live;
    AutoTuneWatch watch;
    AutoTuneWatch::Context context;
    std::mt19937 random{7};
    uint64_t index{0};
    BlipInjector blip;

    explicit Replay(const DetectionSettings& settings) : live(settings)
    {
        context.settings = settings;
        context.spareBytes = size_t{1} << 30;
    }
    void run(int frames, const std::function<double(uint64_t index, int x, int y)>& draw = {})
    {
        for (int i = 0; i < frames; ++i, ++index)
        {
            const uint64_t at = index;
            auto made = frame(at, random, draw ? std::function<double(int, int)>([&](int x, int y) { return draw(at, x, y); })
                : std::function<double(int, int)>{});
            blip.apply(*made);
            live.analyze(made, {}, context.detectorShift);
            live.updateReference(*made);
            if (const auto flash = watch.onFrame(*made, live, live.candidates(), context)) QVERIFY(blip.request(*flash));
            watch.takeChanged(steady_clock::now()); // As the session does: publishes state changes.
            if (watch.status().state == TuneWatchStatus::State::Finished || watch.status().state == TuneWatchStatus::State::Cancelled)
                if (!watch.busy()) return;
        }
    }
};

TuneWatchRequest noiseRequest(const DetectionSettings& settings, double seconds)
{
    TuneWatchRequest request;
    request.kind = TuneWatchRequest::Kind::Noise;
    request.seconds = seconds;
    request.settings = settings;
    request.offline = true;
    return request;
}

// How high the noise reaches for a patch size, after a measurement over plain noise and what draw adds.
double noiseReach(const DetectionSettings& settings, int pixels, const std::function<double(uint64_t index, int x, int y)>& draw = {})
{
    Replay replay(settings);
    replay.run(90);
    replay.watch.start(noiseRequest(settings, 20));
    replay.run(700, draw);
    const auto suggested = suggestSigma(replay.watch.status().noiseLevels, pixels);
    return suggested ? suggested->noiseSigma : 0;
}

// A camera whose raw level is its black level plus a slope times the
// exposure, multiplied by 2 for every gainPerStop gain units (60 unless
// changed), clipped at full scale.
struct ModelCamera
{
    double pedestal{0.02}, perMillisecond{0.001};
    TuneControl exposure{30'000, 32, 2'000'000}, gain{100, 0, 500};
    double gainPerStop{60};
    [[nodiscard]] double level(double brightnessScale = 1) const
    {
        return std::min(1.0, pedestal + perMillisecond * brightnessScale * exposure.value / 1000
            * std::pow(2.0, gain.value / gainPerStop));
    }
    // Feature-34: the temporal noise, as a share of a 12-bit full scale. At
    // gain 0 one electron gives adcPerElectron ADU; the read noise in
    // electrons falls from readNoiseLow towards readNoiseHigh as gain rises,
    // as on CMOS cameras; with highConversionAt set, it drops from one to the
    // other at that gain instead (a high-conversion-gain mode). Never below
    // half a code.
    double adcPerElectron{0.25}, readNoiseLow{6}, readNoiseHigh{1.2};
    double highConversionAt{-1};
    static constexpr double kFullScale = 4095;
    [[nodiscard]] double noise() const
    {
        const double amplify = std::pow(2.0, gain.value / gainPerStop);
        const double perElectron = adcPerElectron * amplify / kFullScale;
        const double electrons = perMillisecond * exposure.value / 1000 * kFullScale / adcPerElectron;
        const double read = highConversionAt >= 0 ? (gain.value >= highConversionAt ? readNoiseHigh : readNoiseLow)
                                                  : readNoiseHigh + (readNoiseLow - readNoiseHigh) / amplify;
        return std::max(0.5 / kFullScale, perElectron * std::sqrt(read * read + electrons));
    }
    [[nodiscard]] double signalToNoise() const { return (level() - pedestal) / noise(); }
};

// Feature-34: the camera loop as the window runs it. Each round measures,
// asks for the next step and sets it, as the live camera would.
struct LoopRun
{
    CameraStep::Outcome outcome{CameraStep::Outcome::Move};
    int rounds{0};
    ModelCamera camera;
    std::string text;
    // Every setting stayed within the camera's range, and the exposure within
    // the workflow's once it was brought there.
    bool withinLimits{true};
};
LoopRun runLoop(TuneWorkflow workflow, ModelCamera camera)
{
    const TuneAim aim = tuneAim(workflow);
    std::vector<TuneMeasurement> history;
    LoopRun run;
    for (int round = 1; round <= kMaxCameraRounds; ++round)
    {
        BrightnessSample measured;
        measured.level = camera.level();
        measured.atMax = measured.level >= 1 ? 0.01 : 0;
        measured.samples = 1000;
        measured.noise = camera.noise();
        history.push_back({camera.exposure.value, camera.gain.value, measured});
        const CameraStep step = nextCameraStep(workflow, TuneCamera{camera.exposure, camera.gain, std::nullopt}, history);
        run.rounds = round;
        run.text = step.text;
        if (step.outcome != CameraStep::Outcome::Move)
        {
            run.outcome = step.outcome;
            break;
        }
        const bool exposureWasInRange = camera.exposure.value >= aim.minExposureUs && camera.exposure.value <= aim.maxExposureUs;
        camera.exposure.value = step.exposureUs;
        camera.gain.value = step.gain;
        if (camera.gain.value < camera.gain.minimum || camera.gain.value > camera.gain.maximum
            || camera.exposure.value < camera.exposure.minimum || camera.exposure.value > camera.exposure.maximum
            || (exposureWasInRange && (camera.exposure.value < aim.minExposureUs || camera.exposure.value > aim.maxExposureUs)))
            run.withinLimits = false;
    }
    run.camera = camera;
    return run;
}

// Feature-34: both stages as the window runs them: the loop to the aim, then
// refining the gain at the tuned exposure until a gain is chosen, which is set.
struct TuneRun
{
    CameraStep::Outcome reached{CameraStep::Outcome::Move};
    GainRefinement choice;
    int rounds{0};
    double reachedGain{0}, tunedExposure{0};
    ModelCamera camera;
    bool withinLimits{true};
};
TuneRun runTune(TuneWorkflow workflow, ModelCamera camera)
{
    std::vector<TuneMeasurement> history;
    TuneRun run;
    const auto measure = [&] {
        BrightnessSample measured;
        measured.level = camera.level();
        measured.atMax = measured.level >= 1 ? 0.01 : 0;
        measured.samples = 1000;
        measured.noise = camera.noise();
        history.push_back({camera.exposure.value, camera.gain.value, measured});
        ++run.rounds;
    };
    const auto settings = [&] { return TuneCamera{camera.exposure, camera.gain, std::nullopt}; };
    for (;;)
    {
        measure();
        const CameraStep step = nextCameraStep(workflow, settings(), history);
        if (step.outcome != CameraStep::Outcome::Move || run.rounds >= kMaxCameraRounds)
        {
            run.reached = step.outcome;
            break;
        }
        camera.exposure.value = step.exposureUs;
        camera.gain.value = step.gain;
    }
    run.reachedGain = camera.gain.value;
    run.tunedExposure = camera.exposure.value;
    if (run.reached == CameraStep::Outcome::InAim && refinesGain(workflow))
    {
        for (int round = 0; round <= kMaxRefineRounds; ++round)
        {
            run.choice = refineGain(workflow, settings(), run.tunedExposure, history);
            if (run.choice.action == GainRefinement::Action::Choose) break;
            camera.exposure.value = run.choice.exposureUs;
            camera.gain.value = run.choice.gain;
            if (camera.gain.value < camera.gain.minimum || camera.gain.value > camera.gain.maximum
                || camera.exposure.value < camera.exposure.minimum) run.withinLimits = false;
            measure();
        }
        camera.exposure.value = run.choice.exposureUs;
        camera.gain.value = run.choice.gain;
    }
    run.camera = camera;
    return run;
}

// The best background signal-to-noise any gain in the aim gives at the
// camera's exposure, found by trying every gain unit.
double bestInAim(TuneWorkflow workflow, ModelCamera camera)
{
    const TuneAim aim = tuneAim(workflow);
    double best = 0;
    for (double g = camera.gain.minimum; g <= camera.gain.maximum; g += 1)
    {
        camera.gain.value = g;
        if (camera.level() >= aim.low && camera.level() <= aim.high) best = std::max(best, camera.signalToNoise());
    }
    return best;
}

// Measure, apply the ticked rows, measure again: as the observer would.
bool reachesTheAim(TuneWorkflow workflow, ModelCamera camera, int rounds, double brightness = 1)
{
    const TuneAim aim = tuneAim(workflow);
    std::optional<TuneMeasurement> previous;
    for (int round = 0; round < rounds; ++round)
    {
        BrightnessSample measured;
        measured.level = camera.level(brightness);
        measured.atMax = measured.level >= 1 ? 0.01 : 0;
        measured.samples = 1000;
        CameraTuneInput input;
        input.workflow = workflow;
        input.camera.exposure = camera.exposure;
        input.camera.gain = camera.gain;
        input.measured = measured;
        input.previous = previous;
        const CameraSuggestion suggestion = suggestCamera(input);
        if (suggestion.inAim && (workflow != TuneWorkflow::MoonFlashes
            || (camera.exposure.value >= aim.minExposureUs && camera.exposure.value <= aim.maxExposureUs))) return true;
        previous = TuneMeasurement{camera.exposure.value, camera.gain.value, measured};
        for (const TuneRow& row : suggestion.rows)
        {
            if (!row.ticked) continue;
            if (row.kind == TuneRow::Kind::Exposure) camera.exposure.value = row.value;
            if (row.kind == TuneRow::Kind::Gain) camera.gain.value = row.value;
        }
    }
    return false;
}

} // namespace

class AutoTuneTest : public QObject
{
    Q_OBJECT
private slots:
    void brightnessIsMeasuredOverTheArea();
    void areaGridCoversBayerPhasesAndResetsNoiseGeometry();
    void theEarthshineAreaGrowsFromTheBox();
    void theEarthshineAreaLeavesTheGlareHaloOut();
    void aRealCrescentsGlareHaloIsLeftOut();
    void theAreaHistogramShowsTheMeasuredSamples();
    void aTwelveBitCameraIn16BitsBurnsOutBelowTheHighestCode();
    void nativeAreaCountsClippedShapes();
    void aTightCropMeasuresTheBoxAlone();
    void eachWorkflowReachesItsAim();
    void theMoonKeepsItsExposureForFlashesAndUsesGain();
    void theSkyLengthensTheExposureThenRaisesGain();
    void aBrighterSkyLowersGainFirst();
    void twoMeasurementsGiveTheBlackLevel();
    void aFullyMaskedSkyGivesNoSuggestion();
    void skyCameraRoundsMeasureBrightnessAndNoiseOutsideTheMask();
    void theFollowersLimitsAreOffered();
    void theLoopReachesEachAimInAFewRounds();
    void theLoopLearnsAnyGainCurve();
    void saturationOnlyBoundsTheLoopsMove();
    void theLoopStopsWhenTheAimIsOutOfReach();
    void temporalNoiseIsEachPixelsSpreadOverTime();
    void theRefinedGainHasTheFaintestThreshold();
    void aShotNoiseLimitedSceneKeepsItsHeadroom();
    void theDarkMeasurementGivesTheBlackLevel();
    void theNoiseLevelIsPassedAboutOnceAMinute();
    void flashesDoNotRaiseTheNoiseLevel();
    void theNoiseLevelDoesNotDependOnTheKThatIsSet();
    void theSuggestedPatchSuitsTheFaintestFlash();
    void noiseThatCannotBeMeasuredGivesNoLevel();
    void cancellationBeforeAFrameAndRapidRestart();
    void theWatchWaitsForTheDetectorAndStopsOnAChange();
    void theNoiseUsesTheLiveShiftAndRejectsAnInterruptedWatch();
    void aLoopEndsTheWatchWithItsCoverage();
    void aTestFlashIsCaughtOrMissed();
    void seeingWidthAndFaintFlashFootprint();
};

// Point-source width from seeing and image scale, and the instant faint-flash
// pixel footprint (about 0.46 x FWHM^2 at 1.5 x K).
void AutoTuneTest::seeingWidthAndFaintFlashFootprint()
{
    const auto width = seeingWidthPixels(2.5, 0.5);
    QVERIFY(width);
    QCOMPARE(*width, 5.0);
    QVERIFY(!seeingWidthPixels(2.5, std::nullopt));
    QVERIFY(!seeingWidthPixels(0.0, 0.5));
    QVERIFY(!seeingWidthPixels(2.5, 0.0));

    QCOMPARE(faintFlashFootprintPixels(0.0), 0);
    QCOMPARE(faintFlashFootprintPixels(1.5), 1);
    QCOMPARE(faintFlashFootprintPixels(2.0), 2);
    QCOMPARE(faintFlashFootprintPixels(2.5), 3);
    QCOMPARE(faintFlashFootprintPixels(3.0), 4);
    QCOMPARE(faintFlashFootprintPixels(4.0), 7);
    QCOMPARE(faintFlashFootprintPixels(6.0), 17);
}

void AutoTuneTest::areaGridCoversBayerPhasesAndResetsNoiseGeometry()
{
    Frame frame;
    frame.width = frame.height = 1024;
    frame.bayer = BayerPattern::RGGB;
    frame.data.resize(1024 * 1024);
    for (int y = 0; y < 1024; ++y)
        for (int x = 0; x < 1024; ++x)
            frame.data[y * 1024 + x] = static_cast<uint8_t>(20 + (x % 2 + 2 * (y % 2)) * 30);
    const auto histogram = areaHistogram(frame, {}, 1, 256);
    QVERIFY(histogram);
    QCOMPARE(histogram->samples, size_t{1024 * 1024});
    for (int value : {20, 50, 80, 110}) QCOMPARE(histogram->bins[value], 262144);
    const auto sky = skyLevel(frame, {});
    QVERIFY(sky);
    QCOMPARE(histogram->median, *sky);
    TuneArea tiny;
    tiny.width = tiny.height = 1024;
    tiny.inside.assign(frame.data.size(), 0);
    tiny.inside.back() = 1;
    const auto measured = measureBrightness(frame, tiny, false);
    QVERIFY(measured);
    QCOMPARE(measured->samples, size_t{1});
    QCOMPARE(measured->level, 110.0 / 255);
    TemporalNoise noise;
    for (int i = 0; i < 3; ++i) noise.add(frame, {});
    QVERIFY(noise.median());
    frame.width = 512;
    frame.height = 2048;
    noise.add(frame, {});
    QVERIFY(!noise.median());
}

void AutoTuneTest::brightnessIsMeasuredOverTheArea()
{
    // The left half at 200, the right half at 20.
    const auto made = flat([](int x, int) { return x < kWidth / 2 ? 200.0 : 20.0; });
    TuneArea right;
    right.width = kWidth; right.height = kHeight;
    right.inside.assign(static_cast<size_t>(kWidth) * kHeight, 0);
    for (int y = 0; y < kHeight; ++y)
        for (int x = kWidth / 2; x < kWidth; ++x) right.inside[static_cast<size_t>(y) * kWidth + x] = 1;
    const auto measured = measureBrightness(*made, right, false);
    QVERIFY(measured);
    QCOMPARE(measured->level, 20.0 / 255);
    QCOMPARE(measured->atZero, 0.0);
    // The 99.9th percentile of the whole frame is the bright half.
    QCOMPARE(measureBrightness(*made, {}, true)->level, 200.0 / 255);
    // Pixels at 0 are counted.
    const auto dark = flat([](int x, int) { return x < 32 ? 0.0 : 30.0; });
    QCOMPARE(measureBrightness(*dark, {}, false)->atZero, 0.25);
    // An area with no pixels has no brightness.
    TuneArea none = right;
    std::fill(none.inside.begin(), none.inside.end(), uint8_t{0});
    QVERIFY(!measureBrightness(*made, none, false));
}

// A crescent: the sky beyond the Moon's edge at 4, earthshine at 16 with a
// darker mare at 11, and the sunlit limb saturated with glare beside it.
std::shared_ptr<Frame> crescent()
{
    return flat([](int x, int y) {
        const double r = std::hypot(x - 64.0, y - 48.0);
        if (r > 40) return 4.0;                       // Sky.
        if (x > 92) return 255.0;                      // The sunlit limb.
        if (x > 84) return 60.0 + (x - 84) * 20.0;     // Glare near the terminator.
        if (std::hypot(x - 50.0, y - 40.0) < 10) return 11.0; // A mare.
        return 16.0;                                  // Earthshine.
    });
}

void AutoTuneTest::theEarthshineAreaGrowsFromTheBox()
{
    const auto moon = crescent();
    const EarthshineArea area = findEarthshine(*moon, {40, 50, 16, 16});
    QVERIFY2(!area.boxOnly, area.problem.c_str());
    QVERIFY(area.cellCount > 40);
    QVERIFY(std::abs(area.boxLevel - 16.0 / 255) < 0.005);
    QVERIFY(std::abs(area.skyLevel - 4.0 / 255) < 0.005);
    // The area is earthshine and the mare. Its 8 x 8 cells along the Moon's
    // edge mix in a little sky or glare, but nothing sunlit.
    const TuneArea pixels = area.pixels(kWidth, kHeight);
    int inside = 0, earthshine = 0, sky = 0, glare = 0, sunlit = 0;
    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x)
        {
            if (!pixels.inside[static_cast<size_t>(y) * kWidth + x]) continue;
            ++inside;
            const double value = moon->data[static_cast<size_t>(y) * kWidth + x];
            if (value == 16 || value == 11) ++earthshine;
            else if (value == 4) ++sky;
            else if (value == 255) ++sunlit;
            else ++glare;
        }
    QVERIFY(inside > 2000);
    QCOMPARE(sunlit, 0);
    QVERIFY2(earthshine > 0.9 * inside && glare < 0.03 * inside && sky < 0.08 * inside,
        qPrintable(QString("earthshine %1, sky %2, glare %3 of %4").arg(earthshine).arg(sky).arg(glare).arg(inside)));
    // Most of the earthshine is in it.
    int allEarthshine = 0;
    for (const uint8_t value : moon->data) allEarthshine += value == 16 || value == 11;
    QVERIFY(earthshine > 0.8 * allEarthshine);
    const auto measured = measureBrightness(*moon, pixels, false);
    QVERIFY(measured && std::abs(measured->level - 16.0 / 255) < 0.005);
}

// Feature-74: a crescent whose glare spreads into the sky as real optics
// scatter it. 320 x 240: the Moon of radius 100 at (160, 120), sunlit beyond
// x = 205 and saturated; earthshine at 16 on a sky at 4; and a halo of
// 150 * exp(-d / 16) at a distance d from the sunlit side, everywhere else.
// A ring of that halo is as bright as the earthshine.
struct HaloCrescent
{
    static constexpr int width = 320, height = 240;
    std::vector<double> halo;  // The glare alone.
    std::vector<uint8_t> moon; // 1 earthshine, 2 sunlit, 0 sky.
    std::shared_ptr<Frame> frame;
    HaloCrescent()
    {
        const size_t pixels = static_cast<size_t>(width) * height;
        moon.assign(pixels, 0);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                if (std::hypot(x - 160.0, y - 120.0) <= 100)
                    moon[static_cast<size_t>(y) * width + x] = x > 205 ? 2 : 1;
        // Distance to the sunlit side: a two-pass city-block transform is enough here.
        std::vector<double> d(pixels, 1e9);
        for (size_t i = 0; i < pixels; ++i) if (moon[i] == 2) d[i] = 0;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                double& v = d[static_cast<size_t>(y) * width + x];
                if (x > 0) v = std::min(v, d[static_cast<size_t>(y) * width + x - 1] + 1);
                if (y > 0) v = std::min(v, d[static_cast<size_t>(y - 1) * width + x] + 1);
            }
        for (int y = height - 1; y >= 0; --y)
            for (int x = width - 1; x >= 0; --x)
            {
                double& v = d[static_cast<size_t>(y) * width + x];
                if (x + 1 < width) v = std::min(v, d[static_cast<size_t>(y) * width + x + 1] + 1);
                if (y + 1 < height) v = std::min(v, d[static_cast<size_t>(y + 1) * width + x] + 1);
            }
        halo.resize(pixels);
        frame = std::make_shared<Frame>();
        frame->width = width;
        frame->height = height;
        frame->data.resize(pixels);
        for (size_t i = 0; i < pixels; ++i)
        {
            halo[i] = moon[i] == 2 ? 0 : 150 * std::exp(-d[i] / 16);
            const double value = moon[i] == 2 ? 255 : (moon[i] == 1 ? 16 : 4) + halo[i];
            frame->data[i] = static_cast<uint8_t>(std::clamp(std::lround(value), 0L, 255L));
        }
    }
};

void AutoTuneTest::theEarthshineAreaLeavesTheGlareHaloOut()
{
    const HaloCrescent scene;
    const EarthshineArea area = findEarthshine(*scene.frame, {90, 100, 32, 40});
    QVERIFY2(!area.boxOnly, area.problem.c_str());
    const TuneArea pixels = area.pixels(scene.width, scene.height);
    int inside = 0, earthshine = 0, sky = 0, clearEarthshine = 0, clearInside = 0;
    for (size_t i = 0; i < pixels.inside.size(); ++i)
    {
        const bool clear = scene.moon[i] == 1 && scene.halo[i] < 3;
        clearEarthshine += clear;
        if (!pixels.inside[i]) continue;
        ++inside;
        earthshine += scene.moon[i] == 1;
        sky += scene.moon[i] == 0;
        clearInside += clear;
        QVERIFY(scene.moon[i] != 2);
    }
    // Before Feature-74 the area followed the halo ring round the crescent
    // into the sky beyond it.
    QVERIFY2(sky < 0.05 * inside && earthshine > 0.9 * inside,
        qPrintable(QString("earthshine %1, sky %2 of %3").arg(earthshine).arg(sky).arg(inside)));
    // Nearly all the earthshine clear of the glare is in it.
    QVERIFY2(clearInside > 0.85 * clearEarthshine, qPrintable(QString("%1 of %2").arg(clearInside).arg(clearEarthshine)));
    const auto measured = measureBrightness(*scene.frame, pixels, false);
    QVERIFY(measured && std::abs(measured->level - 16.0 / 255) < 0.01);
}

// Feature-74: the frames the halo ring was seen on: a crescent from the DMI
// earthshine telescope (doi:10.17632/67tyxkj4sh.1), stretched so the earthshine
// is at about 4 % and the glaring crescent saturates, 512 x 512, 16 bits (see
// DEVELOPER.md). Kept locally in test_data; skipped where it is absent.
void AutoTuneTest::aRealCrescentsGlareHaloIsLeftOut()
{
    QFile file(QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/earthshine_crescent_glare.ser"));
    if (!file.open(QIODevice::ReadOnly)) QSKIP("test_data/earthshine_crescent_glare.ser is not present.");
    const QByteArray header = file.read(178);
    const auto word = [&](int at) { return qFromLittleEndian<qint32>(header.constData() + at); };
    const int width = word(26), height = word(30);
    QCOMPARE(word(34), 16);
    auto frame = std::make_shared<Frame>();
    frame->width = width;
    frame->height = height;
    frame->format = PixelFormat::Mono16;
    frame->significantBits = 16;
    const QByteArray bytes = file.read(static_cast<qint64>(width) * height * 2);
    QCOMPARE(bytes.size(), width * height * 2);
    frame->data.assign(bytes.begin(), bytes.end());

    // The observer's box on the earthshine, left of the crescent.
    const EarthshineArea area = findEarthshine(*frame, {150, 200, 70, 150});
    QVERIFY2(!area.boxOnly, area.problem.c_str());
    // The saturated crescent's leftmost column: nothing to its right may be
    // earthshine. Before Feature-74 the area wrapped round the crescent.
    int crescentLeft = width;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (qFromLittleEndian<quint16>(bytes.constData() + 2 * (static_cast<qsizetype>(y) * width + x)) == 65535)
                crescentLeft = std::min(crescentLeft, x);
    QVERIFY(crescentLeft < width);
    const TuneArea pixels = area.pixels(width, height);
    int inside = 0, beyond = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (pixels.inside[static_cast<size_t>(y) * width + x]) { ++inside; beyond += x > crescentLeft; }
    QVERIFY2(beyond == 0 && inside > 9'000 && inside < 40'000,
        qPrintable(QString("%1 pixels, %2 beyond the crescent's left edge at x = %3").arg(inside).arg(beyond).arg(crescentLeft)));
}

// Feature-73. The triangle picks (0,0), (1,0), (0,1). The clipped box
// adds (1,1). Neither the fifth pixel nor the display range belongs here.
void AutoTuneTest::nativeAreaCountsClippedShapes()
{
    for (const int bits : {8, 12, 16})
    {
        Frame f;
        f.width = 3;
        f.height = 2;
        f.significantBits = bits;
        f.format = bits == 8 ? PixelFormat::Mono8 : PixelFormat::Mono16;
        f.alignment = bits == 12 ? BitAlignment::High : BitAlignment::Low;
        f.bayer = bits == 12 ? BayerPattern::RGGB : BayerPattern::None;
        const int max = (1 << bits) - 1;
        const int level = max / 4;
        f.data.resize(6 * bytesPerPixel(f.format));
        int i = 0;
        for (const int code : {0, level, 1, max, level * 2, 1})
        {
            if (bits == 8) f.data[i++] = static_cast<uint8_t>(code);
            else
            {
                qToLittleEndian<quint16>(static_cast<quint16>(code << frameBitShift(f)), f.data.data() + i);
                i += 2;
            }
        }
        const auto before = f.data;
        const auto stamp = f.timestamp;
        const auto measure = [&](MaskShape shape) {
            TuneArea area;
            area.width = f.width;
            area.height = f.height;
            area.inside.resize(6);
            DetectionMask({shape}).fill(f.width, f.height, area.inside.data());
            return areaHistogram(f, area, 1);
        };
        const auto triangle = measure({{0, 0}, {3, 0}, {0, 3}});
        QVERIFY(triangle);
        QCOMPARE(triangle->samples, size_t{3});
        QCOMPARE(triangle->median, static_cast<double>(level) / max);
        QCOMPARE(triangle->low, 0.0);
        QCOMPARE(triangle->high, 1.0);
        QCOMPARE(triangle->bright, 1.0);
        QCOMPARE(triangle->atMax, 1.0 / 3);
        QCOMPARE(triangle->atZero, 1.0 / 3);
        const auto box = measure(DetectionMask::rectangle(-1, -1, 3, 5));
        QVERIFY(box);
        QCOMPARE(box->samples, size_t{4});
        QCOMPARE(box->median, 2.0 * level / max);
        QVERIFY(!measure(DetectionMask::rectangle(3, 0, 10, 10)));
        QVERIFY(f.data == before && f.timestamp == stamp);
    }
}

void AutoTuneTest::aTwelveBitCameraIn16BitsBurnsOutBelowTheHighestCode()
{
    // Such a camera gives its 4095 as 65520.
    Frame frame;
    frame.width = frame.height = 100;
    frame.significantBits = 16;
    frame.format = PixelFormat::Mono16;
    frame.data.resize(20000);
    for (int i = 0; i < 10000; ++i)
        qToLittleEndian<quint16>(static_cast<quint16>(i % 100 < 70 ? 65520 : 30000 + 16 * (i % 7)), frame.data.data() + 2 * i);
    const auto histogram = areaHistogram(frame, {}, 1);
    QVERIFY(histogram);
    QCOMPARE(histogram->atMax, 0.7);
    const auto brightness = measureBrightness(frame, {}, true);
    QVERIFY(brightness && brightness->atMax > 0.6);
    std::string refusal;
    QVERIFY(!FeatureLock::take(frame, {10, 10, 80, 80}, refusal));
    QVERIFY2(refusal.find("saturated") != std::string::npos, refusal.c_str());
}

void AutoTuneTest::theAreaHistogramShowsTheMeasuredSamples()
{
    const HaloCrescent scene;
    const EarthshineArea area = findEarthshine(*scene.frame, {90, 100, 32, 40});
    const TuneArea pixels = area.pixels(scene.width, scene.height);
    const auto histogram = areaHistogram(*scene.frame, pixels, 0.10);
    QVERIFY(histogram);
    QCOMPARE(histogram->samples, static_cast<size_t>(std::ranges::count(pixels.inside, uint8_t{1})));
    uint64_t counted = 0;
    for (const uint32_t count : histogram->bins) counted += count;
    QCOMPARE(counted, static_cast<uint64_t>(histogram->samples));
    QCOMPARE(histogram->bins.size(), size_t{100});
    // The bins reach past the aim's top, and the percentiles are in order.
    QVERIFY(histogram->top >= 0.15 && histogram->top <= 1.0);
    QVERIFY(histogram->low <= histogram->median && histogram->median <= histogram->high);
    // A saturated area reaches full scale.
    const auto sunlit = areaHistogram(*scene.frame, {}, 0.10);
    QVERIFY(sunlit && sunlit->top == 1.0 && sunlit->atMax > 0);
    // No samples, no histogram.
    TuneArea none = pixels;
    std::fill(none.inside.begin(), none.inside.end(), uint8_t{0});
    QVERIFY(!areaHistogram(*scene.frame, none, 0.10));
}

void AutoTuneTest::aTightCropMeasuresTheBoxAlone()
{
    // Earthshine and a mare fill the frame: no sky beyond the edge to compare with.
    const auto crop = flat([](int x, int y) { return std::hypot(x - 30.0, y - 30.0) < 20 ? 11.0 : 16.0; });
    const EarthshineArea area = findEarthshine(*crop, {64, 40, 16, 16});
    QVERIFY(area.boxOnly);
    QVERIFY(!area.problem.empty());
    QCOMPARE(area.cellCount, 4);
    // A box on the saturated limb is refused.
    const EarthshineArea sunlit = findEarthshine(*crescent(), {96, 44, 4, 4});
    QVERIFY(sunlit.boxOnly && sunlit.cellCount == 0);
}

void AutoTuneTest::eachWorkflowReachesItsAim()
{
    ModelCamera dark;
    dark.perMillisecond = 0.0002;
    QVERIFY(reachesTheAim(TuneWorkflow::MoonFlashes, dark, 6));
    ModelCamera bright;
    bright.perMillisecond = 0.004;
    QVERIFY(reachesTheAim(TuneWorkflow::MoonFlashes, bright, 6));
    // Transits: a sunlit Moon, saturated at first.
    ModelCamera sunlit;
    sunlit.perMillisecond = 0.2;
    sunlit.exposure.value = 20'000;
    QVERIFY(reachesTheAim(TuneWorkflow::MoonTransits, sunlit, 8));
    // The sky at night, and at dusk.
    ModelCamera night;
    night.perMillisecond = 0.0004;
    night.exposure.value = 50'000;
    QVERIFY(reachesTheAim(TuneWorkflow::Sky, night, 8));
    ModelCamera dusk;
    dusk.perMillisecond = 0.01;
    dusk.exposure.value = 100'000;
    QVERIFY(reachesTheAim(TuneWorkflow::Sky, dusk, 8));
}

void AutoTuneTest::theMoonKeepsItsExposureForFlashesAndUsesGain()
{
    CameraTuneInput input;
    input.workflow = TuneWorkflow::MoonFlashes;
    input.camera.exposure = TuneControl{30'000, 32, 2'000'000};
    input.camera.gain = TuneControl{100, 0, 500};
    input.measured = BrightnessSample{0.015, 0, 0, 1000};
    CameraSuggestion s = suggestCamera(input);
    QVERIFY(!s.inAim && s.reachable);
    QCOMPARE(s.rows[0].kind, TuneRow::Kind::Exposure);
    QVERIFY(!s.rows[0].ticked);
    QCOMPARE(s.rows[0].value, 30'000.0);
    QCOMPARE(s.rows[1].kind, TuneRow::Kind::Gain);
    QVERIFY(s.rows[1].ticked && s.rows[1].value > 100 && s.rows[1].value <= 100 + 500.0 / 4);
    // An exposure longer than 40 ms is brought back first.
    input.camera.exposure->value = 50'000;
    input.measured = BrightnessSample{0.06, 0, 0, 1000};
    s = suggestCamera(input);
    QVERIFY(s.rows[0].ticked);
    QCOMPARE(s.rows[0].value, 40'000.0);
    // Pixels at 0 warn, and the offset is raised when the camera has one.
    input.camera.offset = TuneControl{10, 0, 320};
    input.measured = BrightnessSample{0.06, 0.02, 0, 1000};
    s = suggestCamera(input);
    QVERIFY(!s.warnings.empty());
    QVERIFY(std::any_of(s.rows.begin(), s.rows.end(), [](const TuneRow& r) { return r.kind == TuneRow::Kind::Offset && r.ticked && r.value == 20; }));
}

void AutoTuneTest::theSkyLengthensTheExposureThenRaisesGain()
{
    CameraTuneInput input;
    input.workflow = TuneWorkflow::Sky;
    input.camera.exposure = TuneControl{100'000, 32, 2'000'000};
    input.camera.gain = TuneControl{200, 0, 600};
    input.measured = BrightnessSample{0.05, 0, 0, 1000};
    CameraSuggestion s = suggestCamera(input);
    QVERIFY(s.rows[0].ticked && s.rows[0].value > 100'000 && s.rows[0].value <= 250'000);
    QVERIFY(!s.rows[1].ticked);
    // At the sky's longest exposure, gain rises.
    input.camera.exposure->value = 250'000;
    s = suggestCamera(input);
    QVERIFY(!s.rows[0].ticked);
    QVERIFY(s.rows[1].ticked && s.rows[1].value > 200);
    // At the gain's highest too, the aim is out of reach and the panel says so.
    input.camera.gain->value = 600;
    s = suggestCamera(input);
    QVERIFY(!s.reachable);
    QVERIFY(s.verdict.find("cannot reach") != std::string::npos);
}

void AutoTuneTest::aBrighterSkyLowersGainFirst()
{
    CameraTuneInput input;
    input.workflow = TuneWorkflow::Sky;
    input.camera.exposure = TuneControl{100'000, 32, 2'000'000};
    input.camera.gain = TuneControl{200, 0, 600};
    input.measured = BrightnessSample{0.6, 0, 0, 1000};
    CameraSuggestion s = suggestCamera(input);
    QVERIFY(!s.rows[0].ticked);
    QVERIFY(s.rows[1].ticked && s.rows[1].value < 200);
    input.camera.gain->value = 0;
    s = suggestCamera(input);
    QVERIFY(s.rows[0].ticked && s.rows[0].value < 100'000);
}

void AutoTuneTest::twoMeasurementsGiveTheBlackLevel()
{
    // A black level of 10 % with the sky at 12 %: proportion alone would
    // overshoot; two measurements land on the aim.
    ModelCamera camera;
    camera.pedestal = 0.05;
    camera.perMillisecond = 0.0004;
    camera.gain.value = 0;
    camera.exposure.value = 50'000;
    CameraTuneInput input;
    input.workflow = TuneWorkflow::Sky;
    input.camera.exposure = camera.exposure;
    input.camera.gain = camera.gain;
    input.measured = BrightnessSample{camera.level(), 0, 0, 1000};
    input.previous = TuneMeasurement{25'000, 0, BrightnessSample{0.05 + 0.0004 * 25, 0, 0, 1000}};
    const CameraSuggestion s = suggestCamera(input);
    QVERIFY(s.rows[0].ticked);
    camera.exposure.value = s.rows[0].value;
    QVERIFY2(std::abs(camera.level() - 0.15) < 0.002, qPrintable(QString::number(camera.level())));
    QVERIFY(s.rows[0].why.find("black level") != std::string::npos);
}

void AutoTuneTest::aFullyMaskedSkyGivesNoSuggestion()
{
    CameraTuneInput input;
    input.workflow = TuneWorkflow::Sky;
    input.camera.exposure = TuneControl{100'000, 32, 2'000'000};
    const CameraSuggestion s = suggestCamera(input);
    QVERIFY(s.rows.empty() && !s.reachable);
    QVERIFY(s.verdict.find("mask covers the whole frame") != std::string::npos);
    const TuneArea masked = skyArea(DetectionMask({DetectionMask::rectangle(0, 0, kWidth, kHeight)}), kWidth, kHeight);
    QVERIFY(!measureBrightness(*flat([](int, int) { return 40.0; }), masked, false));
}

void AutoTuneTest::skyCameraRoundsMeasureBrightnessAndNoiseOutsideTheMask()
{
    DetectionSettings settings = quickSettings();
    settings.mask = DetectionMask({DetectionMask::rectangle(0, 0, kWidth, 3 * kHeight / 4)});
    Replay replay(settings);
    TuneWatchRequest request;
    request.kind = TuneWatchRequest::Kind::Brightness;
    request.seconds = 1;
    request.settings = settings;
    request.area = skyArea(settings.mask, kWidth, kHeight);
    replay.watch.start(request);
    replay.run(60, [](uint64_t i, int, int y) {
        return y < 3 * kHeight / 4 ? (i % 2 ? 180.0 : 80.0) : -30.0;
    });
    const auto status = replay.watch.status();
    QCOMPARE(status.state, TuneWatchStatus::State::Finished);
    QVERIFY(status.brightness);
    QVERIFY(std::abs(status.brightness->level * 255 - 20) < 1);
    QVERIFY(status.brightness->atMax == 0);
    QVERIFY(status.brightness->noise * 255 > 1 && status.brightness->noise * 255 < 3);
}

void AutoTuneTest::theFollowersLimitsAreOffered()
{
    CameraTuneInput input;
    input.workflow = TuneWorkflow::Sky;
    input.camera.exposure = TuneControl{100'000, 32, 2'000'000};
    input.camera.gain = TuneControl{200, 0, 600};
    input.measured = BrightnessSample{0.15, 0, 0, 1000};
    QCOMPARE(suggestCamera(input).rows.size(), size_t{2});
    input.follow = true;
    const CameraSuggestion s = suggestCamera(input);
    QCOMPARE(s.rows.size(), size_t{4});
    const TuneRow& exposure = s.rows[2];
    QCOMPARE(exposure.kind, TuneRow::Kind::FollowExposure);
    QVERIFY(exposure.ticked);
    QCOMPARE(exposure.value, 0.1);
    QCOMPARE(exposure.value2, 250.0);
    const TuneRow& gain = s.rows[3];
    QCOMPARE(gain.kind, TuneRow::Kind::FollowGain);
    QCOMPARE(gain.value, 350.0);   // 200 + a quarter of 600.
    QCOMPARE(gain.value2, 30.0);   // A twentieth of 600.
}

void AutoTuneTest::theLoopReachesEachAimInAFewRounds()
{
    const auto check = [](TuneWorkflow workflow, const ModelCamera& camera, int maxRounds, const char* name) {
        const LoopRun run = runLoop(workflow, camera);
        QVERIFY2(run.outcome == CameraStep::Outcome::InAim && run.rounds <= maxRounds && run.withinLimits,
            qPrintable(QString("%1: %2 rounds, %3").arg(name).arg(run.rounds).arg(QString::fromStdString(run.text))));
    };
    // Earthshine far too dark, most of the level the black level: gain only.
    ModelCamera dark;
    dark.perMillisecond = 0.00002;
    check(TuneWorkflow::MoonFlashes, dark, 5, "dark earthshine");
    const LoopRun darkRun = runLoop(TuneWorkflow::MoonFlashes, dark);
    QCOMPARE(darkRun.camera.exposure.value, 30'000.0);
    // Earthshine too bright even at gain 0: the exposure comes down within 10-40 ms.
    ModelCamera bright;
    bright.perMillisecond = 0.004;
    check(TuneWorkflow::MoonFlashes, bright, 5, "bright earthshine");
    // An exposure outside 10-40 ms is brought into it first.
    ModelCamera longExposure;
    longExposure.exposure.value = 200'000;
    check(TuneWorkflow::MoonFlashes, longExposure, 5, "long exposure");
    // Transits: a sunlit Moon, saturated at first.
    ModelCamera sunlit;
    sunlit.perMillisecond = 0.2;
    sunlit.exposure.value = 20'000;
    check(TuneWorkflow::MoonTransits, sunlit, 8, "saturated Moon");
    // The sky at night, and at dusk.
    ModelCamera night;
    night.perMillisecond = 0.0004;
    night.exposure.value = 50'000;
    check(TuneWorkflow::Sky, night, 5, "night sky");
    ModelCamera dusk;
    dusk.perMillisecond = 0.01;
    dusk.exposure.value = 100'000;
    check(TuneWorkflow::Sky, dusk, 5, "dusk sky");
}

void AutoTuneTest::theLoopLearnsAnyGainCurve()
{
    // The loop's first guess is a stop per tenth of the range; the camera may
    // answer much faster or much slower. The earthshine's signal starts 80
    // times too faint, under a black level of 1 %.
    for (const double perStop : {5.0, 10.0, 25.0, 60.0, 400.0})
        for (const double range : {100.0, 600.0})
        {
            ModelCamera camera;
            camera.gainPerStop = perStop;
            camera.gain = TuneControl{0, 0, range};
            camera.pedestal = 0.01;
            camera.perMillisecond = 0.0006 / 30; // 0.06 % of signal at 30 ms and gain 0.
            const double needed = perStop * std::log2(0.05 / 0.0006);
            if (needed > range) continue; // Out of this camera's reach.
            const LoopRun run = runLoop(TuneWorkflow::MoonFlashes, camera);
            QVERIFY2(run.outcome == CameraStep::Outcome::InAim && run.rounds <= 7 && run.withinLimits,
                qPrintable(QString("%1 units per stop, range %2: %3 rounds, %4").arg(perStop).arg(range).arg(run.rounds)
                    .arg(QString::fromStdString(run.text))));
        }
}

void AutoTuneTest::saturationOnlyBoundsTheLoopsMove()
{
    // Transits at 10 ms and gain 0, saturated: a quarter of the exposure.
    ModelCamera camera;
    camera.perMillisecond = 0.5;
    camera.exposure.value = 10'000;
    camera.gain.value = 0;
    std::vector<TuneMeasurement> history{{10'000, 0, BrightnessSample{1.0, 0, 0.2, 1000}}};
    const CameraStep first = nextCameraStep(TuneWorkflow::MoonTransits, TuneCamera{camera.exposure, camera.gain, std::nullopt}, history);
    QCOMPARE(first.outcome, CameraStep::Outcome::Move);
    QCOMPARE(first.exposureUs, 2'500.0);
    QCOMPARE(first.gain, 0.0);
    QVERIFY(first.text.find("saturated") != std::string::npos);
    // Too dark at 2.5 ms: the next exposure stays below the saturated 10 ms.
    camera.exposure.value = 2'500;
    history.push_back({2'500, 0, BrightnessSample{0.3, 0, 0, 1000}});
    const CameraStep second = nextCameraStep(TuneWorkflow::MoonTransits, TuneCamera{camera.exposure, camera.gain, std::nullopt}, history);
    QCOMPARE(second.outcome, CameraStep::Outcome::Move);
    QVERIFY(second.exposureUs > 2'500 && second.exposureUs < 10'000);
}

void AutoTuneTest::theLoopStopsWhenTheAimIsOutOfReach()
{
    // A sky too dark at the sky's longest exposure and the highest gain.
    ModelCamera camera;
    camera.perMillisecond = 0.0000001;
    camera.exposure.value = 100'000;
    const LoopRun run = runLoop(TuneWorkflow::Sky, camera);
    QCOMPARE(run.outcome, CameraStep::Outcome::OutOfReach);
    QVERIFY(run.withinLimits);
    QCOMPARE(run.camera.exposure.value, 250'000.0);
    QVERIFY2(run.camera.gain.value == 500.0, run.text.c_str());
    QVERIFY2(run.text.find("cannot reach") != std::string::npos, run.text.c_str());
    // Without a camera nothing moves.
    std::vector<TuneMeasurement> history{{30'000, 0, BrightnessSample{0.01, 0, 0, 1000}}};
    QCOMPARE(nextCameraStep(TuneWorkflow::Sky, TuneCamera{}, history).outcome, CameraStep::Outcome::OutOfReach);
}

void AutoTuneTest::temporalNoiseIsEachPixelsSpreadOverTime()
{
    // Frames with Gaussian noise of 2 ADU: the median spread is about 2 codes.
    std::mt19937 random(3);
    TemporalNoise noise;
    const TuneArea whole;
    QVERIFY(!noise.median());
    for (uint64_t i = 0; i < 40; ++i) noise.add(*frame(i, random), whole);
    const double measured = *noise.median() * 255;
    QVERIFY2(std::abs(measured - 2) < 0.2, qPrintable(QString::number(measured)));
    // Frames that never change are at the floor of half a code.
    TemporalNoise still;
    const auto same = flat([](int, int) { return 60.0; });
    for (int i = 0; i < 5; ++i) still.add(*same, whole);
    QCOMPARE(*still.median(), 0.5 / 255);
}

void AutoTuneTest::theRefinedGainHasTheFaintestThreshold()
{
    // Faint earthshine (about 20 electrons a pixel) on a camera whose read
    // noise drops from 6 to 1.2 electrons in its high-conversion-gain mode,
    // from gain 340, inside the aim: the threshold in photons is lower there.
    ModelCamera camera;
    camera.pedestal = 0.01;
    camera.perMillisecond = 0.00004;
    camera.gain.value = 0;
    camera.highConversionAt = 340;
    const TuneRun run = runTune(TuneWorkflow::MoonFlashes, camera);
    QCOMPARE(run.reached, CameraStep::Outcome::InAim);
    QCOMPARE(run.choice.action, GainRefinement::Action::Choose);
    QVERIFY(run.withinLimits);
    const TuneAim aim = tuneAim(TuneWorkflow::MoonFlashes);
    QVERIFY2(run.camera.level() >= aim.low && run.camera.level() <= aim.high, qPrintable(QString::number(run.camera.level())));
    QCOMPARE(run.camera.exposure.value, run.tunedExposure);
    QVERIFY2(run.camera.gain.value >= 340, qPrintable(QString("reached %1: %2").arg(run.reachedGain)
        .arg(QString::fromStdString(run.choice.text))));
    const double best = bestInAim(TuneWorkflow::MoonFlashes, run.camera);
    QVERIFY2(run.camera.signalToNoise() >= 0.9 * best, qPrintable(QString("%1 of %2: %3").arg(run.camera.signalToNoise())
        .arg(best).arg(QString::fromStdString(run.choice.text))));
    QVERIFY2(run.rounds <= 10, qPrintable(QString::number(run.rounds)));
    // The sky, the same way.
    ModelCamera sky;
    sky.perMillisecond = 0.0002;
    sky.exposure.value = 100'000;
    sky.gain.value = 0;
    const TuneRun skyRun = runTune(TuneWorkflow::Sky, sky);
    QCOMPARE(skyRun.choice.action, GainRefinement::Action::Choose);
    QVERIFY(skyRun.camera.signalToNoise() >= 0.9 * bestInAim(TuneWorkflow::Sky, skyRun.camera));
    // Transits keep the gain as low as the exposure allows.
    QVERIFY(!refinesGain(TuneWorkflow::MoonTransits));
}

void AutoTuneTest::aShotNoiseLimitedSceneKeepsItsHeadroom()
{
    // Many electrons per ADU: the background's own noise dominates, more
    // gain changes nothing, and the lower gain is kept.
    ModelCamera camera;
    camera.adcPerElectron = 0.01;
    camera.readNoiseLow = 2;
    camera.readNoiseHigh = 1;
    camera.perMillisecond = 0.0004;
    camera.gain.value = 0;
    const TuneRun run = runTune(TuneWorkflow::MoonFlashes, camera);
    QCOMPARE(run.choice.action, GainRefinement::Action::Choose);
    QVERIFY2(run.choice.candidates.size() >= 2, qPrintable(QString::fromStdString(run.choice.text)));
    QCOMPARE(run.camera.gain.value, run.reachedGain);
    QVERIFY2(run.choice.text.find("headroom") != std::string::npos, run.choice.text.c_str());
}

void AutoTuneTest::theDarkMeasurementGivesTheBlackLevel()
{
    ModelCamera camera;
    camera.pedestal = 0.03;
    camera.perMillisecond = 0.00004;
    camera.gain.value = 0;
    const TuneRun run = runTune(TuneWorkflow::MoonFlashes, camera);
    QVERIFY2(run.choice.action == GainRefinement::Action::Choose, qPrintable(QString("%1 rounds, reached %2 at %3: %4").arg(run.rounds)
        .arg(run.reachedGain).arg(run.tunedExposure).arg(QString::fromStdString(run.choice.text))));
    for (const GainCandidate& c : run.choice.candidates)
        QVERIFY2(std::abs(c.black - 0.03) < 0.0005, qPrintable(QString("gain %1: %2").arg(c.gain).arg(c.black)));
}

// The meaning of the number: a detector with K at the noise level triggers on
// noise about once a minute, and with the suggested K not at all.
void AutoTuneTest::theNoiseLevelIsPassedAboutOnceAMinute()
{
    DetectionSettings settings = quickSettings();
    settings.minPixels = 4;
    settings.maxPixels = 100;
    const double level = noiseReach(settings, 4);
    QVERIFY2(level > 2 && level < 5, qPrintable(QString::number(level)));

    Replay replay(settings);
    replay.run(90);
    FlashDetector atLevel = replay.live, above = replay.live;
    int noiseTriggers = 0, triggersAbove = 0;
    for (auto [detector, k] : {std::pair{&atLevel, level}, std::pair{&above, suggestSigma({{4, level}}, 4)->sigma}})
    {
        settings.sigma = k;
        detector->setSettings(settings);
        detector->rearm();
    }
    constexpr int kMinutes = 6;
    for (int i = 0; i < kMinutes * 60 * 30; ++i, ++replay.index)
    {
        const auto made = frame(replay.index, replay.random);
        for (auto [detector, count] : {std::pair{&atLevel, &noiseTriggers}, std::pair{&above, &triggersAbove}})
        {
            detector->analyze(*made);
            *count += static_cast<int>(detector->candidates().size());
            detector->updateReference(*made);
        }
    }
    const QByteArray found = QString("K %1: %2 triggers in %3 minutes, at the suggested K: %4").arg(level).arg(noiseTriggers)
        .arg(kMinutes).arg(triggersAbove).toUtf8();
    QVERIFY2(noiseTriggers >= 1 && noiseTriggers <= 4 * kMinutes, found);
    QVERIFY2(triggersAbove == 0, found);
}

void AutoTuneTest::flashesDoNotRaiseTheNoiseLevel()
{
    const DetectionSettings settings = quickSettings();
    // A bright flash in a new place on every sixth frame.
    const auto flashes = [](uint64_t index, int x, int y) {
        if (index % 6 != 0) return 0.0;
        const int cx = 10 + static_cast<int>(index * 7 % 108), cy = 10 + static_cast<int>(index * 11 % 76);
        return 120 * std::exp(-((x - cx) * (x - cx) + (y - cy) * (y - cy)) / 4.0);
    };
    for (const int pixels : {4, 6, 8})
    {
        const double quiet = noiseReach(settings, pixels), busy = noiseReach(settings, pixels, flashes);
        QVERIFY2(quiet > 1.5 && std::abs(busy - quiet) < 0.4, qPrintable(QString("%1 px: %2 and %3").arg(pixels).arg(quiet).arg(busy)));
    }
}

void AutoTuneTest::theNoiseLevelDoesNotDependOnTheKThatIsSet()
{
    DetectionSettings settings = quickSettings();
    settings.sigma = 3;
    const double low = noiseReach(settings, 4);
    settings.sigma = 20;
    const double high = noiseReach(settings, 4);
    QVERIFY2(low > 2 && std::abs(low - high) < 0.1, qPrintable(QString("%1 and %2").arg(low).arg(high)));

    // So K may move during a measurement, and no other setting may.
    Replay replay(settings);
    replay.run(90);
    replay.watch.start(noiseRequest(settings, 4));
    replay.run(30);
    replay.context.settings.sigma = 5;
    replay.run(120);
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Finished);
    QVERIFY(!replay.watch.status().noiseLevels.empty());
    replay.context.settings = settings;
    replay.watch.start(noiseRequest(settings, 4));
    replay.run(30);
    replay.context.settings.minNoiseAdu = 3;
    replay.run(1);
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Cancelled);
}

void AutoTuneTest::theSuggestedPatchSuitsTheFaintestFlash()
{
    // As measured on a real night: from 7 px on, K stops at its lowest value, and more pixels only cost.
    const std::vector<NoiseLevel> night{{4, 3.3}, {5, 2.9}, {6, 2.7}, {7, 2.3}, {8, 1.8}};
    const auto usual = suggestSigmaAndPatch(night, 0);
    QVERIFY(usual);
    QCOMPARE(*usual, (NoiseSuggestion{3.5, 7, 2.3}));
    // Noise that hardly falls with the size: the smallest patch, and for a wide point of light a larger one.
    const std::vector<NoiseLevel> shimmer{{4, 6.6}, {5, 6.3}, {6, 6.0}, {7, 5.8}, {8, 5.6}};
    QCOMPARE(suggestSigmaAndPatch(shimmer, 3.3)->minPixels, 4);
    QCOMPARE(suggestSigmaAndPatch(shimmer, 12)->minPixels, 8);
    // K alone, for the patch that is set, rounded up in the steps of the control.
    QCOMPARE(suggestSigma(shimmer, 8)->sigma, 6.6);
    QCOMPARE(suggestSigma({{20, 4.83}}, 20)->sigma, 5.9);
    QVERIFY(!suggestSigma(shimmer, 20));
    QVERIFY(!suggestSigmaAndPatch({}, 3));
}

void AutoTuneTest::noiseThatCannotBeMeasuredGivesNoLevel()
{
    DetectionSettings settings = quickSettings();
    Replay replay(settings);
    replay.run(90);
    // Three seconds hold 90 frames: the measurement goes on to 100.
    replay.watch.start(noiseRequest(settings, 3));
    replay.run(95);
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Measuring);
    replay.run(20);
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Finished);
    QCOMPARE(replay.watch.status().noiseLevels.size(), size_t{5}); // 4 to 8 px, with the 8 px that are set.

    // A recording that ends too early.
    replay.watch.start(noiseRequest(settings, 3));
    replay.run(40);
    replay.watch.sourceInterrupted("the recording ended");
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Finished);
    QVERIFY(replay.watch.status().noiseLevels.empty());
    QVERIFY2(replay.watch.status().note.find("at least 100 are needed") != std::string::npos, replay.watch.status().note.c_str());

    // No room, and nothing to test.
    replay.context.spareBytes = 1000;
    replay.watch.start(noiseRequest(settings, 3));
    replay.run(5);
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Cancelled);
    QVERIFY(replay.watch.status().note.find("RAM ceiling") != std::string::npos);
    settings.mask = DetectionMask::fromText("0,0 128,0 128,96 0,96");
    QVERIFY(!settings.mask.empty());
    Replay masked(settings);
    masked.run(90);
    masked.watch.start(noiseRequest(settings, 3));
    masked.run(5);
    QCOMPARE(masked.watch.status().state, TuneWatchStatus::State::Cancelled);
    QVERIFY2(masked.watch.status().note.find("nothing to measure") != std::string::npos, masked.watch.status().note.c_str());
}

void AutoTuneTest::cancellationBeforeAFrameAndRapidRestart()
{
    const auto settings = quickSettings();
    Replay replay(settings);
    auto& watch = replay.watch;
    const auto request = noiseRequest(settings, 1.0);
    const auto first = watch.start(request);
    watch.cancel("before first frame");
    QVERIFY(!watch.busy());
    QCOMPARE(watch.status().id, first);
    QCOMPARE(watch.status().state, TuneWatchStatus::State::Cancelled);

    watch.start(request);
    replay.run(1);
    watch.cancel("in progress");
    QVERIFY(watch.busy()); // The source still owns this request.
    const auto next = watch.start(request);
    watch.sourceInterrupted("old stream ended");
    QCOMPARE(watch.status().id, next);
    QCOMPARE(watch.status().state, TuneWatchStatus::State::Waiting);
    QVERIFY(watch.busy());
    replay.run(1);
    watch.cancel("last request");
    replay.run(1);
    QVERIFY(!watch.busy());
    QCOMPARE(watch.status().id, next);
    QCOMPARE(watch.status().note, std::string("last request"));
}

void AutoTuneTest::theWatchWaitsForTheDetectorAndStopsOnAChange()
{
    const DetectionSettings settings = quickSettings();
    Replay replay(settings);
    replay.watch.start(noiseRequest(settings, 1.0));
    replay.run(5);
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Waiting);
    replay.watch.takeChanged(steady_clock::now() + seconds{1});
    QVERIFY2(replay.watch.status().note.find("learn") != std::string::npos, replay.watch.status().note.c_str());
    // While the camera settles it waits too.
    replay.context.settling = true;
    replay.run(60);
    replay.watch.takeChanged(steady_clock::now() + seconds{2});
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Waiting);
    replay.context.settling = false;
    replay.run(10);
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Measuring);
    // A detection setting changed: the result would not match it.
    replay.context.settings.oneFrame = false;
    replay.run(1);
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Cancelled);
    QVERIFY(replay.watch.status().note.find("detection settings changed") != std::string::npos);
    // Monitoring starting cancels it too.
    replay.context.settings = settings;
    replay.watch.start(noiseRequest(settings, 1.0));
    replay.context.preview = false;
    replay.run(1);
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Cancelled);
    QVERIFY(replay.watch.status().note.find("Monitoring") != std::string::npos);
}

void AutoTuneTest::theNoiseUsesTheLiveShiftAndRejectsAnInterruptedWatch()
{
    DetectionSettings settings = quickSettings();
    settings.darkening = true;
    settings.stabilizeDetection = true;
    Replay replay(settings);
    auto scene = [](int offset) {
        return [offset](uint64_t, int x, int y) {
            return x >= 50 + offset && x < 55 + offset && y >= 35 && y < 40 ? 70.0 : 0.0;
        };
    };
    replay.context.detectorShift = {ShiftMode::Integer, 0, 0, StabilizationState::Locked, StabilizationMethod::FeatureLock};
    replay.run(90, scene(0));
    replay.watch.start(noiseRequest(settings, 4));
    replay.run(3, scene(0));
    // The ground moves and the measurement follows it: the bright square stays out of the noise.
    replay.context.detectorShift.dx = 4;
    replay.run(140, scene(4));
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Finished);
    const auto level = suggestSigma(replay.watch.status().noiseLevels, 8);
    QVERIFY(level);
    QVERIFY2(level->noiseSigma < 4, qPrintable(QString::number(level->noiseSigma)));

    replay.watch.start(noiseRequest(settings, 4));
    replay.run(30, scene(4));
    replay.context.detectorShift.referenceReset = true;
    replay.run(1, scene(4));
    QCOMPARE(replay.watch.status().state, TuneWatchStatus::State::Cancelled);
    QVERIFY(replay.watch.status().noiseLevels.empty());
}

void AutoTuneTest::aLoopEndsTheWatchWithItsCoverage()
{
    const DetectionSettings settings = quickSettings();
    Replay replay(settings);
    replay.run(90);
    replay.watch.start(noiseRequest(settings, 10.0));
    replay.run(130);
    // The recording starts again from its first frame.
    replay.index = 0;
    replay.run(1);
    const TuneWatchStatus status = replay.watch.status();
    QCOMPARE(status.state, TuneWatchStatus::State::Finished);
    QVERIFY(status.note.find("Ended early") != std::string::npos);
    QVERIFY(status.seconds < 5);
    QVERIFY(!status.noiseLevels.empty()); // What was measured counts.
}

void AutoTuneTest::aTestFlashIsCaughtOrMissed()
{
    for (const double amplitude : {60.0, 6.0})
    {
        const DetectionSettings settings = quickSettings();
        Replay replay(settings);
        replay.run(90);
        TuneWatchRequest request;
        request.kind = TuneWatchRequest::Kind::FlashCheck;
        request.settings = settings;
        request.flash = BlipSettings{64, 48, 3.0, amplitude, 2, BlipKind::BrightFlash};
        replay.watch.start(request);
        replay.run(20);
        const TuneWatchStatus status = replay.watch.status();
        QCOMPARE(status.state, TuneWatchStatus::State::Finished);
        QVERIFY(status.recovered);
        QCOMPARE(*status.recovered, amplitude > 30);
        QVERIFY(status.checkText.find(amplitude > 30 ? "Caught" : "Missed") == 0);
    }
}

QTEST_GUILESS_MAIN(AutoTuneTest)
#include "auto_tune_tests.moc"
