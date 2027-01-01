#include "core/row_bands.h"
#include "detection/faint_flash_search.h"
#include "detection/target_defaults.h"
#include "recording/nightly_report.h"
#include "recording/recording_reader.h"
#include "recording/event_writer.h"
#include "recording/output_paths.h"
#include "session/faint_flash_watch.h"
#include "session/session.h"
#include "watch_folders.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QScopeGuard>
#include <QtCore/QTemporaryDir>
#include <QtTest/QtTest>

#include <atomic>
#include <cmath>
#include <functional>
#include <random>

// Feature-100: the search for faint flashes, the worker beside the watch and
// its part of the nightly report, on drawn pictures with camera-like noise.
class FaintFlashTests : public QObject
{
    Q_OBJECT

private slots:
    void aFaintWideSpotIsFoundWhereItIs();
    void severalCoresFindTheSame();
    void aMaskedSpotIsLeftOut();
    void aFadingFlashIsOneFind();
    void theFirstLitFrameIsKnown();
    void theReadingsNameTheirFrames();
    void aFindAtTheVeryEndSaysSo();
    void aFlashThatBeginsTooSharpStillHasItsFrames();
    void aSharpHitIsNotAFlash();
    void aTrackIsNotAFlash();
    void aSatelliteIsOneRow();
    void aSatelliteThatIsMostlyTooFaintStillMoves();
    void aBrightAndLongFlashIsFound();
    void aLongFlashInMovingAirIsFound();
    void weakSpotsOnALineTakeNoFlashAway();
    void publicRecordingsOfFlashesAreListed();
    void aFlickeringEdgeStaysQuiet();
    void aSteadySlopeHidesNoFlash();
    void aSpotOnFlickeringGroundScoresLower();
    void steepGroundNeedsAHigherScore();
    void theSearchFollowsADriftingMoon();
    void theMaskStaysWithTheCamera();
    void groundBesideAMaskedObstacleIsWatched();
    void aMaskDrawnDuringTheWatchCounts();
    void theWatchTellsTheSearchWhereTheMoonIs();
    void aWidthThatIsTooLargeIsNoticed();
    void aNewStarIsNotAFlash();
    void aTwinklingStarIsNotAFlash();
    void aStreakAcrossACornerIsNotAFlash();
    void aChangedPictureIsLearnedAgain();
    void theSamePlaceIsCounted();
    void theSamePlaceIsOneOnTheMoon();
    void sixteenBitSamplesGiveTheSame();
    void hotPixelsUnderDriftGiveNoFalseFinds();
    void hotPixelsWithShakeOnlyGiveNoFalseFinds();
    void hotPixelsThatAppearLaterAreLeftOutToo();
    void hotPixelsAndBrightCratersAndIgnoreAbove();
    void restartClearsHotPixelList();
    void theWatchWritesWhatItFindsAndTheReportShowsIt();
    void theReportNamesTheWeakerFindsToo();
    void eachFindAsksForAClipOnceAndTheListSaysWhatBecameOfIt();
    void aFindAsksForItsClipBeforeItIsWritten();
    void everyFindAsksForAClipHoweverManyThereAre();
    void aWatchSavesAClipOfTheWholePictureForEachFind();
    void aFlashJustBeforeTheEndHasItsClip_data();
    void aFlashJustBeforeTheEndHasItsClip();
    void aSmallRamCeilingIsSaidWhenTheWatchStarts();
    void aClipThatIsNotSavedIsNoLostTrigger();
    void theClipOfTheSearchServesTheGroupAsWell();
    void aBusyComputerSkipsFramesAndCountsThem();
    void aColourCameraIsRefusedInWords();
};

namespace {

constexpr int kWidth = 480, kHeight = 360;
constexpr double kNoise = 3.0, kLevel = 28.0;
using Light = std::function<double(int frame, int x, int y)>;

double spot(double x, double y, double cx, double cy, double height, double width)
{
    return height * std::exp(-2.7726 * ((x - cx) * (x - cx) + (y - cy) * (y - cy)) / (width * width));
}

FramePtr picture(int index, const Light& light, int bits = 8)
{
    auto frame = std::make_shared<Frame>();
    frame->width = kWidth;
    frame->height = kHeight;
    frame->format = bits > 8 ? PixelFormat::Mono16 : PixelFormat::Mono8;
    frame->significantBits = bits;
    frame->frameIndex = static_cast<uint64_t>(index) + 1000;
    frame->timestamp = std::chrono::sys_days(std::chrono::year(2026) / 12 / 13) + std::chrono::hours(17) + std::chrono::milliseconds(index * 33);
    frame->data.resize(frameBytes(kWidth, kHeight, frame->format));
    std::mt19937 random(static_cast<unsigned>(index) * 7919U + 11U);
    std::normal_distribution<double> noise(0, kNoise);
    const double scale = bits > 8 ? 16 : 1;
    size_t i = 0;
    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x, ++i)
        {
            const double value = std::clamp(std::round(scale * (kLevel + noise(random) + (light ? light(index, x, y) : 0))), 0.0, scale * 255);
            if (bits > 8)
            {
                const auto word = static_cast<uint16_t>(value);
                frame->data[2 * i] = static_cast<uint8_t>(word & 0xff);
                frame->data[2 * i + 1] = static_cast<uint8_t>(word >> 8);
            }
            else frame->data[i] = static_cast<uint8_t>(value);
        }
    return frame;
}

std::vector<FaintFlash> run(FaintFlashSearch& search, int frames, const Light& light, int bits = 8)
{
    std::vector<FaintFlash> all;
    for (int i = 0; i < frames; ++i)
        for (FaintFlash& flash : search.add(picture(i, light, bits))) all.push_back(std::move(flash));
    for (FaintFlash& flash : search.finish()) all.push_back(std::move(flash));
    return all;
}

// The finds in words, for a failed check.
QString listed(const std::vector<FaintFlash>& all)
{
    QStringList lines;
    for (const FaintFlash& f : all)
        lines << QString("%1 frame %2 (%3,%4) score %5 sum %6").arg(faintVerdictName(f.verdict)).arg(f.frameIndex).arg(f.x).arg(f.y)
            .arg(f.score, 0, 'f', 1).arg(f.framesSummed);
    return lines.join("; ");
}

std::vector<FaintFlash> possible(std::vector<FaintFlash> all)
{
    std::erase_if(all, [](const FaintFlash& f) { return f.verdict != FaintVerdict::Possible; });
    return all;
}

QString text(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).replace("\r\n", "\n") : QString();
}

// The drawn pictures as a recording: each one waits for the faint search.
class DrawnRecording : public FrameSource
{
public:
    DrawnRecording(int frames, Light light) : frames_(frames), light_(std::move(light)) {}
    ~DrawnRecording() override { stop(); }
    bool open(std::string&) override { return true; }
    StreamInfo streamInfo() const override
    {
        StreamInfo info;
        info.source = "TEST: drawn pictures";
        return info;
    }
    void start(FrameSourceListener& listener) override
    {
        worker_ = std::jthread([this, &listener](std::stop_token stop) {
            for (int i = 0; i < frames_ && !stop.stop_requested(); ++i)
            {
                auto frame = std::make_shared<Frame>(*picture(i, light_));
                frame->replayed = true;
                listener.onFrame(std::move(frame));
            }
            listener.onEnded();
        });
    }
    void stop() override
    {
        worker_.request_stop();
        if (worker_.joinable()) worker_.join();
    }

private:
    int frames_;
    Light light_;
    std::jthread worker_;
};

// What a whole watch on the drawn pictures left behind.
struct WatchedRecording
{
    QString folder, list, candidates, report, warning;
    std::vector<ClipWriteResult> clips;
    int candidatesSeen{0};
};

WatchedRecording watchRecording(const QString& output, bool faintSearch, int frames, const Light& light, const CaptureSettings& settings)
{
    WatchedRecording result;
    QObject context;
    bool ended = false, reported = false;
    {
        Session::Notifications notices;
        notices.candidateStarted = [&] { ++result.candidatesSeen; };
        notices.clipWritten = [&](const ClipWriteResult& clip) { result.clips.push_back(clip); };
        notices.watchWarning = [&](const QString& text) { result.warning = text; };
        notices.ended = [&] { ended = true; };
        notices.reportReady = [&](const QString&, const QString&) { reported = true; };
        Session session(&context, output, std::move(notices));
        session.setSource(std::make_unique<DrawnRecording>(frames, light));
        session.setCaptureSettings(settings);
        session.setFaintSearch(faintSearch);
        QString error;
        if (!session.start(error, Session::Mode::Monitoring)) { qWarning() << error; return result; }
        (void)QTest::qWaitFor([&] { return ended; }, 60000);
        session.stop();
        (void)QTest::qWaitFor([&] { return reported; }, 30000);
    }
    QCoreApplication::processEvents();
    result.folder = latestWatch(eventsFolder(output, Target::Moon));
    result.list = text(result.folder + "/faint/faint.txt");
    result.candidates = text(result.folder + "/candidates.txt");
    result.report = text(result.folder + "/report.html");
    return result;
}

} // namespace

// Five times the noise of a pixel: the live detection at K 6 has no pixel to start from.
void FaintFlashTests::aFaintWideSpotIsFoundWhereItIs()
{
    FaintFlashSearch search;
    const auto found = run(search, 160, [](int i, int x, int y) { return i == 80 ? spot(x, y, 201, 143, 15, 5.5) : 0.0; });
    QCOMPARE(found.size(), size_t{1});
    const FaintFlash& flash = found.front();
    QCOMPARE(flash.verdict, FaintVerdict::Possible);
    QCOMPARE(flash.frameIndex, uint64_t{1080});
    QVERIFY(std::abs(flash.x - 201) <= 3 && std::abs(flash.y - 143) <= 3);
    QVERIFY2(flash.heightAdu > 9 && flash.heightAdu < 21, qPrintable(QString::number(flash.heightAdu)));
    QVERIFY2(std::abs(flash.backgroundAdu - kLevel) < 1.5, qPrintable(QString::number(flash.backgroundAdu)));
    // The raw square holds the flash, with frames before and after it.
    QVERIFY(flash.peakCrop >= 10 && flash.crops.size() >= flash.peakCrop + 35);
    QCOMPARE(flash.crops[flash.peakCrop].frameIndex, uint64_t{1080});
    const auto whole = picture(80, [](int i, int x, int y) { return i == 80 ? spot(x, y, 201, 143, 15, 5.5) : 0.0; });
    for (int y = 0; y < FaintFlashSearch::kCropSide; y += 5)
        for (int x = 0; x < FaintFlashSearch::kCropSide; x += 5)
            QCOMPARE(flash.crops[flash.peakCrop].data[static_cast<size_t>(y * FaintFlashSearch::kCropSide + x)],
                whole->data[static_cast<size_t>((flash.cropY + y) * kWidth + flash.cropX + x)]);
}

// Feature-105: as in the live detection, nothing under the mask is tested.
void FaintFlashTests::aMaskedSpotIsLeftOut()
{
    const auto two = [](int i, int x, int y) {
        return i == 80 ? spot(x, y, 201, 143, 15, 5.5) + spot(x, y, 350, 250, 15, 5.5) : 0.0;
    };
    FaintFlashSearch all;
    QCOMPARE(possible(run(all, 140, two)).size(), size_t{2});
    FaintSearchSettings settings;
    settings.mask = DetectionMask({DetectionMask::rectangle(180, 125, 41, 41)});
    FaintFlashSearch masked(settings);
    const auto found = possible(run(masked, 140, two));
    QVERIFY2(found.size() == 1 && std::abs(found.front().x - 350) <= 3 && std::abs(found.front().y - 250) <= 3, qPrintable(listed(found)));
}

void FaintFlashTests::aFadingFlashIsOneFind()
{
    FaintFlashSearch search;
    const auto found = run(search, 160, [](int i, int x, int y) {
        return i >= 80 && i < 86 ? spot(x, y, 300, 100, 24 * std::pow(0.6, i - 80), 5) : 0.0;
    });
    QCOMPARE(found.size(), size_t{1});
    QCOMPARE(found.front().verdict, FaintVerdict::Possible);
    QCOMPARE(found.front().frameIndex, uint64_t{1080});
}

// Feature-126: a group is told when a flash began. Its brightest frame, which
// the find is on, can be a later one.
void FaintFlashTests::theFirstLitFrameIsKnown()
{
    const double rising[] = {24, 26, 40, 24};
    FaintFlashSearch search;
    const auto found = run(search, 160, [&](int i, int x, int y) {
        return i >= 80 && i < 84 ? spot(x, y, 300, 100, rising[i - 80], 5.5) : 0.0;
    });
    QCOMPARE(found.size(), size_t{1});
    QCOMPARE(found.front().frameIndex, uint64_t{1082});
    QCOMPARE(found.front().framesLit, 4);
    QCOMPARE(found.front().litBefore, std::chrono::nanoseconds(std::chrono::milliseconds(66)));

    // One frame alone began with itself.
    FaintFlashSearch other;
    const auto single = run(other, 160, [](int i, int x, int y) { return i == 80 ? spot(x, y, 300, 100, 24, 5.5) : 0.0; });
    QCOMPARE(single.size(), size_t{1});
    QCOMPARE(single.front().framesLit, 1);
    QCOMPARE(single.front().litBefore, std::chrono::nanoseconds{0});
    QVERIFY(found.front().firstLitFrame == 1080 && found.front().lastLitFrame == 1083);
    QVERIFY(single.front().firstLitFrame == 1080 && single.front().lastLitFrame == 1080);
}

// Feature-135: a live watch can skip frames, so counting back from the trigger would name wrong ones.
void FaintFlashTests::theReadingsNameTheirFrames()
{
    for (const int bits : {8, 16})
    {
        FaintFlashSearch search;
        std::vector<FaintFlash> found;
        for (int i = 0; i < 160; ++i)
            if (i != 81 && i != 85) // Two frames of the source that the search never saw.
                for (FaintFlash& flash : search.add(picture(i, [](int at, int x, int y) {
                         return at >= 80 && at <= 83 ? spot(x, y, 300, 100, 5.5, 5.5) : 0.0;
                     }, bits))) found.push_back(std::move(flash));
        found = possible(std::move(found));
        QVERIFY2(found.size() == 1 && found.front().framesSummed == 3 && found.front().frameIndex == 1083, qPrintable(listed(found)));
        const FaintFlash& flash = found.front();
        QCOMPARE(flash.lightFrames.size(), flash.light.size());
        QCOMPARE((std::vector<uint64_t>{flash.lightFrames.begin(), flash.lightFrames.begin() + 6}),
            (std::vector<uint64_t>{1080, 1082, 1083, 1084, 1086, 1087}));
        QCOMPARE(flash.searchWidthPixels, FaintSearchSettings{}.pointWidthPixels);
        QVERIFY(flash.firstLitFrame == 1080 && flash.lastLitFrame == 1083);
    }

    // The frames of the score are named, or none of them.
    FaintFind find{.id = 1, .frameIndex = 1083, .framesSummed = 3};
    find.readings = {{1080, 4.0F}, {1082, 4.5F}, {1083, 5.0F}, {1084, 0.1F}};
    QCOMPARE(framesOfScore(find), (std::vector<uint64_t>{1080, 1082, 1083}));
    find.framesSummed = 1;
    QCOMPARE(framesOfScore(find), std::vector<uint64_t>{1083});
    find.framesSummed = 3;
    find.readings.erase(find.readings.begin());
    QVERIFY(framesOfScore(find).empty());
}

// Whether light stays or flickers shows only in the frames after it.
void FaintFlashTests::aFindAtTheVeryEndSaysSo()
{
    constexpr int least = FaintFlashSearch::kLeastAfter;
    for (const int after : {8, least - 1, least, FaintFlashSearch::kDecisionFrames + 20})
    {
        FaintFlashSearch search;
        const auto found = run(search, 81 + after, [](int i, int x, int y) { return i == 80 ? spot(x, y, 300, 100, 24, 5.5) : 0.0; });
        QCOMPARE(found.size(), size_t{1});
        QCOMPARE(found.front().verdict, FaintVerdict::Possible);
        QCOMPARE(found.front().endedAfter, after < least ? std::optional(after) : std::nullopt);
    }
}

// The weak first frame of a narrow flash can look too sharp. The next one shows
// what it is, and then the frames from before it are still there.
void FaintFlashTests::aFlashThatBeginsTooSharpStillHasItsFrames()
{
    FaintFlashSearch search;
    const auto found = run(search, 160, [](int i, int x, int y) {
        return i == 80 ? spot(x, y, 201, 143, 60, 1.4) : i == 81 ? spot(x, y, 201, 143, 40, 5.5) : 0.0;
    });
    QVERIFY2(found.size() == 1 && found.front().verdict == FaintVerdict::Possible, qPrintable(listed(found)));
    const FaintFlash& flash = found.front();
    QCOMPARE(flash.frameIndex, uint64_t{1081});
    QVERIFY(flash.peakCrop >= 10 && flash.crops.size() >= flash.peakCrop + 35);
    QCOMPARE(flash.crops[flash.peakCrop].frameIndex, uint64_t{1081});
}

void FaintFlashTests::aSharpHitIsNotAFlash()
{
    for (const double height : {60.0, 120.0, 220.0})
    {
        FaintFlashSearch search;
        const auto found = run(search, 140, [height](int i, int x, int y) { return i == 80 ? spot(x, y, 200.3, 140.4, height, 1.5) : 0.0; });
        QVERIFY(possible(found).empty());
        QCOMPARE(search.counts().sharp, uint64_t{1});
    }
}

void FaintFlashTests::aTrackIsNotAFlash()
{
    FaintFlashSearch search;
    const auto found = run(search, 140, [](int i, int x, int y) {
        return i == 80 && std::abs(x - y - 60) <= 1 && x > 195 && x < 215 ? 150.0 : 0.0;
    });
    QVERIFY(possible(found).empty());
    QVERIFY(search.counts().sharp + search.counts().irregular >= 1);
}

void FaintFlashTests::aSatelliteIsOneRow()
{
    for (const double height : {20.0, 120.0, 400.0})
    {
        FaintFlashSearch search;
        const auto found = run(search, 200, [height](int i, int x, int y) {
            return i >= 80 && i < 110 ? spot(x, y, 60 + 11.0 * (i - 80), 300 - 7.0 * (i - 80), height, 5.5) : 0.0;
        });
        QVERIFY2(possible(found).empty(), qPrintable(QString("height %1: ").arg(height) + listed(found)));
        QCOMPARE(search.counts().satellites, uint64_t{1});
    }
}

// Feature-114: only one of its spots is strong enough to be listed. The weaker ones still show the motion.
void FaintFlashTests::aSatelliteThatIsMostlyTooFaintStillMoves()
{
    const auto counts = [](double strong, double weak) {
        FaintSearchSettings settings;
        settings.minScore = 12;
        FaintFlashSearch search(settings);
        run(search, 200, [=](int i, int x, int y) {
            const double height = i == 90 ? strong : i >= 80 && i <= 100 && i % 5 == 0 ? weak : 0;
            return height > 0 ? spot(x, y, 60 + 11.0 * (i - 80), 300 - 7.0 * (i - 80), height, 5.5) : 0.0;
        });
        return search.counts();
    };
    const auto alone = counts(15, 0), weak = counts(0, 9.5), both = counts(15, 9.5);
    QVERIFY2(alone.possible == 1 && alone.satellites == 0, qPrintable(QString("alone %1, %2").arg(alone.possible).arg(alone.satellites)));
    QVERIFY2(weak.possible == 0 && weak.satellites == 0, qPrintable(QString("weak %1, %2").arg(weak.possible).arg(weak.satellites)));
    QVERIFY2(both.possible == 0 && both.satellites == 1, qPrintable(QString("both %1, %2").arg(both.possible).arg(both.satellites)));
}

// Feature-112: a flash that fades for a second or more, also one that is overexposed at first.
void FaintFlashTests::aBrightAndLongFlashIsFound()
{
    for (const double height : {16.0, 120.0, 400.0})
        for (const int length : {8, 45})
        {
            FaintFlashSearch search;
            const auto found = possible(run(search, 150, [&](int i, int x, int y) {
                return i >= 80 && i < 80 + length ? spot(x, y, 201, 143, height * (1 - (i - 80.0) / length), 5.5) : 0.0;
            }));
            QVERIFY2(found.size() == 1 && found.front().frameIndex >= 1080 && found.front().frameIndex <= 1082
                    && std::abs(found.front().x - 201) <= 3 && std::abs(found.front().y - 143) <= 3,
                qPrintable(QString("height %1, %2 frames: ").arg(height).arg(length) + listed(found)));
        }
}

void FaintFlashTests::aLongFlashInMovingAirIsFound()
{
    FaintFlashSearch search;
    const auto found = possible(run(search, 180, [](int i, int x, int y) {
        return i >= 80 && i < 105 ? spot(x, y, 201 + 1.5 * std::sin(i * 1.7), 143 + 1.5 * std::cos(i * 2.3), 150 * std::pow(0.9, i - 80), 5.5) : 0.0;
    }));
    QVERIFY2(found.size() == 1 && std::abs(found.front().x - 201) <= 4, qPrintable(listed(found)));
}

// A satellite carries its light along. Weaker spots that lie on a line with a flash do not.
void FaintFlashTests::weakSpotsOnALineTakeNoFlashAway()
{
    FaintFlashSearch search;
    const auto found = possible(run(search, 180, [](int i, int x, int y) {
        return (i == 74 ? spot(x, y, 153, 143, 16, 5.5) : 0.0) + (i == 86 ? spot(x, y, 249, 143, 16, 5.5) : 0.0)
            + (i >= 80 && i < 92 ? spot(x, y, 201, 143, 100 * std::pow(0.8, i - 80), 5.5) : 0.0);
    }));
    QVERIFY2(std::any_of(found.begin(), found.end(), [](const FaintFlash& f) { return f.frameIndex == 1080 && std::abs(f.x - 201) <= 3; }),
        qPrintable(listed(found)));
}

// Flashes that others recorded and published. Only the frames around each are read.
void FaintFlashTests::publicRecordingsOfFlashesAreListed()
{
    struct Recording { const char* file; int first, last, flash, x, y; };
    int read = 0;
    for (const Recording& r : {Recording{"neliota/FDS_moon_1.avi", 1440, 1560, 1507, 923, 275},
             Recording{"neliota/FDS_moon_2.avi", 0, 1000, 81, 163, 947},
             Recording{"nasa/nasa_msfc_lunar_impact_20130317.ser", 0, 200, 128, 749, 417},
             Recording{"Flash170201_replay_20s.ser", 940, 1060, 1011, 91, 139}})
    {
        const QString path = QFINDTESTDATA(QString("../test_data/%1").arg(r.file));
        if (path.isEmpty()) continue;
        ++read;
        std::string error;
        auto reader = openRecordingReader(std::filesystem::path(path.toStdWString()), 30, error);
        QVERIFY2(reader, error.c_str());
        FaintFlashSearch search;
        std::vector<FaintFlash> found;
        const auto keep = [&](std::vector<FaintFlash> more) { for (FaintFlash& f : more) found.push_back(std::move(f)); };
        for (int i = r.first; i < std::min(r.last, reader->frameCount()); ++i)
        {
            auto frame = std::make_shared<Frame>();
            frame->data.resize(reader->frameBytes());
            QVERIFY2(reader->readFrame(i, *frame, error), error.c_str());
            frame->frameIndex = static_cast<uint64_t>(i);
            frame->timestamp = reader->frameTime(i);
            keep(search.add(frame));
        }
        keep(search.finish());
        QVERIFY2(std::any_of(found.begin(), found.end(), [&](const FaintFlash& f) {
            return f.verdict == FaintVerdict::Possible && std::abs(static_cast<int>(f.frameIndex) - r.flash) <= 2
                && std::abs(f.x - r.x) <= 6 && std::abs(f.y - r.y) <= 6;
        }), qPrintable(QString("%1, %2 frames, %3 searched: %4").arg(r.file).arg(reader->frameCount()).arg(search.counts().searched).arg(listed(found))));
    }
    if (!read) QSKIP("Optional public recordings of flashes missing");
}

// The Moon's edge moves by up to a pixel from frame to frame in moving air.
void FaintFlashTests::aFlickeringEdgeStaysQuiet()
{
    FaintFlashSearch search;
    const auto found = run(search, 400, [](int i, int x, int y) {
        const double shift = 0.8 * std::sin(i * 1.7 + y * 0.05) + 0.5 * std::sin(i * 0.9 + y * 0.11);
        return 16 / (1 + std::exp((x - 240 - shift) / 1.5));
    });
    QVERIFY2(possible(found).empty(), qPrintable(QString::number(possible(found).size())));
    QVERIFY(search.counts().searched > 300);
}

// Feature-108: a faint flash is found on steep ground that does not flicker. After ten
// seconds a little of the assumed flicker is still left in the score.
void FaintFlashTests::aSteadySlopeHidesNoFlash()
{
    const auto score = [](double steepness) {
        FaintFlashSearch search;
        const auto found = possible(run(search, 400, [&](int i, int x, int y) {
            return steepness * std::sin(x / 4.0) + (i == 340 ? spot(x, y, 201, 143, 15, 5.5) : 0.0);
        }));
        return found.size() == 1 ? found.front().score : 0.0;
    };
    const double flat = score(0), steep = score(7);
    QVERIFY2(flat > 8 && steep > 0.6 * flat, qPrintable(QString("flat %1, steep %2").arg(flat).arg(steep)));
}

// The same ground in moving air: there a spot must stand out more.
void FaintFlashTests::aSpotOnFlickeringGroundScoresLower()
{
    const auto score = [](double shift) {
        FaintFlashSearch search;
        double best = 0;
        for (const FaintFlash& f : run(search, 400, [&](int i, int x, int y) {
                 const double air = shift * std::sin(i * 1.7 + y * 0.05);
                 return 7 * std::sin((x + air) / 4.0) + (i == 340 ? spot(x, y, 201, 143, 40, 5.5) : 0.0);
             }))
            if (f.frameIndex == 1340 && std::abs(f.x - 201) <= 3 && std::abs(f.y - 143) <= 3) best = std::max(best, f.score);
        return best;
    };
    const double calm = score(0), restless = score(1.5);
    QVERIFY2(calm > 8 && restless < 0.8 * calm, qPrintable(QString("calm %1, restless %2").arg(calm).arg(restless)));
}

// Feature-114: a spot with a score between 7 and 8 is listed on calm ground, and not at the Moon's edge.
void FaintFlashTests::steepGroundNeedsAHigherScore()
{
    const auto score = [](double edge, double height, double minScore) {
        FaintSearchSettings settings;
        settings.minScore = minScore;
        FaintFlashSearch search(settings);
        double best = 0;
        for (const FaintFlash& f : possible(run(search, 460, [=](int i, int x, int y) {
                 return edge / (1 + std::exp((x - 206) / 1.5)) + (i == 400 ? spot(x, y, 201, 143, height, 5.5) : 0.0);
             })))
            if (f.frameIndex == 1400 && std::abs(f.x - 201) <= 3 && std::abs(f.y - 143) <= 3) best = std::max(best, f.score);
        return best;
    };
    const double normal = FaintSearchSettings{}.minScore;
    const double calm = score(0, 5, normal), edge = score(60, 17.5, 6), edgeNormally = score(60, 17.5, normal);
    QVERIFY2(calm > 7 && calm < 8, qPrintable(QString::number(calm)));
    QVERIFY2(edge > 7 && edge < 8 && edgeNormally == 0, qPrintable(QString("%1, %2").arg(edge).arg(edgeNormally)));
}

// Flashes 2.6 px wide while the search was told 5.5 px. Hits of a single pixel say nothing.
// Feature-115: steep ground that goes with the Moon, here a row of bright and dark craters.
double craters(double x, double y)
{
    double light = 0;
    for (int k = 0; k < 24; ++k)
        light += (k % 3 ? 26 : -16) * std::exp(-0.03 * (std::pow(x - 60 - 97 * (k % 6), 2) + std::pow(y - 30 - 85 * (k / 6), 2)));
    return light;
}

// Feature-130: the maps are worked on in bands of rows, each on its own core. The finds
// must be those of a single pass, to the last digit: their scores hold what the maps learned.
void FaintFlashTests::severalCoresFindTheSame()
{
    const auto reset = qScopeGuard([] { rowBandsForTests = 0; });
    const Light light = [](int i, int x, int y) {
        const double mx = x + 0.18 * i, my = y - 0.07 * i;
        // The bright area ends just below the middle, where two bands meet. Its margin reaches
        // into the band above and hides the flash there.
        return craters(mx, my) + (x < 200 && y > 184 ? 120.0 : 0.0) + (i == 100 ? spot(x, y, 120, 173, 25, 5.5) : 0.0) + (i == 70 ? spot(mx, my, 250, 180, 18, 5.5) : 0.0) + (i == 90 ? spot(mx, my, 330, 137, 14, 5.5) : 0.0);
    };
    std::vector<FramePtr> frames;
    for (int i = 0; i < 140; ++i) frames.push_back(picture(i, light));
    const auto run = [&](int bands) {
        rowBandsForTests = bands;
        FaintSearchSettings settings;
        settings.minScore = 4.6; // So that noise is found too.
        settings.ignoreAboveShare = 0.4;
        settings.ignoreMarginPixels = 15;
        settings.mask = DetectionMask{}.with(DetectionMask::rectangle(300, 200, 90, 70));
        FaintFlashSearch search(settings);
        std::vector<double> all;
        const auto add = [&](const std::vector<FaintFlash>& finds) {
            for (const FaintFlash& f : finds)
            {
                for (const double value : {f.score, f.heightAdu, f.backgroundAdu, f.widthPixels}) all.push_back(value);
                for (const int value : {static_cast<int>(f.verdict), static_cast<int>(f.frameIndex), f.x, f.y, f.framesSummed, f.framesLit}) all.push_back(value);
                all.insert(all.end(), f.light.begin(), f.light.end());
            }
        };
        for (int i = 0; i < 140; ++i) add(search.add(frames[static_cast<size_t>(i)], -0.18 * i, 0.07 * i));
        add(search.finish());
        all.push_back(static_cast<double>(search.counts().disturbed));
        return all;
    };
    const std::vector<double> one = run(1);
    QVERIFY(one.size() > 100);
    for (const int bands : {2, 5, kMostRowBands}) QVERIFY2(run(bands) == one, qPrintable(QString("%1 bands").arg(bands)));
}

void FaintFlashTests::theSearchFollowsADriftingMoon()
{
    // 0.18 pixels a frame: 45 in all, so that the maps move twice.
    const auto moonX = [](int i) { return -0.18 * i; };
    const auto moonY = [](int i) { return 0.07 * i; };
    const Light light = [&](int i, int x, int y) {
        const double mx = x - moonX(i), my = y - moonY(i);
        return craters(mx, my) + (i == 90 ? spot(mx, my, 240, 160, 18, 5.5) : 0.0) + (i == 190 ? spot(mx, my, 330, 220, 18, 5.5) : 0.0);
    };
    const auto search = [&](bool told) {
        FaintFlashSearch faint;
        std::vector<FaintFlash> all;
        for (int i = 0; i < 250; ++i)
            for (FaintFlash& flash : faint.add(picture(i, light), told ? moonX(i) + 5 : 0, told ? moonY(i) - 3 : 0)) all.push_back(std::move(flash));
        for (FaintFlash& flash : faint.finish()) all.push_back(std::move(flash));
        return all;
    };
    const std::vector<FaintFlash> all = search(true), found = possible(all);
    QVERIFY2(found.size() == 2, qPrintable(listed(all)));
    // The places are those of the frame, where the light is in the recording.
    QCOMPARE(found[0].frameIndex, uint64_t{1090});
    QVERIFY2(std::abs(found[0].x - (240 + moonX(90))) <= 3 && std::abs(found[0].y - (160 + moonY(90))) <= 3, qPrintable(listed(found)));
    QCOMPARE(found[1].frameIndex, uint64_t{1190});
    QVERIFY2(std::abs(found[1].x - (330 + moonX(190))) <= 3 && std::abs(found[1].y - (220 + moonY(190))) <= 3, qPrintable(listed(found)));
    // Without being told, the moving craters look like light that comes and goes.
    const std::vector<FaintFlash> still = search(false);
    QVERIFY2(still.size() > all.size(), qPrintable(listed(still)));
}

void FaintFlashTests::theMaskStaysWithTheCamera()
{
    FaintSearchSettings settings;
    settings.mask = DetectionMask::fromText("150,110 250,110 250,180 150,180");
    FaintFlashSearch faint(settings);
    std::vector<FaintFlash> all;
    // The first flash is on ground that was under the mask and has left it, the second on ground that has come under it.
    const Light light = [](int i, int x, int y) {
        return (i == 150 ? spot(x, y, 265, 150, 25, 5.5) : 0.0) + (i == 200 ? spot(x, y, 160, 150, 25, 5.5) : 0.0);
    };
    for (int i = 0; i < 260; ++i)
        for (FaintFlash& flash : faint.add(picture(i, light), 0.2 * i, 0)) all.push_back(std::move(flash));
    for (FaintFlash& flash : faint.finish()) all.push_back(std::move(flash));
    QVERIFY2(all.size() == 1 && all[0].verdict == FaintVerdict::Possible && all[0].frameIndex == 1150, qPrintable(listed(all)));
}

// The Moon drifts out from behind a tree or a tube edge that is masked. The search
// must not take the obstacle for the ground: flashes near it were missed, and a
// bright one must not look like flashes.
void FaintFlashTests::groundBesideAMaskedObstacleIsWatched()
{
    for (const double obstacle : {-20.0, 60.0})
    {
        FaintSearchSettings settings;
        settings.mask = DetectionMask::fromText("150,100 250,100 250,260 150,260");
        FaintFlashSearch faint(settings);
        std::vector<FaintFlash> all;
        const auto moonX = [](int i) { return 0.05 * i; };
        const Light light = [&](int i, int x, int y) {
            if (x >= 152 && x < 248 && y >= 102 && y < 258) return obstacle;
            return craters(x - moonX(i), y) + (i == 300 ? spot(x, y, 257, 180, 18, 5.5) : 0.0) + (i == 360 ? spot(x, y, 263, 140, 18, 5.5) : 0.0);
        };
        for (int i = 0; i < 420; ++i)
            for (FaintFlash& flash : faint.add(picture(i, light), moonX(i), 0)) all.push_back(std::move(flash));
        for (FaintFlash& flash : faint.finish()) all.push_back(std::move(flash));
        const auto found = possible(all);
        QVERIFY2(found.size() == 2 && found[0].frameIndex == 1300 && found[1].frameIndex == 1360, qPrintable(QString::number(obstacle) + ": " + listed(all)));
    }
}

// All three checks leave out the same, from the same frame on.
void FaintFlashTests::aMaskDrawnDuringTheWatchCounts()
{
    QTemporaryDir temp;
    FaintFlashWatch watch;
    watch.start(temp.path(), {}, 0);
    DetectionSettings settings;
    settings.ignoreAboveShare = 0;
    settings.ignoreMarginPixels = 0;
    // One place under the later mask, one that the later ceiling leaves out, and one on open ground.
    const Light light = [](int i, int x, int y) {
        const bool now = i == 80 || i == 200;
        return (x > 330 ? 60.0 : 0.0) + (now ? spot(x, y, 201, 143, 25, 5.5) + spot(x, y, 400, 250, 25, 5.5) + spot(x, y, 100, 250, 25, 5.5) : 0.0);
    };
    for (int i = 0; i < 260; ++i)
    {
        if (i == 150)
        {
            settings.mask = DetectionMask::fromText("180,120 220,120 220,170 180,170");
            settings.ignoreAboveShare = 0.25;
            settings.ignoreMarginPixels = 6;
        }
        watch.leaveOut(settings);
        watch.offer(picture(i, light), {});
        watch.waitIdle();
    }
    watch.finish("stopped");
    watch.waitIdle();
    const QString log = text(temp.filePath("faint/faint.txt"));
    QVERIFY2(log.count(" possible id=") == 4 && log.count(" frame=1080 ") == 3, qPrintable(log));
    QVERIFY2(log.contains(" frame=1200 x=101 ") || log.contains(" frame=1200 x=99 ") || log.contains(" frame=1200 x=100 "), qPrintable(log));
    QCOMPARE(log.count(" left_out_changed "), 1);
    QVERIFY2(log.contains(" left_out_changed first_frame=1150 ignore_above=0.25 ignore_margin_px=6 mask_shapes=1\n"), qPrintable(log));
}

// The stabilization moves its reference and takes a new one; the Moon goes on evenly.
void FaintFlashTests::theWatchTellsTheSearchWhereTheMoonIs()
{
    QTemporaryDir temp;
    const QString folder = temp.filePath("moon/session-example");
    QVERIFY(QDir().mkpath(folder));
    FaintFlashWatch watch;
    watch.start(folder, {}, 0);
    const auto moonX = [](int i) { return 0.15 * i; };
    const Light light = [&](int i, int x, int y) {
        return craters(x - moonX(i), y) + (i == 200 ? spot(x, y, 240, 160, 18, 5.5) : 0.0);
    };
    double reference = 0;
    for (int i = 0; i < 260; ++i)
    {
        FrameShift shift;
        shift.mode = ShiftMode::Subpixel;
        shift.state = StabilizationState::Locked;
        if (i == 80) reference += shift.recenterX = 11;
        if (i == 130)
        {
            shift.referenceReset = true;
            reference = moonX(i);
        }
        shift.dx = moonX(i) - reference;
        // For a moment nothing holds; the Moon is taken to be where it was.
        if (i == 129) shift = {.state = StabilizationState::LostFallback};
        watch.offer(picture(i, light), shift);
        watch.waitIdle();
    }
    watch.finish("stopped");
    watch.waitIdle();
    const QString log = text(folder + "/faint/faint.txt");
    QVERIFY2(log.count(" possible id=") == 1 && log.contains(" frame=1200 ") && log.contains(" disturbed_frames=0 "), qPrintable(log));
}

void FaintFlashTests::aWidthThatIsTooLargeIsNoticed()
{
    const auto likelier = [](double width) {
        FaintFlashSearch search;
        run(search, 420, [width](int i, int x, int y) {
            return i >= 60 && i % 25 == 0 ? spot(x, y, 60 + (i * 7) % 360, 60 + (i * 11) % 240, 80, width) : 0.0;
        });
        return search.likelierWidth();
    };
    const auto width = likelier(2.6);
    QVERIFY(width.has_value());
    QVERIFY2(*width > 2.6 && *width < 3.6, qPrintable(QString::number(*width)));
    QVERIFY(!likelier(1.0));
    QVERIFY(!likelier(5.5));
}

void FaintFlashTests::aNewStarIsNotAFlash()
{
    FaintFlashSearch search;
    const auto found = run(search, 260, [](int i, int x, int y) { return i >= 80 ? spot(x, y, 200, 140, 30, 5) : 0.0; });
    QVERIFY2(possible(found).empty(), qPrintable(listed(found)));
    QVERIFY(search.counts().lasting >= 1);
}

// A star beside the Moon is part of the background and sometimes flares up.
void FaintFlashTests::aTwinklingStarIsNotAFlash()
{
    FaintFlashSearch search;
    const auto found = run(search, 400, [](int i, int x, int y) {
        const double twinkle = 9 + 7 * std::sin(i * 2.4) + 4 * std::sin(i * 1.1) + (i % 97 == 80 ? 45 : 0);
        return spot(x, y, 200, 140, std::max(0.0, twinkle), 5);
    });
    QVERIFY2(possible(found).empty(), qPrintable(listed(found)));
    QVERIFY(!found.empty());
}

void FaintFlashTests::aStreakAcrossACornerIsNotAFlash()
{
    FaintFlashSearch search;
    const auto found = run(search, 160, [](int i, int x, int y) {
        // One frame's piece of a fast satellite: 50 px long, as wide as a point of light.
        const double along = (x - 60) * 0.94 + (y - 300) * 0.34, across = (x - 60) * -0.34 + (y - 300) * 0.94;
        return i == 80 && std::abs(along) < 25 ? spot(0, across, 0, 0, 45, 5.5) : 0.0;
    });
    QVERIFY2(possible(found).empty(), qPrintable(listed(found)));
    QVERIFY(!found.empty());
}

// After a slew the picture is another one. It is learned again, and a flash after that is found.
void FaintFlashTests::aChangedPictureIsLearnedAgain()
{
    FaintFlashSearch search;
    const auto ground = [](double x, double y) { return 7 * std::sin(x / 9.0) * std::sin(y / 8.0); };
    const auto found = run(search, 420, [&](int i, int x, int y) {
        return -4 + (i < 100 ? ground(x, y) : ground(x + 35, y + 20)) + (i == 350 ? spot(x, y, 200, 140, 45, 5.5) : 0.0);
    });
    QVERIFY2(possible(found).size() == 1, qPrintable(listed(found)));
    QVERIFY2(possible(found).front().frameIndex == 1350, qPrintable(listed(found)));
}

void FaintFlashTests::theSamePlaceIsCounted()
{
    FaintFlashSearch search;
    const auto found = possible(run(search, 320, [](int i, int x, int y) {
        return i == 80 || i == 180 || i == 260 ? spot(x, y, 200, 140, 18, 5.5) : 0.0;
    }));
    QCOMPARE(found.size(), size_t{3});
    QCOMPARE(found[0].samePlace, 0);
    QCOMPARE(found[2].samePlace, 2);
}

// The Moon drifts by 40 px. A flash that stays with the camera is at another
// place on the Moon each time, and one that goes with the Moon at the same.
void FaintFlashTests::theSamePlaceIsOneOnTheMoon()
{
    const auto moonX = [](int i) { return 0.15 * i; };
    for (const bool onTheMoon : {false, true})
    {
        FaintFlashSearch search;
        std::vector<FaintFlash> all;
        const Light light = [&](int i, int x, int y) {
            return i == 80 || i == 200 || i == 340 ? spot(x, y, 240 + (onTheMoon ? moonX(i) : 0), 160, 18, 5.5) : 0.0;
        };
        for (int i = 0; i < 400; ++i)
            for (FaintFlash& flash : search.add(picture(i, light), moonX(i), 0)) all.push_back(std::move(flash));
        const auto found = possible(std::move(all));
        QVERIFY2(found.size() == 3, qPrintable(listed(found)));
        QCOMPARE(found[1].samePlace, onTheMoon ? 1 : 0);
        QCOMPARE(found[2].samePlace, onTheMoon ? 2 : 0);
        QVERIFY(std::abs(found[2].groundX - (onTheMoon ? 240 : 240 - moonX(340))) <= 3);
    }
}

void FaintFlashTests::sixteenBitSamplesGiveTheSame()
{
    FaintFlashSearch search;
    const auto found = run(search, 140, [](int i, int x, int y) { return i == 80 ? spot(x, y, 201, 143, 15, 5.5) : 0.0; }, 12);
    QCOMPARE(possible(found).size(), size_t{1});
    QVERIFY2(std::abs(found.front().heightAdu - 240) < 90, qPrintable(QString::number(found.front().heightAdu)));
}

void FaintFlashTests::hotPixelsUnderDriftGiveNoFalseFinds()
{
    for (const int bits : {8, 12})
    {
        FaintFlashSearch search;
        const std::vector<std::tuple<int, int, double>> hot{
            {120, 100, 65}, {250, 140, 100}, {360, 220, 50},
            {180, 260, 70}, {181, 260, 70}, // Adjacent 2-pixel hot pair.
        };
        const auto isHot = [&](int x, int y) -> double {
            for (const auto& [hx, hy, v] : hot)
                if (x == hx && y == hy) return v;
            return 0.0;
        };
        const auto moonX = [](int i) { return 0.18 * i + 0.4 * std::sin(i * 1.3); };
        const auto moonY = [](int i) { return -0.07 * i + 0.4 * std::cos(i * 1.9); };
        const Light light = [&](int i, int x, int y) {
            double v = craters(x - moonX(i), y - moonY(i)) + isHot(x, y);
            // 1-frame flash directly on hot pixel (250, 140).
            if (i == 120) v += spot(x, y, 250, 140, 16, 4.5);
            // 3-frame fading flash 3 px beside hot pixel (120, 100).
            if (i >= 200 && i < 203) v += spot(x, y, 123, 100, 15 * std::pow(0.65, i - 200), 4.5);
            // 1-frame flash away from hot pixels (in flat ground between craters).
            if (i == 300) v += spot(x, y, 310, 145, 16, 4.5);
            return v;
        };
        std::vector<FaintFlash> all;
        for (int i = 0; i < 400; ++i)
            for (FaintFlash& f : search.add(picture(i, light, bits), moonX(i), moonY(i))) all.push_back(std::move(f));
        for (FaintFlash& f : search.finish()) all.push_back(std::move(f));

        QCOMPARE(search.hotPixelCount(), hot.size());
        const auto found = possible(all);
        QVERIFY2(found.size() == 3, qPrintable(QString("bits=%1 count=%2: %3").arg(bits).arg(found.size()).arg(listed(all))));
        QCOMPARE(search.counts().sharp, uint64_t{0});
        const auto has = [&](int frame, int tx, int ty) {
            return std::any_of(found.begin(), found.end(), [&](const FaintFlash& f) {
                return std::abs(static_cast<int>(f.frameIndex) - (1000 + frame)) <= 1
                    && std::abs(f.x - tx) <= 4 && std::abs(f.y - ty) <= 4;
            });
        };
        QVERIFY2(has(120, 250, 140), qPrintable(listed(found)));
        QVERIFY2(has(200, 123, 100), qPrintable(listed(found)));
        QVERIFY2(has(300, 310, 145), qPrintable(listed(found)));
    }
}

void FaintFlashTests::hotPixelsWithShakeOnlyGiveNoFalseFinds()
{
    FaintFlashSearch search;
    const auto sx = [](int i) { return 0.9 * std::sin(i * 1.7) + 0.4 * std::cos(i * 0.8); };
    const auto sy = [](int i) { return 0.8 * std::cos(i * 1.3) + 0.3 * std::sin(i * 2.1); };
    const Light light = [&](int i, int x, int y) {
        double v = craters(x - sx(i), y - sy(i));
        if ((x == 140 && y == 120) || (x == 310 && y == 210) || (x == 311 && y == 210)) v += 80;
        return v;
    };
    std::vector<FaintFlash> all;
    for (int i = 0; i < 320; ++i)
        for (FaintFlash& f : search.add(picture(i, light), sx(i), sy(i))) all.push_back(std::move(f));
    for (FaintFlash& f : search.finish()) all.push_back(std::move(f));
    QCOMPARE(search.hotPixelCount(), size_t{3});
    QVERIFY2(possible(all).empty(), qPrintable(listed(all)));
    QCOMPARE(search.counts().sharp, uint64_t{0});
}

// The sensor warms up during a watch, or the Moon drifts off a hot pixel that its bright side
// covered: the pixel stands out only from frame 60 on. Three rounds over the sensor recognize
// it, and from then on it gives no false find, and a flash on it is found.
void FaintFlashTests::hotPixelsThatAppearLaterAreLeftOutToo()
{
    FaintFlashSearch search;
    const std::vector<std::pair<int, int>> late{{120, 100}, {250, 140}, {360, 220}};
    const auto moonX = [](int i) { return 0.1 * i + 0.4 * std::sin(i * 1.3); };
    const auto moonY = [](int i) { return 0.4 * std::cos(i * 1.9); };
    const Light light = [&](int i, int x, int y) {
        double v = craters(x - moonX(i), y - moonY(i));
        if ((x == 180 && y == 260) || (i >= 60 && std::find(late.begin(), late.end(), std::pair{x, y}) != late.end())) v += 75;
        if (i == 320) v += spot(x, y, 250, 140, 18, 4.5);
        return v;
    };
    std::vector<FaintFlash> all;
    for (int i = 0; i < 380; ++i)
    {
        for (FaintFlash& f : search.add(picture(i, light), moonX(i), moonY(i))) all.push_back(std::move(f));
        if (i == 59) QCOMPARE(search.hotPixelCount(), size_t{1});
        if (i == 260) QCOMPARE(search.hotPixelCount(), size_t{4});
    }
    for (FaintFlash& f : search.finish()) all.push_back(std::move(f));
    QCOMPARE(search.hotPixelCount(), size_t{4});
    auto found = possible(all);
    std::erase_if(found, [](const FaintFlash& f) { return f.frameIndex < 1260; });
    QVERIFY2(found.size() == 1 && found[0].frameIndex == 1320 && std::abs(found[0].x - 250) <= 4 && std::abs(found[0].y - 140) <= 4,
        qPrintable(listed(all)));
}

void FaintFlashTests::hotPixelsAndBrightCratersAndIgnoreAbove()
{
    FaintSearchSettings settings;
    settings.ignoreAboveShare = 0.4;
    settings.ignoreMarginPixels = 10;
    settings.mask = DetectionMask({DetectionMask::rectangle(360, 220, 40, 40)});
    FaintFlashSearch search(settings);
    const Light light = [](int i, int x, int y) {
        double v = 0;
        // Small bright craters (3-5 px FWHM) must NOT be treated as hot pixels.
        v += spot(x, y, 100, 100, 50, 3.0);
        v += spot(x, y, 160, 140, 60, 4.0);
        v += spot(x, y, 220, 100, 45, 5.0);
        // Bright area excluded by ignoreAboveShare (> 102 ADU in 8-bit).
        if (x > 330 && y < 130) v += 140;
        // Exactly two real hot pixels.
        if ((x == 120 && y == 240) || (x == 260 && y == 200)) v += 85;
        // Flash inside mask (ignored), flash inside bright area (ignored), flash on open ground (found).
        if (i == 90)
            v += spot(x, y, 380, 240, 20, 5.5) + spot(x, y, 390, 70, 20, 5.5) + spot(x, y, 200, 260, 20, 5.5);
        return v;
    };
    const auto found = possible(run(search, 160, light));
    QCOMPARE(search.hotPixelCount(), size_t{2});
    QVERIFY2(found.size() == 1 && std::abs(found[0].x - 200) <= 3 && std::abs(found[0].y - 260) <= 3, qPrintable(listed(found)));
}

void FaintFlashTests::restartClearsHotPixelList()
{
    FaintFlashSearch search;
    const Light withHot = [](int, int x, int y) { return x == 200 && y == 140 ? 90.0 : 0.0; };
    for (int i = 0; i < 60; ++i) search.add(picture(i, withHot));
    QCOMPARE(search.hotPixelCount(), size_t{1});

    // Simulate an ROI shift: same frame layout, old hot pixel address now shows normal ground.
    search.restart();
    QCOMPARE(search.hotPixelCount(), size_t{0});
    const Light shifted = [](int i, int x, int y) {
        return i == 80 ? spot(x, y, 200.0, 140.0, 90.0, 1.5) : 0.0;
    };
    const auto found = run(search, 140, shifted);
    QCOMPARE(search.hotPixelCount(), size_t{0});
    QVERIFY(possible(found).empty());
    QCOMPARE(search.counts().sharp, uint64_t{1});
}

void FaintFlashTests::theWatchWritesWhatItFindsAndTheReportShowsIt()
{
    QTemporaryDir temp;
    const QString folder = temp.filePath("moon/session-example");
    QVERIFY(QDir().mkpath(folder));
    FaintFlashWatch watch;
    watch.start(folder, {}, 0);
    const Light light = [](int i, int x, int y) {
        return (i == 80 ? spot(x, y, 201, 143, 18, 5.5) : 0.0) + (i == 120 || i == 220 ? spot(x, y, 350, 250, 18, 5.5) : 0.0)
            + (i == 160 ? spot(x, y, 100, 90, 150, 1.4) : 0.0);
    };
    for (int i = 0; i < 300; ++i)
    {
        watch.offer(picture(i, light), {});
        watch.waitIdle();
    }
    QCOMPARE(watch.status().possible, uint64_t{3});
    watch.finish("stopped");
    watch.waitIdle();
    QVERIFY(!watch.status().active);
    QVERIFY2(watch.status().problem.isEmpty(), qPrintable(watch.status().problem));

    const QString log = text(folder + "/faint/faint.txt");
    QCOMPARE(log.count(" possible id="), 3);
    QVERIFY2(log.contains("software: SeleneWatch ") && log.contains("2026-12-13T17:00:02.640Z possible id=001 frame=1080 "), qPrintable(log));
    QVERIFY2(log.contains(" sharp=1 ") && log.contains(" skipped_frames=0 ") && log.contains(" reason=stopped"), qPrintable(log));
    QCOMPARE(QImage(folder + "/faint/001.png").height(), 3 * FaintFlashSearch::kCropSide);

    QFile journal(folder + "/candidates.txt");
    QVERIFY(journal.open(QIODevice::WriteOnly));
    journal.write("2026-12-13T17:00:00.000Z session_start camera=\"Test\"\n");
    journal.close();
    QString reportError;
    const QString html = text(writeNightlyReport(folder, reportError));
    QVERIFY2(html.contains("<h2>Possible faint flashes</h2>"), qPrintable(reportError));
    QVERIFY(html.contains("faint/001.png") && html.contains("href='#faint'"));
    QVERIFY(html.contains("Look under <a href='#findings'>Events</a> for saved clips. Several finds can share one clip."));
    for (const QString& page : {html, log}) QVERIFY(!page.contains("sends nothing") && !page.contains("small recording"));
    // The two at one place are folded away, after the one that stands alone.
    QVERIFY(html.contains("2 came back at the same place"));
    QVERIFY(html.indexOf("faint/001.png") < html.indexOf("came back at the same place"));
    QVERIFY(html.indexOf("faint/002.png") > html.indexOf("came back at the same place"));
    QVERIFY(html.contains("too sharp for light through the telescope: 1;") && html.contains("stayed or flickered: 0."));

    // Without a search, the report has no such section.
    QVERIFY(QDir(folder + "/faint").removeRecursively());
    const QString without = text(writeNightlyReport(folder, reportError));
    QVERIFY(!without.isEmpty() && !without.contains("aint flash") && !without.contains("'faint'") && !without.contains("Faint search"));
}

// An event names its finds. The list shows the strongest 40, and the others have their number there.
void FaintFlashTests::theReportNamesTheWeakerFindsToo()
{
    QTemporaryDir temp;
    const QString folder = temp.filePath("moon/session-example");
    QVERIFY(QDir().mkpath(folder + "/faint"));
    QFile list(folder + "/faint/faint.txt"), journal(folder + "/candidates.txt");
    QVERIFY(list.open(QIODevice::WriteOnly) && journal.open(QIODevice::WriteOnly));
    journal.write("2026-12-13T17:00:00.000Z session_start camera=\"Test\"\n");
    journal.close();
    for (int i = 1; i <= 43; ++i)
        list.write(QString("2026-12-13T17:00:02.640Z possible id=%1 frame=%2 x=%3 y=143 score=%4 same_place=0\n")
            .arg(i, 3, 10, QChar('0')).arg(1000 + i).arg(40 * i).arg(50 - i).toLatin1());
    list.close();
    QString error;
    const QString html = text(writeNightlyReport(folder, error));
    QVERIFY2(html.contains("<p>3 weaker ones are in "), qPrintable(error));
    for (int i = 1; i <= 43; ++i) QCOMPARE(html.count(QString("id='faint-%1'").arg(i, 3, 10, QChar('0'))), 1);
}

// Feature-104: the search asks, the session answers. Feature-126: also for a place that lights up again.
void FaintFlashTests::eachFindAsksForAClipOnceAndTheListSaysWhatBecameOfIt()
{
    QTemporaryDir temp;
    FaintFlashWatch watch;
    watch.start(temp.path(), {}, 0);
    const Light light = [](int i, int x, int y) {
        return (i == 80 || i == 180 || i == 260 ? spot(x, y, 201, 143, 18, 5.5) : 0.0) + (i == 100 ? spot(x, y, 350, 250, 18, 5.5) : 0.0)
            + (i == 140 ? spot(x, y, 100, 90, 18, 5.5) : 0.0) + (i == 220 ? spot(x, y, 400, 60, 18, 5.5) : 0.0)
            + (i == 285 ? spot(x, y, 60, 300, 18, 5.5) : 0.0);
    };
    std::vector<FaintFind> asked;
    using Result = FaintClipAnswer::Result;
    for (int i = 0; i < 300; ++i)
    {
        watch.offer(picture(i, light), {});
        watch.waitIdle();
        for (const FaintFind& find : watch.takeClipRequests())
        {
            asked.push_back(find);
            constexpr Result results[]{Result::Own, Result::Held, Result::Gone, Result::Own, Result::Joined};
            watch.clipAnswered(find.id, {results[std::min<size_t>(asked.size() - 1, 4)], 1080, picture(80, {})->timestamp, true, asked.size(), {}});
        }
    }
    QCOMPARE(asked.size(), size_t{5});
    QCOMPARE(asked[0].frameIndex, uint64_t{1080});
    QVERIFY(asked[0].timestamp == picture(80, {})->timestamp && asked[0].score > 6 && asked[0].widthPixels > 3);
    QVERIFY(std::abs(asked[0].x - 201) <= 3 && std::abs(asked[0].y - 143) <= 3);
    QCOMPARE(asked[0].framesLit, 1);
    QCOMPARE(asked[0].readings.size(), size_t{6}); // Feature-135: from two frames before it to three after it.
    QVERIFY(asked[0].readings.front().frameIndex == 1078 && asked[0].readings[2].sigma > 6 && std::abs(asked[0].readings[3].sigma) < 4);
    QCOMPARE(framesOfScore(asked[0]), std::vector<uint64_t>{1080});
    QCOMPARE(watch.status().clips, 2);
    watch.finish("stopped");
    watch.waitIdle();
    QCOMPARE(watch.status().possible, uint64_t{7});
    QVERIFY(watch.takeClipRequests().empty());
    const QString log = text(temp.filePath("faint/faint.txt"));
    QVERIFY2(log.contains("Each find has a clip of the whole picture"), qPrintable(log));
    QVERIFY2(log.contains(" clip id=001 result=own clip_frame=1080 clip_time=2026-12-13T17:00:02.640Z\n"), qPrintable(log));
    QVERIFY(log.contains(" clip id=002 result=held clip_frame=1080 "));
    QVERIFY(log.contains(" clip id=003 result=none reason=left_memory\n"));
    QVERIFY(log.contains(" same_place=1 ") && log.contains(" clip id=004 result=own "));
    QVERIFY(log.contains(" clip id=005 result=joined "));
    // Decided when nobody took the requests any more.
    QVERIFY2(log.contains(" clip id=007 result=none reason=watch_ended\n"), qPrintable(log));
    QCOMPARE(log.count(" clip id="), 7);
    QVERIFY(log.contains(" clips=2 reason=stopped"));
}

// Feature-146: the frames are in memory for a few seconds, and a disk that
// sleeps needs longer to wake up.
void FaintFlashTests::aFindAsksForItsClipBeforeItIsWritten()
{
    QTemporaryDir temp;
    FaintFlashWatch watch;
    watch.start(temp.path(), {}, 0);
    const Light two = [](int i, int x, int y) {
        return i == 80 ? spot(x, y, 201, 143, 18, 5.5) + spot(x, y, 350, 250, 18, 5.5) : 0.0;
    };
    for (int i = 0; i < 100; ++i)
    {
        watch.offer(picture(i, two), {});
        watch.waitIdle();
    }
    watch.setWriteDelay(std::chrono::milliseconds{700});
    watch.interrupted();
    QVERIFY(!watch.waitIdle(std::chrono::milliseconds{350}));
    const std::vector<FaintFind> asked = watch.takeClipRequests();
    QCOMPARE(asked.size(), size_t{2});
    const QString list = temp.filePath("faint/faint.txt");
    QVERIFY(!text(list).contains(" possible id="));
    for (const FaintFind& find : asked) watch.clipAnswered(find.id, {FaintClipAnswer::Result::Own, 1080, find.timestamp, true, 1, {}});
    watch.finish("stopped");
    watch.waitIdle();
    // The list still has each find before what became of it.
    const QString log = text(list);
    for (const QString id : {"001", "002"})
    {
        const auto found = log.indexOf(" possible id=" + id), clip = log.indexOf(" clip id=" + id + " result=own ");
        QVERIFY2(found >= 0 && clip > found, qPrintable(log));
    }
    QVERIFY(!log.contains("watch_ended"));
}

void FaintFlashTests::everyFindAsksForAClipHoweverManyThereAre()
{
    QTemporaryDir temp;
    FaintFlashWatch watch;
    // Below the disk reserve no picture is written. The clip is asked for all
    // the same, and the writer refuses it as it does every other.
    watch.start(temp.path(), {}, uint64_t{1} << 60);
    // A find at a new place every 16 frames. Closer in time, three of them
    // along a line would be a satellite.
    constexpr int finds = 35;
    const Light light = [](int i, int x, int y) {
        const int n = (i - 64) / 16;
        return i >= 64 && i % 16 == 0 && n < finds ? spot(x, y, 45 + 60 * (n % 7), 45 + 65 * (n / 7), 20, 5.5) : 0.0;
    };
    int asked = 0;
    for (int i = 0; i < 64 + 16 * finds + 50; ++i)
    {
        watch.offer(picture(i, light), {});
        watch.waitIdle();
        asked += static_cast<int>(watch.takeClipRequests().size());
    }
    QCOMPARE(asked, finds);
    watch.finish("stopped");
    watch.waitIdle();
    QCOMPARE(QDir(temp.filePath("faint")).entryList(QDir::Files).join(' '), QString("faint.txt"));
}

// A whole watch. The live detection misses the first flash and catches the
// second. The third place lights up three times.
void FaintFlashTests::aWatchSavesAClipOfTheWholePictureForEachFind()
{
    const Light light = [](int i, int x, int y) {
        return (i == 80 ? spot(x, y, 201, 143, 15, 5.5) : 0.0) + (i == 190 ? spot(x, y, 350, 250, 150, 5.5) : 0.0)
            + (i == 300 || i == 380 || i == 460 ? spot(x, y, 101, 91, 15, 5.5) : 0.0);
    };
    CaptureSettings settings;
    settings.historySeconds = 3;
    settings.postSeconds = 1;
    settings.maxPostSeconds = 5;
    settings.diskReserveBytes = 0;
    QTemporaryDir temp;
    const WatchedRecording off = watchRecording(temp.filePath("off"), false, 540, light, settings);
    const WatchedRecording on = watchRecording(temp.filePath("on"), true, 540, light, settings);

    // Without the search: one clip, of the flash that the live detection caught.
    QCOMPARE(off.clips.size(), size_t{1});
    QVERIFY(!QFile::exists(off.folder + "/faint") && !off.candidates.contains("faint") && !off.report.contains("data-key='faint'"));
    // With it: the same live triggers, and a clip of every other flash, also at a place that had one.
    // The flash that has one already gets no second clip, and the report leads to it.
    QCOMPARE(on.candidatesSeen, off.candidatesSeen);
    QCOMPARE(on.candidates.count(" kind=automatic"), off.candidates.count(" kind=automatic"));
    QVERIFY2(on.list.count(" result=own ") == 4 && on.list.count(" result=held ") == 1, qPrintable(on.list));
    QCOMPARE(on.clips.size(), size_t{5});
    QVERIFY(QDir(on.folder + "/faint").entryList({"*.ser"}).isEmpty());
    for (size_t i = 0; i < on.clips.size(); ++i) QCOMPARE(on.clips[i].group == "faint", i != 1);

    const QDir clip(on.clips[0].folder);
    const QString event = text(clip.filePath("event.txt"));
    QVERIFY2(event.contains("complete: yes") && event.contains(" kind=faint faint_id=001 faint_score=") && event.contains("trigger_frame_index=1080"),
        qPrintable(event));
    QVERIFY(event.contains("group: faint"));
    {
        std::string error;
        const auto reader = openRecordingReader(clip.filePath("event.ser").toStdWString(), 30, error);
        QVERIFY2(reader, error.c_str());
        QCOMPARE(reader->frameBytes(), frameBytes(kWidth, kHeight, PixelFormat::Mono8)); // The whole picture.
        // The whole history was asked for, but the recording began 2.6 s before the flash. One second after it.
        QCOMPARE(reader->frameCount(), 80 + 1 + 31);
        // Feature-126: counted from the flash like every other clip, not from the decision.
        const auto later = openRecordingReader(QDir(on.clips[2].folder).filePath("event.ser").toStdWString(), 30, error);
        const auto live = openRecordingReader(QDir(on.clips[1].folder).filePath("event.ser").toStdWString(), 30, error);
        const auto alone = openRecordingReader(QDir(off.clips[0].folder).filePath("event.ser").toStdWString(), 30, error);
        QVERIFY2(later && live && alone, error.c_str());
        QCOMPARE(later->frameCount(), 90 + 1 + 31);
        QCOMPARE(live->frameCount(), alone->frameCount());
    }
    for (const char* file : {"00_overview.png", "02_event_peak.png"}) QVERIFY2(QFile::exists(clip.filePath(file)), file);
    // Its measurement page, with the flash in the light curve.
    const QStringList sheets = clip.entryList({"flash*.html"}, QDir::Files);
    QCOMPARE(sheets.size(), 1);
    QVERIFY(text(clip.filePath(sheets[0])).contains("\"faint_score\":"));

    // The report: an event of its own kind, which is no trigger, tied to the list both ways.
    const QString& report = on.report;
    QVERIFY(report.contains("<span class='badge faint'>Faint search</span>"));
    QVERIFY(report.contains("Faint search <b>4</b>"));
    QVERIFY(report.contains("Faint finds with a clip"));
    QVERIFY(report.contains("id='faint-001'") && report.contains("href='#faint-001'"));
    QCOMPARE(report.count("Clip: <a class='indexJump'"), 5);
    QVERIFY(!report.contains("No clip:") && report.contains("3 came back at the same place"));
    bool linked = false;
    for (const QString& page : QDir(on.folder + "/events").entryList({"event-*.html"}, QDir::Files))
        linked = linked || text(on.folder + "/events/" + page).contains("report.html#faint-001'");
    QVERIFY(linked);
}

// The search has not decided yet when the recording ends, starts again, or Monitoring is stopped.
void FaintFlashTests::aFlashJustBeforeTheEndHasItsClip_data()
{
    QTest::addColumn<bool>("stopped");
    QTest::addColumn<int>("writeMs");
    QTest::addColumn<bool>("another");
    QTest::newRow("the recording ends") << false << 0 << false;
    QTest::newRow("Monitoring is stopped") << true << 0 << false;
    // Feature-146: longer than Monitoring waits for the search.
    QTest::newRow("the recording ends, slow disk") << false << 1500 << false;
    QTest::newRow("Monitoring is stopped, slow disk") << true << 1500 << false;
    QTest::newRow("the recording ends, the disk still writes another find") << false << 1500 << true;
}

void FaintFlashTests::aFlashJustBeforeTheEndHasItsClip()
{
    QFETCH(bool, stopped);
    QFETCH(int, writeMs);
    QFETCH(bool, another);
    // The search decides about the other find just before the end.
    const int at = another ? 142 : 80, frames = stopped ? 200 : at + 20;
    std::atomic<int> reached{0};
    std::atomic<bool> goOn{!stopped};
    const Light light = [&](int i, int x, int y) {
        if (i == 90 && stopped && x == 0 && y == 0) { reached = i; goOn.wait(false); }
        return i == at ? spot(x, y, 201, 143, 15, 5.5) : another && i == 118 ? spot(x, y, 350, 250, 15, 5.5) : 0.0;
    };
    QTemporaryDir temp;
    QObject context;
    std::vector<ClipWriteResult> clips;
    bool ended = false, reported = false;
    int told = 0;
    Session::Notifications notices;
    notices.clipWritten = [&](const ClipWriteResult& clip) { clips.push_back(clip); };
    std::optional<int> endedAfter;
    notices.faintFlashFound = [&](const ClipTrigger& found, FlashMoment, std::chrono::milliseconds) { ++told; endedAfter = found.faint.endedAfter; };
    notices.ended = [&] { ended = true; };
    QString page;
    notices.reportReady = [&](const QString& path, const QString&) { reported = true; page = path; };
    Session session(&context, temp.path(), std::move(notices));
    session.setSource(std::make_unique<DrawnRecording>(frames, light));
    CaptureSettings settings;
    settings.diskReserveBytes = 0;
    session.setCaptureSettings(settings);
    session.setFaintSearch(true);
    session.faintWatch().setWriteDelay(std::chrono::milliseconds{writeMs});
    QString error;
    const auto release = qScopeGuard([&] { goOn = true; goOn.notify_all(); });
    QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
    if (stopped)
    {
        QTRY_COMPARE_WITH_TIMEOUT(reached, 90, 30000);
        QVERIFY(session.requestMonitoring(false));
        goOn = true;
        goOn.notify_all();
    }
    QTRY_VERIFY_WITH_TIMEOUT(ended, 30000);
    session.stop();
    QTRY_VERIFY_WITH_TIMEOUT(reported, 30000);
    QCOMPARE(clips.size(), size_t{1});
    QVERIFY(clips[0].group == "faint" && !clips[0].folder.isEmpty());
    const QString list = text(QDir(clips[0].folder).filePath("../../faint/faint.txt"));
    QVERIFY2(list.contains(" clip id=001 result=own ") && !list.contains(" result=none "), qPrintable(list));
    QCOMPARE(list.contains(" clip id=002 result=joined "), another);
    QCOMPARE(told, another ? 2 : 1);
    std::string problem;
    const auto reader = openRecordingReader(QDir(clips[0].folder).filePath("event.ser").toStdWString(), 30, problem);
    QVERIFY2(reader && reader->frameCount() == (stopped ? 90 : frames), problem.c_str());
    // Too few frames are left to judge the light, and everything says so.
    const int after = stopped ? 9 : 19;
    QCOMPARE(endedAfter, std::optional(after));
    QVERIFY2(list.contains(QString(" ended_after=%1 ").arg(after)), qPrintable(list));
    QVERIFY(text(QDir(clips[0].folder).filePath("event.txt")).contains(QString(" faint_ended_after=%1 ").arg(after)));
    QVERIFY(text(page).contains(QString("Only %1 frames after it.").arg(after)));
}

// Without room for the frames that the search needs, a find cannot have a clip.
void FaintFlashTests::aSmallRamCeilingIsSaidWhenTheWatchStarts()
{
    const Light light = [](int i, int x, int y) { return i == 80 ? spot(x, y, 201, 143, 15, 5.5) : 0.0; };
    CaptureSettings settings;
    settings.diskReserveBytes = 0;
    settings.memoryBytes = 24 * 1024 * 1024;
    QTemporaryDir temp;
    const WatchedRecording small = watchRecording(temp.path(), true, 200, light, settings);
    QVERIFY(small.clips.empty());
    QVERIFY(small.warning.startsWith("The RAM ceiling is too small for the faint search"));
    QVERIFY(text(small.folder + "/session.txt").contains(" faint_search_memory frames_in_memory="));
    QVERIFY2(small.list.contains(" clip id=001 result=none reason=left_memory\n") && small.list.contains(" advice=\"The RAM ceiling"), qPrintable(small.list));
    QVERIFY(small.report.contains("No clip: the flash was no longer in memory") && small.report.contains("The RAM ceiling is too small for the faint search"));

    // Enough for the flash, not for the whole time before it.
    settings.memoryBytes = 64 * 1024 * 1024;
    settings.historySeconds = 5;
    const WatchedRecording short_ = watchRecording(temp.filePath("short"), true, 250, [](int i, int x, int y) {
        return i == 200 ? spot(x, y, 201, 143, 15, 5.5) : 0.0; }, settings);
    QCOMPARE(short_.clips.size(), size_t{1});
    QVERIFY2(short_.warning.startsWith("The RAM ceiling is small for the faint search"), qPrintable(short_.warning));

    settings.memoryBytes = CaptureSettings{}.memoryBytes;
    QVERIFY(watchRecording(temp.filePath("enough"), true, 200, light, settings).warning.isEmpty());
}

// The clip was asked for, and the writer had to refuse it. The report says why.
void FaintFlashTests::aClipThatIsNotSavedIsNoLostTrigger()
{
    QTemporaryDir temp;
    const QString folder = temp.filePath("moon/session-example");
    QVERIFY(QDir().mkpath(folder + "/faint"));
    QObject context;
    std::vector<ClipWriteResult> results;
    {
        EventWriter writer(&context, folder, 64 * 1024 * 1024, [&](const ClipWriteResult& r) { results.push_back(r); });
        writer.setFreeSpace([](const QString&) { return std::optional<uint64_t>{uint64_t{1} << 30}; });
        EventClip clip;
        clip.captureSettings.target = Target::Moon;
        clip.captureSettings.diskReserveBytes = uint64_t{2} << 30;
        clip.frames = {picture(80, {}), picture(81, {})};
        ClipTrigger trigger;
        trigger.kind = TriggerKind::Faint;
        trigger.faint = {.id = 1, .frameIndex = 1080, .timestamp = clip.frames[0]->timestamp, .x = 201, .y = 143, .score = 9};
        trigger.onsetFrameIndex = trigger.triggerFrameIndex = 1080;
        trigger.triggerTime = clip.frames[0]->timestamp;
        clip.triggers = {trigger};
        writer.submit(std::move(clip));
        QTRY_COMPARE_WITH_TIMEOUT(results.size(), size_t{1}, 10000);
    }
    QVERIFY(results[0].diskReserve && results[0].folder.isEmpty());
    QFile list(folder + "/faint/faint.txt");
    QVERIFY(list.open(QIODevice::WriteOnly));
    list.write("2026-12-13T17:00:02.640Z possible id=001 frame=1080 x=201 y=143 score=9.0 same_place=0\n"
        "2026-12-13T17:00:04.000Z clip id=001 result=own clip_frame=1080 clip_time=2026-12-13T17:00:02.640Z\n");
    list.close();
    QString error;
    const QString html = text(writeNightlyReport(folder, error));
    QVERIFY2(html.contains("No clip: disk reserve."), qPrintable(error));
    QVERIFY2(!html.contains("Unsaved"), "A find of the faint search is no trigger that was lost");
}

// Feature-113: a group asks this station to look for a flash that its faint
// search has found already. The clip of the search serves the group's event too.
void FaintFlashTests::theClipOfTheSearchServesTheGroupAsWell()
{
    // What the check of the group's flash would save.
    const auto recovered = [](int frame, int x, int y, const char* event) {
        EventClip clip;
        clip.collabOrigin = std::string("recovery event_id=") + event;
        clip.collabEventId = event;
        clip.frames = {picture(frame, {})};
        ClipTrigger trigger;
        trigger.onsetFrameIndex = trigger.triggerFrameIndex = clip.frames[0]->frameIndex;
        trigger.triggerTime = clip.frames[0]->timestamp;
        trigger.peakX = x;
        trigger.peakY = y;
        clip.triggers.push_back(trigger);
        return clip;
    };
    // The recording waits at frame 90, before the search has decided, at 135,
    // where its clip is still open, and at 195, before the watch ends.
    std::atomic<int> reached{0}, allowed{0};
    const Light light = [&](int i, int x, int y) {
        if ((i == 90 || i == 135 || i == 195) && x == 0 && y == 0)
        {
            reached = i;
            for (int upTo = allowed; upTo < i; upTo = allowed) allowed.wait(upTo);
        }
        return i == 80 ? spot(x, y, 201, 143, 15, 5.5) + spot(x, y, 350, 250, 15, 5.5) + spot(x, y, 100, 250, 15, 5.5) : 0.0;
    };
    QTemporaryDir temp;
    QObject context;
    std::vector<ClipWriteResult> clips, forGroup;
    bool ended = false, reported = false;
    std::vector<std::pair<ClipTrigger, FlashMoment>> told;
    Session::Notifications notices;
    notices.faintFlashFound = [&](const ClipTrigger& found, FlashMoment moment, std::chrono::milliseconds ago) {
        // The search has decided about 40 frames after the flash.
        if (ago > std::chrono::milliseconds{1300} && ago < std::chrono::milliseconds{1600}) told.emplace_back(found, moment);
    };
    notices.clipWritten = [&](const ClipWriteResult& clip) { clips.push_back(clip); };
    notices.groupClipFinished = [&](const ClipWriteResult& clip) { forGroup.push_back(clip); };
    notices.ended = [&] { ended = true; };
    notices.reportReady = [&](const QString&, const QString&) { reported = true; };
    Session session(&context, temp.path(), std::move(notices));
    session.setSource(std::make_unique<DrawnRecording>(200, light));
    CaptureSettings settings;
    settings.historySeconds = 3;
    settings.postSeconds = 1;
    settings.maxPostSeconds = 5;
    settings.diskReserveBytes = 0;
    session.setCaptureSettings(settings);
    session.setFaintSearch(true);
    QString error;
    const auto goOnTo = [&](int frame) { allowed = frame; allowed.notify_all(); };
    const auto release = qScopeGuard([&] { goOnTo(200); });
    QVERIFY2(session.start(error, Session::Mode::Monitoring), qPrintable(error));
    // The group's check of the second flash is quicker than the search, which then saves no more.
    QTRY_COMPARE_WITH_TIMEOUT(reached, 90, 30000);
    const QString watch = session.activeWatchFolder();
    QVERIFY(session.promoteCollabRecoveryClip(recovered(80, 351, 249, "5"), {}));
    QTRY_COMPARE_WITH_TIMEOUT(clips.size(), size_t{1}, 5000);
    QCOMPARE(clips[0].collabEventId, QString("5"));
    clips.clear();
    goOnTo(90);
    // The first flash while its clip is open.
    QTRY_COMPARE_WITH_TIMEOUT(reached, 135, 30000);
    QVERIFY(session.promoteCollabRecoveryClip(recovered(81, 203, 141, "6"), {}));
    // Another flash in the same clip.
    QVERIFY(session.promoteCollabRecoveryClip(recovered(80, 101, 249, "10"), {}));
    QCoreApplication::processEvents();
    QVERIFY(clips.empty() && forGroup.empty());
    // What the observer leaves out from now on, the faint search leaves out too.
    DetectionSettings masked = defaultDetectionSettings(Watch::MoonFlashes);
    masked.mask = DetectionMask::fromText("10,10 50,10 50,50 10,50");
    session.setDetectionSettings(masked);
    goOnTo(135);
    QTRY_VERIFY_WITH_TIMEOUT(clips.size() == 1 && forGroup.size() == 2, 30000);
    QVERIFY(clips[0].group == "faint" && !clips[0].folder.isEmpty() && clips[0].collabEventId.isEmpty());
    // Both finds are told, as one moment of one clip. The third was found with the group already.
    QCOMPARE(told.size(), size_t{2});
    QVERIFY(told[0].second == told[1].second && told[0].second.clip == clips[0].clipNumber && told[0].second.frame == 1080);
    QVERIFY(told[0].first.peakX != told[1].first.peakX && told[0].first.faint.score > 6);
    QCOMPARE((QSet<QString>{forGroup[0].collabEventId, forGroup[1].collabEventId}), (QSet<QString>{"6", "10"}));
    for (const ClipWriteResult& served : forGroup) QCOMPARE(served.folder, clips[0].folder);
    forGroup.erase(forGroup.begin());

    // The same flash when its clip is on the disk already.
    QVERIFY(session.promoteCollabRecoveryClip(recovered(80, 201, 143, "7"), {}));
    QTRY_COMPARE_WITH_TIMEOUT(forGroup.size(), size_t{2}, 5000);
    QCOMPARE(forGroup[1].collabEventId, QString("7"));
    QCOMPARE(forGroup[1].folder, clips[0].folder);
    QVERIFY(session.promoteCollabRecoveryClip(recovered(80, 100, 250, "11"), {}));
    QTRY_COMPARE_WITH_TIMEOUT(forGroup.size(), size_t{3}, 5000);
    QCOMPARE(forGroup[2].collabEventId, QString("11"));
    // Another place and another time are other flashes.
    QVERIFY(session.promoteCollabRecoveryClip(recovered(80, 300, 143, "8"), {}));
    QVERIFY(session.promoteCollabRecoveryClip(recovered(120, 201, 143, "9"), {}));
    QTRY_COMPARE_WITH_TIMEOUT(clips.size(), size_t{3}, 5000);
    QCOMPARE(clips[1].collabEventId, QString("8"));
    QCOMPARE(clips[2].collabEventId, QString("9"));
    QCOMPARE(forGroup.size(), size_t{3});
    goOnTo(195);
    QTRY_VERIFY_WITH_TIMEOUT(ended, 30000);
    session.stop();
    QTRY_VERIFY_WITH_TIMEOUT(reported, 30000);
    const QString record = text(watch + "/session.txt");
    QCOMPARE(record.count(" saved_in_clip_of_faint_search=2026-12-13T17:00:02.640Z\n"), 4);
    QVERIFY2(record.contains(" group_check recovery event_id=6 peak_sigma="), qPrintable(record));
    const QString list = text(watch + "/faint/faint.txt");
    QVERIFY2(list.count(" possible id=") == 3 && list.count(" result=own ") == 1 && list.count(" result=joined ") == 1
        && list.count(" result=held ") == 1, qPrintable(list));
    QVERIFY2(list.contains(" left_out_changed first_frame=1135 ") && list.contains(" mask_shapes=1\n"), qPrintable(list));
    QVERIFY(list.contains(" clips=1 "));
    QCOMPARE(text(watch + "/report.html").count("Clip: <a class='indexJump'"), 3);
}

void FaintFlashTests::aBusyComputerSkipsFramesAndCountsThem()
{
    QTemporaryDir temp;
    FaintFlashWatch watch;
    watch.start(temp.path(), {}, 0);
    const FramePtr frame = picture(0, {});
    for (int i = 0; i < 2000; ++i) watch.offer(frame, {}); // Faster than any search.
    watch.finish("stopped");
    watch.waitIdle();
    const QString log = text(temp.filePath("faint/faint.txt"));
    QVERIFY(watch.status().skipped > 0);
    QVERIFY2(log.contains(QString(" skipped_frames=%1 ").arg(watch.status().skipped)), qPrintable(log));

    // A recording waits instead: every frame of it is searched.
    QTemporaryDir second;
    auto replayed = std::make_shared<Frame>(*frame);
    replayed->replayed = true;
    watch.start(second.path(), {}, 0);
    for (int i = 0; i < 100; ++i) watch.offer(replayed, {});
    watch.finish("ended");
    watch.waitIdle();
    QCOMPARE(watch.status().skipped, uint64_t{0});
    QVERIFY(text(second.filePath("faint/faint.txt")).contains(" searched_frames=60 learning_frames=40 "));
}

void FaintFlashTests::aColourCameraIsRefusedInWords()
{
    QTemporaryDir temp;
    FaintFlashWatch watch;
    watch.start(temp.path(), {}, 0);
    auto frame = std::make_shared<Frame>(*picture(0, {}));
    frame->bayer = BayerPattern::RGGB;
    watch.offer(frame, {});
    watch.waitIdle();
    QVERIFY(watch.status().problem.contains("mono camera"));
    watch.finish("stopped");
    watch.waitIdle();
    QVERIFY(text(temp.filePath("faint/faint.txt")).contains("problem=\"The faint search needs a mono camera"));

    // The report gives the reason too.
    QFile journal(temp.filePath("candidates.txt"));
    QVERIFY(journal.open(QIODevice::WriteOnly));
    journal.write("2026-12-13T17:00:00.000Z session_start camera=\"Test\"\n");
    journal.close();
    QString reportError;
    const QString html = text(writeNightlyReport(temp.path(), reportError));
    QVERIFY2(html.contains("<p class='hint'>Not searched. The faint search needs a mono camera"), qPrintable(reportError));
    QVERIFY(!html.contains("stopped early") && !html.contains("frames searched"));
}

QTEST_MAIN(FaintFlashTests)
#include "faint_flash_tests.moc"
