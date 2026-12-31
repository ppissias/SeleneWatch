#include "mounts/ascom_mount.h"
#include "simulation/simulated_sky.h"
#include "sky/star_catalogue.h"
#include "sky/star_finder.h"
#include "sky/star_lookup.h"
#include "simulation/telescope_follower.h"
#include "simulator_place.h"
#include "sky/plate_solve.h"
#include "sky/polar_alignment.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtTest/QTest>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>

namespace {

using Clock = SimulatedSky::Clock;
constexpr double kDegrees = std::numbers::pi / 180.0;

SkyVector direction(double raDeg, double decDeg)
{
    const double ra = raDeg * kDegrees, dec = decDeg * kDegrees;
    return {std::cos(dec) * std::cos(ra), std::cos(dec) * std::sin(ra), std::sin(dec)};
}

double raOf(const SkyVector& v) { return std::fmod(std::atan2(v[1], v[0]) / kDegrees + 360, 360); }
double decOf(const SkyVector& v) { return std::asin(v[2]) / kDegrees; }
double dot(const SkyVector& a, const SkyVector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
SkyVector cross(const SkyVector& a, const SkyVector& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
double arcsecBetween(const SkyVector& a, const SkyVector& b) { return 3600 / kDegrees * std::atan2(std::sqrt(dot(cross(a, b), cross(a, b))), dot(a, b)); }

// The mount's north, from celestial north to the east.
double northAngle(const SkyPose& pose)
{
    const double ra = raOf(pose.centre) * kDegrees;
    const SkyVector east{-std::sin(ra), std::cos(ra), 0};
    return std::atan2(dot(pose.north, east), dot(pose.north, cross(pose.centre, east))) / kDegrees;
}

// An invented place in the Atlantic Ocean, where the stars of kField never set.
constexpr double kLatitude = 60, kLongitude = -30;

// A stance with which a perfect mount looks at this place of the sky now, and tracks it.
MountStance aimedAt(double raDeg, double decDeg)
{
    MountStance stance{raDeg, decDeg, kLongitude, false, Clock::now() - std::chrono::hours(1)};
    for (int i = 0; i < 6; ++i)
    {
        const auto pose = skyPose(stance, {}, kLatitude, kLongitude, std::chrono::system_clock::now());
        if (!pose) break;
        stance.raDeg += std::remainder(raDeg - raOf(pose->centre), 360.0);
        stance.decDeg += decDeg - decOf(pose->centre);
    }
    return stance;
}

struct InventedStar { const char* cell; double raDeg, decDeg, magnitude; };
// Around 100 degrees, 75 degrees: one in the middle, one 400 arcseconds to the north, one
// 200 to the east, and a faint one. And one each at places where a circle crosses a border.
constexpr double kNorth = 400, kEast = 200;
const std::vector<InventedStar> kField{{"3305", 100, 75, 6}, {"3305", 100, 75 + kNorth / 3600, 7}, {"3305", 100 + kEast / 3600 / 0.2588190, 75, 8},
    {"0101", 200, -89.5, 5}, {"3601", 20, 89.5, 5}, {"3127", 359.99, 64, 5}, {"3101", 0.01, 64, 5}, {"1801", 0.01, -0.01, 5}, {"1969", 359.99, 0.01, 5}};

// The files of ASTAP's database, 1476 of them, with only these stars.
void writeCatalogue(const QString& folder, const std::vector<InventedStar>& stars)
{
    constexpr int cells[18] = {1, 3, 9, 15, 21, 27, 33, 38, 43, 48, 52, 56, 60, 63, 65, 67, 68, 69};
    for (int ring = 1; ring <= 36; ++ring)
        for (int cell = 1; cell <= cells[ring <= 18 ? ring - 1 : 36 - ring]; ++cell)
        {
            const QString name = QString("%1%2").arg(ring, 2, 10, QChar('0')).arg(cell, 2, 10, QChar('0'));
            QByteArray bytes = QByteArray("invented stars").leftJustified(109, ' ') + char(5);
            for (const InventedStar& star : stars)
            {
                if (name != star.cell) continue;
                const int ra = static_cast<int>(std::lround(star.raDeg / 360 * 0xFFFFFF));
                const int dec = static_cast<int>(std::lround(star.decDeg / 90 * (128 * 65536 - 1)));
                const char records[] = {char(-1), char(-1), char(-1), char((dec >> 16) + 128), char(std::lround(star.magnitude * 10) + 16),
                    char(ra & 255), char(ra >> 8 & 255), char(ra >> 16 & 255), char(dec & 255), char(dec >> 8 & 255)};
                bytes.append(records, sizeof records);
            }
            QFile file(folder + "/d50_" + name + ".1476");
            QVERIFY(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
        }
}

QString astap()
{
    const QString program = qEnvironmentVariable("ProgramFiles") + "/astap/astap_cli.exe";
    return QFileInfo(program).isFile() && QFileInfo(QFileInfo(program).path() + "/d50_0101.1476").isFile() ? program : QString();
}

} // namespace

// Feature-124: the stars of the simulated camera, and where a crooked mount looks.
class SimulatedStarsTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void readsTheCellsOfACircle();
    void saysWhyThereAreNoStars();
    void looksWhereErfaSays_data();
    void looksWhereErfaSays();
    void onlyPracticeIgnoresTheSun();
    void theAssistantFindsTheErrorThatWasSet_data();
    void theAssistantFindsTheErrorThatWasSet();
    void starsStandWhereTheyShould_data();
    void starsStandWhereTheyShould();
    void starsGiveTheLightOfTheirMagnitude();
    void neverShowsTheStarsOfBefore();
    void oneStarCanBeOcculted();
    void turnsWithTheMountNearThePole();
    void astapSolvesTheField_data();
    void astapSolvesTheField();
    void followsATelescopeSimulator();

private:
    struct Spot { double x{0}, y{0}, electrons{0}; };
    [[nodiscard]] std::unique_ptr<SimulatedSky> sky(const SimulatedSkySettings& settings, const SimulatedSensor& sensor, MountStance stance);
    // So short that none of the stars is burnt out.
    [[nodiscard]] std::vector<uint8_t> frame(SimulatedSky& sky, double seconds = 0.004);
    // The light in a square around this point, above the sky.
    [[nodiscard]] Spot spot(const std::vector<uint8_t>& frame, double x, double y, int reach = 10) const;

    QTemporaryDir folder_;
    SimulatedSensor sensor_ = simulatedAsi120();
    SimulatedSkySettings still_; // Without noise and without air.
    MountStance stance_;         // Of the sky made last.
};

void SimulatedStarsTest::initTestCase()
{
    QVERIFY(folder_.isValid());
    writeCatalogue(folder_.path(), kField);
    still_.picture = SimulatedPicture::Stars;
    still_.seeingArcsec = 0;
    still_.noise = 0;
}

std::unique_ptr<SimulatedSky> SimulatedStarsTest::sky(const SimulatedSkySettings& settings, const SimulatedSensor& sensor, MountStance stance)
{
    auto made = std::make_unique<SimulatedSky>(nullptr);
    made->setSettings(settings);
    made->setCatalogue(folder_.path().toStdWString());
    made->setPlace(kLatitude, kLongitude);
    stance_ = stance;
    made->setStance([this] { return stance_; });
    made->setCamera(sensor, {0, 0, sensor.width, sensor.height});
    for (int i = 0; i < 1000 && !made->ready() && made->problem().empty(); ++i) QThread::msleep(5);
    return made;
}

std::vector<uint8_t> SimulatedStarsTest::frame(SimulatedSky& sky, double seconds)
{
    std::vector<uint8_t> pixels(frameBytes(sensor_.width, sensor_.height, PixelFormat::Mono16));
    sky.draw(pixels, {seconds, 0, 8, 1, PixelFormat::Mono16}, Clock::now());
    return pixels;
}

SimulatedStarsTest::Spot SimulatedStarsTest::spot(const std::vector<uint8_t>& frame, double x, double y, int reach) const
{
    const auto value = [&](int column, int row) {
        const size_t at = 2 * (static_cast<size_t>(row) * sensor_.width + column);
        return (frame[at] | frame[at + 1] << 8) / 16.0;
    };
    const int left = static_cast<int>(std::lround(x)) - reach, top = static_cast<int>(std::lround(y)) - reach;
    double level = 0;
    for (int i = 0; i <= 2 * reach; ++i) level += (value(left + i, top) + value(left + i, top + 2 * reach)) / (4 * reach + 2);
    Spot found;
    double sum = 0;
    for (int row = top; row <= top + 2 * reach; ++row)
        for (int column = left; column <= left + 2 * reach; ++column)
        {
            const double light = value(column, row) - level;
            if (light < 2) continue; // Steps of the converter.
            sum += light;
            found.x += light * column;
            found.y += light * row;
        }
    found.electrons = sum * sensor_.electronsPerAdc(0);
    if (sum > 0)
    {
        found.x /= sum;
        found.y /= sum;
    }
    return found;
}

void SimulatedStarsTest::readsTheCellsOfACircle()
{
    const StarCatalogue catalogue(folder_.path().toStdWString());
    const auto near = [&](double ra, double dec, double radius) {
        int count = 0;
        for (const CatalogueStar& star : catalogue.around(direction(ra, dec), radius))
            count += arcsecBetween(star.direction, direction(ra, dec)) <= radius * 3600;
        return count;
    };
    QCOMPARE(near(100, 75, 0.2), 3);
    QCOMPARE(near(0, 64, 0.1), 2);   // Both sides of 0 h.
    QCOMPARE(near(0, 0, 0.1), 2);    // The same on the equator, in two rings.
    QCOMPARE(near(20, -89.9, 1), 1); // Beyond the poles.
    QCOMPARE(near(200, 89.9, 1), 1);
    for (const CatalogueStar& star : catalogue.around(direction(100, 75), 0.01))
        if (arcsecBetween(star.direction, direction(100, 75)) < 1) QCOMPARE(star.magnitude, 6.0);
}

void SimulatedStarsTest::saysWhyThereAreNoStars()
{
    const QTemporaryDir empty;
    SimulatedSky made(nullptr);
    made.setSettings(still_);
    made.setCatalogue(empty.path().toStdWString());
    made.setCamera(sensor_, {0, 0, sensor_.width, sensor_.height});
    QTRY_VERIFY(!made.problem().empty());
    QVERIFY(QString::fromStdString(made.problem()).contains("ASTAP"));
    QVERIFY(!made.ready());
    made.setCatalogue(folder_.path().toStdWString());
    QTRY_VERIFY(made.ready());
    QVERIFY(made.problem().empty());
}

void SimulatedStarsTest::looksWhereErfaSays_data()
{
    // Made with ERFA only: pmat06, gmst06, refco (1010 hPa, 10 degrees, 0.65 micrometres)
    // and plain rotations of the base. Both hemispheres, both sides of the pier.
    struct Case { qint64 utc; double latitude, longitude, hour, dec; AxisError error; bool flipped; double ra, decJ2000, north; };
    static const Case cases[] = {
        {1773964800, 40, 10, -50, 30, {0, 0}, false, 237.291081, 30.071910, 0.14930},
        {1773964800, 40, 10, -50, 30, {27, 42}, false, 236.837384, 29.374065, 0.14916},
        {1798859045, 52, -3, 35, -8, {-120, 90}, true, 108.091159, -5.809099, 179.46004},
        {1789075800, -35, -70, -40, -25, {0, 0}, false, 282.028689, -25.026455, 0.15539},
        {1789075800, -35, -70, -40, -25, {-27, 42}, false, 281.969563, -25.001807, -0.64968},
        {1798401600, -35, 150, 55, 12, {60, -150}, true, 132.448893, 14.369936, -179.73350},
        {1798401600, 60, 25, -88, 86, {-30, -45}, false, 156.532650, 86.495801, 6.93024}};
    QTest::addColumn<int>("number");
    QTest::addColumn<double>("arcsec");
    QTest::addColumn<double>("degrees");
    for (int i = 0; i < static_cast<int>(std::size(cases)); ++i)
    {
        const Case& c = cases[i];
        const std::chrono::system_clock::time_point utc{std::chrono::seconds(c.utc)};
        const MountStance stance{greenwichSiderealDeg(utc) + c.longitude - c.hour, c.dec, c.longitude, c.flipped, {}};
        const auto pose = skyPose(stance, c.error, c.latitude, c.longitude, utc);
        QTest::addRow("%d", i) << i << (pose ? arcsecBetween(pose->centre, direction(c.ra, c.decJ2000)) : 1e9)
            << (pose ? std::abs(std::remainder(northAngle(*pose) - c.north, 360.0)) : 1e9);
    }
}

void SimulatedStarsTest::looksWhereErfaSays()
{
    QFETCH(double, arcsec);
    QFETCH(double, degrees);
    // The refraction is 163 arcseconds in one formula and 168 in the other, 19 degrees above
    // the horizon. Above 45 degrees they agree within two.
    QVERIFY2(arcsec < 6, qPrintable(QString::number(arcsec)));
    QVERIFY2(degrees < 0.01, qPrintable(QString::number(degrees)));
}

void SimulatedStarsTest::onlyPracticeIgnoresTheSun()
{
    using namespace std::chrono;
    const system_clock::time_point noon = sys_days{2026y / December / 27} + 14h;
    PolarPlan plan{50, kLongitude, {}, 15, 2min, 5min, {}};
    const PolarChoices real = recommendedPolarViews(plan, noon);
    QVERIFY(real.views.empty() && real.problem.contains("Sun"));
    plan.simulated = true;
    const PolarChoices practice = recommendedPolarViews(plan, noon);
    QVERIFY2(!practice.views.empty(), qPrintable(practice.problem));
    plan.first = practice.views.front().first;
    plan.step = practice.views.front().step;
    QCOMPARE(checkPolarRoute(plan, noon), QString());
    plan.simulated = false;
    QVERIFY(checkPolarRoute(plan, noon).contains("Sun"));
}

void SimulatedStarsTest::theAssistantFindsTheErrorThatWasSet_data()
{
    QTest::addColumn<double>("latitude");
    QTest::addColumn<bool>("five");
    QTest::addColumn<double>("up");
    QTest::addColumn<double>("east");
    for (const double latitude : {50.0, 28.0, -35.0})
        for (const bool five : {false, true})
            for (const auto [up, east] : {std::pair{0.0, 0.0}, {4.0, -3.0}, {30.0, 45.0}, {-30.0, 45.0}, {30.0, -45.0}, {-30.0, -45.0}, {150.0, -170.0}, {-120.0, 200.0}, {-240.0, 180.0},
                    {-300.0, -450.0}, {420.0, 700.0}, {-600.0, 750.0}, {500.0, -780.0}})
                QTest::addRow("latitude %g, %d views, %g up, %g east", latitude, five ? 5 : 3, up, east) << latitude << five << up << east;
}

// A whole alignment without a mount and a camera: the views that a mount would take which
// believes that it stands perfectly, the stars that it would then see, and what the polar
// alignment assistant makes of them. The two know nothing of each other's formulas.
void SimulatedStarsTest::theAssistantFindsTheErrorThatWasSet()
{
    using namespace std::chrono;
    QFETCH(double, latitude);
    QFETCH(bool, five);
    QFETCH(double, up);
    QFETCH(double, east);
    const system_clock::time_point start = sys_days{2026y / December / 27}; // Night at 30 degrees west.
    PolarPlan plan{latitude, kLongitude, {}, 15, 2min, 5min, {}};
    plan.extraChecks = five;
    // The plans do not depend on the error, and to find them takes seconds.
    static std::map<std::pair<double, bool>, PolarChoices> found;
    PolarChoices& choices = found[{latitude, five}];
    if (choices.views.empty()) choices = recommendedPolarViews(plan, start);
    QVERIFY2(!choices.views.empty(), qPrintable(choices.problem));
    double worst = 0, left = 0, wrong = 1e9;
    int rough = 0;
    for (const PolarChoice& choice : choices.views)
    {
        plan.first = choice.first;
        plan.step = choice.step;
        // How far the mount turns from the meridian to the first view.
        const double az = plan.first.azimuth * kDegrees, alt = plan.first.altitude * kDegrees, lat = latitude * kDegrees;
        const double dec = std::asin(std::sin(alt) * std::sin(lat) + std::cos(alt) * std::cos(az) * std::cos(lat)) / kDegrees;
        const double hour = std::atan2(-std::cos(alt) * std::sin(az), std::sin(alt) * std::cos(lat) - std::cos(alt) * std::cos(az) * std::sin(lat)) / kDegrees;
        MountStance stance{greenwichSiderealDeg(start) + kLongitude - hour, dec, kLongitude, false, {}};
        const auto shot = [&](AxisError error, seconds after) {
            constexpr double exposure = 2;
            const auto end = start + after + seconds(1);
            const auto pose = skyPose(stance, error, latitude, kLongitude, end - seconds(1));
            PolarSample sample{{}, end, steady_clock::time_point{} + after + seconds(1), exposure};
            if (!pose) return sample;
            const CameraAxes camera = cameraAxes(*pose, 70, true);
            sample.solution = {raOf(camera.centre), decOf(camera.centre), 0.6, northAngle({camera.centre, camera.up}), true};
            return sample;
        };
        const AxisError error{up, east};
        std::vector<PolarSample> samples;
        PolarReport report;
        for (size_t view = 0; view < plan.views() && !report.correction; ++view)
        {
            if (view) stance.raDeg -= plan.step; // It tracks between the turns.
            samples.push_back(shot(error, view * plan.interval));
            report = measurePolar(plan, samples);
            QVERIFY2(report.problem.isEmpty(), qPrintable(report.problem));
        }
        QVERIFY(report.correction);
        QCOMPARE(samples.size() == 2, report.correction->rough());
        worst = std::max({worst, std::abs(report.correction->raise + up), std::abs(report.correction->east + east) * std::cos(lat)});

        // Turn the knobs as asked, and look again.
        const auto adjusted = plan.views() * plan.interval;
        if (report.correction->rough()) // The whole tripod: first a part of the way.
        {
            ++rough;
            for (const double part : {0.5, 1.0})
            {
                const AxisError now{up + part * report.correction->raise, east + part * report.correction->east};
                const PolarReport after = followPolar(plan, samples, shot(now, adjusted + seconds(int(100 * part))));
                QVERIFY2(after.correction, qPrintable(after.problem));
                left = std::max({left, std::abs(after.correction->raise + now.upArcmin), std::abs(after.correction->east + now.eastArcmin) * std::cos(lat)});
            }
            continue;
        }
        samples.push_back(shot({up + report.correction->raise, east + report.correction->east}, adjusted));
        const PolarReport after = measurePolar(plan, samples);
        QVERIFY2(after.correction, qPrintable(after.problem));
        left = std::max(left, after.correction->total);
        if (std::hypot(up, east) < 10 || std::hypot(up, east) > 100) continue;
        // One knob the wrong way: the assistant must see that it got worse.
        for (const AxisError& bad : {AxisError{up - report.correction->raise, east + report.correction->east}, AxisError{up + report.correction->raise, east - report.correction->east}})
        {
            samples.back() = shot(bad, adjusted);
            const PolarReport worse = measurePolar(plan, samples);
            QVERIFY2(worse.correction, qPrintable(worse.problem));
            wrong = std::min(wrong, worse.correction->total);
        }
    }
    qInfo("%d plans, %d with the rough step: error found within %.2f', %.2f' left afterwards", int(choices.views.size()), rough, worst, left);
    QVERIFY(worst < 1);
    QVERIFY(left < 1);
    QVERIFY(wrong > 30);
}

void SimulatedStarsTest::starsStandWhereTheyShould_data()
{
    QTest::addColumn<double>("angle");
    QTest::addColumn<bool>("mirrored");
    QTest::newRow("north up") << 0.0 << false;
    QTest::newRow("turned") << 35.0 << false;
    QTest::newRow("turned the other way") << -120.0 << false;
    QTest::newRow("mirrored") << 0.0 << true;
    QTest::newRow("turned and mirrored") << 35.0 << true;
}

void SimulatedStarsTest::starsStandWhereTheyShould()
{
    QFETCH(double, angle);
    QFETCH(bool, mirrored);
    SimulatedSkySettings settings = still_;
    settings.focalLengthMm = 600;
    settings.cameraAngleDeg = angle;
    settings.mirrored = mirrored;
    MountStance stance = aimedAt(100, 75);
    const auto made = sky(settings, sensor_, stance);
    QVERIFY2(made->ready(), made->problem().c_str());
    (void)frame(*made); // It learns where the mount looks.
    const double scale = SimulatedSky::arcsecPerPixel(settings, sensor_), turn = angle * kDegrees;
    const double middleX = 0.5 * (sensor_.width - 1), middleY = 0.5 * (sensor_.height - 1), mirror = mirrored ? -1 : 1;
    QTRY_VERIFY(spot(frame(*made), middleX, middleY).electrons > 1000);
    const auto picture = frame(*made);
    const Spot centre = spot(picture, middleX, middleY);
    QVERIFY2(std::hypot(centre.x - middleX, centre.y - middleY) < 0.1, qPrintable(QString("%1, %2").arg(centre.x).arg(centre.y)));
    const auto pose = skyPose(stance, {}, kLatitude, kLongitude, std::chrono::system_clock::now());
    QVERIFY(pose);
    // The mount's north stands a little to the east of that of the catalogue.
    const double up = turn - northAngle(*pose) * kDegrees;
    for (const auto [north, east] : {std::pair{kNorth, 0.0}, {0.0, kEast}})
    {
        // North is counter-clockwise from up, and east a quarter turn further.
        const double x = middleX + mirror * (-std::sin(up) * north - std::cos(up) * east) / scale;
        const double y = middleY + (-std::cos(up) * north + std::sin(up) * east) / scale;
        const Spot star = spot(picture, x, y);
        QVERIFY2(star.electrons > 1000 && std::hypot(star.x - x, star.y - y) < 0.3,
            qPrintable(QString("expected %1, %2; found %3, %4 (%5 e)").arg(x).arg(y).arg(star.x).arg(star.y).arg(star.electrons)));
    }
}

void SimulatedStarsTest::starsGiveTheLightOfTheirMagnitude()
{
    const auto made = sky(still_, sensor_, aimedAt(100, 75));
    (void)frame(*made);
    const double x = 0.5 * (sensor_.width - 1), y = 0.5 * (sensor_.height - 1);
    // 5.85e8 electrons for each second and square metre at magnitude 3.4, like the Moon.
    const double expected = 0.004 * 5.85e8 * std::pow(10, 0.4 * (3.4 - 6)) * std::numbers::pi * 0.01;
    QTRY_VERIFY(spot(frame(*made), x, y).electrons > 0);
    const double found = spot(frame(*made), x, y).electrons;
    QVERIFY2(std::abs(found / expected - 1) < 0.05, qPrintable(QString("%1 against %2").arg(found).arg(expected)));
}

void SimulatedStarsTest::neverShowsTheStarsOfBefore()
{
    const double x = 0.5 * (sensor_.width - 1), y = 0.5 * (sensor_.height - 1);
    const auto light = [&](const std::vector<uint8_t>& picture) {
        double most = 0;
        for (size_t i = 0; i < picture.size(); i += 2) most = std::max(most, double(picture[i] | picture[i + 1] << 8));
        return most / 16;
    };
    const auto made = sky(still_, sensor_, aimedAt(100, 75));
    const double sky = light(frame(*made)); // Before anything is known of the stars.
    QTRY_VERIFY(spot(frame(*made), x, y).electrons > 1000);

    // It slews to a place without stars. The first frame after it must not show the old ones.
    const MountStance here = stance_;
    stance_ = aimedAt(140, 70);
    stance_.since = Clock::now();
    QCOMPARE(light(frame(*made)), sky);
    QTest::qWait(400);
    QCOMPARE(light(frame(*made)), sky);
    // And back: an exposure that began before the slew ended has no stars either.
    stance_ = here;
    stance_.since = Clock::now();
    QTest::qWait(400);
    (void)frame(*made);
    QTRY_VERIFY(light(frame(*made)) > sky + 300);
    stance_.since = Clock::now();
    QCOMPARE(light(frame(*made)), sky);
    // Nothing is known of the mount any more.
    made->setStance({});
    QCOMPARE(light(frame(*made)), sky);
}

// Feature-144: for practice one star is gone for a while, and only this one. An exposure that
// is half inside shows half of its light.
void SimulatedStarsTest::oneStarCanBeOcculted()
{
    const double x = 0.5 * (sensor_.width - 1), y = 0.5 * (sensor_.height - 1);
    const auto made = sky(still_, sensor_, aimedAt(100, 75)); // The star to the east is left of the middle.
    const double east = x - kEast / SimulatedSky::arcsecPerPixel(still_, sensor_);
    QTRY_VERIFY(spot(frame(*made), x, y).electrons > 1000);
    const double before = spot(frame(*made), x, y).electrons, other = spot(frame(*made), east, y).electrons;
    QVERIFY(other > 300);
    const auto now = [] { return std::chrono::system_clock::now(); };
    using std::chrono::milliseconds;
    made->occult(SimulatedSky::Occultation{direction(100, 75), now() - milliseconds(500), now() + std::chrono::hours(1)});
    QTRY_VERIFY(spot(frame(*made), x, y).electrons < 0.02 * before);
    QVERIFY(std::abs(spot(frame(*made), east, y).electrons / other - 1) < 0.05);
    // Not yet, and over again.
    made->occult(SimulatedSky::Occultation{direction(100, 75), now() + std::chrono::hours(1), now() + std::chrono::hours(2)});
    QVERIFY(std::abs(spot(frame(*made), x, y).electrons / before - 1) < 0.05);
    made->occult(SimulatedSky::Occultation{direction(100, 75), now() - std::chrono::hours(2), now() - std::chrono::hours(1)});
    QVERIFY(std::abs(spot(frame(*made), x, y).electrons / before - 1) < 0.05);
    // The end of the exposure is given with each frame, so half of one can be tried exactly.
    const auto at = Clock::now();
    const auto utc = now();
    std::vector<uint8_t> pixels(frameBytes(sensor_.width, sensor_.height, PixelFormat::Mono16));
    made->occult(SimulatedSky::Occultation{direction(100, 75), utc - std::chrono::hours(1), utc - milliseconds(2)});
    made->draw(pixels, {0.004, 0, 8, 1, PixelFormat::Mono16}, at);
    const double half = spot(pixels, x, y).electrons / before;
    QVERIFY2(std::abs(half - 0.5) < 0.05, qPrintable(QString::number(half)));
    made->occult({});
    QTRY_VERIFY(std::abs(spot(frame(*made), x, y).electrons / before - 1) < 0.05);
}

// Near the pole a small step in right ascension turns the picture. The old map, moved and
// turned, must show the stars where a new map shows them.
void SimulatedStarsTest::turnsWithTheMountNearThePole()
{
    SimulatedSkySettings settings = still_;
    settings.cameraAngleDeg = 20;
    settings.focalLengthMm = 300;
    QTemporaryDir folder;
    // Four stars around 40 degrees, 89 degrees.
    writeCatalogue(folder.path(), {{"3601", 40, 89, 6}, {"3601", 30, 89.2, 6}, {"3601", 60, 88.9, 6}, {"3601", 35, 88.7, 6}});
    const auto made = sky(settings, sensor_, aimedAt(40, 89));
    made->setCatalogue(folder.path().toStdWString());
    const double middleX = 0.5 * (sensor_.width - 1), middleY = 0.5 * (sensor_.height - 1);
    QTRY_VERIFY(spot(frame(*made), middleX, middleY).electrons > 1000);
    const auto places = [&](const std::vector<uint8_t>& picture) {
        std::vector<Spot> found;
        for (int y = 12; y < sensor_.height - 12; ++y)
            for (int x = 12; x < sensor_.width - 12; ++x)
            {
                const size_t at = 2 * (static_cast<size_t>(y) * sensor_.width + x);
                if (picture[at + 1] < 15 || std::ranges::any_of(found, [&](const Spot& s) { return std::hypot(s.x - x, s.y - y) < 12; })) continue;
                const Spot rough = spot(picture, x, y);
                found.push_back(spot(picture, rough.x, rough.y));
            }
        std::ranges::sort(found, {}, &Spot::x);
        return found;
    };
    const auto before = places(frame(*made));
    const MountStance moved = aimedAt(44, 89.01);
    stance_ = moved;
    const auto turned = places(frame(*made)); // Still with the old map.
    QCOMPARE(before.size(), 4u);
    QCOMPARE(turned.size(), 4u);
    stance_ = aimedAt(200, 80);
    (void)frame(*made);
    QTest::qWait(400);
    stance_ = moved;
    QTRY_COMPARE(places(frame(*made)).size(), 4u);
    const auto fresh = places(frame(*made));
    double step = 0;
    for (size_t i = 0; i < 4; ++i)
    {
        step = std::max(step, std::hypot(turned[i].x - before[i].x, turned[i].y - before[i].y));
        QVERIFY2(std::hypot(turned[i].x - fresh[i].x, turned[i].y - fresh[i].y) < 0.2, qPrintable(QString("%1, %2 against %3, %4").arg(turned[i].x).arg(turned[i].y).arg(fresh[i].x).arg(fresh[i].y)));
    }
    QVERIFY2(step > 20, qPrintable(QString::number(step)));
}

void SimulatedStarsTest::astapSolvesTheField_data()
{
    QTest::addColumn<int>("camera"); // Place in simulatedSensors().
    QTest::addColumn<double>("focal");
    QTest::addColumn<double>("latitude");
    QTest::addColumn<double>("hour");
    QTest::addColumn<double>("dec");
    QTest::addColumn<double>("angle");
    QTest::addColumn<bool>("mirrored");
    QTest::addColumn<double>("up");
    QTest::addColumn<double>("east");
    QTest::newRow("north") << 3 << 1280.0 << 50.0 << -30.0 << 40.0 << 0.0 << false << 0.0 << 0.0;
    QTest::newRow("north, turned and mirrored") << 3 << 1280.0 << 50.0 << 25.0 << 20.0 << 110.0 << true << 0.0 << 0.0;
    QTest::newRow("north, crooked mount") << 3 << 1280.0 << 50.0 << -40.0 << 30.0 << -35.0 << false << 90.0 << -120.0;
    QTest::newRow("south, turned") << 3 << 1280.0 << -35.0 << -30.0 << -30.0 << 60.0 << false << 0.0 << 0.0;
    QTest::newRow("south, crooked mount, mirrored") << 3 << 1280.0 << -35.0 << 40.0 << -50.0 << -80.0 << true << -60.0 << 75.0;
    QTest::newRow("small telescope, ASI120MM") << 0 << 400.0 << 50.0 << 20.0 << 55.0 << 15.0 << false << 0.0 << 0.0;
    QTest::newRow("large sensor") << 4 << 1280.0 << 50.0 << -35.0 << 60.0 << 0.0 << false << 0.0 << 0.0;
}

void SimulatedStarsTest::astapSolvesTheField()
{
    if (astap().isEmpty()) QSKIP("ASTAP with its star database D50 is not installed");
    QFETCH(int, camera);
    QFETCH(double, focal);
    QFETCH(double, latitude);
    QFETCH(double, hour);
    QFETCH(double, dec);
    QFETCH(double, angle);
    QFETCH(bool, mirrored);
    QFETCH(double, up);
    QFETCH(double, east);
    const SimulatedSensor sensor = simulatedSensors()[camera];
    SimulatedSkySettings settings;
    settings.picture = SimulatedPicture::Stars;
    settings.focalLengthMm = focal;
    settings.apertureMm = focal / 6.4;
    settings.cameraAngleDeg = angle;
    settings.mirrored = mirrored;
    settings.axis = {up, east};
    const auto utcNow = std::chrono::system_clock::now();
    const MountStance stance{greenwichSiderealDeg(utcNow) + kLongitude - hour, dec, kLongitude, false, Clock::now() - std::chrono::hours(1)};
    SimulatedSky made(nullptr);
    made.setSettings(settings);
    made.setCatalogue(QFileInfo(astap()).path().toStdWString());
    made.setPlace(latitude, kLongitude);
    made.setStance([stance] { return stance; });
    made.setCamera(sensor, {0, 0, sensor.width, sensor.height});
    QTRY_VERIFY_WITH_TIMEOUT(made.ready() || !made.problem().empty(), 10000);
    QVERIFY2(made.ready(), made.problem().c_str());

    auto taken = std::make_shared<Frame>();
    taken->width = sensor.width;
    taken->height = sensor.height;
    taken->format = PixelFormat::Mono16;
    taken->significantBits = 16;
    taken->data.resize(frameBytes(sensor.width, sensor.height, PixelFormat::Mono16));
    const SimulatedSky::Exposure exposure{2, 0.0 + sensor.startGain, 0.0 + sensor.startOffset, 1, PixelFormat::Mono16};
    const auto draw = [&] { made.draw(taken->data, exposure, Clock::now()); };
    const auto began = Clock::now();
    draw();
    QTRY_VERIFY_WITH_TIMEOUT((draw(), measureStarField(*taken).peaks >= 20), 15000);
    const double ready = std::chrono::duration<double>(Clock::now() - began).count();
    if (const QString pictures = qEnvironmentVariable("SELENEWATCH_SIMULATED_PICTURES"); !pictures.isEmpty())
        QImage(taken->data.data(), sensor.width, sensor.height, sensor.width * 2, QImage::Format_Grayscale16)
            .save(QDir(pictures).filePath(QString("stars %1.png").arg(QTest::currentDataTag())));

    const auto pose = skyPose(stance, settings.axis, latitude, kLongitude, std::chrono::system_clock::now());
    QVERIFY(pose);
    const double scale = SimulatedSky::arcsecPerPixel(settings, sensor);
    SolveOptions options{StarSolver::Astap, astap(), sensor.height * scale / 3600};
    // Half a degree beside, as a mount would know it.
    options.centre = StarPosition{raOf(pose->centre), std::clamp(decOf(pose->centre) + 0.5, -90.0, 90.0)};
    const std::atomic_bool cancel{false};
    const SolveResult result = solveStarField(taken, options, {}, cancel);
    QVERIFY2(result.solution, qPrintable(result.message));
    const double off = arcsecBetween(direction(result.solution->raDeg, result.solution->decDeg), pose->centre);
    qInfo("stars after %.1f s; centre %.2f arcseconds off, scale %+.4f %%, %d peaks", ready, off, 100 * (result.solution->arcsecPerPixel / scale - 1), measureStarField(*taken).peaks);
    QVERIFY2(off < 2, qPrintable(QString::number(off)));
    QVERIFY(std::abs(result.solution->arcsecPerPixel / scale - 1) < 0.002);
    QCOMPARE(result.solution->mirrored, mirrored);
    // The top of the picture, from north to the east.
    const CameraAxes axes = cameraAxes(*pose, angle, mirrored);
    const double top = northAngle({axes.centre, axes.up});
    QVERIFY2(std::abs(std::remainder(result.solution->upAngleDeg - top, 360.0)) < 0.05,
        qPrintable(QString("%1 against %2").arg(result.solution->upAngleDeg).arg(top)));

    // Feature-144: with this solution, stars of the database are found at their places in the
    // picture. The places here are those with which the simulation drew them.
    const double half = sensor.height * scale / 7200;
    const auto around = StarCatalogue(QFileInfo(astap()).path().toStdWString()).around(pose->centre, 2 * half);
    int tried = 0, named = 0;
    double worst = 0;
    for (const CatalogueStar& star : around)
    {
        const double depth = dot(star.direction, axes.centre), pixels = 3600 / kDegrees / scale;
        const QPointF drawn{sensor.width / 2.0 + pixels * dot(star.direction, axes.right) / depth, sensor.height / 2.0 - pixels * dot(star.direction, axes.up) / depth};
        if (std::hypot(drawn.x() - sensor.width / 2.0, drawn.y() - sensor.height / 2.0) > 0.3 * sensor.height || star.magnitude > 12.5 || star.magnitude < 8 || tried == 6) continue;
        ++tried;
        KnownStar known;
        const StarPosition place = placeOf(star.direction);
        known.raDeg = place.raDeg;
        known.decDeg = place.decDeg;
        const StarMark mark = markStar(*taken, known, *result.solution, std::chrono::system_clock::now(), around);
        named += mark.identified;
        if (mark.identified) worst = std::max(worst, std::hypot(mark.place.x() - drawn.x(), mark.place.y() - drawn.y()));
        else qInfo("magnitude %.1f: %s", star.magnitude, qPrintable(mark.reason));
        QVERIFY(mark.inPicture && std::hypot(mark.place.x() - drawn.x(), mark.place.y() - drawn.y()) < 4);
        if (tried == 1) qInfo("compared with %d stars", mark.compared);
    }
    qInfo("%d of %d stars got their name, at most %.2f pixels off", named, tried, worst);
    QVERIFY(tried == 0 || named >= tried - 1);
}

void SimulatedStarsTest::followsATelescopeSimulator()
{
    const QString simulator = qEnvironmentVariable("SELENEWATCH_TEST_ASCOM_SIM");
    if (simulator.isEmpty()) QSKIP("Set SELENEWATCH_TEST_ASCOM_SIM to an ASCOM mount simulator that tracks");
    const SimulatorPlace putBack(simulator);
    const TelescopeFollower follower(simulator.toStdString(), kLatitude, kLongitude);
    QTRY_VERIFY_WITH_TIMEOUT(follower.stance(), 15000);
    QTest::qWait(2000);
    const auto first = follower.stance();
    QTest::qWait(3000);
    const auto later = follower.stance();
    QVERIFY(first && later);
    // It tracks, so it has not slewed, and its clock runs like ours.
    QVERIFY(first->since == later->since);
    QVERIFY(3600 * std::abs(std::remainder(later->raDeg - first->raDeg, 360.0)) < 1);
    QVERIFY(3600 * std::abs(std::remainder(later->longitudeDeg - first->longitudeDeg, 360.0)) < 1);
    // A Sync changes what the mount says. The tube stands still, and so does the picture.
    // Far from the pole, where an hour angle means something.
    AscomMount mount(simulator.toStdString());
    mount.connect();
    QVERIFY(mount.state().connected && mount.liveMotion() && mount.liveMotion()->canSync());
    auto said = mount.pointing();
    QVERIFY(said && said->hourAngleDeg);
    mount.liveMotion()->slewAsync(std::fmod(said->raDeg + *said->hourAngleDeg + 330, 360), std::copysign(40, said->latitude));
    QTest::qWait(1000);
    QTRY_VERIFY_WITH_TIMEOUT(!mount.state().slewing, 60000);
    QTest::qWait(500);
    said = mount.pointing();
    const auto before = follower.stance();
    QVERIFY(said && before && std::abs(before->decDeg - said->decDeg) < 0.02);
    const double dec = said->decDeg - std::copysign(1, said->decDeg);
    mount.liveMotion()->sync(std::fmod(said->raDeg + 1.5, 360), dec);
    QTest::qWait(1500);
    QVERIFY(std::abs(mount.pointing()->decDeg - dec) < 0.05);
    const auto after = follower.stance();
    QVERIFY(after && after->since == before->since);
    QVERIFY2(std::abs(std::remainder(after->raDeg - before->raDeg, 360.0)) < 0.02 && std::abs(after->decDeg - before->decDeg) < 0.02,
        qPrintable(QString("%1 %2, before %3 %4").arg(after->raDeg).arg(after->decDeg).arg(before->raDeg).arg(before->decDeg)));
    mount.liveMotion()->sync(said->raDeg, said->decDeg); // As it was.
    QTest::qWait(500);
    // No place on Earth: the simulator refuses it, says so, and is still followed.
    TelescopeFollower refused(simulator.toStdString(), 200, kLongitude);
    QCOMPARE(refused.homeProblem(), std::string());
    refused.toPoleHome();
    QTRY_VERIFY_WITH_TIMEOUT(!refused.homeProblem().empty(), 15000);
    QVERIFY2(refused.homeProblem().starts_with("The simulator did not take your latitude and longitude."), refused.homeProblem().c_str());
    QTRY_VERIFY_WITH_TIMEOUT(refused.stance() && refused.problem().empty(), 5000);
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    SimulatedStarsTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "simulated_stars_tests.moc"
