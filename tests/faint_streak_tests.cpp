#include "core/row_bands.h"
#include "detection/faint_streak_search.h"
#include "detection/flash_detector.h"
#include "detection/target_defaults.h"

#include <QtCore/QScopeGuard>
#include <QtTest/QtTest>

#include <cmath>
#include <functional>
#include <map>
#include <numbers>
#include <random>

// Feature-148: the search for faint meteors, on drawn pictures with camera-like noise.
class FaintStreakTests : public QObject
{
    Q_OBJECT

private slots:
    void aFaintMeteorIsOneFind();
    void theDetectorDoesNotSeeIt();
    void everyPixelFormatGivesTheSame_data();
    void everyPixelFormatGivesTheSame();
    void fastCamerasHaveTheirFramesAddedTogether();
    void aFastCameraFindsItToo_data();
    void aFastCameraFindsItToo();
    void severalCoresFindTheSame();
    void twoMeteorsBesideEachOtherAreTwoFinds();
    void aMeteorAtTheEdgeIsFound();
    void aMissingPictureDoesNotMakeASecondFind();
    void aLostFrameKeepsTheSky();
    void threeInARowDoNotReachOverAGap();
    void aLoopLearnsTheSkyAgain();
    void theTimeThatCountsIsTheOneInWhichAMeteorCouldBeFound();
    void nothingElseIsAMeteor_data();
    void nothingElseIsAMeteor();
    void lightUnderTheMaskIsLeftOut();
};

namespace {

constexpr int kWidth = 320, kHeight = 240;
constexpr double kNoise = 3, kLevel = 28;
using Light = std::function<double(int frame, int x, int y)>;

// How the samples of a picture are stored.
struct Layout
{
    PixelFormat format{PixelFormat::Mono8};
    int bits{8};
    BitAlignment alignment{BitAlignment::Low};
    BayerPattern bayer{BayerPattern::None};
};

// The light of a meteor that moves on by (vx, vy) during each exposure, as it falls on one pixel.
double streak(double x, double y, double fromX, double fromY, double vx, double vy, double light)
{
    constexpr double width = 0.9;
    const double length = std::hypot(vx, vy), ux = vx / length, uy = vy / length;
    const double along = (x - fromX) * ux + (y - fromY) * uy, beside = (x - fromX) * uy - (y - fromY) * ux;
    const double share = 0.5 * (std::erf((length - along) / (width * std::numbers::sqrt2)) - std::erf(-along / (width * std::numbers::sqrt2)));
    return light / length * share * std::exp(-beside * beside / (2 * width * width));
}

// A meteor on the frames from first on, so many of them. Its light is the height of its line times the length of it.
Light meteor(int first, int frames, double x, double y, double vx, double vy, double light)
{
    return [=](int frame, int px, int py) {
        const int i = frame - first;
        return i < 0 || i >= frames ? 0.0 : streak(px, py, x + i * vx, y + i * vy, vx, vy, light);
    };
}

Frame picture(int index, const Light& light, double fps = 30, const Layout& layout = {}, double noise = kNoise)
{
    Frame frame;
    frame.width = kWidth;
    frame.height = kHeight;
    frame.format = layout.format;
    frame.significantBits = layout.bits;
    frame.alignment = layout.alignment;
    frame.bayer = layout.bayer;
    frame.frameIndex = static_cast<uint64_t>(index) + 1000;
    frame.timestamp = std::chrono::sys_days(std::chrono::year(2027) / 1 / 2)
        + std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::duration<double>(index / fps));
    frame.data.resize(frameBytes(kWidth, kHeight, frame.format));
    std::mt19937 random(static_cast<unsigned>(index) * 7919U + 11U);
    std::normal_distribution<double> spread(0, noise);
    const int shift = layout.bits - 8;
    size_t i = 0;
    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x, ++i)
        {
            const double value = std::clamp(kLevel + spread(random) + (light ? light(index, x, y) : 0), 0.0, 255.0);
            if (layout.format == PixelFormat::Mono16)
            {
                const int code = static_cast<int>(std::lround(value * (1 << shift))) << (layout.alignment == BitAlignment::High ? 16 - layout.bits : 0);
                frame.data[2 * i] = static_cast<uint8_t>(code & 0xff);
                frame.data[2 * i + 1] = static_cast<uint8_t>(code >> 8);
            }
            else if (layout.format == PixelFormat::RGB888)
                std::fill_n(frame.data.begin() + static_cast<ptrdiff_t>(3 * i), 3, static_cast<uint8_t>(std::lround(value)));
            else frame.data[i] = static_cast<uint8_t>(std::lround(value));
        }
    return frame;
}

// The finds as they were when they ended, by their number.
using Finds = std::map<int, FaintStreak>;

Finds searched(FaintStreakSearch& search, int from, int to, const Light& light, double fps = 30, const Layout& layout = {})
{
    Finds finds;
    for (int i = from; i < to; ++i)
        for (const FaintStreak& find : search.add(picture(i, light, fps, layout))) finds[find.id] = find;
    return finds;
}

// A meteor that no single pixel shows well: 12 pixels a frame, and at most 9 above a noise of 3.
Light faintMeteor(int first = 60) { return meteor(first, 6, 80, 60, 10.4, 6, 110); }

} // namespace

void FaintStreakTests::aFaintMeteorIsOneFind()
{
    FaintStreakSearch search;
    const Finds finds = searched(search, 0, 80, faintMeteor());
    QCOMPARE(finds.size(), 1U);
    const FaintStreak& find = finds.begin()->second;
    QVERIFY2(find.places.size() >= 5 && find.places.size() <= 6, qPrintable(QString::number(find.places.size())));
    QVERIFY2(std::abs(find.pixelsPerSecond - 360) < 40, qPrintable(QString::number(find.pixelsPerSecond)));
    QVERIFY(find.sigma >= 12);
    for (const StreakPlace& place : find.places)
    {
        const int i = static_cast<int>(place.firstFrame) - 1060;
        QVERIFY(i >= 0 && i < 6);
        QCOMPARE(place.lastFrame, place.firstFrame);
        // The middle of the line it drew during the exposure.
        const double off = std::hypot(place.x - (80 + (i + 0.5) * 10.4), place.y - (60 + (i + 0.5) * 6));
        QVERIFY2(off < 5, qPrintable(QString::number(off)));
    }
}

// The reason for a second search, with the detector as sensitive as in a real night with a wide lens.
void FaintStreakTests::theDetectorDoesNotSeeIt()
{
    DetectionSettings settings = defaultDetectionSettings(Target::Sky);
    settings.sigma = 4.3;
    settings.minPixels = 4;
    FlashDetector detector(settings);
    const Light bright = meteor(140, 6, 80, 160, 10.4, 6, 440);
    const auto seen = [&](int from, int to, const Light& light) {
        int frames = 0;
        for (int i = from; i < to; ++i)
        {
            const Frame frame = picture(i, light);
            frames += detector.analyze(frame) ? 1 : 0;
            detector.updateReference(frame);
        }
        return frames;
    };
    QCOMPARE(seen(0, 140, faintMeteor(100)), 0);
    QVERIFY(seen(140, 150, bright) > 0); // Four times the light.
}

void FaintStreakTests::everyPixelFormatGivesTheSame_data()
{
    QTest::addColumn<int>("format");
    QTest::addColumn<int>("bits");
    QTest::addColumn<bool>("high");
    QTest::addColumn<bool>("bayer");
    QTest::newRow("raw colour") << static_cast<int>(PixelFormat::Mono8) << 8 << false << true;
    QTest::newRow("12 bits low") << static_cast<int>(PixelFormat::Mono16) << 12 << false << false;
    QTest::newRow("12 bits high") << static_cast<int>(PixelFormat::Mono16) << 12 << true << false;
    QTest::newRow("16 bits") << static_cast<int>(PixelFormat::Mono16) << 16 << false << false;
    QTest::newRow("rgb") << static_cast<int>(PixelFormat::RGB888) << 8 << false << false;
}

void FaintStreakTests::everyPixelFormatGivesTheSame()
{
    QFETCH(int, format);
    QFETCH(int, bits);
    QFETCH(bool, high);
    QFETCH(bool, bayer);
    const Layout layout{static_cast<PixelFormat>(format), bits, high ? BitAlignment::High : BitAlignment::Low, bayer ? BayerPattern::RGGB : BayerPattern::None};
    FaintStreakSearch search;
    const Finds finds = searched(search, 0, 80, faintMeteor(), 30, layout);
    QCOMPARE(finds.size(), 1U);
    QVERIFY(finds.begin()->second.places.size() >= 5);
}

void FaintStreakTests::fastCamerasHaveTheirFramesAddedTogether()
{
    QCOMPARE(FaintStreakSearch::framesTogether(20), 1);
    QCOMPARE(FaintStreakSearch::framesTogether(30), 1);
    QCOMPARE(FaintStreakSearch::framesTogether(47), 1);
    QCOMPARE(FaintStreakSearch::framesTogether(60), 2);
    QCOMPARE(FaintStreakSearch::framesTogether(128), 5);
}

void FaintStreakTests::aFastCameraFindsItToo_data()
{
    QTest::addColumn<int>("fps");
    QTest::newRow("60") << 60;
    QTest::newRow("120") << 120;
}

// As far above the noise as the meteor at 30 frames a second, after its frames are added together.
void FaintStreakTests::aFastCameraFindsItToo()
{
    QFETCH(int, fps);
    const int times = fps / 30;
    StreakSearchSettings settings;
    settings.framesTogether = FaintStreakSearch::framesTogether(fps);
    QCOMPARE(settings.framesTogether, times);
    FaintStreakSearch search(settings);
    const Finds finds = searched(search, 0, 80 * times, meteor(60 * times, 6 * times, 80, 60, 10.4 / times, 6.0 / times, 110.0 / std::sqrt(times)), fps);
    QCOMPARE(finds.size(), 1U);
    const FaintStreak& find = finds.begin()->second;
    QVERIFY(std::abs(find.pixelsPerSecond - 360) < 40);
    for (const StreakPlace& place : find.places)
    {
        QCOMPARE(place.lastFrame - place.firstFrame, static_cast<uint64_t>(times - 1));
        QVERIFY(place.lastTime > place.firstTime);
    }
}

void FaintStreakTests::severalCoresFindTheSame()
{
    const auto reset = qScopeGuard([] { rowBandsForTests = 0; });
    // The second one crosses the middle, where two bands meet.
    const Light first = faintMeteor(), second = meteor(70, 6, 200, 95, 3, 9, 110), third = meteor(80, 6, 250, 200, -11, 1, 110);
    std::vector<Frame> frames;
    for (int i = 0; i < 100; ++i) frames.push_back(picture(i, [&](int f, int x, int y) { return first(f, x, y) + second(f, x, y) + third(f, x, y); }));
    const auto run = [&](int bands) {
        rowBandsForTests = bands;
        StreakSearchSettings settings;
        settings.minSigma = 6.9; // So that noise is found too.
        FaintStreakSearch search(settings);
        std::vector<FaintStreak> all;
        for (const Frame& frame : frames)
            for (FaintStreak& find : search.add(frame)) all.push_back(std::move(find));
        return all;
    };
    const auto one = run(1);
    QVERIFY2(one.size() >= 10, qPrintable(QString::number(one.size())));
    for (const int bands : {2, 8})
    {
        const auto several = run(bands);
        QCOMPARE(several.size(), one.size());
        for (size_t i = 0; i < one.size(); ++i)
        {
            QCOMPARE(several[i].id, one[i].id);
            QCOMPARE(several[i].sigma, one[i].sigma);
            QCOMPARE(several[i].places.size(), one[i].places.size());
            QCOMPARE(several[i].places.back().x, one[i].places.back().x);
            QCOMPARE(several[i].places.back().y, one[i].places.back().y);
        }
    }
}

void FaintStreakTests::twoMeteorsBesideEachOtherAreTwoFinds()
{
    const Light first = faintMeteor(), second = meteor(60, 6, 80, 100, 10.4, 6, 110);
    FaintStreakSearch search;
    const Finds finds = searched(search, 0, 80, [&](int i, int x, int y) { return first(i, x, y) + second(i, x, y); });
    QCOMPARE(finds.size(), 2U);
    for (const auto& [id, find] : finds) QVERIFY(find.places.size() >= 5);
}

// Its way runs along the lowest rows, where half of its light is outside the picture.
void FaintStreakTests::aMeteorAtTheEdgeIsFound()
{
    FaintStreakSearch search;
    const Finds finds = searched(search, 0, 80, meteor(60, 6, 40, kHeight - 2, 12, 0, 160));
    QCOMPARE(finds.size(), 1U);
}

// A meteor that nearly goes out on one picture, as some do.
void FaintStreakTests::aMissingPictureDoesNotMakeASecondFind()
{
    const Light whole = meteor(60, 9, 60, 50, 10.4, 6, 110);
    FaintStreakSearch search;
    const Finds finds = searched(search, 0, 80, [&](int i, int x, int y) { return i == 64 ? 0 : whole(i, x, y); });
    QCOMPARE(finds.size(), 1U);
    QVERIFY(finds.begin()->second.places.back().firstFrame >= 1067);
}

void FaintStreakTests::aLostFrameKeepsTheSky()
{
    FaintStreakSearch search;
    Finds finds;
    const Light light = faintMeteor(100);
    for (int i = 0; i < 120; ++i)
    {
        if (i == 99) continue; // Just before the meteor.
        for (const FaintStreak& find : search.add(picture(i, light))) finds[find.id] = find;
    }
    QCOMPARE(finds.size(), 1U);
    QVERIFY(finds.begin()->second.places.size() >= 5);
}

void FaintStreakTests::threeInARowDoNotReachOverAGap()
{
    // Four pictures of a meteor, with a frame lost in the middle: no three in a row are left.
    const Light light = meteor(60, 5, 80, 60, 10.4, 6, 200);
    FaintStreakSearch whole, cut;
    size_t wholeFinds = 0, cutFinds = 0;
    for (int i = 0; i < 80; ++i)
    {
        wholeFinds += whole.add(picture(i, light)).size();
        if (i != 62) cutFinds += cut.add(picture(i, light)).size();
    }
    QVERIFY(wholeFinds > 0);
    QCOMPARE(cutFinds, 0U);
}

void FaintStreakTests::aLoopLearnsTheSkyAgain()
{
    // The second time, the meteor comes before the sky is learned.
    FaintStreakSearch search;
    QCOMPARE(searched(search, 0, 80, faintMeteor()).size(), 1U);
    QCOMPARE(searched(search, 0, 40, meteor(20, 6, 80, 160, 10.4, -6, 110)).size(), 0U);
    QCOMPARE(searched(search, 40, 80, faintMeteor()).size(), 1U);
}

void FaintStreakTests::theTimeThatCountsIsTheOneInWhichAMeteorCouldBeFound()
{
    FaintStreakSearch search;
    for (int i = 0; i < 300; ++i)
        if (i != 200) (void)search.add(picture(i, {}));
    const double ready = std::chrono::duration<double>(search.counts().ready).count();
    // Ten seconds less the 1.3 of learning and a little for the gap.
    QVERIFY2(ready > 8.3 && ready < 8.7, qPrintable(QString::number(ready)));
}

void FaintStreakTests::nothingElseIsAMeteor_data()
{
    QTest::addColumn<Light>("light");
    QTest::newRow("noise") << Light{};
    QTest::newRow("a particle hit") << Light([](int i, int x, int y) {
        return i % 20 == 10 && std::abs(x - 100 - i) <= 1 && std::abs(y - 120) <= 1 ? 200.0 : 0.0;
    });
    QTest::newRow("a track on one frame") << Light([](int i, int x, int y) {
        return i % 20 == 10 && std::abs(y - 60 - i / 4) <= 1 && x > 50 && x < 90 ? 60.0 : 0.0;
    });
    QTest::newRow("a twinkling star") << Light([](int i, int x, int y) {
        return (60 + 50 * std::sin(i * 2.1) * std::sin(i * 0.7)) * std::exp(-((x - 150) * (x - 150) + (y - 100) * (y - 100)) / 2.0);
    });
    QTest::newRow("a lamp that is switched on") << Light([](int i, int x, int y) {
        return i < 100 ? 0.0 : 150 * std::exp(-((x - 200) * (x - 200) + (y - 100) * (y - 100)) / 8.0);
    });
    QTest::newRow("a slow satellite") << Light([](int i, int x, int y) {
        const double cx = 40 + 0.5 * i;
        return 40 * std::exp(-((x - cx) * (x - cx) + (y - 130) * (y - 130)) / 3.0);
    });
    QTest::newRow("a drifting cloud") << Light([](int i, int x, int y) {
        return 30 / (1 + std::exp((x + 0.4 * y - 0.8 * i) / 12.0));
    });
    QTest::newRow("a steady picture") << Light([](int, int x, int y) { return (x / 20 + y / 20) % 2 ? 80.0 : 0.0; });
}

void FaintStreakTests::nothingElseIsAMeteor()
{
    QFETCH(Light, light);
    FaintStreakSearch search;
    const Finds finds = searched(search, 0, 240, light);
    for (const auto& [id, find] : finds)
        qInfo("frame %d at %.0f,%.0f sigma %.1f", static_cast<int>(find.places.front().firstFrame) - 1000, find.places.front().x, find.places.front().y, find.sigma);
    QCOMPARE(finds.size(), 0U);
}

void FaintStreakTests::lightUnderTheMaskIsLeftOut()
{
    StreakSearchSettings settings;
    settings.mask = DetectionMask{}.with(DetectionMask::rectangle(60, 40, 120, 80));
    FaintStreakSearch search(settings);
    QCOMPARE(searched(search, 0, 80, faintMeteor()).size(), 0U);
}

QTEST_GUILESS_MAIN(FaintStreakTests)
#include "faint_streak_tests.moc"
