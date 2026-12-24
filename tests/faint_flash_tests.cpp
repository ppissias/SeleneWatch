#include "detection/faint_flash_search.h"
#include "recording/nightly_report.h"
#include "recording/recording_reader.h"
#include "session/faint_flash_watch.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>
#include <QtTest/QtTest>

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
    void aFadingFlashIsOneFind();
    void aFlashThatBeginsTooSharpStillHasItsFrames();
    void aSharpHitIsNotAFlash();
    void aTrackIsNotAFlash();
    void aSatelliteIsOneRow();
    void aFlickeringEdgeStaysQuiet();
    void aNewStarIsNotAFlash();
    void aTwinklingStarIsNotAFlash();
    void aStreakAcrossACornerIsNotAFlash();
    void aChangedPictureIsLearnedAgain();
    void theSamePlaceIsCounted();
    void sixteenBitSamplesGiveTheSame();
    void theWatchWritesWhatItFindsAndTheReportShowsIt();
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
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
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
    FaintFlashSearch search;
    const auto found = run(search, 200, [](int i, int x, int y) {
        return i >= 80 && i < 110 ? spot(x, y, 60 + 11.0 * (i - 80), 300 - 7.0 * (i - 80), 20, 5.5) : 0.0;
    });
    QVERIFY(possible(found).empty());
    QCOMPARE(search.counts().satellites, uint64_t{1});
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

void FaintFlashTests::sixteenBitSamplesGiveTheSame()
{
    FaintFlashSearch search;
    const auto found = run(search, 140, [](int i, int x, int y) { return i == 80 ? spot(x, y, 201, 143, 15, 5.5) : 0.0; }, 12);
    QCOMPARE(possible(found).size(), size_t{1});
    QVERIFY2(std::abs(found.front().heightAdu - 240) < 90, qPrintable(QString::number(found.front().heightAdu)));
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
        watch.offer(picture(i, light));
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
    {
        std::string error;
        const auto reader = openRecordingReader((folder + "/faint/001.ser").toStdWString(), 30, error);
        QVERIFY2(reader, error.c_str());
        QVERIFY(reader->frameCount() > 45);
    }
    QCOMPARE(QImage(folder + "/faint/001.png").height(), 3 * FaintFlashSearch::kCropSide);

    QFile journal(folder + "/candidates.txt");
    QVERIFY(journal.open(QIODevice::WriteOnly));
    journal.write("2026-12-13T17:00:00.000Z session_start camera=\"Test\"\n");
    journal.close();
    QString reportError;
    const QString html = text(writeNightlyReport(folder, reportError));
    QVERIFY2(html.contains("<h2>Possible faint flashes</h2>"), qPrintable(reportError));
    QVERIFY(html.contains("faint/001.png") && html.contains("href='#faint'"));
    // A bright flash is listed too, so neither file may say that it had no clip.
    QVERIFY(html.contains("its clip is under <a href='#findings'>Events</a>"));
    for (const QString& page : {html, log})
        QVERIFY(!page.contains("triggered no clip") && !page.contains("triggered a clip") && !page.contains("not sent"));
    // The two at one place are folded away, after the one that stands alone.
    QVERIFY(html.contains("2 came back at the same place"));
    QVERIFY(html.indexOf("faint/001.png") < html.indexOf("came back at the same place"));
    QVERIFY(html.indexOf("faint/002.png") > html.indexOf("came back at the same place"));
    QVERIFY(html.contains("too sharp for light through the telescope: 1;") && html.contains("stayed or flickered: 0."));

    // Without a search, the report has no such section.
    QVERIFY(QDir(folder + "/faint").removeRecursively());
    QVERIFY(!text(writeNightlyReport(folder, reportError)).contains("faint"));
}

void FaintFlashTests::aBusyComputerSkipsFramesAndCountsThem()
{
    QTemporaryDir temp;
    FaintFlashWatch watch;
    watch.start(temp.path(), {}, 0);
    const FramePtr frame = picture(0, {});
    for (int i = 0; i < 2000; ++i) watch.offer(frame); // Faster than any search.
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
    for (int i = 0; i < 100; ++i) watch.offer(replayed);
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
    watch.offer(frame);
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
    QVERIFY2(html.contains("The search stopped early: The faint search needs a mono camera"), qPrintable(reportError));
}

QTEST_GUILESS_MAIN(FaintFlashTests)
#include "faint_flash_tests.moc"
