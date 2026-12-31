#include "cameras/zwo_source.h"
#include "session/session.h"
#include "timelapse/fits_io.h"
#include "timelapse/timelapse_session.h"
#include "timelapse/timelapse_settings.h"

#include "drawn_planet.h"
#include "fake_zwo_api.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtGui/QGuiApplication>
#include <QtTest/QTest>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <optional>
#include <vector>

namespace {

constexpr int kSide = 96;
constexpr double kShort = 0.01, kLong = 0.9;

// The planet and one faint moon as a camera with that exposure sees them, at four places
// that lie half a pixel around the middle.
std::array<std::vector<uint8_t>, 4> drawFrames(double exposure)
{
    std::array<std::vector<uint8_t>, 4> out;
    for (int i = 0; i < 4; ++i)
    {
        const double x = 48 + (i % 2 ? 0.5 : -0.5), y = 48 + (i / 2 ? 0.5 : -0.5);
        const double times = exposure / kShort;
        const FitsImage drawn = drawnPlanet(kSide, x, y, 7, 3, 0.6 * times, {{30, 12, 0.02 * times}});
        out[i].resize(drawn.pixels.size());
        std::transform(drawn.pixels.begin(), drawn.pixels.end(), out[i].begin(),
            [](float v) { return static_cast<uint8_t>(std::lround(v * 255)); });
    }
    return out;
}

const std::vector<uint8_t>& scene(double exposure, uint64_t index)
{
    static const auto shortFrames = drawFrames(kShort), longFrames = drawFrames(kLong);
    return (exposure > 0.1 ? longFrames : shortFrames)[index % 4];
}

// A camera on simulated time, so that minutes pass in a second. It takes a new exposure
// between two frames, and then delivers some that still have the old one.
class SimulatedTimeCamera
{
public:
    TimelapseSession* session{nullptr};
    int oldFrames{2};    // after a change
    bool answers{true};  // to requests
    std::vector<double> asked;
    double now{0};

    bool request(double exposure)
    {
        asked.push_back(exposure);
        if (answers) next_ = exposure;
        return true;
    }
    [[nodiscard]] double exposure() const { return exposure_; }

    void runUntil(double seconds)
    {
        while (now < seconds && session->active())
        {
            now += std::max(0.2, exposure_);
            const double shown = old_ > 0 ? before_ : exposure_;
            if (old_ > 0) --old_;
            auto frame = std::make_shared<Frame>();
            frame->width = frame->height = kSide;
            frame->frameIndex = ++index_;
            frame->steadyTimestamp = start_ + after(now);
            frame->timestamp = utc_ + std::chrono::duration_cast<std::chrono::system_clock::duration>(after(now));
            const auto& picture = scene(shown, index_);
            frame->data.assign(picture.begin(), picture.end());
            const TimelapseWork work = session->onFrame(frame);
            if (next_)
            {
                before_ = exposure_;
                old_ = oldFrames;
                const double settling = 2 * std::max(exposure_, *next_) + 1;
                exposure_ = *std::exchange(next_, std::nullopt);
                session->exposureChanged(exposure_, std::chrono::duration<double>(settling), start_ + after(now));
            }
            // The stacker works in real time.
            if (work == TimelapseWork::Stacking) QThread::msleep(20);
        }
    }

private:
    static std::chrono::steady_clock::duration after(double seconds)
    {
        return std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(seconds));
    }
    std::chrono::steady_clock::time_point start_{std::chrono::steady_clock::now()};
    std::chrono::system_clock::time_point utc_{std::chrono::sys_days{std::chrono::year{2026} / 12 / 31} + std::chrono::hours{20}};
    uint64_t index_{0};
    double exposure_{kShort}, before_{kShort};
    std::optional<double> next_;
    int old_{0};
};

TimelapseSettings pairSettings()
{
    TimelapseSettings s = defaultTimelapseSettings(TimelapsePreset::Planet);
    s.intervalSeconds = 40;
    s.captureWindowSeconds = 10;
    s.keepPercent = 50;
    s.longExposureSeconds = kLong;
    s.longWindowSeconds = 15;
    return s;
}

TimelapseSession::Config configFor(const QString& folder, const TimelapseSettings& settings, SimulatedTimeCamera& camera)
{
    TimelapseSession::Config config;
    config.timelapsesRoot = folder;
    config.settings = settings;
    config.memory = MemoryBudget(256ULL * 1024 * 1024);
    config.stream.camera = "TEST camera";
    config.stream.exposure = "10000 us";
    config.stream.gain = "32";
    config.stream.liveExposureSeconds = kShort;
    config.requestExposure = [&camera](double seconds) { return camera.request(seconds); };
    return config;
}

QStringList stacksIn(const QString& session, const QString& folder)
{
    QStringList out;
    const QDir dir(QDir(session).filePath(folder));
    for (const QString& name : dir.entryList({"*.fits"}, QDir::Files, QDir::Name)) out << dir.filePath(name);
    return out;
}

QStringList logLines(const QString& session, const QString& start)
{
    QFile file(QDir(session).filePath("timelapse.txt"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(file.readAll()).split('\n').filter(QRegularExpression("^" + start));
}

float at(const FitsImage& image, int x, int y) { return image.pixels[static_cast<size_t>(y) * image.width + x]; }

// Every stack of a folder shows its own exposure and nothing of the other one.
void checkStacks(const QString& session, const QString& folder, int count, double exposure)
{
    const QStringList files = stacksIn(session, folder);
    QCOMPARE(files.size(), count);
    for (const QString& path : files)
    {
        FitsImage image;
        QString error;
        QVERIFY2(readFitsFloat(path, image, error), qPrintable(error));
        QVERIFY2(std::abs(image.meta.exptimeSeconds - exposure) < 1e-6, qPrintable(path));
        QVERIFY(image.meta.hasGain && image.meta.gain == 32);
        const double planet = at(image, 48, 48), moon = at(image, 78, 60);
        const QString what = QString("%1: planet %2, moon %3").arg(path).arg(planet).arg(moon);
        if (exposure > 0.1) QVERIFY2(planet > 0.999 && moon > 0.1, qPrintable(what));
        else QVERIFY2(planet > 0.55 && planet < 0.63 && moon < 0.03, qPrintable(what));
        QVERIFY(std::abs(image.meta.shiftX) < 1.1 && std::abs(image.meta.shiftY) < 1.1);
    }
}

} // namespace

// Feature-141, part B: a short and a long exposure in each interval of a planet's time-lapse.
class TwoExposureTests : public QObject
{
    Q_OBJECT
private slots:
    void eachBurstHasItsTime()
    {
        TimelapseSettings s = pairSettings();
        s.captureWindowSeconds = 15;
        s.longWindowSeconds = 20;
        QVERIFY(std::abs(s.shortestInterval() - 42.4) < 1e-9);
        QVERIFY(!s.valid()); // 40 s
        s.intervalSeconds = 42.4;
        QVERIFY(s.valid());
        s.intervalSeconds = 60;
        const BurstSlot second = burstSlot(s, 2), moons = burstSlot(s, 3);
        QCOMPARE(second.period, 1);
        QVERIFY(!second.longExposure && moons.longExposure && moons.period == 1);
        QCOMPARE(second.start, 60.0);
        QCOMPARE(second.end, 75.0);
        QCOMPARE(moons.start, 78.7);
        QCOMPARE(moons.end, 98.7);
        QCOMPARE(burstSlotDue(s, 59.9), 1);
        QCOMPARE(burstSlotDue(s, 60.0), 2);
        QCOMPARE(burstSlotDue(s, 78.6), 2);
        QCOMPARE(burstSlotDue(s, 78.7), 3);

        // One exposure: one burst in each interval, as before.
        TimelapseSettings one = s;
        one.longExposureSeconds = 0;
        QCOMPARE(one.shortestInterval(), 15.0);
        QCOMPARE(burstSlotDue(one, 125.0), 2);
        QCOMPARE(burstSlot(one, 2).period, 2);
        QCOMPARE(burstSlot(one, 2).end, 135.0);

        for (const auto& spoil : std::vector<std::function<void(TimelapseSettings&)>>{
                 [](auto& x) { x.preset = TimelapsePreset::Moon; }, [](auto& x) { x.preset = TimelapsePreset::FixedCamera; },
                 [](auto& x) { x.watchTransits = true; }, [](auto& x) { x.saveRawSer = true; },
                 [](auto& x) { x.longExposureSeconds = 1.0; }, [](auto& x) { x.longWindowSeconds = 0; }})
        {
            TimelapseSettings bad = s;
            spoil(bad);
            QVERIFY(!bad.valid());
        }
    }

    void shortAndLongBurstsTakeTurns()
    {
        QTemporaryDir dir;
        QObject context;
        SimulatedTimeCamera camera;
        TimelapseSettings settings = pairSettings();
        settings.stopKind = StopConditionKind::StackCount;
        settings.targetStacks = 3;
        TimelapseSession session(&context, configFor(dir.path(), settings, camera));
        QVERIFY2(session.valid(), qPrintable(session.initError()));
        camera.session = &session;
        camera.runUntil(200);
        session.waitFinished();

        // It ends with the third pair, not with the third short stack.
        const TimelapseStatus status = session.status();
        QCOMPARE(status.stopReason, QString("target stack count reached"));
        QCOMPARE(status.stacksCompleted, 3);
        QCOMPARE(status.longStacksCompleted, 3);
        QCOMPARE(status.periodsSkipped, 0);
        checkStacks(session.sessionDir(), "stacks", 3, kShort);
        checkStacks(session.sessionDir(), "stacks_long", 3, kLong);
        QVERIFY(camera.asked.size() >= 5);
        for (size_t i = 0; i < camera.asked.size(); ++i) QCOMPARE(camera.asked[i], i % 2 ? kShort : kLong);

        const QStringList stacks = logLines(session.sessionDir(), "stack: ");
        QCOMPARE(stacks.size(), 6);
        for (int i = 0; i < 6; ++i)
        {
            const bool isLong = i % 2;
            QVERIFY2(stacks[i].contains(QString("index=%1 file=%2%3_").arg(i / 2 + 1).arg(isLong ? "stacks_long/" : "").arg(i / 2 + 1, 4, 10, QChar('0'))), qPrintable(stacks[i]));
            QVERIFY2(stacks[i].contains(QString("period=%1 exposure=%2 exptime_s=%3").arg(i / 2).arg(isLong ? "long" : "short").arg(isLong ? "0.9" : "0.01")),
                qPrintable(stacks[i]));
            QVERIFY(!stacks[i].contains("wrong_exposure"));
            // 15 s of 0.9 s: every frame. 10 s of 0.2 s from one to the next: the better half.
            const auto counts = QRegularExpression(" captured=(\\d+) kept=(\\d+)").match(stacks[i]);
            const int captured = counts.captured(1).toInt(), kept = counts.captured(2).toInt();
            if (isLong) QVERIFY2(captured >= 15 && captured <= 17 && kept == captured, qPrintable(stacks[i]));
            else QVERIFY2(captured >= 48 && captured <= 51 && kept == (captured + 1) / 2, qPrintable(stacks[i]));
        }
        QCOMPARE(logLines(session.sessionDir(), "stacks_completed: "), QStringList{"stacks_completed: 3"});
        QCOMPARE(logLines(session.sessionDir(), "long_stacks_completed: "), QStringList{"long_stacks_completed: 3"});
        QCOMPARE(logLines(session.sessionDir(), "long_exposure_seconds: "), QStringList{"long_exposure_seconds: 0.9"});
    }

    // A camera that delivers old frames for longer than expected.
    void framesOfTheOtherExposureAreLeftOut()
    {
        QTemporaryDir dir;
        QObject context;
        SimulatedTimeCamera camera;
        camera.oldFrames = 6; // The settling time covers 3 of 0.9 s.
        TimelapseSession session(&context, configFor(dir.path(), pairSettings(), camera));
        camera.session = &session;
        camera.runUntil(115);
        session.stop("test done");
        session.waitFinished();
        QCOMPARE(session.status().periodsSkipped, 0);
        checkStacks(session.sessionDir(), "stacks", 3, kShort);
        checkStacks(session.sessionDir(), "stacks_long", 3, kLong);
        const QStringList stacks = logLines(session.sessionDir(), "stack: ");
        for (int i = 0; i < stacks.size(); ++i)
        {
            const int wrong = QRegularExpression("wrong_exposure=(\\d+)").match(stacks[i]).captured(1).toInt();
            QVERIFY2(i % 2 ? wrong >= 1 && wrong <= 3 : wrong == 0, qPrintable(stacks[i]));
        }
    }

    // Most of the long burst, or all of it, still has the short exposure: no stack that says otherwise.
    void aBurstWithTheWrongExposureIsNotSaved()
    {
        QTemporaryDir dir;
        QObject context;
        SimulatedTimeCamera camera;
        camera.oldFrames = 18;
        TimelapseSession session(&context, configFor(dir.path(), pairSettings(), camera));
        camera.session = &session;
        camera.runUntil(75);
        session.stop("test done");
        session.waitFinished();
        checkStacks(session.sessionDir(), "stacks", 2, kShort);
        checkStacks(session.sessionDir(), "stacks_long", 0, kLong);
        const QStringList skipped = logLines(session.sessionDir(), "skip ");
        QCOMPARE(skipped.size(), 2);
        for (const QString& line : skipped)
            QVERIFY2(line.contains(" exposure=long ") && line.endsWith("reason=\"brightness does not fit the exposure\""), qPrintable(line));
    }

    void aCameraThatDoesNotAnswerCostsOnlyItsBursts()
    {
        QTemporaryDir dir;
        QObject context;
        SimulatedTimeCamera camera;
        camera.answers = false;
        TimelapseSession session(&context, configFor(dir.path(), pairSettings(), camera));
        camera.session = &session;
        camera.runUntil(41);
        // It is asked again every ten seconds.
        QCOMPARE(camera.asked, (std::vector<double>{kLong, kLong}));
        const QString late = session.status().warningText;
        QVERIFY2(late.contains("1 skipped"), qPrintable(late));
        camera.answers = true;
        camera.runUntil(75);
        session.stop("test done");
        session.waitFinished();
        checkStacks(session.sessionDir(), "stacks", 2, kShort);
        checkStacks(session.sessionDir(), "stacks_long", 1, kLong);
        const QStringList skipped = logLines(session.sessionDir(), "skip ");
        QCOMPARE(skipped.size(), 1);
        QVERIFY2(skipped[0].startsWith("skip period=0 exposure=long ") && skipped[0].endsWith("reason=\"exposure change not finished\""),
            qPrintable(skipped[0]));
    }

    // The last long burst never comes: the time-lapse ends all the same.
    void theStackCountIsReachedWithoutTheLastLongStack()
    {
        QTemporaryDir dir;
        QObject context;
        SimulatedTimeCamera camera;
        camera.answers = false;
        TimelapseSettings settings = pairSettings();
        settings.stopKind = StopConditionKind::StackCount;
        settings.targetStacks = 1;
        TimelapseSession session(&context, configFor(dir.path(), settings, camera));
        camera.session = &session;
        camera.runUntil(200);
        QVERIFY2(camera.now < 41, qPrintable(QString::number(camera.now)));
        session.waitFinished();
        QCOMPARE(session.status().stopReason, QString("target stack count reached"));
        checkStacks(session.sessionDir(), "stacks", 1, kShort);
        checkStacks(session.sessionDir(), "stacks_long", 0, kLong);
    }

    // The first short stack is lost. Its long partner stays and holds the place until the next
    // short one takes over, so that all of them lie on each other.
    void aLostStackLeavesItsPartner()
    {
        QTemporaryDir dir;
        QObject context;
        SimulatedTimeCamera camera;
        TimelapseSession session(&context, configFor(dir.path(), pairSettings(), camera));
        std::atomic<bool> first{true};
        session.setBeforeStackForTests([&first](int) {
            if (first.exchange(false)) throw std::bad_alloc();
        });
        camera.session = &session;
        camera.runUntil(75);
        session.stop("test done");
        session.waitFinished();
        checkStacks(session.sessionDir(), "stacks", 1, kShort);
        checkStacks(session.sessionDir(), "stacks_long", 2, kLong);
        const QStringList skipped = logLines(session.sessionDir(), "skip ");
        QCOMPARE(skipped.size(), 1);
        QVERIFY2(skipped[0].startsWith("skip period=0 exposure=short ") && skipped[0].contains("out of memory while stacking"), qPrintable(skipped[0]));
        const QStringList stacks = logLines(session.sessionDir(), "stack: ");
        QCOMPARE(stacks.size(), 3);
        QVERIFY(stacks[0].contains("index=1 file=stacks_long/0001_") && stacks[0].contains("period=0 exposure=long"));
        QVERIFY(stacks[1].contains("index=1 file=0001_") && stacks[1].contains("period=1 exposure=short"));
        QVERIFY(stacks[2].contains("index=2 file=stacks_long/0002_") && stacks[2].contains("period=1 exposure=long"));
    }

    // Stop in both bursts and in both changes: what was captured is saved, and nothing is mixed.
    void stopAnywhere_data()
    {
        QTest::addColumn<double>("until");
        QTest::addColumn<int>("longStacks");
        QTest::newRow("short burst") << 5.0 << 0;
        QTest::newRow("change to the long exposure") << 12.0 << 0;
        QTest::newRow("long burst") << 24.0 << 1;
        QTest::newRow("change back") << 31.0 << 1;
    }
    void stopAnywhere()
    {
        QFETCH(double, until);
        QFETCH(int, longStacks);
        QTemporaryDir dir;
        QObject context;
        SimulatedTimeCamera camera;
        TimelapseSession session(&context, configFor(dir.path(), pairSettings(), camera));
        camera.session = &session;
        camera.runUntil(until);
        session.stop("test done");
        session.waitFinished();
        checkStacks(session.sessionDir(), "stacks", 1, kShort);
        checkStacks(session.sessionDir(), "stacks_long", longStacks, kLong);
        QCOMPARE(session.status().periodsSkipped, 0);
    }

    // The same through the program: a camera, its worker, Session and the time-lapse.
    void theCameraGetsItsOwnExposureBack()
    {
        QTemporaryDir dir;
        QObject context;
        auto api = std::make_shared<FakeZwoApi>();
        api->camera.width = api->camera.height = kSide;
        api->settings.width = api->settings.height = kSide;
        api->settings.format = PixelFormat::Mono8;
        const auto cameraExposure = [api] {
            for (const auto& control : api->caps)
                if (control.kind == ZwoControl::Exposure) return static_cast<double>(control.value) / 1e6;
            return 0.0;
        };
        api->setControl(0, ZwoControl::Exposure, 10'000);
        // 60 ms are the long exposure here, so that the test is short. The picture is that of 0.9 s.
        api->customFrame = [cameraExposure, n = uint64_t{0}](std::span<uint8_t> out, int, int, PixelFormat) mutable {
            const auto& picture = scene(cameraExposure() > 0.05 ? kLong : kShort, ++n);
            std::copy(picture.begin(), picture.end(), out.begin());
        };
        const auto profile = ZwoSource::inspect(api, 0);
        std::optional<TimelapseFinishResult> finished;
        int readbacks = 0;
        Session::Notifications notices;
        notices.timeLapseFinished = [&](const TimelapseFinishResult& result) { finished = result; };
        notices.cameraSettingsChanged = [&] { ++readbacks; };
        Session session(&context, dir.path(), std::move(notices));
        session.setSource(std::make_unique<ZwoSource>(api, profile, profile.current));
        QString error;
        QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(session.acquiredFrames() >= 4, 3000);

        TimelapseSettings settings = pairSettings();
        settings.captureWindowSeconds = settings.longWindowSeconds = 0.4;
        settings.longExposureSeconds = 0.06;
        settings.intervalSeconds = 3.3;
        TimelapseSettings shorter = settings;
        shorter.longExposureSeconds = 0.01;
        QVERIFY(!session.startTimeLapse(shorter, error));
        QVERIFY2(error.contains("at least three times the exposure of the camera"), qPrintable(error));
        error.clear();

        QVERIFY2(session.startTimeLapse(settings, error), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(session.timeLapseStatus().longStacksCompleted >= 1, 8000);
        QTRY_VERIFY_WITH_TIMEOUT(session.timeLapseStatus().stacksCompleted >= 2, 8000);
        // Stop while the long exposure is on.
        QTRY_VERIFY_WITH_TIMEOUT(session.streamInfo().liveExposureSeconds > 0.05, 8000);
        QCOMPARE(readbacks, 0); // The camera panel never sees the long exposure.
        session.stopTimeLapse("test done");
        QTRY_VERIFY_WITH_TIMEOUT(finished.has_value(), 8000);
        QTRY_COMPARE_WITH_TIMEOUT(session.streamInfo().liveExposureSeconds, 0.01, 3000);
        QTRY_VERIFY_WITH_TIMEOUT(session.finishingWork().isEmpty(), 3000);
        QCOMPARE(cameraExposure(), 0.01);
        QCOMPARE(api->starts.load(), 1);
        QVERIFY(!session.sourceFinished());

        FitsMetadata meta;
        int width = 0, height = 0, channels = 0;
        for (const auto& [folder, exposure] : {std::pair{"stacks", 0.01}, std::pair{"stacks_long", 0.06}})
        {
            const QStringList files = stacksIn(finished->sessionDir, folder);
            QVERIFY(!files.isEmpty());
            for (const QString& path : files)
            {
                QVERIFY2(readFitsMetadata(path, meta, width, height, channels, error), qPrintable(error));
                QVERIFY(std::abs(meta.exptimeSeconds - exposure) < 1e-6);
            }
        }

        // Unplugged during the long exposure: the capture ends, and the next start has the observer's settings.
        QVERIFY2(session.startTimeLapse(settings, error), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(session.streamInfo().liveExposureSeconds > 0.05, 8000);
        api->connected = false;
        QTRY_VERIFY_WITH_TIMEOUT(session.sourceFinished(), 3000);
        session.stop("unplugged");
        session.waitTimeLapseFinished();
        QTRY_VERIFY_WITH_TIMEOUT(session.finishingWork().isEmpty(), 5000);
        api->connected = true;
        QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
        QCOMPARE(session.streamInfo().liveExposureSeconds, 0.01);
        session.stop();
    }
};

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    TwoExposureTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "two_exposure_tests.moc"
