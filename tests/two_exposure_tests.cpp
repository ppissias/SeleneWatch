#include "autotune/planet_exposure.h"
#include "cameras/zwo_source.h"
#include "session/session.h"
#include "timelapse/combine_exposures.h"
#include "timelapse/fits_io.h"
#include "timelapse/timelapse_session.h"
#include "timelapse/timelapse_settings.h"

#include "drawn_planet.h"
#include "fake_zwo_api.h"

#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMap>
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
#include <random>
#include <thread>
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

// A camera in real time that has just left the long exposure: it has reported the short one,
// and for a while it still delivers frames that it took before.
class JustChangedCamera final : public FrameSource
{
public:
    static constexpr std::chrono::milliseconds kOld{400}, kSettling{700};
    ~JustChangedCamera() override { stop(); }
    bool open(std::string&) override { return true; }
    [[nodiscard]] StreamInfo streamInfo() const override
    {
        StreamInfo info;
        info.camera = "TEST camera";
        info.exposure = "10000 us";
        info.gain = "32";
        info.liveExposureSeconds = kShort;
        return info;
    }
    [[nodiscard]] bool acceptsExposure(double) const override { return true; }
    void requestExposure(double) override {}
    void start(FrameSourceListener& listener) override
    {
        thread_ = std::jthread([this, &listener](std::stop_token stop) {
            std::optional<std::chrono::steady_clock::time_point> changedAt;
            for (uint64_t index = 1; !stop.stop_requested(); ++index)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds{10});
                const auto now = std::chrono::steady_clock::now();
                if (change.exchange(false))
                {
                    changedAt = now;
                    listener.onSettingsChanged(streamInfo(), kSettling);
                    changed = true;
                }
                auto frame = std::make_shared<Frame>();
                frame->width = frame->height = kSide;
                frame->frameIndex = index;
                frame->steadyTimestamp = now;
                frame->timestamp = std::chrono::system_clock::now();
                const auto& picture = scene(changedAt && now < *changedAt + kOld ? kLong : kShort, index);
                frame->data.assign(picture.begin(), picture.end());
                listener.onFrame(std::move(frame));
            }
        });
    }
    void stop() override
    {
        thread_.request_stop();
        if (thread_.joinable()) thread_.join();
    }
    std::atomic_bool change{false}, changed{false};

private:
    std::jthread thread_;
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

// A captured session as files: a planet, a faint moon and one that burns out in the long
// exposure, 20 times as long. The planet stands in the middle of the picture.
constexpr double kRatio = 20;
const std::vector<DrawnMoon> kMoons{{32, 10, 0.02}, {-30, -14, 1.5}};
constexpr double kSkyShort = 0.02, kSkyLong = 0.05;

FitsImage drawnStack(double exposureTimes, double sky, double fwhm, int channels = 1, double noise = 0.0004)
{
    std::vector<DrawnMoon> moons = kMoons;
    for (DrawnMoon& moon : moons) moon.light *= exposureTimes;
    FitsImage image = drawnPlanet(120, 60, 60, 8, fwhm, 0.6 * exposureTimes, moons, sky, noise);
    // A colour camera: green is weaker, blue has another sky.
    const std::vector<float> one = image.pixels;
    for (int c = 1; c < channels; ++c)
        for (const float v : one) image.pixels.push_back(static_cast<float>(c == 1 ? sky + 0.8 * (v - sky) : v + 0.03));
    image.channels = channels;
    image.meta.targetPreset = "Planet";
    image.meta.gain = 32;
    image.meta.hasGain = true;
    image.meta.qualityScore = 0.5;
    image.meta.validArea = QRect(3, 2, 114, 115);
    return image;
}

struct LoggedPair { int period; bool hasShort, hasLong; };

void writeSession(const QString& folder, const std::vector<LoggedPair>& pairs, int channels = 1)
{
    const auto start = std::chrono::sys_days{std::chrono::year{2026} / 12 / 31} + std::chrono::hours{20};
    QString log = "preset: Planet\ninterval_seconds: 60\nstacks_completed: 9\nlong_stacks_completed: 9\ncommon_overlap: x=0 y=0 width=120 height=120\n"
        "skip period=7 utc=x reason=\"window missed\"\n";
    for (const LoggedPair& pair : pairs)
        for (const bool isLong : {false, true})
        {
            if (!(isLong ? pair.hasLong : pair.hasShort)) continue;
            // The seeing differs from burst to burst.
            FitsImage stack = drawnStack(isLong ? kRatio : 1, isLong ? kSkyLong : kSkyShort, 3 + 0.1 * (pair.period % 3), channels);
            stack.meta.exptimeSeconds = isLong ? 0.2 : 0.01;
            stack.meta.dateObs = start + std::chrono::seconds{60 * pair.period + (isLong ? 20 : 0)};
            stack.meta.dateEnd = stack.meta.dateObs + std::chrono::seconds{15};
            stack.meta.framesKept = isLong ? 80 : 150;
            if (isLong) stack.meta.validArea = QRect(0, 0, 118, 120);
            const QString name = QString("%1_x.fits").arg(pair.period + 1, 4, 10, QChar('0'));
            const QString file = (isLong ? "stacks_long/" : "") + name;
            QString error;
            QVERIFY2(writeFitsFloat(QDir(folder).filePath(isLong ? file : "stacks/" + name), stack, error), qPrintable(error));
            log += QString("stack: index=1 file=%1 start=S%2 end=E%2 captured=200 kept=%3 quality=0.5 dx=0.00 dy=0.00 rot_deg=0.000 proc_s=0.1 "
                "burst_alignment=\"single shift\" period=%4 exposure=%5 exptime_s=%6\n").arg(file).arg(isLong ? 2 : 1).arg(stack.meta.framesKept)
                .arg(pair.period).arg(isLong ? "long" : "short").arg(stack.meta.exptimeSeconds);
        }
    QFile file(QDir(folder).filePath("timelapse.txt"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(log.toUtf8());
}

QMap<QString, QByteArray> everyFile(const QString& folder)
{
    QMap<QString, QByteArray> out;
    QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        QFile file(it.next());
        if (file.open(QIODevice::ReadOnly)) out[QDir(folder).relativeFilePath(file.fileName())] = file.readAll();
    }
    return out;
}

// The light of a moon, against the mean of the ring around it. (A middle value would shift with the
// noise, because the planet's glow slopes through the ring.)
double lightOf(const FitsImage& image, double x, double y, int channel = 0)
{
    double moon = 0, ring = 0;
    int moonPixels = 0, ringPixels = 0;
    for (int v = 0; v < image.height; ++v)
        for (int u = 0; u < image.width; ++u)
        {
            const double away = std::hypot(u - x, v - y);
            const double value = image.pixels[(static_cast<size_t>(channel) * image.height + v) * image.width + u];
            if (away < 6) { moon += value; ++moonPixels; }
            else if (away >= 8 && away < 12) { ring += value; ++ringPixels; }
        }
    return moon - ring / ringPixels * moonPixels;
}

// Frames as a camera with 12 bits delivers them: a drawn picture and new noise in each.
// The numbers are shares of the range. fixedNoise is the same in every frame.
struct CameraNoise { double changing, fixed; };
std::vector<FramePtr> framesOf(const FitsImage& picture, int count, CameraNoise noise, PixelFormat format, BayerPattern bayer = BayerPattern::None)
{
    std::mt19937 random(5);
    std::normal_distribution<double> unit(0.0, 1.0);
    std::vector<double> pattern(picture.pixels.size());
    for (double& p : pattern) p = noise.fixed * unit(random);
    const int channels = format == PixelFormat::RGB888 ? 3 : 1;
    std::vector<FramePtr> out;
    for (int n = 0; n < count; ++n)
    {
        auto frame = std::make_shared<Frame>();
        frame->width = picture.width;
        frame->height = picture.height;
        frame->format = format;
        frame->bayer = bayer;
        frame->significantBits = format == PixelFormat::Mono16 ? 12 : 8;
        frame->alignment = BitAlignment::High;
        frame->data.resize(frameBytes(frame->width, frame->height, format));
        for (size_t i = 0; i < picture.pixels.size(); ++i)
        {
            // The red and blue pixels of a colour camera get half of the light.
            const bool green = bayer == BayerPattern::None || ((i % picture.width) + (i / picture.width)) % 2 == 1;
            for (int c = 0; c < channels; ++c)
            {
                const double value = std::clamp((green ? 1.0 : 0.5) * picture.pixels[i] + pattern[i] + noise.changing * unit(random), 0.0, 1.0);
                if (format == PixelFormat::Mono16)
                    reinterpret_cast<uint16_t*>(frame->data.data())[i] = static_cast<uint16_t>(std::lround(value * 4095) << 4);
                else frame->data[i * channels + c] = static_cast<uint8_t>(std::lround(value * 255));
            }
        }
        out.push_back(frame);
    }
    return out;
}

// The planet in the middle and one spot at (92, 70).
FitsImage planetAndSpot(double planet, double spot, double sky = 0.03) { return drawnPlanet(120, 60, 60, 8, 3, planet, {{32, 10, spot}}, sky, 0); }

SpotExposure spotIn(const std::vector<FramePtr>& frames, double x, double y, double seconds, const LongBurstPlan& plan = {})
{
    SpotMeasurement spot(x, y);
    for (const FramePtr& frame : frames)
        if (!spot.add(*frame)) qFatal("the spot could not be measured");
    return spot.result(seconds, plan).value();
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

    // Step 5: the planet and what is burnt out from the short stack, the rest from the long one.
    void bothExposuresBecomeOnePicture_data()
    {
        QTest::addColumn<int>("channels");
        QTest::newRow("mono") << 1;
        QTest::newRow("colour") << 3;
    }
    void bothExposuresBecomeOnePicture()
    {
        QFETCH(int, channels);
        QTemporaryDir dir;
        const QString session = QDir(dir.path()).filePath("20261231-200000-000");
        QVERIFY(QDir().mkpath(session));
        writeSession(session, {{0, true, true}, {1, true, false}, {2, true, true}, {3, false, true}, {4, true, true}}, channels);
        if (QTest::currentTestFailed()) return;
        const auto before = everyFile(session);
        QVERIFY2(combineObstacle(session).isEmpty(), qPrintable(combineObstacle(session)));
        int last = 0;
        const CombineResult made = combineExposures(session, [&](int done, int total) { QVERIFY(done >= last && done <= total); last = done; });
        QVERIFY2(made.ok, qPrintable(made.error));
        QCOMPARE(everyFile(session), before);
        QCOMPARE(made.stacks, 3);
        QCOMPARE(made.leftOut, (QStringList{"period 1: no long stack", "period 3: no short stack"}));
        QCOMPARE(QFileInfo(made.folder).fileName(), QFileInfo(session).fileName() + "_combined");
        QCOMPARE(QDir(made.folder + "/stacks").entryList({"*.fits"}, QDir::Files, QDir::Name), (QStringList{"0001_x.fits", "0003_x.fits", "0005_x.fits"}));

        for (const int period : {0, 2, 4})
        {
            FitsImage joined, planet;
            QString error;
            const QString name = QString("stacks/%1_x.fits").arg(period + 1, 4, 10, QChar('0'));
            QVERIFY2(readFitsFloat(QDir(made.folder).filePath(name), joined, error), qPrintable(error));
            QVERIFY2(readFitsFloat(QDir(session).filePath(name), planet, error), qPrintable(error));
            QCOMPARE(joined.channels, channels);
            // What a camera without noise and in which nothing burns out would show.
            const FitsImage perfect = drawnStack(1, kSkyShort, 3 + 0.1 * (period % 3), channels, 0);
            for (int c = 0; c < channels; ++c)
            {
                const size_t start = static_cast<size_t>(c) * 120 * 120;
                double worst = 0;
                for (int y = 0; y < 120; ++y)
                    for (int x = 0; x < 120; ++x)
                    {
                        const size_t i = start + static_cast<size_t>(y) * 120 + x;
                        if (std::hypot(x - 60, y - 60) < 8) QCOMPARE(joined.pixels[i], planet.pixels[i]);
                        worst = std::max(worst, std::abs(static_cast<double>(joined.pixels[i]) - perfect.pixels[i]));
                    }
                // Far from the planet, the noise is that of the long stack, 20 times less than 0.0004.
                double noise = 0;
                for (int i = 0; i < 400; ++i)
                {
                    const size_t pixel = start + static_cast<size_t>(90 + i / 20) * 120 + 50 + i % 20;
                    noise += std::pow(static_cast<double>(joined.pixels[pixel]) - perfect.pixels[pixel], 2) / 400;
                }
                QVERIFY2(std::sqrt(noise) < 0.00004, qPrintable(QString::number(std::sqrt(noise))));
                // The noise of the short stack is 0.0004: no step anywhere.
                QVERIFY2(worst < 0.0025, qPrintable(QString("channel %1: %2").arg(c).arg(worst)));
                for (const DrawnMoon& moon : kMoons)
                {
                    const double got = lightOf(joined, 60 + moon.dx, 60 + moon.dy, c), right = lightOf(perfect, 60 + moon.dx, 60 + moon.dy, c);
                    QVERIFY2(std::abs(got / right - 1) < 0.03, qPrintable(QString("moon of %1: %2 instead of %3").arg(moon.light).arg(got).arg(right)));
                }
            }
            // The header is that of the short stack, and names the long one.
            const FitsMetadata& meta = joined.meta;
            QVERIFY(meta.dateObs == planet.meta.dateObs && meta.dateEnd == planet.meta.dateEnd && meta.gain == 32 && meta.qualityScore == 0.5);
            QCOMPARE(meta.exptimeSeconds, 0.01);
            QCOMPARE(meta.framesKept, uint64_t{150});
            QCOMPARE(meta.validArea, std::optional(QRect(3, 2, 114, 115) & QRect(0, 0, 118, 120)));
            QVERIFY(meta.joined);
            QCOMPARE(QString::fromStdString(meta.joined->shortFile), name);
            QCOMPARE(QString::fromStdString(meta.joined->longFile), QString(name).replace("stacks/", "stacks_long/"));
            QVERIFY(meta.joined->longDateObs == planet.meta.dateObs + std::chrono::seconds{20});
            QCOMPARE(meta.joined->longExptimeSeconds, 0.2);
            QCOMPARE(meta.joined->longFramesKept, uint64_t{80});
        }

        QCOMPARE(logLines(made.folder, "combined_from: "), QStringList{"combined_from: 20261231-200000-000 (short and long exposures)"});
        QCOMPARE(logLines(made.folder, "stacks_completed: "), QStringList{"stacks_completed: 3"});
        QCOMPARE(logLines(made.folder, "long_stacks_completed: "), QStringList{});
        QCOMPARE(logLines(made.folder, "common_overlap: "), QStringList{"common_overlap: x=3 y=2 width=114 height=115"});
        QCOMPARE(logLines(made.folder, "skip ").size(), 1);
        QCOMPARE(logLines(made.folder, "not_combined: "), (QStringList{"not_combined: period 1: no long stack", "not_combined: period 3: no short stack"}));
        const QStringList stacks = logLines(made.folder, "stack: ");
        QCOMPARE(stacks.size(), 3);
        QVERIFY2(stacks[1].contains("file=0003_x.fits start=S1") && stacks[1].contains("period=2 exposure=combined exptime_s=0.01 ")
            && stacks[1].endsWith("long_file=stacks_long/0003_x.fits long_start=S2 long_end=E2 long_kept=80 long_exptime_s=0.2"), qPrintable(stacks[1]));
        // The new session has one exposure, and is not offered for combining again.
        QVERIFY(!combineObstacle(made.folder).isEmpty());

        // Cancelling, at the start or while files are written, leaves no folder behind.
        const auto folders = [&] { return QDir(dir.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(); };
        const auto had = folders();
        for (const int from : {0, 4})
        {
            std::atomic<bool> cancel{false};
            QCOMPARE(combineExposures(session, [&](int done, int) { if (done >= from) cancel = true; }, &cancel).error, QString("cancelled"));
            QCOMPARE(folders(), had);
        }
    }

    // The planet is taken from the short, sharp stacks also when the long exposure does not burn it out.
    void aPlanetThatDoesNotBurnOutStaysSharp()
    {
        QTemporaryDir dir;
        const QString session = QDir(dir.path()).filePath("dim");
        QVERIFY(QDir().mkpath(session));
        writeSession(session, {{0, true, true}});
        if (QTest::currentTestFailed()) return;
        QString error;
        FitsImage dim = drawnPlanet(120, 60, 60, 8, 5, 0.5, {}, kSkyLong), sharp, joined;
        dim.meta.exptimeSeconds = 0.2;
        QVERIFY(writeFitsFloat(session + "/stacks_long/0001_x.fits", dim, error));
        const CombineResult made = combineExposures(session);
        QVERIFY2(made.ok, qPrintable(made.error));
        QVERIFY(readFitsFloat(session + "/stacks/0001_x.fits", sharp, error) && readFitsFloat(made.folder + "/stacks/0001_x.fits", joined, error));
        for (int x = 53; x <= 67; ++x) QCOMPARE(at(joined, x, 60), at(sharp, x, 60));
    }

    // From the camera to the joined picture.
    void aCapturedSessionCanBeCombined()
    {
        QTemporaryDir dir;
        QObject context;
        SimulatedTimeCamera camera;
        TimelapseSession session(&context, configFor(dir.path(), pairSettings(), camera));
        camera.session = &session;
        camera.runUntil(115);
        session.stop("test done");
        session.waitFinished();
        const CombineResult made = combineExposures(session.sessionDir());
        QVERIFY2(made.ok && made.leftOut.isEmpty(), qPrintable(made.error + made.leftOut.join('\n')));
        QCOMPARE(made.stacks, 3);
        for (const QString& path : stacksIn(made.folder, "stacks"))
        {
            FitsImage joined;
            QString error;
            QVERIFY2(readFitsFloat(path, joined, error), qPrintable(error));
            QVERIFY(at(joined, 48, 48) > 0.55 && at(joined, 48, 48) < 0.63);
            // The moon has 0.02 of light.
            const double moon = lightOf(joined, 78, 60);
            QVERIFY2(moon > 0.016 && moon < 0.025, qPrintable(QString::number(moon)));
        }
    }

    // Step 6, the helper: the planet's brightest part, and the exposure for 70%.
    void theHelperMeasuresThePlanet_data()
    {
        QTest::addColumn<PixelFormat>("format");
        QTest::addColumn<BayerPattern>("bayer");
        QTest::newRow("mono, 12 bits") << PixelFormat::Mono16 << BayerPattern::None;
        QTest::newRow("mono, 8 bits") << PixelFormat::Mono8 << BayerPattern::None;
        QTest::newRow("raw colour") << PixelFormat::Mono16 << BayerPattern::GRBG;
        QTest::newRow("RGB") << PixelFormat::RGB888 << BayerPattern::None;
    }
    void theHelperMeasuresThePlanet()
    {
        QFETCH(PixelFormat, format);
        QFETCH(BayerPattern, bayer);
        const CameraNoise noise{0.008, 0.001};
        const auto measured = [&](double level) { return measurePlanet(*framesOf(planetAndSpot(level, 0.5), 1, noise, format, bayer).front(), 0.01); };
        for (const double level : {0.15, 0.4, 0.6})
        {
            const auto planet = measured(level);
            QVERIFY(planet && !planet->burntOut);
            QVERIFY2(std::abs(planet->level - level - 0.03) < 0.03, qPrintable(QString("%1: %2").arg(level).arg(planet->level)));
            // With the exposure it names, the planet has about 70%. The aim is 50 to 75%.
            const auto aimed = measured(level * planet->secondsForAim / 0.01);
            QVERIFY2(aimed && std::abs(aimed->level - PlanetExposure::kAim) < 0.05, qPrintable(QString("%1: %2").arg(level).arg(aimed->level)));
        }
        const auto burnt = measured(3);
        QVERIFY(burnt && burnt->burntOut);
        QCOMPARE(burnt->secondsForAim, 0.005);
        // No planet: only noise, or one hot pixel.
        QVERIFY(!measurePlanet(*framesOf(drawnPlanet(120, 60, 60, 0.4, 3, 0, {}, 0.03, 0), 1, noise, format, bayer).front(), 0.01));
    }

    void theHelperJudgesASpot_data()
    {
        QTest::addColumn<PixelFormat>("format");
        QTest::addColumn<BayerPattern>("bayer");
        QTest::newRow("mono, 12 bits") << PixelFormat::Mono16 << BayerPattern::None;
        QTest::newRow("raw colour") << PixelFormat::Mono16 << BayerPattern::RGGB;
        QTest::newRow("RGB") << PixelFormat::RGB888 << BayerPattern::None;
    }
    void theHelperJudgesASpot()
    {
        using State = SpotExposure::State;
        QFETCH(PixelFormat, format);
        QFETCH(BayerPattern, bayer);
        const CameraNoise noise{0.008, 0.001};
        const LongBurstPlan plan; // 20 s
        QCOMPARE(plan.frames(0.2), 100.0);
        QCOMPARE(plan.frames(0.01), 200.0);

        // Burnt out: named, with a shorter exposure. The click is two pixels beside it.
        const SpotExposure bright = spotIn(framesOf(planetAndSpot(12, 60), 10, noise, format, bayer), 94, 69, 0.2, plan);
        QCOMPARE(bright.state, State::BurntOut);
        QCOMPARE(bright.secondsToTry, 0.1);

        // Clear, although it fills only a few percent of the range, and the click is not exact.
        const SpotExposure clear = spotIn(framesOf(planetAndSpot(12, 0.4), 10, noise, format, bayer), 89, 72, 0.2, plan);
        QVERIFY2(clear.state == State::Clear, qPrintable(QString::number(clear.signalToNoise)));
        QVERIFY2(std::hypot(clear.x - 92, clear.y - 70) < 2.1, qPrintable(QString("%1, %2").arg(clear.x).arg(clear.y)));

        // The number is what a real stack of these frames has. Measured in stacks of 100 frames, without the camera's pattern.
        if (bayer == BayerPattern::None && format == PixelFormat::Mono16)
        {
            const SpotExposure faint = spotIn(framesOf(planetAndSpot(12, 0.1), 40, {0.008, 0}, format), 92, 70, 0.2, plan);
            const double noiseInStack = 0.008 / std::sqrt(100.0);
            double best = 0;
            const FitsImage drawn = planetAndSpot(0, 0.1, 0);
            for (const double radius : {1.5, 2.5, 3.5, 5.0})
            {
                double light = 0;
                int pixels = 0;
                for (int v = -5; v <= 5; ++v)
                    for (int u = -5; u <= 5; ++u)
                        if (std::hypot(u, v) <= radius) { light += at(drawn, 92 + u, 70 + v); ++pixels; }
                best = std::max(best, light / std::sqrt(pixels) / noiseInStack);
            }
            QVERIFY2(std::abs(faint.signalToNoise / best - 1) < 0.25, qPrintable(QString("%1 instead of %2").arg(faint.signalToNoise).arg(best)));
        }

        // Too faint: with the exposure it names, the spot is clear.
        const double faintLight = format == PixelFormat::RGB888 ? 0.030 : bayer == BayerPattern::None ? 0.070 : 0.100;
        const SpotExposure faint = spotIn(framesOf(planetAndSpot(3, faintLight), 60, noise, format, bayer), 92, 70, 0.05, plan);
        QVERIFY2(faint.state == State::TooFaint && faint.secondsToTry > 0.05 && faint.secondsToTry <= 0.9,
            qPrintable(QString("state %1, S/N %2, %3 s").arg(int(faint.state)).arg(faint.signalToNoise).arg(faint.secondsToTry)));
        const double times = faint.secondsToTry / 0.05;
        const SpotExposure longer = spotIn(framesOf(planetAndSpot(3 * times, faintLight * times), 30, noise, format, bayer), 92, 70, faint.secondsToTry, plan);
        QVERIFY2(longer.state == State::Clear, qPrintable(QString::number(longer.signalToNoise)));

        // Nothing there, and nothing to measure.
        const SpotExposure nothing = spotIn(framesOf(planetAndSpot(12, 0), 10, noise, format, bayer), 92, 70, 0.2, plan);
        QVERIFY2(nothing.state == State::Nothing, qPrintable(QString("state %1, S/N %2").arg(int(nothing.state)).arg(nothing.signalToNoise)));
        SpotMeasurement early(92, 70);
        QVERIFY(early.add(*framesOf(planetAndSpot(12, 0.4), 1, noise, format, bayer).front()) && !early.result(0.2, plan));
        QVERIFY(!early.add(*framesOf(drawnPlanet(90, 45, 45, 8, 3, 1), 1, noise, format, bayer).front()));
        // A click in the corner is harmless.
        (void)spotIn(framesOf(planetAndSpot(12, 0.4), 3, noise, format, bayer), 0, 119, 0.2, plan);
    }

    // Many faint spots: how often a clear one is called too faint, and the other way round.
    void theHelperIsRarelyWrong()
    {
        const LongBurstPlan plan;
        int wrong = 0, clearOnes = 0;
        for (int i = 0; i < 40; ++i)
        {
            FitsImage picture = drawnPlanet(120, 60, 60, 8, 3, 12, {{32, 10, 0.05 + 0.01 * i}}, 0.03, 0.0);
            std::mt19937 random(static_cast<unsigned>(100 + i));
            std::normal_distribution<float> pattern(0.f, 0.001f);
            for (float& p : picture.pixels) p += pattern(random);
            const SpotExposure spot = spotIn(framesOf(picture, 8, {0.008, 0}, PixelFormat::Mono16), 92, 70, 0.2, plan);
            // Its true signal-to-noise: the best of the apertures, as above, with the pattern.
            const FitsImage drawn = drawnPlanet(120, 60, 60, 8, 3, 0, {{32, 10, 0.05 + 0.01 * i}}, 0, 0);
            double best = 0;
            for (const double radius : {1.5, 2.5, 3.5, 5.0})
            {
                double light = 0;
                int pixels = 0;
                for (int v = -5; v <= 5; ++v)
                    for (int u = -5; u <= 5; ++u)
                        if (std::hypot(u, v) <= radius) { light += at(drawn, 92 + u, 70 + v); ++pixels; }
                best = std::max(best, light / std::sqrt(pixels) / std::sqrt(0.001 * 0.001 + 0.008 * 0.008 / 100));
            }
            clearOnes += best >= 10;
            if (best >= 13 && spot.state != SpotExposure::State::Clear) ++wrong;
            if (best < 7.5 && spot.state == SpotExposure::State::Clear) ++wrong;
        }
        QVERIFY2(clearOnes > 5 && clearOnes < 40, qPrintable(QString::number(clearOnes)));
        QVERIFY2(wrong == 0, qPrintable(QString::number(wrong)));
    }

    void theFirstStackWaitsForTheCamera_data()
    {
        QTest::addColumn<bool>("two");
        QTest::newRow("one exposure") << false;
        QTest::newRow("two exposures") << true;
    }
    // Started at once after a change in Preview, as after trying a long exposure.
    void theFirstStackWaitsForTheCamera()
    {
        QFETCH(bool, two);
        QTemporaryDir dir;
        QObject context;
        Session session(&context, dir.path(), {});
        auto source = std::make_unique<JustChangedCamera>();
        JustChangedCamera& camera = *source;
        session.setSource(std::move(source));
        QString error;
        QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(session.acquiredFrames() >= 4, 3000);
        TimelapseSettings settings = pairSettings();
        settings.keepPercent = 100;
        settings.captureWindowSeconds = settings.longWindowSeconds = 0.3;
        settings.intervalSeconds = 10;
        if (!two) settings.longExposureSeconds = 0;
        camera.change = true;
        QTRY_VERIFY_WITH_TIMEOUT(camera.changed.load(), 3000);
        QVERIFY2(session.startTimeLapse(settings, error), qPrintable(error));
        QTRY_VERIFY_WITH_TIMEOUT(session.timeLapseStatus().stacksCompleted >= 1, 8000);
        const QString folder = session.timeLapseStatus().sessionDir;
        session.stopTimeLapse("test done");
        session.waitTimeLapseFinished();
        session.stop();
        checkStacks(folder, "stacks", 1, kShort);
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
