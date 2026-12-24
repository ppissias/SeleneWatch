#include "recording/collab_hold_store.h"
#include "recording/collab_recovery_checker.h"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QTemporaryDir>
#include <QtTest/QtTest>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <random>

// Recover (Feature-95, fix 5): which frames it keeps for a partner's flash, that
// it gives way to the local capture, and what the search says about them.

namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::system_clock;
constexpr int kSide = 160;
constexpr double kFps = 30.0;
constexpr double kKmPerPixel = 4.3435;

Clock::duration after(double seconds)
{
    return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
}

LockedLunarSolve lockedSolve()
{
    LockedLunarSolve locked;
    locked.view.valid = locked.view.solved = true;
    locked.view.cx = locked.view.cy = 80.0;
    locked.view.radiusPx = 400.0;
    locked.view.parity = 1;
    locked.view.scaleKmPerPx = kKmPerPixel;
    return locked;
}

QString owner(const char* name) { return QString::fromLatin1(name); }

// A store with its own folder, fed with frames of any size and time.
struct Feed
{
    QTemporaryDir folder;
    CollabHoldStore store;
    Clock::time_point zero{Clock::now()};
    uint64_t index{0};
    BayerPattern bayer{BayerPattern::None};
    MemoryBudget memory;

    Feed()
    {
        store.configure(folder.path(), CollabHoldStore::kDefaultCacheBudgetBytes, 0);
        store.setEnabled(true);
    }
    // Side by side with the camera, unless the test wants a disk that is too slow.
    void frame(double atSeconds, int side = kSide, bool writeAtOnce = true, uint64_t generation = 1)
    {
        auto frame = std::make_shared<Frame>(memory);
        frame->width = frame->height = side;
        frame->bayer = bayer;
        frame->frameIndex = index++;
        frame->timestamp = zero + after(atSeconds);
        frame->data.assign(static_cast<size_t>(side) * side, 80);
        store.onFrame(frame, frame->timestamp, 0, 0, generation, StabilizationState::Locked, {}, {});
        if (writeAtOnce) store.waitIdle();
    }
    void frames(double from, double to, int side = kSide)
    {
        for (int i = 0; from + i / kFps < to; ++i) frame(from + i / kFps, side);
    }
    bool ask(const char* name, double flashAt, double span = 2.5)
    {
        return store.requestNoticeHold(owner(name), zero + after(flashAt), Clock::now() + 60s, lockedSolve(), 1, span);
    }
    [[nodiscard]] double at(const CollabFrameMeta& meta) const
    {
        return std::chrono::duration<double>(meta.collabUtc - zero).count();
    }
    [[nodiscard]] int folders() const
    {
        return static_cast<int>(QDir(folder.filePath("collab_cache")).entryList({"hold-*"}, QDir::Dirs).size());
    }
};

// Drawn frames of the Moon around a flash at time 0, without a store.
struct Scene
{
    double flash{0};      // Brightness above the background, in ADU; the noise is 2.
    double quietSpot{0};  // The same spot once more, in the quiet frames.
    double feature{0};    // A small bright feature of the Moon at the same place.
    double hotPixel{0};   // On the sensor, where the flash is at time 0.
    double driftPerSecond{0};
    double wall{0};       // Half the height of a short, steep crater wall at the same place.
    double shake{0};      // How far the picture is from where the stabilization has it, in pixels.
    double from{-3}, to{3};
    double holeFrom{0}, holeTo{0};
    int seed{42};

    [[nodiscard]] CollabKeptFrames kept() const
    {
        std::mt19937 random(seed);
        std::normal_distribution<double> noise(0.0, 2.0);
        std::normal_distribution<double> jitter(0.0, 1.0);
        CollabKeptFrames kept;
        kept.ok = true;
        kept.lockedSolve = lockedSolve();
        auto frames = std::make_shared<std::vector<FramePtr>>();
        const Clock::time_point zero{std::chrono::seconds{1800000000}};
        for (int i = 0; i <= static_cast<int>((to - from) * kFps); ++i)
        {
            const double t = from + i / kFps;
            if (t > holeFrom && t < holeTo) continue;
            const double shift = driftPerSecond * t;
            const auto spot = [&](int x, int y) {
                return std::exp(-0.5 * ((x - 80 - shift) * (x - 80 - shift) + (y - 80.0) * (y - 80.0)) / (1.27 * 1.27));
            };
            const double wallX = 80 + shift + (shake > 0 ? shake * jitter(random) : 0.0);
            const double wallY = 80 + (shake > 0 ? shake * jitter(random) : 0.0);
            double height = feature;
            if (std::abs(t) < 0.05) height += flash;
            if (std::abs(t - 2.0) < 0.02) height += quietSpot;
            auto frame = std::make_shared<Frame>();
            frame->width = frame->height = kSide;
            frame->frameIndex = static_cast<uint64_t>(i);
            frame->timestamp = zero + after(t);
            frame->data.reserve(kSide * kSide);
            for (int y = 0; y < kSide; ++y)
                for (int x = 0; x < kSide; ++x)
                {
                    double value = 80 + noise(random) + height * spot(x, y);
                    if (x == 80 && y == 80) value += hotPixel;
                    if (wall > 0) value += wall * std::erf((x - wallX) / 1.8) * std::exp(-0.5 * (y - wallY) * (y - wallY) / 16);
                    frame->data.push_back(static_cast<uint8_t>(std::clamp(std::lround(value), 0L, 255L)));
                }
            kept.frames.push_back({*frame, frame->timestamp, shift, 0, StabilizationState::Locked});
            frames->push_back(std::move(frame));
        }
        kept.load = [frames](size_t index) { return frames->at(index); };
        return kept;
    }
    [[nodiscard]] static CollabRecoveryRequest request()
    {
        CollabRecoveryRequest request;
        request.eventId = QStringLiteral("5");
        request.senderStationId = QStringLiteral("P");
        request.captureUtc = Clock::time_point{std::chrono::seconds{1800000000}};
        request.positionErrorKm = 4.0;
        request.configuredHalfWinSec = 1.0;
        return request;
    }
};

QByteArray facts(const CollabRecoveryOutcome& outcome)
{
    return QStringLiteral("%1 (%2) spot %3, limit %4, quiet %5").arg(outcome.result, outcome.reason)
        .arg(outcome.peakSigma.value_or(-1)).arg(outcome.limitSigma).arg(outcome.controlMaxSigma.value_or(-1)).toUtf8();
}

} // namespace

class CollabRecoverTests : public QObject
{
    Q_OBJECT

private slots:
    void anImmediateReportFindsItsFrames_data();
    void anImmediateReportFindsItsFrames();
    void everyFlashHasItsOwnFrames();
    void aFrameComesBackAsItWas();
    void aSlowDiskNeverHoldsUpTheCamera();
    void theCaptureGetsItsMemoryBack();
    void aRecordingGetsTheDisk();
    void theLimitsHoldWhileWriting();
    void rawColourFramesAreNotKept();
    void theCopyStaysUntilTheLastOwnerIsDone();
    void theSearchAllowsForBothPositions_data();
    void theSearchAllowsForBothPositions();
    void aSpotIsKeptWhenItMayBeAFlash_data();
    void aSpotIsKeptWhenItMayBeAFlash();
    void aFaintFlashIsFound();
    void aFlashOnASteepWallIsFound();
    void aMovingMoonHasTheSameNoise();
    void missingFramesAreNotAnAnswer_data();
    void missingFramesAreNotAnAnswer();
    void aBrightFeatureIsNotAHotPixel_data();
    void aBrightFeatureIsNotAHotPixel();
    void aLaterFlashInTheSameCopyDoesNotCount();
    void aLargeClipIsShortened();
    void withoutMemoryTheCheckSaysSo();
};

void CollabRecoverTests::anImmediateReportFindsItsFrames_data()
{
    // How many seconds 512 MiB hold.
    QTest::addColumn<double>("memorySeconds");
    QTest::newRow("1280 x 960, 8 bits, 30 fps") << 10.0;
    QTest::newRow("1920 x 1080, 8 bits, 60 fps") << 4.3;
    QTest::newRow("3096 x 2080, 8 bits, 30 fps") << 2.8;
    QTest::newRow("1920 x 1080, 16 bits, 60 fps") << 2.1;
    QTest::newRow("3840 x 2160, 8 bits, 30 fps") << 2.1;
}

void CollabRecoverTests::anImmediateReportFindsItsFrames()
{
    QFETCH(double, memorySeconds);
    Feed feed;
    feed.store.setMemory({}, static_cast<size_t>(memorySeconds * kFps * kSide * kSide), 0);
    feed.frames(-12, 0.8);
    // The partner had a lock and measured the flash for half a second.
    QVERIFY(feed.ask("P:1", 0.0));
    feed.frames(0.8, 3.2);
    const CollabKeptFrames kept = feed.store.acquireFrames(owner("P:1"));
    QVERIFY2(kept.ok, qPrintable(kept.failReason));
    QVERIFY2(feed.at(kept.frames.front()) <= -0.9, qPrintable(QString::number(feed.at(kept.frames.front()))));
    QVERIFY(feed.at(kept.frames.back()) >= 2.5);
    for (size_t i = 1; i < kept.frames.size(); ++i)
        QCOMPARE(kept.frames[i].info.frameIndex, kept.frames[i - 1].info.frameIndex + 1);
    QVERIFY(std::abs(feed.store.status().memorySeconds - memorySeconds) < 0.1);
}

void CollabRecoverTests::everyFlashHasItsOwnFrames()
{
    Feed feed;
    feed.frames(-9, 0.2);
    QVERIFY(feed.ask("P:1", 0.0));
    // The same flash, seen by another partner a little earlier.
    QVERIFY(feed.ask("Q:1", -0.3));
    QCOMPARE(feed.store.status().activeHolds, 1);
    // An earlier flash, announced later: the first copy does not have its frames.
    QVERIFY(feed.ask("Q:2", -4.0));
    QCOMPARE(feed.store.status().activeHolds, 2);
    feed.frames(0.2, 3.5);
    const auto later = feed.store.acquireFrames(owner("Q:1"));
    const auto earlier = feed.store.acquireFrames(owner("Q:2"));
    QVERIFY(later.ok && earlier.ok);
    QVERIFY(feed.at(later.frames.front()) <= -2.8 && feed.at(later.frames.back()) >= 2.5);
    QVERIFY(feed.at(earlier.frames.front()) <= -6.5 && feed.at(earlier.frames.back()) >= -1.5);
    // Too long ago for the memory: no copy, and the reason.
    QVERIFY(!feed.ask("Q:3", -30.0));
    QCOMPARE(feed.store.acquireFrames(owner("Q:3")).failReason, QStringLiteral("frames_expired_before_report"));
    QCOMPARE(feed.store.acquireFrames(owner("nobody")).failReason, QStringLiteral("frames_not_kept"));
}

void CollabRecoverTests::aFrameComesBackAsItWas()
{
    Feed feed;
    QVERIFY(feed.ask("P:1", 0.0));
    std::vector<Frame> sent;
    for (int i = 0; i < 8; ++i)
    {
        Frame frame;
        frame.width = 20;
        frame.height = 10;
        frame.format = PixelFormat::Mono16;
        frame.significantBits = 12;
        frame.alignment = BitAlignment::High;
        frame.frameIndex = 100 + i;
        // An undated recording: its times count from its first frame.
        frame.timestamp = Clock::time_point{after(i * 0.0333333)};
        frame.timestampKnown = false;
        frame.replayed = true;
        frame.fallbackTiming = i % 2 == 0;
        frame.steadyTimestamp = std::chrono::steady_clock::time_point{1234567891234ns + i * 1ns};
        frame.sourceDroppedFrames = 7;
        if (i == 5) frame.blip.emplace();
        for (int p = 0; p < 400; ++p) frame.data.push_back(static_cast<uint8_t>(p % 2 ? p + i : 16 * (p % 16)));
        sent.push_back(frame);
        feed.store.onFrame(std::make_shared<Frame>(frame), feed.zero + after(i * 0.0333333), 0.25 * i, -0.5 * i, 1,
            StabilizationState::Locked, {}, {});
    }
    const CollabKeptFrames kept = feed.store.acquireFrames(owner("P:1"));
    QVERIFY2(kept.ok, qPrintable(kept.failReason));
    QCOMPARE(kept.frames.size(), sent.size());
    for (size_t i = 0; i < sent.size(); ++i)
    {
        const FramePtr back = kept.load(i);
        QVERIFY(back);
        QVERIFY(back->data == sent[i].data);
        QVERIFY(sameFrameLayout(*back, sent[i]));
        QCOMPARE(back->frameIndex, sent[i].frameIndex);
        QVERIFY(back->timestamp == sent[i].timestamp && back->steadyTimestamp == sent[i].steadyTimestamp);
        QVERIFY(!back->timestampKnown && back->replayed && !back->testSource);
        QCOMPARE(back->fallbackTiming, sent[i].fallbackTiming);
        QCOMPARE(back->sourceDroppedFrames, sent[i].sourceDroppedFrames);
        QCOMPARE(hasTestFlash(*back), i == 5);
        QCOMPARE(kept.frames[i].cumDx, 0.25 * static_cast<double>(i));
        QCOMPARE(kept.frames[i].cumDy, -0.5 * static_cast<double>(i));
    }
}

void CollabRecoverTests::aSlowDiskNeverHoldsUpTheCamera()
{
    Feed feed;
    feed.store.setWriteDelay(40ms);
    feed.store.setMemory({}, 60 * kSide * kSide, 0);
    QVERIFY(feed.ask("P:1", 1.0));
    for (int i = 0; i < 3; ++i) feed.frame(i / kFps, kSide, false);
    QTRY_VERIFY(feed.store.status().cachedBytes > 0); // The copy has begun, so it will have a hole.
    const auto begin = std::chrono::steady_clock::now();
    for (int i = 3; i < 120; ++i) feed.frame(i / kFps, kSide, false);
    // Writing them would take almost five seconds.
    QVERIFY(std::chrono::steady_clock::now() - begin < 1s);
    QCOMPARE(feed.store.acquireFrames(owner("P:1")).failReason, QStringLiteral("not_enough_memory"));
    feed.store.waitIdle();
    QCOMPARE(feed.folders(), 0);
    QCOMPARE(feed.store.status().cachedBytes, uint64_t{0});
}

void CollabRecoverTests::theCaptureGetsItsMemoryBack()
{
    constexpr size_t frameSize = kSide * kSide;
    Feed feed;
    feed.memory = MemoryBudget(100 * frameSize);
    feed.store.setMemory(feed.memory, 80 * frameSize, 20 * frameSize);
    feed.frames(0, 2);
    QVERIFY(feed.memory.usage().used >= 59 * frameSize);
    // A long clip of the local capture takes the rest.
    std::vector<Frame> clip(35, Frame(feed.memory));
    for (Frame& frame : clip) frame.data.assign(frameSize, 0);
    for (int i = 0; i < 5; ++i) feed.frame(2 + i / kFps);
    QVERIFY(feed.memory.usage().used <= 81 * frameSize);
    QCOMPARE(feed.memory.usage().refused, size_t{0});
}

void CollabRecoverTests::aRecordingGetsTheDisk()
{
    Feed feed;
    feed.frames(-4, 0);
    QVERIFY(feed.ask("P:1", -2.6, 1.5));
    feed.store.waitIdle();
    QVERIFY(feed.ask("P:2", 0.0));
    feed.store.giveWayToRecording();
    QVERIFY(feed.store.acquireFrames(owner("P:1")).ok); // It was complete.
    QCOMPARE(feed.store.acquireFrames(owner("P:2")).failReason, QStringLiteral("recording_needs_the_disk"));
    feed.store.waitIdle();
    QCOMPARE(feed.folders(), 1);
}

void CollabRecoverTests::theLimitsHoldWhileWriting()
{
    constexpr uint64_t frameSize = kSide * kSide;
    {
        Feed feed;
        feed.store.configure(feed.folder.path(), 50 * frameSize, 0);
        QVERIFY(feed.ask("P:1", 1.0)); // Its size is not known yet.
        feed.frames(0, 3);
        QCOMPARE(feed.store.acquireFrames(owner("P:1")).failReason, QStringLiteral("cache_limit"));
        QVERIFY(!feed.ask("P:2", 1.0)); // Now it is.
        QCOMPARE(feed.folders(), 0);
    }
    Feed feed;
    feed.store.configure(feed.folder.path(), CollabHoldStore::kDefaultCacheBudgetBytes, uint64_t{1} << 60);
    feed.frames(0, 1);
    (void)feed.ask("P:1", 0.0);
    QCOMPARE(feed.store.acquireFrames(owner("P:1")).failReason, QStringLiteral("disk_reserve"));
}

void CollabRecoverTests::rawColourFramesAreNotKept()
{
    Feed feed;
    feed.bayer = BayerPattern::RGGB;
    feed.frames(0, 1);
    QCOMPARE(feed.store.status().memorySeconds, 0.0);
    QVERIFY(!feed.ask("P:1", 0.5));
    QCOMPARE(feed.store.acquireFrames(owner("P:1")).failReason, QStringLiteral("raw_bayer_unsupported"));
    QCOMPARE(feed.folders(), 0);
}

void CollabRecoverTests::theCopyStaysUntilTheLastOwnerIsDone()
{
    Feed feed;
    feed.frames(-4, 0);
    QVERIFY(feed.ask("P:1", -2.0, 1.5));
    QVERIFY(feed.ask("Q:1", -2.1, 1.5));
    feed.store.waitIdle();
    feed.store.cancelNoticeHold(owner("P:1"));
    {
        const CollabKeptFrames kept = feed.store.acquireFrames(owner("Q:1"));
        QVERIFY(kept.ok);
        // Released during the search: the files stay until it ends.
        feed.store.cancelNoticeHold(owner("Q:1"));
        QTest::qWait(50);
        QVERIFY(kept.load(kept.frames.size() - 1));
    }
    feed.store.waitIdle();
    QCOMPARE(feed.folders(), 0);

    // The clip could not be saved.
    QVERIFY(feed.ask("P:2", -2.0, 1.5));
    QVERIFY(feed.store.acquireFrames(owner("P:2")).ok);
    const QString kept = feed.store.keepUntilWatchEnds(owner("P:2"));
    feed.store.cancelNoticeHold(owner("P:2"));
    feed.store.setEnabled(false);
    feed.store.waitIdle();
    QVERIFY(QFileInfo::exists(kept + "/hold.ser"));
    feed.store.clearAll();
    feed.store.waitIdle();
    QVERIFY(!QFileInfo::exists(kept));
}

void CollabRecoverTests::theSearchAllowsForBothPositions_data()
{
    QTest::addColumn<double>("kmPerPixel");
    QTest::addColumn<double>("partnerKm");
    QTest::addColumn<int>("pixels");
    QTest::newRow("fine scale, both 4 km") << 0.5 << 4.0 << 16;
    QTest::newRow("1 km per pixel") << 1.0 << 4.0 << 8;
    QTest::newRow("coarse here") << 4.3 << 4.0 << 5;
    QTest::newRow("coarse on both sides") << 4.3 << 17.2 << 8;
    QTest::newRow("at most 35 km") << 4.3 << 60.0 << 9;
}

void CollabRecoverTests::theSearchAllowsForBothPositions()
{
    QFETCH(double, kmPerPixel);
    QFETCH(double, partnerKm);
    QFETCH(int, pixels);
    CollabKeptFrames kept = Scene{}.kept();
    kept.lockedSolve.view.scaleKmPerPx = kmPerPixel;
    CollabRecoveryRequest request = Scene::request();
    request.positionErrorKm = partnerKm;
    QCOMPARE(evaluateCollabRecovery(request, kept).searchRadiusKm, pixels * kmPerPixel);
}

void CollabRecoverTests::aSpotIsKeptWhenItMayBeAFlash_data()
{
    QTest::addColumn<double>("flash");
    QTest::addColumn<double>("quietSpot");
    QTest::addColumn<QString>("result");
    QTest::addColumn<bool>("saved");
    QTest::newRow("nothing") << 0.0 << 0.0 << "checked_negative" << false;
    QTest::newRow("a clear flash") << 20.0 << 0.0 << "supporting_signal" << true;
    QTest::newRow("stronger than a spot in the quiet frames") << 26.0 << 14.0 << "inconclusive" << true;
    QTest::newRow("weaker than a spot in the quiet frames") << 14.0 << 26.0 << "inconclusive" << false;
}

void CollabRecoverTests::aSpotIsKeptWhenItMayBeAFlash()
{
    QFETCH(double, flash);
    QFETCH(double, quietSpot);
    QFETCH(QString, result);
    QFETCH(bool, saved);
    const CollabRecoveryOutcome outcome = evaluateCollabRecovery(Scene::request(),
        Scene{.flash = flash, .quietSpot = quietSpot}.kept());
    QVERIFY2(outcome.result == result, facts(outcome));
    QVERIFY2(outcome.promotedClip.has_value() == saved, facts(outcome));
    QCOMPARE(outcome.clipWanted, saved);
    // Only a supporting signal tells the partners when and where.
    QCOMPARE(outcome.offsetKm.has_value(), result == "supporting_signal");
    QCOMPARE(outcome.peakUtc.isEmpty(), result != "supporting_signal");
    if (!saved) return;
    QVERIFY(QString::fromStdString(outcome.promotedClip->collabOrigin).endsWith("result=" + result));
    const ClipTrigger& trigger = outcome.promotedClip->triggers.front();
    QVERIFY(std::abs(trigger.peakX - 80) <= 1 && std::abs(trigger.peakY - 80) <= 1);
}

// The spot test used to count the noise in its square against the flash, so
// that nothing below about 10.6 sigma was found, with a stated limit of 4.4.
void CollabRecoverTests::aFaintFlashIsFound()
{
    constexpr int trials = 20;
    int found = 0, invented = 0;
    for (int seed = 1; seed <= trials; ++seed)
    {
        // Five times the noise on its brightest pixel.
        const CollabRecoveryOutcome outcome = evaluateCollabRecovery(Scene::request(), Scene{.flash = 10.0, .seed = seed}.kept());
        found += outcome.result == QStringLiteral("supporting_signal") && outcome.offsetKm.value_or(1e9) < 2 * kKmPerPixel;
        invented += evaluateCollabRecovery(Scene::request(), Scene{.seed = seed}.kept()).result != QStringLiteral("checked_negative");
    }
    qInfo("%d of %d faint flashes found, %d invented", found, trials, invented);
    QVERIFY(found >= trials * 8 / 10);
    QCOMPARE(invented, 0);
}

// The change of brightness across a short crater wall has the shape of a flash.
// The shape test used to give that part of the light to the ground, as if the
// ground had moved, and some clear flashes were answered with "nothing found".
void CollabRecoverTests::aFlashOnASteepWallIsFound()
{
    constexpr int trials = 20;
    int found = 0, invented = 0;
    for (int seed = 1; seed <= trials; ++seed)
    {
        // Seven times the noise on its brightest pixel.
        const Scene scene{.flash = 14.0, .wall = 25.0, .shake = 0.1, .seed = seed};
        found += evaluateCollabRecovery(Scene::request(), scene.kept()).result == QStringLiteral("supporting_signal");
        // The wall alone, when the stabilization is a third of a pixel off.
        const Scene quiet{.wall = 25.0, .shake = 0.3, .seed = seed};
        invented += evaluateCollabRecovery(Scene::request(), quiet.kept()).result == QStringLiteral("supporting_signal");
    }
    qInfo("%d of %d flashes on a wall found, %d invented", found, trials, invented);
    QVERIFY(found >= trials * 9 / 10);
    QCOMPARE(invented, 0);
}

// The quiet frames of a moving Moon are read between their pixels, which
// smooths their noise. Compared with that, noise in the searched frames looked
// like a flash.
void CollabRecoverTests::aMovingMoonHasTheSameNoise()
{
    const CollabRecoveryOutcome outcome = evaluateCollabRecovery(Scene::request(),
        Scene{.flash = 20.0, .driftPerSecond = 0.7}.kept());
    QVERIFY(outcome.promotedClip);
    // The floor is three quarters of the noise, which is drawn with 2.
    const double floor = outcome.promotedClip->triggers.front().noiseFloor;
    QVERIFY2(std::abs(floor - 1.5) < 0.1, qPrintable(QString::number(floor)));
}

void CollabRecoverTests::missingFramesAreNotAnAnswer_data()
{
    QTest::addColumn<double>("from");
    QTest::addColumn<double>("to");
    QTest::addColumn<double>("holeFrom");
    QTest::addColumn<double>("holeTo");
    QTest::addColumn<double>("flash");
    QTest::addColumn<QString>("result");
    QTest::newRow("all there") << -3.0 << 3.0 << 0.0 << 0.0 << 0.0 << "checked_negative";
    QTest::newRow("two frames dropped") << -3.0 << 3.0 << 0.45 << 0.52 << 0.0 << "checked_negative";
    QTest::newRow("begins too late") << -0.4 << 3.0 << 0.0 << 0.0 << 0.0 << "unable_to_check";
    QTest::newRow("ends too early") << -3.0 << 0.5 << 0.0 << 0.0 << 0.0 << "unable_to_check";
    QTest::newRow("a hole in the search") << -3.0 << 3.0 << -0.3 << 0.3 << 0.0 << "unable_to_check";
    QTest::newRow("a hole in the quiet frames") << -3.0 << 3.0 << 1.2 << 1.9 << 0.0 << "checked_negative";
    QTest::newRow("a flash in what is there") << -0.4 << 3.0 << 0.0 << 0.0 << 20.0 << "supporting_signal";
}

void CollabRecoverTests::missingFramesAreNotAnAnswer()
{
    QFETCH(double, from);
    QFETCH(double, to);
    QFETCH(double, holeFrom);
    QFETCH(double, holeTo);
    QFETCH(double, flash);
    QFETCH(QString, result);
    const CollabRecoveryOutcome outcome = evaluateCollabRecovery(Scene::request(),
        Scene{.flash = flash, .from = from, .to = to, .holeFrom = holeFrom, .holeTo = holeTo}.kept());
    QVERIFY2(outcome.result == result, facts(outcome));
    if (result == "unable_to_check") QCOMPARE(outcome.reason, QStringLiteral("frames_missing_in_window"));
}

void CollabRecoverTests::aBrightFeatureIsNotAHotPixel_data()
{
    QTest::addColumn<double>("flash");
    QTest::addColumn<double>("feature");
    QTest::addColumn<double>("hotPixel");
    QTest::addColumn<double>("drift");
    QTest::addColumn<bool>("found");
    QTest::newRow("a flash on the feature, no drift") << 25.0 << 40.0 << 0.0 << 0.0 << true;
    QTest::newRow("a flash on the feature, 0.6 px/s") << 25.0 << 40.0 << 0.0 << 0.6 << true;
    QTest::newRow("a flash on the feature, 1.5 px/s") << 25.0 << 40.0 << 0.0 << 1.5 << true;
    QTest::newRow("a hot pixel, 0.6 px/s") << 0.0 << 0.0 << 60.0 << 0.6 << false;
    QTest::newRow("a hot pixel, 1.5 px/s") << 0.0 << 0.0 << 60.0 << 1.5 << false;
    QTest::newRow("a hot pixel, 6 px/s") << 0.0 << 0.0 << 60.0 << 6.0 << false;
}

void CollabRecoverTests::aBrightFeatureIsNotAHotPixel()
{
    QFETCH(double, flash);
    QFETCH(double, feature);
    QFETCH(double, hotPixel);
    QFETCH(double, drift);
    QFETCH(bool, found);
    const CollabRecoveryOutcome outcome = evaluateCollabRecovery(Scene::request(),
        Scene{.flash = flash, .feature = feature, .hotPixel = hotPixel, .driftPerSecond = drift}.kept());
    QVERIFY2((outcome.result == "supporting_signal") == found, facts(outcome));
    QVERIFY2(found || !outcome.clipWanted, facts(outcome));
}

void CollabRecoverTests::aLaterFlashInTheSameCopyDoesNotCount()
{
    // The quiet frames end 2.5 s after the flash.
    CollabKeptFrames kept = Scene{.flash = 20.0, .quietSpot = 20.0, .to = 6.0}.kept();
    CollabRecoveryRequest request = Scene::request();
    QCOMPARE(evaluateCollabRecovery(request, kept).result, QStringLiteral("inconclusive"));
    request.controlSpanSec = 0.9;
    const CollabRecoveryOutcome outcome = evaluateCollabRecovery(request, kept);
    QVERIFY2(outcome.result == "supporting_signal", facts(outcome));
}

void CollabRecoverTests::aLargeClipIsShortened()
{
    CollabKeptFrames kept = Scene{.flash = 20.0}.kept();
    const CollabRecoveryOutcome whole = evaluateCollabRecovery(Scene::request(), kept);
    QVERIFY(whole.promotedClip);
    QVERIFY(whole.promotedClip->frames.size() >= 115 && whole.promotedClip->frames.size() <= 122);
    kept.clipByteLimit = 31 * kSide * kSide;
    const CollabRecoveryOutcome outcome = evaluateCollabRecovery(Scene::request(), kept);
    QVERIFY(outcome.promotedClip);
    const EventClip& clip = *outcome.promotedClip;
    QCOMPARE(clip.frames.size(), size_t{31});
    QCOMPARE(clip.framesBefore, 15);
    QCOMPARE(clip.framesAfter, 15);
    QCOMPARE(clip.frames.at(15)->frameIndex, clip.triggers.front().triggerFrameIndex);

    // The search has its answer, but the frame of the flash cannot be loaded again.
    int reads = 0;
    const auto load = kept.load;
    const int searched = 151; // Five seconds.
    kept.load = [&, load](size_t index) { return ++reads <= searched ? load(index) : nullptr; };
    const CollabRecoveryOutcome lost = evaluateCollabRecovery(Scene::request(), kept);
    QVERIFY2(lost.result == "supporting_signal", facts(lost));
    QVERIFY(lost.clipWanted && !lost.promotedClip);
}

void CollabRecoverTests::withoutMemoryTheCheckSaysSo()
{
    std::promise<CollabRecoveryOutcome> finished;
    CollabRecoveryChecker checker([](const CollabRecoveryRequest&) {
        CollabKeptFrames kept = Scene{.flash = 20.0}.kept();
        kept.load = [](size_t) -> FramePtr { throw MemoryLimitError(); };
        return kept;
    }, [&finished](const CollabRecoveryOutcome& outcome) { finished.set_value(outcome); });
    CollabRecoveryRequest request = Scene::request();
    request.checkId = 9;
    checker.enqueue(request);
    auto result = finished.get_future();
    QVERIFY(result.wait_for(10s) == std::future_status::ready);
    const CollabRecoveryOutcome outcome = result.get();
    QCOMPARE(outcome.checkId, uint64_t{9});
    QCOMPARE(outcome.eventId, request.eventId);
    QCOMPARE(outcome.result, QStringLiteral("unable_to_check"));
    QCOMPARE(outcome.reason, QStringLiteral("not_enough_memory"));

    // The store refuses to read when the capture needs the memory.
    Feed feed;
    feed.frames(-4, 0);
    QVERIFY(feed.ask("P:1", -2.0, 1.5));
    feed.store.waitIdle();
    MemoryBudget memory(4 * kSide * kSide);
    feed.store.setMemory(memory, CollabHoldStore::kDefaultMemoryBytes, 2 * kSide * kSide);
    const CollabKeptFrames kept = feed.store.acquireFrames(owner("P:1"));
    QVERIFY(kept.load(0));
    const FramePtr first = kept.load(0);
    const FramePtr second = kept.load(1);
    QVERIFY(first && second);
    QVERIFY_THROWS_EXCEPTION(MemoryLimitError, (void)kept.load(2));
}

QTEST_GUILESS_MAIN(CollabRecoverTests)
#include "collab_recover_tests.moc"
