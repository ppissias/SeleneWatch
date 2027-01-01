#include "autotune/planet_exposure.h"
#include "cameras/zwo_source.h"
#include "display/local_lunar_solver.h"
#include "guiding/guider.h"
#include "mounts/ascom_mount.h"
#include "mounts/simulated_mount.h"
#include "recording/event_writer.h"
#include "session/session.h"
#include "simulation/simulated_camera.h"
#include "simulation/telescope_follower.h"
#include "sky/moon_position.h"
#include "timelapse/combine_exposures.h"
#include "timelapse/fits_io.h"

#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtTest/QTest>

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <numbers>
#include <numeric>

namespace {

// The average and the spread of a square of a Mono16 frame, in 8-bit steps.
struct Level
{
    double mean{0}, sigma{0};
};

Level level(const std::vector<uint8_t>& frame, int width, QRect area)
{
    double sum = 0, squares = 0;
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x)
        {
            const size_t at = 2 * (static_cast<size_t>(y) * width + x);
            const double value = (frame[at] | frame[at + 1] << 8) / 256.0;
            sum += value;
            squares += value * value;
        }
    const double count = static_cast<double>(area.width()) * area.height();
    return {sum / count, std::sqrt(std::max(0.0, squares / count - sum / count * sum / count))};
}

// Collects what the camera's source delivers.
class Receiver : public FrameSourceListener
{
public:
    void onFrame(std::shared_ptr<Frame> frame) override { std::lock_guard lock(mutex); frames.push_back(std::move(frame)); }
    void onDiscontinuity() override {}
    void onEnded() override {}
    void onFailed(const std::string& error) override { std::lock_guard lock(mutex); failure = error; }
    size_t count() { std::lock_guard lock(mutex); return frames.size(); }
    std::mutex mutex;
    std::vector<FramePtr> frames;
    std::string failure;
};

} // namespace

// Feature-118: the light, the noise and the timing of the simulated camera, and the
// way its picture follows a mount.
class SimulatedCameraTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void drawingFitsTheSolversMap();
    void lightGrowsWithExposureAndGain();
    void darkSideIsAsInTheClips();
    void moonMovesWithTheMount();
    void phaseChangesTheLitPart();
    void deliversFramesThroughTheRealSource();
    void onlyALateProgramLosesFrames();
    void sensorsFollowTheirData();
    void automaticBoxIsRightWhileTheMoonMoves_data();
    void automaticBoxIsRightWhileTheMoonMoves();
    void refusesRealMounts();
    void guidingFindsTheCameraAndHoldsTheMoon_data();
    void guidingFindsTheCameraAndHoldsTheMoon();
    void twoExposuresOfASmallDiskWhileGuiding();

private:
    using Clock = SimulatedSky::Clock;
    [[nodiscard]] std::unique_ptr<SimulatedSky> sky(const SimulatedSkySettings& settings, const SimulatedSensor& sensor) const;
    [[nodiscard]] std::vector<uint8_t> frame(SimulatedSky& sky, const SimulatedSensor& sensor, SimulatedSky::Exposure exposure) const;
    void save(const std::vector<uint8_t>& frame, const SimulatedSensor& sensor, const QString& name) const;

    std::shared_ptr<LocalLunarSolver> maps_;
    // The 80 mm telescope of 13 December 2026, and its settings of that night.
    SimulatedSkySettings evening_;
    const SimulatedSky::Exposure exposure_{0.033, 82, 8, 1, PixelFormat::Mono16};
};

namespace {

// The Moon turns to us by up to 8 degrees and changes its size, so each day another ground
// lies in a small picture. With a fixed day the tests see the same one every time.
std::chrono::system_clock::time_point evening(std::chrono::year_month_day day) { return std::chrono::sys_days{day} + std::chrono::hours(21); }

} // namespace

void SimulatedCameraTest::initTestCase()
{
    maps_ = std::make_shared<LocalLunarSolver>();
    if (!maps_->loadMaps()) QSKIP("The lunar maps are not in this checkout (data/lunar_atlas)");
    evening_.apertureMm = 80;
    evening_.focalLengthMm = 580;
    // The Moon's axis then lay at -128 degrees in the picture; its angle to north changes.
    evening_.moonMoment = evening(std::chrono::year{2026} / 12 / 13);
    evening_.cameraAngleDeg = -128.3 - topocentricMoon(geocentricMoon(*evening_.moonMoment), 0, 0).northAngleDeg;
    evening_.moonAgeDays = 4.24;
}

std::unique_ptr<SimulatedSky> SimulatedCameraTest::sky(const SimulatedSkySettings& settings, const SimulatedSensor& sensor) const
{
    auto made = std::make_unique<SimulatedSky>(maps_);
    made->setSettings(settings);
    made->setCamera(sensor, {0, 0, sensor.width, sensor.height});
    for (int i = 0; i < 1000 && !made->ready(); ++i) QThread::msleep(10);
    return made;
}

std::vector<uint8_t> SimulatedCameraTest::frame(SimulatedSky& sky, const SimulatedSensor& sensor, SimulatedSky::Exposure exposure) const
{
    std::vector<uint8_t> pixels(frameBytes(sensor.width / exposure.bin, sensor.height / exposure.bin, exposure.format));
    sky.draw(pixels, exposure, Clock::now());
    return pixels;
}

void SimulatedCameraTest::save(const std::vector<uint8_t>& frame, const SimulatedSensor& sensor, const QString& name) const
{
    const QString folder = qEnvironmentVariable("SELENEWATCH_SIMULATED_PICTURES");
    if (folder.isEmpty()) return;
    QImage image(frame.data(), sensor.width, sensor.height, sensor.width * 2, QImage::Format_Grayscale16);
    QVERIFY(image.save(QDir(folder).filePath(name + ".png")));
}

// The picture that the plate solver compares with is the measure for the geometry.
void SimulatedCameraTest::drawingFitsTheSolversMap()
{
    const LunarEphemeris moon = computeLunarEphemeris(std::chrono::system_clock::now());
    for (const int parity : {1, -1})
    {
        constexpr int side = 640;
        const QImage known = QImage::fromData(QByteArray::fromBase64(maps_->renderSyntheticMoonJpeg(moon, 300, side, side, false, 40, parity)))
            .convertToFormat(QImage::Format_Grayscale8);
        QCOMPARE(known.size(), QSize(side, side));
        MoonLight light;
        // Mirroring the finished picture leaves its centre one pixel to the left.
        const double centre = parity > 0 ? side / 2.0 : side / 2.0 - 1;
        QVERIFY(maps_->moonLight(moon, {centre, side / 2.0, 300, 40, parity}, side, side, light));
        // That picture has more contrast on purpose, so only the place of the best match counts.
        const auto match = [&](int dx, int dy) {
            double n = 0, a = 0, b = 0, aa = 0, bb = 0, ab = 0;
            for (int y = 170; y < side - 170; ++y)
                for (int x = 170; x < side - 170; ++x)
                {
                    const double p = known.constScanLine(y)[x], q = light.ground[static_cast<size_t>(y + dy) * side + x + dx];
                    ++n; a += p; b += q; aa += p * p; bb += q * q; ab += p * q;
                }
            return (n * ab - a * b) / std::sqrt((n * aa - a * a) * (n * bb - b * b));
        };
        const double here = match(0, 0);
        QVERIFY2(here > 0.75, qPrintable(QString("parity %1: %2").arg(parity).arg(here)));
        for (const auto [dx, dy] : {std::pair{2, 0}, {-2, 0}, {0, 2}, {0, -2}})
            QVERIFY2(match(dx, dy) < here - 0.02, qPrintable(QString("parity %1: %2, %3").arg(parity).arg(dx).arg(dy)));
    }
}

void SimulatedCameraTest::lightGrowsWithExposureAndGain()
{
    const SimulatedSensor sensor = simulatedAsi120();
    const auto made = sky(evening_, sensor);
    QVERIFY2(made->ready(), made->problem().c_str());
    const double black = 8 * sensor.blackAdcPerOffset / 16;
    SimulatedSky::Exposure exposure = exposure_;
    const auto once = frame(*made, sensor, exposure);
    save(once, sensor, "evening");
    exposure.seconds *= 2;
    const auto twice = frame(*made, sensor, exposure);
    exposure.seconds = exposure_.seconds;
    exposure.gain -= 20 * std::log10(2.0) / sensor.gainDbPerUnit;
    const auto half = frame(*made, sensor, exposure);
    const QRect middle(600, 440, 60, 60);
    const double light = level(once, sensor.width, middle).mean - black;
    QVERIFY(light > 3);
    QVERIFY(std::abs((level(twice, sensor.width, middle).mean - black) / light - 2) < 0.05);
    QVERIFY(std::abs((level(half, sensor.width, middle).mean - black) / light - 0.5) < 0.05);
    // The sunlit part is burnt out at this exposure.
    QCOMPARE(std::ranges::count(once, uint8_t{255}) > 1000, true);
}

// The mean picture of a clip of 13 December 2026: squares of 80 pixels, 8-bit steps.
void SimulatedCameraTest::darkSideIsAsInTheClips()
{
    struct Square { int x, y; double level; };
    constexpr std::array<Square, 10> clip{{{160, 240, 25.8}, {320, 80, 22.4}, {320, 400, 25.5}, {480, 240, 19.2},
        {640, 480, 20.5}, {640, 720, 24.0}, {800, 160, 17.4}, {960, 480, 17.4}, {960, 640, 19.0}, {1120, 320, 16.8}}};
    const SimulatedSensor sensor = simulatedAsi120();
    const auto made = sky(evening_, sensor);
    const auto first = frame(*made, sensor, exposure_), second = frame(*made, sensor, exposure_);
    const double black = 8 * sensor.blackAdcPerOffset / 16;
    double light = 0, real = 0;
    for (const Square& square : clip)
    {
        const double drawn = level(first, sensor.width, {square.x, square.y, 80, 80}).mean;
        QVERIFY2(std::abs((drawn - black) / (square.level - black) - 1) < 0.2,
            qPrintable(QString("%1, %2: %3 against %4").arg(square.x).arg(square.y).arg(drawn).arg(square.level)));
        light += drawn - black;
        real += square.level - black;
    }
    QVERIFY2(std::abs(light / real - 1) < 0.15, qPrintable(QString::number(light / real)));

    // From frame to frame a pixel at level L had a variance of 0.58 L + 0.3 steps.
    std::vector<uint8_t> difference(first.size());
    for (size_t i = 0; i < first.size(); i += 2)
    {
        const int value = 32768 + ((first[i] | first[i + 1] << 8) - (second[i] | second[i + 1] << 8)) / 2;
        difference[i] = static_cast<uint8_t>(value & 255);
        difference[i + 1] = static_cast<uint8_t>(value >> 8);
    }
    for (const Square& square : clip)
    {
        const QRect area(square.x, square.y, 80, 80);
        const double variance = 2 * std::pow(level(difference, sensor.width, area).sigma, 2);
        const double expected = 0.58 * level(first, sensor.width, area).mean + 0.3;
        QVERIFY2(std::abs(variance / expected - 1) < 0.15, qPrintable(QString("%1 against %2").arg(variance).arg(expected)));
    }
}

// North is up: a Moon that is east of the middle stands to the left of it.
void SimulatedCameraTest::moonMovesWithTheMount()
{
    const SimulatedSensor sensor = simulatedAsi120();
    SimulatedSkySettings settings = evening_;
    settings.cameraAngleDeg = 0;
    settings.seeingArcsec = 0;
    settings.noise = 0;
    const double scale = SimulatedSky::arcsecPerPixel(settings, sensor);
    const auto made = sky(settings, sensor);
    const auto still = frame(*made, sensor, exposure_);
    // The second place is far enough for new light, which must fit the old.
    for (const QPoint moved : {QPoint(-40, 25), QPoint(-170, 60)})
    {
        made->setPointing([=] { return MoonOffset{-moved.x() * scale, -moved.y() * scale}; });
        for (int turn = 0; turn < 2; ++turn)
        {
            const auto now = frame(*made, sensor, exposure_);
            double sum = 0;
            for (int y = 300; y < 700; ++y)
                for (int x = 400; x < 800; ++x)
                {
                    const size_t from = 2 * (static_cast<size_t>(y) * sensor.width + x);
                    const size_t to = 2 * (static_cast<size_t>(y + moved.y()) * sensor.width + x + moved.x());
                    sum += std::abs(still[from + 1] - now[to + 1]);
                }
            QVERIFY2(sum / 160000 < 0.6, qPrintable(QString::number(sum / 160000)));
            QThread::msleep(700);
        }
    }
}

void SimulatedCameraTest::phaseChangesTheLitPart()
{
    SimulatedSkySettings settings = evening_;
    settings.moonAgeDays = SimulatedSkySettings::kSynodicDays / 2;
    QVERIFY(SimulatedSky::litShare(settings) > 0.97);
    const SimulatedSensor sensor = simulatedAsi120();
    const auto full = sky(settings, sensor);
    save(frame(*full, sensor, {0.0005, 0, 8, 1, PixelFormat::Mono16}), sensor, "full");
    settings.moonAgeDays = 7.5;
    const auto half = sky(settings, sensor);
    save(frame(*half, sensor, {0.003, 9, 8, 1, PixelFormat::Mono16}), sensor, "half");
    settings.focalLengthMm = 2800;
    settings.apertureMm = 280;
    const auto close = sky(settings, sensor);
    save(frame(*close, sensor, {0.005, 9, 8, 1, PixelFormat::Mono16}), sensor, "close");
}

void SimulatedCameraTest::deliversFramesThroughTheRealSource()
{
    auto shared = std::make_shared<SimulatedSky>(maps_);
    shared->setSettings(evening_);
    auto api = std::make_shared<SimulatedCameraApi>(shared);
    const ZwoProfile profile = ZwoSource::inspect(api, 0);
    ZwoSettings settings = profile.current;
    settings.controls[ZwoControl::Exposure] = 33000;
    settings.controls[ZwoControl::Gain] = 82;
    Receiver receiver;
    ZwoSource source(api, profile, settings);
    std::string error;
    QVERIFY2(source.open(error), error.c_str());
    source.start(receiver);
    QTRY_VERIFY_WITH_TIMEOUT(receiver.count() > 90, 10000);
    source.stop();
    QVERIFY2(receiver.failure.empty(), receiver.failure.c_str());
    QCOMPARE(api->dropped(0), 0);
    const auto frames = receiver.frames;
    QVERIFY(frames.front()->testSource);
    QCOMPARE(frames.front()->width, 1280);
    // The camera's own rhythm: one frame for each exposure.
    std::vector<double> gaps;
    for (size_t i = 11; i < frames.size(); ++i)
        gaps.push_back(std::chrono::duration<double, std::milli>(frames[i]->steadyTimestamp - frames[i - 1]->steadyTimestamp).count());
    const double mean = std::accumulate(gaps.begin(), gaps.end(), 0.0) / gaps.size();
    QVERIFY2(std::abs(mean - 33) < 1.5, qPrintable(QString::number(mean)));
}

// The camera draws beside the program. Work that fits into the exposure loses nothing; before,
// drawing and work had to fit into it together. Longer work loses frames, and they are counted.
void SimulatedCameraTest::onlyALateProgramLosesFrames()
{
    auto shared = std::make_shared<SimulatedSky>(maps_);
    shared->setSettings(evening_);
    SimulatedCameraApi camera(shared);
    constexpr int id = 1; // The ASI178MM, which takes a while to draw.
    ZwoSettings settings = camera.roi(id);
    QCOMPARE(settings.width, 3096);
    settings.format = PixelFormat::Mono8;
    camera.setRoi(id, settings);
    camera.setControl(id, ZwoControl::Exposure, 120000);
    camera.startVideo(id);
    std::vector<uint8_t> frame(frameBytes(settings.width, settings.height, settings.format));
    const auto next = [&] {
        for (int i = 0; i < 300; ++i)
            if (camera.read(id, frame, 100)) return true;
        return false;
    };
    QVERIFY(next());
    for (int i = 0; i < 20; ++i)
    {
        QThread::msleep(100);
        QVERIFY(next());
    }
    QCOMPARE(camera.dropped(id), 0);
    QThread::msleep(1500); // 12 exposures; the camera keeps 4 frames.
    const int lost = camera.dropped(id);
    QVERIFY2(lost >= 6 && lost <= 9, qPrintable(QString::number(lost)));
    QVERIFY(next());
    camera.stopVideo(id);
    QVERIFY(!camera.read(id, frame, 10));
}

void SimulatedCameraTest::sensorsFollowTheirData()
{
    const SimulatedSensor sensor = simulatedAsi2600();
    QCOMPARE(sensor.readNoise(0), 3.38);
    QCOMPARE(sensor.readNoise(100), 1.45); // The step of the high conversion gain.
    QVERIFY(std::abs(sensor.readNoise(75) - 3.26) < 0.001);
    QCOMPARE(sensor.readNoise(450), 1.16);
    QVERIFY(std::abs(simulatedAsi174().electronsPerAdc(189) - 0.9) < 0.05); // About 1, says the manual.

    auto shared = std::make_shared<SimulatedSky>(maps_);
    shared->setSettings(evening_);
    SimulatedCameraApi camera(shared);
    const auto cameras = camera.cameras();
    QCOMPARE(cameras.size(), simulatedSensors().size());
    for (const ZwoCameraInfo& info : cameras)
    {
        ZwoSettings settings = camera.roi(info.id);
        settings.format = PixelFormat::Mono16;
        camera.setRoi(info.id, settings);
        camera.startVideo(info.id);
        std::vector<uint8_t> frame(frameBytes(settings.width, settings.height, settings.format));
        bool got = false;
        QElapsedTimer took;
        took.start();
        while (!got && took.elapsed() < 60000) got = camera.read(info.id, frame, 100);
        QVERIFY2(got, info.name.c_str());
        qInfo("%s: the first picture after %.1f s", info.name.c_str(), took.elapsed() / 1000.0);
        // Black, noise and light, and not everything burnt out.
        size_t dark = 0, burnt = 0;
        for (size_t i = 0; i + 1 < frame.size(); i += 2)
        {
            const int value = frame[i] | frame[i + 1] << 8;
            dark += value == 0;
            burnt += value >= 65472;
        }
        QVERIFY2(dark < frame.size() / 20 && burnt < frame.size() / 4, qPrintable(QString("%1: %2 dark, %3 burnt").arg(info.name.c_str()).arg(dark).arg(burnt)));
        camera.stopVideo(info.id);
    }
}

// The automatic box works with coarse pixels. What it loses between them must not add up
// when the picture moves fast and the box is taken anew on the way. Still air, so that
// only the box itself can be wrong.
void SimulatedCameraTest::automaticBoxIsRightWhileTheMoonMoves_data()
{
    // The best and the worst of 28 days in a row, and one between them.
    QTest::addColumn<int>("day");
    QTest::newRow("much detail") << 4;
    QTest::newRow("in between") << 15;
    QTest::newRow("little detail") << 20;
}

void SimulatedCameraTest::automaticBoxIsRightWhileTheMoonMoves()
{
    QFETCH(int, day);
    const SimulatedSensor sensor = simulatedAsi120();
    SimulatedSkySettings settings = evening_;
    settings.apertureMm = 200;
    settings.focalLengthMm = 1280;
    settings.cameraAngleDeg = 25;
    settings.seeingArcsec = 0;
    settings.moonAgeDays = 8;
    *settings.moonMoment += std::chrono::days(day);
    const double scale = SimulatedSky::arcsecPerPixel(settings, sensor), angle = settings.cameraAngleDeg * std::numbers::pi / 180;
    SimulatedSky made(maps_);
    made.setSettings(settings);
    made.setCamera(sensor, {320, 240, 640, 480});
    MoonOffset moon;
    made.setPointing([&] { return moon; });
    QTRY_VERIFY_WITH_TIMEOUT(made.ready(), 10000);

    LockTracker tracker;
    const auto start = Clock::now();
    double moving = 0, resting = 0;
    for (int i = 0; i <= 200; ++i)
    {
        const double t = i * 0.21;
        // The Moon's own drift, and pulses out and back on both axes, as in a calibration.
        const auto out = [t](double from) { return 10 * (std::clamp(t - from, 0.0, 1.6) - std::clamp(t - from - 6, 0.0, 1.6)); };
        moon = {out(12) - 0.5 * t, out(26)};
        auto frame = std::make_shared<Frame>();
        frame->width = 640;
        frame->height = 480;
        frame->format = PixelFormat::Mono16;
        frame->significantBits = 16;
        frame->steadyTimestamp = start + std::chrono::milliseconds(210 * i);
        frame->data.resize(frameBytes(640, 480, PixelFormat::Mono16));
        made.draw(frame->data, {0.005, 16, 8, 1, PixelFormat::Mono16}, frame->steadyTimestamp);
        if (i == 0)
        {
            QVERIFY2(tracker.lockAutomatically(*frame), tracker.status().message.c_str());
            continue;
        }
        QVERIFY(tracker.step(*frame));
        const double x = (-std::cos(angle) * moon.east - std::sin(angle) * moon.north) / scale;
        const double y = (std::sin(angle) * moon.east - std::cos(angle) * moon.north) / scale;
        const double wrong = std::hypot(tracker.status().foundDx - x, tracker.status().foundDy - y);
        moving = std::max(moving, wrong);
        if (t > 37) resting = std::max(resting, wrong);
    }
    qInfo("%d new templates; at most %.2f px wrong, and %.2f px after the last movement", tracker.status().templateRefreshes, moving, resting);
    QVERIFY(tracker.status().templateRefreshes >= 1);
    QVERIFY(moving < 2.5 && resting < 1.5);
}

void SimulatedCameraTest::refusesRealMounts()
{
    QVERIFY(isAscomSimulator("ASCOM.Simulator.Telescope"));
    QVERIFY(!isAscomSimulator("EQMOD.Telescope"));
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, TelescopeFollower("EQMOD.Telescope", {}, {}));
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, AscomSimulator("ASCOM.GS.Sky.Telescope"));
}

void SimulatedCameraTest::guidingFindsTheCameraAndHoldsTheMoon_data()
{
    QTest::addColumn<QString>("simulator");
    QTest::addColumn<bool>("automatic");
    QTest::newRow("simulated mount") << QString() << false;
    QTest::newRow("simulated mount, automatic box") << QString() << true;
    // For example ASCOM.Simulator.Telescope, on a computer that has it. Its tracking must be on,
    // and its guide rates at 10 arcseconds per second at most.
    QTest::newRow("ASCOM simulator") << qEnvironmentVariable("SELENEWATCH_TEST_ASCOM_SIM", "none") << false;
    QTest::newRow("ASCOM simulator, automatic box") << qEnvironmentVariable("SELENEWATCH_TEST_ASCOM_SIM", "none") << true;
}

// The whole way: camera, lock, calibration and guide pulses, and back to the picture.
void SimulatedCameraTest::guidingFindsTheCameraAndHoldsTheMoon()
{
    QFETCH(QString, simulator);
    QFETCH(bool, automatic);
    if (simulator == "none") QSKIP("Set SELENEWATCH_TEST_ASCOM_SIM to the ProgID of an installed mount simulator to run this");
    auto shared = std::make_shared<SimulatedSky>(maps_);
    SimulatedSkySettings settings = evening_;
    settings.apertureMm = 200;
    settings.focalLengthMm = 1280;
    settings.cameraAngleDeg = 25;
    // Calm air: with 3 arcseconds the calibration itself is up to 8 degrees off.
    settings.seeingArcsec = 0.7;
    settings.moonAgeDays = 8; // The terminator is in the middle of the picture.
    shared->setSettings(settings);
    auto api = std::make_shared<SimulatedCameraApi>(shared);
    const ZwoProfile profile = ZwoSource::inspect(api, 0);
    ZwoSettings camera = profile.current;
    // The sunlit part, well exposed.
    camera.controls = {{ZwoControl::Exposure, 5000}, {ZwoControl::Gain, 16}, {ZwoControl::Offset, 8}, {ZwoControl::Bandwidth, 100}};
    // A small region gives many frames a second: a pulse may move the picture by a
    // quarter of a pixel from frame to frame at most.
    camera.width = 640;
    camera.height = 480;
    camera.x = 320;
    camera.y = 240;

    QTemporaryDir directory;
    QObject context;
    EventWriter writer(&context, directory.path(), size_t{1} << 20, {});
    Guider guider(writer, {});
    SimulatedPointing::Settings mount;
    mount.guideRate = 10;
    auto pointing = std::make_shared<SimulatedPointing>(mount);
    std::shared_ptr<TelescopeFollower> follower;
    double guideRate = mount.guideRate;
    if (simulator.isEmpty())
    {
        shared->setPointing([pointing] {
            const auto offset = pointing->skyOffset(Clock::now());
            return MoonOffset{-offset.x, offset.y};
        });
        guider.requestConnect([pointing] { return std::make_unique<SimulatedMount>(pointing); });
    }
    else
    {
        guider.requestConnect([id = simulator.toStdString()] { return std::make_unique<AscomMount>(id); });
        follower = std::make_shared<TelescopeFollower>(simulator.toStdString(), std::nullopt, std::nullopt);
        shared->setPointing([follower] { return follower->offset(); });
        QTRY_VERIFY2_WITH_TIMEOUT(follower->problem().empty(), follower->problem().c_str(), 30000);
    }
    QTRY_VERIFY2_WITH_TIMEOUT(guider.status().guide.mountConnected, guider.status().guide.mountError.c_str(), 30000);
    if (const auto rate = guider.status().guide.mount.guideRateDec; !simulator.isEmpty() && rate) guideRate = *rate * 3600;

    struct Feed final : FrameSourceListener
    {
        explicit Feed(Guider& to) : guider(to) {}
        void onFrame(std::shared_ptr<Frame> frame) override
        {
            guider.offer(frame, false);
            std::lock_guard lock(mutex);
            latest = std::move(frame);
        }
        void onDiscontinuity() override {}
        void onEnded() override {}
        void onFailed(const std::string&) override {}
        FramePtr newest() { std::lock_guard lock(mutex); return latest; }
        Guider& guider;
        std::mutex mutex;
        FramePtr latest;
    } feed(guider);
    ZwoSource source(api, profile, camera);
    std::string error;
    QVERIFY2(source.open(error), error.c_str());
    source.start(feed);
    QTRY_VERIFY_WITH_TIMEOUT(feed.newest(), 10000);

    // The box with the most structure that is not burnt out. The lock refuses one with half
    // of it burnt out, and near that the noise of a single frame would decide.
    std::optional<LockRegion> best;
    double contrast = 0;
    for (int y = 64; y + 128 < 420; y += 32)
        for (int x = 64; x + 128 < 580; x += 32)
        {
            std::string refusal;
            const auto lock = FeatureLock::take(*feed.newest(), {x, y, 128, 128}, refusal);
            if (!lock || lock->quality().saturatedFraction > 0.2 || lock->quality().contrast * lock->quality().structureRatio <= contrast) continue;
            contrast = lock->quality().contrast * lock->quality().structureRatio;
            best = LockRegion{x, y, 128, 128};
        }
    QVERIFY(best);
    if (automatic) guider.requestAutomaticLock();
    else guider.requestLock(*best);
    QTRY_VERIFY2_WITH_TIMEOUT(guider.status().lock.state == LockState::Locked, guider.status().lock.message.c_str(), 10000);
    guider.requestCalibration();
    QTRY_VERIFY2_WITH_TIMEOUT(guider.status().guide.mode == GuideMode::Calibrating, guider.status().guide.message.c_str(), 5000);
    QElapsedTimer took;
    took.start();
    QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mode == GuideMode::Idle, 90000);
    qInfo("calibrated in %.0f s", took.elapsed() / 1000.0);
    const auto found = guider.status().guide.calibration;
    QVERIFY2(found, guider.status().guide.message.c_str());

    QCOMPARE(guider.status().lock.automatic, automatic);
    const double scale = SimulatedSky::arcsecPerPixel(settings, simulatedAsi120());
    const double angle = settings.cameraAngleDeg * std::numbers::pi / 180, speed = guideRate / scale / 1000;
    // A telescope that moves west leaves the Moon to the east, which is left when north is up.
    const ImageVector west{-std::cos(angle) * speed, std::sin(angle) * speed}, north{std::sin(angle) * speed, std::cos(angle) * speed};
    const auto say = [](const char* axis, ImageVector is, ImageVector should) {
        const double turn = std::atan2(is.x * should.y - is.y * should.x, is.x * should.x + is.y * should.y) * 180 / std::numbers::pi;
        qInfo("%s: speed %.3f of the true one, %.2f degrees off", axis, is.length() / should.length(), turn);
        return std::pair{is.length() / should.length(), turn};
    };
    const auto [westSpeed, westTurn] = say("West", found->west, west);
    const auto [northSpeed, northTurn] = say("North", found->north, north);
    // A calibration moves the picture by 25 pixels. In this air the automatic box was up to
    // 2.9 of them wrong, a small box less than one (Feature-121). That is 12% or 7 degrees.
    const double speedLimit = automatic ? 0.12 : 0.05, turnLimit = automatic ? 7 : 3;
    QVERIFY(std::abs(northSpeed - 1) < speedLimit && std::abs(northTurn) < turnLimit && std::abs(westTurn) < turnLimit);
    // An ASCOM simulator away from the equator moves less in right ascension.
    if (simulator.isEmpty()) QVERIFY(std::abs(westSpeed - 1) < speedLimit);

    guider.setTolerance(8);
    guider.setGiveUpTolerance(100);
    guider.requestGuiding(true);
    QTRY_VERIFY2_WITH_TIMEOUT(guider.status().guide.mode == GuideMode::Guiding, guider.status().guide.message.c_str(), 5000);
    // The Moon drifted away during the calibration, by 60 pixels and more. It is held where it is now.
    const LockStatus held = guider.status().lock;
    QVERIFY2(std::hypot(held.foundDx, held.foundDy) < 8, qPrintable(QString("%1 %2").arg(held.foundDx).arg(held.foundDy)));
    // The tolerance is 8. A pulse that reverses in declination waits until twice of that.
    // One axis is corrected at a time: beside the ASCOM simulator the Moon goes on by about
    // 1.2 pixels a second in right ascension while a pulse in declination runs and settles.
    const double raLimit = simulator.isEmpty() ? 12 : 16, decLimit = automatic ? 23 : 20;
    double ra = 0, dec = 0;
    const int seconds = qEnvironmentVariableIntValue("SELENEWATCH_TEST_GUIDE_SECONDS");
    for (int i = 0; i < 10 * std::max(20, seconds); ++i)
    {
        QTest::qWait(100);
        const auto status = guider.status();
        QVERIFY2(status.guide.mode == GuideMode::Guiding, status.guide.message.c_str());
        ra = std::max(ra, std::abs(status.guide.raErrorPixels));
        dec = std::max(dec, std::abs(status.guide.decErrorPixels));
    }
    qInfo("%d pulses, at most %.1f pixels away in right ascension and %.1f in declination", guider.status().guide.pulses, ra, dec);
    QVERIFY(ra < raLimit && dec < decLimit);
    source.stop();
    guider.shutdown();
}

// Feature-141: a time-lapse with two exposures from the camera to the joined pictures, while
// the mount drifts and is guided. At this focal length the full Moon is a disk of about 240
// pixels, which SeleneWatch treats like a planet, and it burns out in the long exposure.
void SimulatedCameraTest::twoExposuresOfASmallDiskWhileGuiding()
{
    auto shared = std::make_shared<SimulatedSky>(maps_);
    SimulatedSkySettings settings;
    settings.apertureMm = 16;
    settings.focalLengthMm = 100;
    settings.moonMoment = evening_.moonMoment;
    settings.moonAgeDays = 14.7;
    shared->setSettings(settings);
    SimulatedPointing::Settings mount;
    mount.guideRate = 100;
    mount.driftDec = -8; // about a pixel a second, so that guiding has work to do
    auto pointing = std::make_shared<SimulatedPointing>(mount);
    shared->setPointing([pointing] {
        const auto offset = pointing->skyOffset(Clock::now());
        return MoonOffset{-offset.x, offset.y};
    });
    auto api = std::make_shared<SimulatedCameraApi>(shared);
    const ZwoProfile profile = ZwoSource::inspect(api, 0);
    ZwoSettings camera = profile.current;
    constexpr double kOwn = 0.001, kLong = 0.06;
    camera.controls = {{ZwoControl::Exposure, 1000}, {ZwoControl::Gain, 0}, {ZwoControl::Offset, 8}, {ZwoControl::Bandwidth, 100}};
    camera.width = 640;
    camera.height = 480;
    camera.x = 320;
    camera.y = 240;

    QTemporaryDir directory;
    QObject context;
    std::optional<TimelapseFinishResult> finished;
    Session::Notifications notices;
    notices.timeLapseFinished = [&](const TimelapseFinishResult& result) { finished = result; };
    Session session(&context, directory.path(), std::move(notices));
    session.setSource(std::make_unique<ZwoSource>(api, profile, camera));
    QString error;
    QVERIFY2(session.start(error, Session::Mode::Preview), qPrintable(error));
    // The helper finds the disk and says how well it is exposed.
    std::optional<PlanetExposure> planet;
    const auto look = [&] {
        if (const FramePtr frame = session.takePreview().frame; frame && !planet) planet = measurePlanet(*frame, kOwn);
        return planet.has_value();
    };
    QTRY_VERIFY_WITH_TIMEOUT(look(), 20000);
    qInfo("brightest part %.0f%% of the range, %.2f ms would give 70%%", 100 * planet->level, 1000 * planet->secondsForAim);
    QVERIFY(!planet->burntOut && planet->level > 0.2);

    Guider& guider = session.guider();
    const auto guide = [&] { return guider.status().guide; };
    guider.requestConnect([pointing] { return std::make_unique<SimulatedMount>(pointing); });
    QTRY_VERIFY2_WITH_TIMEOUT(guide().mountConnected, guide().mountError.c_str(), 10000);
    guider.requestLock({140, 60, 360, 360});
    QTRY_VERIFY2_WITH_TIMEOUT(guider.status().lock.state == LockState::Locked, guider.status().lock.message.c_str(), 10000);
    QCOMPARE(guider.status().lock.method, LockMethod::DiskCentroid);
    // Feature-144: a recording in Preview keeps every pulse beside its video.
    QVERIFY(session.requestRecording(true));
    QTRY_VERIFY_WITH_TIMEOUT(session.recordingStatus().frames > 0, 5000);
    guider.requestCalibration();
    QTRY_VERIFY2_WITH_TIMEOUT(guide().mode == GuideMode::Calibrating, guide().message.c_str(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(guide().mode == GuideMode::Idle, 90000);
    QVERIFY2(guide().calibration, guide().message.c_str());
    const int calibrationPulses = guide().pulses;
    QVERIFY(session.requestRecording(false));
    QTRY_VERIFY_WITH_TIMEOUT(!session.recordingStatus().active, 5000);
    session.recordingWriter().waitIdle();
    QFile guiding(QDir(directory.path()).filePath("recordings/" + session.recordingStatus().name + "/guiding.txt"));
    QVERIFY2(guiding.open(QIODevice::ReadOnly), qPrintable(guiding.fileName()));
    const QString guidingLog = QString::fromUtf8(guiding.readAll());
    QVERIFY2(calibrationPulses > 0 && guidingLog.count(" guide_pulse purpose=calibration ") == calibrationPulses, qPrintable(guidingLog));
    QVERIFY(guidingLog.contains(" guide_calibration_start"));
    QVERIFY2(guidingLog.section('\n', 0, 0).contains(" guide_status mode=idle mount=") && guidingLog.contains(" last_pulse=none"), qPrintable(guidingLog));
    guider.setTolerance(5);
    guider.requestGuiding(true);
    QTRY_VERIFY2_WITH_TIMEOUT(guide().mode == GuideMode::Guiding, guide().message.c_str(), 5000);

    // A recording that starts while guiding is on names the pulse before it.
    QTRY_VERIFY_WITH_TIMEOUT(guide().lastPulse, 30000);
    QVERIFY(session.requestRecording(true, 5));
    QTRY_VERIFY_WITH_TIMEOUT(session.recordingStatus().frames == 5 && !session.recordingStatus().active, 5000);
    session.recordingWriter().waitIdle();
    QFile later(QDir(directory.path()).filePath("recordings/" + session.recordingStatus().name + "/guiding.txt"));
    QVERIFY2(later.open(QIODevice::ReadOnly), qPrintable(later.fileName()));
    const QString first = QString::fromUtf8(later.readLine());
    QVERIFY2(QRegularExpression(R"( guide_status mode=guiding mount=.* last_pulse=\S+Z direction=\w+ ms=\d+)").match(first).hasMatch(), qPrintable(first));

    TimelapseSettings lapse = defaultTimelapseSettings(TimelapsePreset::Planet);
    lapse.captureWindowSeconds = lapse.longWindowSeconds = 1.5;
    lapse.longExposureSeconds = kLong;
    lapse.intervalSeconds = std::ceil(lapse.shortestInterval() * 10) / 10;
    lapse.stopKind = StopConditionKind::StackCount;
    lapse.targetStacks = 4;
    QVERIFY2(session.startTimeLapse(lapse, error), qPrintable(error));
    const int pulsesBefore = guide().pulses;
    double worst = 0;
    bool sawLong = false;
    QElapsedTimer took;
    took.start();
    while (!finished && took.elapsed() < 60000)
    {
        QTest::qWait(50);
        if (finished) break;
        const auto status = guider.status();
        sawLong |= session.streamInfo().liveExposureSeconds > 0.9 * kLong;
        QVERIFY2(status.guide.mode == GuideMode::Guiding && status.lock.state != LockState::Lost,
            qPrintable(QString::fromStdString(status.guide.message + " / " + status.lock.message)));
        worst = std::max(worst, std::hypot(status.guide.raErrorPixels, status.guide.decErrorPixels));
    }
    QVERIFY(finished && sawLong);
    const int pulses = guide().pulses - pulsesBefore;
    qInfo("four intervals in %.0f s, %d guide pulses, at most %.1f pixels from the place", took.elapsed() / 1000.0, pulses, worst);
    // Without guiding, the drift would have moved the disk by about 20 pixels.
    QVERIFY2(pulses >= 2 && worst < 12, qPrintable(QString("%1 pulses, %2 pixels").arg(pulses).arg(worst)));
    QTRY_VERIFY_WITH_TIMEOUT(session.finishingWork().isEmpty(), 5000);
    QCOMPARE(session.streamInfo().liveExposureSeconds, kOwn);
    session.stop();

    const CombineResult made = combineExposures(finished->sessionDir);
    QVERIFY2(made.ok, qPrintable(made.error));
    QVERIFY2(made.stacks == 4 && made.leftOut.isEmpty(), qPrintable(made.leftOut.join('\n')));
    for (const QString& name : QDir(made.folder + "/stacks").entryList({"*.fits"}))
    {
        FitsImage joined, own;
        QVERIFY2(readFitsFloat(made.folder + "/stacks/" + name, joined, error), qPrintable(error));
        const QString number = name.left(4);
        const QStringList from = QDir(finished->sessionDir + "/stacks").entryList({number + "*.fits"});
        QCOMPARE(from.size(), 1);
        QVERIFY2(readFitsFloat(finished->sessionDir + "/stacks/" + from.front(), own, error), qPrintable(error));
        QCOMPARE(QSize(joined.width, joined.height), QSize(own.width, own.height));
        QVERIFY(own.meta.testData && joined.meta.testData); // Feature-146
        const auto measure = [](const FitsImage& image, QRect area) {
            double sum = 0, squares = 0;
            for (int y = area.top(); y <= area.bottom(); ++y)
                for (int x = area.left(); x <= area.right(); ++x)
                {
                    const double value = image.pixels[static_cast<size_t>(y) * image.width + x];
                    sum += value;
                    squares += value * value;
                }
            const double count = static_cast<double>(area.width()) * area.height();
            return std::pair{sum / count, std::sqrt(std::max(0.0, squares / count - sum / count * sum / count))};
        };
        // The disk is that of the short exposure, and the sky beside it has less noise.
        const QRect middle(joined.width / 2 - 20, joined.height / 2 - 20, 40, 40), sky(30, 30, 40, 40);
        const auto [disk, structure] = measure(joined, middle);
        const auto [ownDisk, ownStructure] = measure(own, middle);
        const auto [level, noise] = measure(joined, sky);
        const auto [ownLevel, ownNoise] = measure(own, sky);
        qInfo("%s: disk %.4f and %.4f, sky %.5f and %.5f, its noise %.6f and %.6f", qPrintable(number), disk, ownDisk, level, ownLevel, noise, ownNoise);
        QVERIFY(std::abs(disk - ownDisk) < 1e-6 && std::abs(structure - ownStructure) < 1e-6);
        QVERIFY(std::abs(level - ownLevel) < 0.001);
        QVERIFY(noise < 0.5 * ownNoise);
    }
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    SimulatedCameraTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "simulated_camera_tests.moc"
