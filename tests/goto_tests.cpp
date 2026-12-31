// Features 129 and 143, Go to…: the geometry, and whole runs with a scripted mount that
// turns at a limited speed, changes its side of the pier and is off by some degrees. No camera,
// solver, driver or saved settings take part.

#include "crooked_mount.h"
#include "guiding/guider.h"
#include "mounts/slew_watch.h"
#include "recording/event_writer.h"
#include "session/goto_run.h"
#include "simulation/star_direction.h"
#include "sky/equator.h"
#include "sky/moon_position.h"
#include "sky/planet_position.h"
#include "sky/target_aim.h"

#include <QtCore/QLocale>
#include <QtCore/QRegularExpression>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimeZone>
#include <QtTest/QtTest>

#include <atomic>
#include <cmath>
#include <numbers>

using namespace std::chrono;
using State = GotoRun::State;
using Outcome = GotoRun::Outcome;

namespace {

constexpr double kDegree = std::numbers::pi / 180;

system_clock::time_point at(const char* utc)
{
    return system_clock::time_point{milliseconds{QDateTime::fromString(utc, Qt::ISODate).toMSecsSinceEpoch()}};
}

// Invented: a place where the target stands two hours past the meridian now. It is
// practice, so the Sun does not matter.
TargetSite siteUnder(const GotoTarget& target)
{
    const auto now = system_clock::now();
    const double ra = equatorOfDate(targetPlace(target, {10, 0, true}, now).j2000, now).raDeg;
    return {10, std::remainder(ra + 30 - greenwichSiderealDeg(now), 360.0), true};
}

struct Script
{
    TargetSite place;
    StarPosition start{};              // Of date, as the mount says.
    PierSide pier = PierSide::West, arrives = PierSide::West;
    bool saysSide = true;
    double speed = 60;                 // Degrees per second.
    // Where the camera looks, less what the mount says. A Sync takes it away. After the next
    // slew the second one is left, as with a crooked mount.
    double raOff = 0, decOff = 0, raLeft = 0, decLeft = 0;
    double wander = 0;                 // Added to the declination with each slew, to and fro.
    bool hasSync = true, deafToSync = false;
    double syncLimit = 22;             // As EQMOD has it, for each axis.
    std::atomic<int> synced{};
    std::atomic<bool> deadAbort{false}, stuck{false}, sinks{false};
    std::atomic<int> sent{}, aborted{};
    std::atomic<PierSide> answers{PierSide::Unknown}; // Another prediction than arrives, once set.
};

class SkyMount final : public Mount, public SetupMotion
{
public:
    explicit SkyMount(Script& script) : script_(script), from_(script.start), to_(script.start) {}
    std::string name() const override { return "Scripted sky mount"; }
    void connect() override {}
    void disconnect() override {}
    void pulseGuide(GuideDirection, int) override { throw std::runtime_error("Unexpected pulse."); }
    void stopTracking() override { throw std::runtime_error("Unexpected tracking change."); }
    SetupMotion* liveMotion() override { return this; }
    PierSide destinationSide(double, double) override
    {
        if (!script_.saysSide) throw std::runtime_error("Not implemented.");
        return script_.answers != PierSide::Unknown ? script_.answers.load() : script_.arrives;
    }
    void slewAsync(double raDeg, double decDeg) override
    {
        from_ = here();
        to_ = {raDeg, decDeg};
        began_ = steady_clock::now();
        ++script_.sent;
        if (script_.synced) { script_.raOff = script_.raLeft; script_.decOff = script_.decLeft; }
        script_.decOff += script_.wander * (script_.sent % 2 ? 1 : -1);
    }
    bool canSync() override { return script_.hasSync; }
    void sync(double raDeg, double decDeg) override
    {
        const StarPosition p = here();
        if (std::abs(std::remainder(raDeg - p.raDeg, 360.0)) > script_.syncLimit || std::abs(decDeg - p.decDeg) > script_.syncLimit)
            throw std::runtime_error("RaDec sync was rejected.");
        ++script_.synced;
        if (script_.deafToSync) return;
        from_ = to_ = {raDeg, decDeg};
        script_.raOff = script_.decOff = 0;
    }
    void abortSlew() override
    {
        ++script_.aborted;
        if (script_.deadAbort) throw std::runtime_error("The abort was lost.");
        from_ = to_ = here();
        script_.stuck = false;
    }
    MountState state() override
    {
        MountState s;
        s.connected = s.tracking = s.canPulseGuide = true;
        s.slewing = script_.stuck || share() < 1;
        s.pierSide = script_.sent && share() > 0.5 ? script_.arrives : script_.pier;
        return s;
    }
    std::optional<MountPointing> pointing() override
    {
        const StarPosition p = here();
        const auto now = system_clock::now();
        const SkyDirection up = directionOf(p, script_.place.latitude, script_.place.longitude, now);
        return MountPointing{up.azimuth, script_.sinks && script_.sent ? -3 : std::max(up.altitude, 0.0), script_.place.latitude, script_.place.longitude, now, true, true,
            p.raDeg, p.decDeg, 1, PierSide::Unknown, false};
    }

private:
    double share() const
    {
        const double way = mountDistance(from_.raDeg, from_.decDeg, to_.raDeg, to_.decDeg);
        const double done = duration<double>(steady_clock::now() - began_).count() * script_.speed;
        return way < 1e-6 ? 1 : std::min(script_.stuck ? 0.4 : 1.0, done / way);
    }
    StarPosition here() const
    {
        const double k = share();
        return {std::fmod(from_.raDeg + k * std::remainder(to_.raDeg - from_.raDeg, 360.0) + 360, 360), from_.decDeg + k * (to_.decDeg - from_.decDeg)};
    }
    Script& script_;
    StarPosition from_, to_;
    steady_clock::time_point began_{};
};

struct Fixture
{
    QTemporaryDir directory;
    QObject context;
    EventWriter writer{&context, directory.path(), size_t{1} << 20, {}};
    Script script;
    Guider guider{writer, {}};
    std::unique_ptr<GotoRun> run;

    GotoTarget target = SkyTarget::Saturn;

    void start(std::optional<double> dec = {})
    {
        script.place = siteUnder(target);
        const StarPosition there = now();
        script.start = {std::fmod(there.raDeg + 300, 360), dec.value_or(40)}; // About 60 degrees from the target.
        guider.requestConnect([this] { return std::make_unique<SkyMount>(script); });
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mountConnected, 3000);
        run = std::make_unique<GotoRun>(guider, script.place, guider.status().guide.liveConnection);
    }
    bool reaches(State state, int ms = 15000)
    {
        QDeadlineTimer limit(ms);
        while (run->state() != state && !limit.hasExpired())
        {
            QTest::qWait(20);
            run->poll();
        }
        return run->state() == state;
    }
    [[nodiscard]] StarPosition now() const
    {
        const auto utc = system_clock::now();
        return equatorOfDate(targetPlace(target, script.place, utc).j2000, utc);
    }
    // The stars where the camera looks now.
    void solve(double nearEnough = 0.05)
    {
        const auto p = guider.requestPointing().get();
        QTest::qWait(60);
        const auto utc = system_clock::now();
        const StarPosition seen = equatorOf2000({p.raDeg + script.raOff, p.decDeg + script.decOff}, utc);
        run->solved(PolarSample{{seen.raDeg, seen.decDeg, 1, 0, false}, utc, steady_clock::now(), 0.02}, {}, nearEnough);
    }
    bool toApproval()
    {
        run->look(target);
        if (!reaches(State::Solve)) return false;
        solve();
        return reaches(State::Approval);
    }
    // As the window does it, which discards the calibration of the guiding first.
    void approve()
    {
        guider.discardForSlews();
        run->approve();
    }
    // From an approval to the next picture of the stars.
    bool toNextPicture()
    {
        approve();
        return reaches(State::Moving) && reaches(State::Solve, 20000);
    }
};

} // namespace

class GotoTest : public QObject
{
    Q_OBJECT

private slots:
    void theEquatorTurns()
    {
        // Meeus, Astronomical Algorithms, example 21.b: theta Persei for 13.19 November 2028.
        const auto when = at("2028-11-13T04:32:29Z");
        const StarPosition then = equatorOfDate({41.054063, 49.227750}, when);
        QVERIFY2(std::abs(then.raDeg - 41.547214) < 2e-6 && std::abs(then.decDeg - 49.348483) < 2e-6,
            qPrintable(QString("%1 %2").arg(then.raDeg, 0, 'f', 6).arg(then.decDeg, 0, 'f', 6)));
        const StarPosition back = equatorOf2000(then, when);
        QVERIFY(std::abs(back.raDeg - 41.054063) < 1e-9 && std::abs(back.decDeg - 49.227750) < 1e-9);
    }

    void onlyWithTheMoonUpAndTheSunDown()
    {
        // A place in the Atlantic Ocean. The first quarter of 16 December 2026 is near.
        const TargetSite night{50, -30};
        QVERIFY2(targetProblem(SkyTarget::Moon, night, at("2026-12-17T21:00:00Z")).isEmpty(), qPrintable(targetProblem(SkyTarget::Moon, night, at("2026-12-17T21:00:00Z"))));
        const QString day = targetProblem(SkyTarget::Moon, night, at("2026-12-17T15:00:00Z"));
        QVERIFY2(day.contains("The Sun is above the horizon"), qPrintable(day));
        TargetSite practice = night;
        practice.simulated = true;
        QVERIFY(!targetProblem(SkyTarget::Moon, practice, at("2026-12-17T15:00:00Z")).contains("Sun"));
        const QString down = targetProblem(SkyTarget::Moon, night, at("2026-12-18T06:00:00Z"));
        QVERIFY2(down.contains("The Moon is below the horizon. It reaches 10° at 18 Dec") && down.endsWith("UTC."), qPrintable(down));
    }

    // JPL Horizons, astrometric J2000 from the centre of the Earth, on dates that were not
    // used when the calculation was chosen.
    void planetsStandWhereHorizonsSays()
    {
        struct { const char* utc; double jupiter[2], saturn[2], uranus[2], neptune[2]; } const known[] = {
            {"2026-12-31T18:00:00Z", {148.64246, 13.69979}, {8.26418, 0.89216}, {59.85881, 20.40567}, {1.77389, -0.73292}},
            {"2027-03-09T21:00:00Z", {141.17265, 16.33156}, {13.50540, 3.33740}, {59.59722, 20.37365}, {3.41672, 0.01079}},
            {"2029-08-20T03:00:00Z", {201.77454, -7.94083}, {52.55324, 16.63121}, {76.55510, 22.87422}, {10.12486, 2.69875}},
            {"2033-11-05T12:00:00Z", {329.89736, -13.52811}, {112.47243, 21.43889}, {95.84712, 23.59001}, {16.82837, 5.34276}},
            {"2041-05-27T06:00:00Z", {200.87361, -7.23219}, {197.23976, -4.42459}, {126.78970, 19.76484}, {34.38521, 11.94958}},
            {"2049-02-14T00:00:00Z", {79.43051, 22.82553}, {293.59797, -21.47531}, {165.56660, 7.04901}, {48.47538, 16.18258}}};
        for (const auto& row : known)
            for (const auto& [planet, place] : {std::pair{Planet::Jupiter, row.jupiter}, {Planet::Saturn, row.saturn}, {Planet::Uranus, row.uranus}, {Planet::Neptune, row.neptune}})
            {
                const StarPosition p = planetPosition(planet, at(row.utc));
                const double off = 60 * mountDistance(p.raDeg, p.decDeg, place[0], place[1]);
                QVERIFY2(off < 1.5, qPrintable(QString("%1 planet %2: %3 arcminutes").arg(row.utc).arg(static_cast<int>(planet)).arg(off)));
            }
    }

    // The program's own sidereal time against that of the simulated sky, and the direction
    // against the Moon's, which is calculated in another way.
    void knowsWhereInTheSky()
    {
        for (const char* utc : {"2026-12-31T18:00:00Z", "2031-06-02T04:30:00Z"})
        {
            const auto when = at(utc);
            QVERIFY(std::abs(std::remainder(siderealOverGreenwich(when) - greenwichSiderealDeg(when), 360.0)) < 0.001);
            const auto moon = topocentricMoon(geocentricMoon(when), 50, -30);
            const SkyDirection d = directionOf({moon.rightAscensionDeg, moon.declinationDeg}, 50, -30, when);
            QVERIFY2(std::abs(d.altitude - moon.direction.altitude) < 0.01 && std::abs(std::remainder(d.azimuth - moon.direction.azimuth, 360.0)) < 0.02,
                qPrintable(QString("%1 %2, %3 %4").arg(d.altitude).arg(moon.direction.altitude).arg(d.azimuth).arg(moon.direction.azimuth)));
        }
    }

    void saysWhenAPlanetIsHighEnough()
    {
        const TargetSite night{50, -30};
        const auto when = at("2026-12-17T21:00:00Z");
        QVERIFY(targetProblem(SkyTarget::Saturn, night, when).isEmpty() && targetProblem(SkyTarget::Uranus, night, when).isEmpty());
        const QString low = targetProblem(SkyTarget::Jupiter, night, when);
        const auto told = QRegularExpression("^Jupiter is .* It reaches 10° at (\\d\\d \\w+ \\d\\d:\\d\\d) UTC\\.$").match(low);
        QVERIFY2(told.hasMatch(), qPrintable(low));
        const auto rises = at(qPrintable(QDateTime(QLocale::c().toDate("2026 " + told.captured(1).left(6), "yyyy dd MMM"),
            QTime::fromString(told.captured(1).right(5), "HH:mm"), QTimeZone::UTC).toString(Qt::ISODate)));
        const double height = targetPlace(SkyTarget::Jupiter, night, rises).direction.altitude;
        QVERIFY2(rises > when && rises < when + 24h && std::abs(height - 10) < 0.3, qPrintable(QString::number(height)));
        // Never there: Uranus from far in the south.
        QVERIFY(!targetProblem(SkyTarget::Uranus, {-75, -30, true}, when).contains("reaches"));
    }

    void aimsWithTheErrorOfTheMount()
    {
        const auto when = at("2026-12-17T21:00:00Z");
        const TargetSite place{50, -30};
        const StarPosition saturn2000 = targetPlace(SkyTarget::Saturn, place, when).j2000, saturn = equatorOfDate(saturn2000, when);
        const StarPosition says{saturn.raDeg + 40, 55};
        // A mount without error is told the target itself, in its own coordinates.
        TargetAim aim = aimAt(SkyTarget::Saturn, place, equatorOf2000(says, when), says, 1, when);
        QVERIFY2(aim.problem.isEmpty() && !aim.beside && !aim.nearPole, qPrintable(aim.problem));
        QVERIFY(aim.mountOff < 1e-6 && mountDistance(aim.slewTo.raDeg, aim.slewTo.decDeg, saturn.raDeg, saturn.decDeg) < 1e-6);
        aim = aimAt(SkyTarget::Saturn, place, says, says, 2, when);
        QVERIFY(mountDistance(aim.slewTo.raDeg, aim.slewTo.decDeg, saturn2000.raDeg, saturn2000.decDeg) < 1e-6);
        // The two differ: 27 years of precession.
        QVERIFY(mountDistance(saturn2000.raDeg, saturn2000.decDeg, saturn.raDeg, saturn.decDeg) > 0.2);
        QVERIFY(aimAt(SkyTarget::Saturn, place, says, says, 3, when).problem.contains("coordinate system 3"));
        // The program has no limit of its own.
        aim = aimAt(SkyTarget::Saturn, place, {says.raDeg, says.decDeg - 40}, says, 1, when);
        QVERIFY(aim.problem.isEmpty() && aim.mountOff > 39);
        QVERIFY(aimAt(SkyTarget::Saturn, place, {says.raDeg, 80}, says, 1, when).nearPole);
    }

    // First to a place beside the Moon, higher in the sky and on the same hour angle, and from there to the Moon.
    void stopsBesideTheMoon()
    {
        const auto when = at("2026-12-17T21:00:00Z");
        for (const TargetSite site : {TargetSite{50, -30}, TargetSite{-35, -30, true}})
        {
            const TargetPlace moon = targetPlace(SkyTarget::Moon, site, when);
            const StarPosition far{moon.j2000.raDeg + 50, 20}, close{moon.j2000.raDeg + 2, moon.j2000.decDeg + 6};
            TargetAim aim = aimAt(SkyTarget::Moon, site, far, far, 2, when);
            QVERIFY(aim.beside && std::abs(mountDistance(aim.slewTo.raDeg, aim.slewTo.decDeg, moon.j2000.raDeg, moon.j2000.decDeg) - kBesideMoonDegrees) < 1e-6);
            QVERIFY(std::abs(std::remainder(aim.slewTo.raDeg - moon.j2000.raDeg, 360.0)) < 1e-6);
            QVERIFY(directionOf(equatorOfDate(aim.slewTo, when), site.latitude, site.longitude, when).altitude > moon.direction.altitude);
            aim = aimAt(SkyTarget::Moon, site, close, close, 2, when);
            QVERIFY(!aim.beside && mountDistance(aim.slewTo.raDeg, aim.slewTo.decDeg, moon.j2000.raDeg, moon.j2000.decDeg) < 1e-6);
        }
    }

    // A crooked mount with a wrong home position, as three turns, that has no Sync. From
    // anywhere, also from the pole, where the solved right ascension says nothing, a second
    // solve beside the target brings the camera onto it.
    void secondSolveIsExact_data()
    {
        QTest::addColumn<double>("ra");
        QTest::addColumn<double>("dec");
        QTest::newRow("beside the target") << 5.0 << 10.0;
        QTest::newRow("across the sky") << 100.0 << 60.0;
        QTest::newRow("pole home") << 90.0 << 90.0;
        QTest::newRow("south") << -50.0 << -30.0;
    }
    void secondSolveIsExact()
    {
        QFETCH(double, ra);
        QFETCH(double, dec);
        const auto when = at("2026-12-17T21:00:00Z");
        const TargetSite place{50, -30};
        const StarPosition saturn = equatorOfDate(targetPlace(SkyTarget::Saturn, place, when).j2000, when);
        const auto looks = [&](StarPosition says) {
            crooked::Vector v{std::cos(says.decDeg * kDegree) * std::cos(says.raDeg * kDegree),
                std::cos(says.decDeg * kDegree) * std::sin(says.raDeg * kDegree), std::sin(says.decDeg * kDegree)};
            v = crooked::rotated(crooked::rotated(crooked::rotated(v, {0, 0, 1}, 2.5), {0, 1, 0}, -0.9), {1, 0, 0}, 1.4);
            return equatorOf2000({std::fmod(std::atan2(v[1], v[0]) / kDegree + 360, 360), std::asin(std::clamp(v[2], -1.0, 1.0)) / kDegree}, when);
        };
        StarPosition says{std::fmod(saturn.raDeg + ra + 360, 360), dec};
        double off[3];
        for (double& left : off)
        {
            const TargetAim aim = aimAt(SkyTarget::Saturn, place, looks(says), says, 1, when);
            QVERIFY2(aim.problem.isEmpty(), qPrintable(aim.problem));
            says = aim.slewTo;
            left = aimAt(SkyTarget::Saturn, place, looks(says), says, 1, when).fromCamera;
        }
        QVERIFY2(off[0] < 6 && off[1] < 0.2 && off[2] < 0.01, qPrintable(QString("%1 %2 %3").arg(off[0]).arg(off[1]).arg(off[2])));
    }

    // The whole run after one approval: one Sync, the slew, a picture, a correction, a picture.
    void syncsSlewsAndCorrects()
    {
        Fixture f;
        f.script.raOff = 2.5;
        f.script.decOff = -1.2;
        f.script.raLeft = 0.9;
        f.script.decLeft = 0.5;
        f.script.arrives = PierSide::East;
        f.start();
        QVERIFY2(f.toApproval(), qPrintable(f.run->message()));
        const auto plan = *f.run->plan();
        QVERIFY(plan.flips() && !plan.mayFlip() && plan.sync && !plan.farOff() && !plan.correction);
        QVERIFY(plan.aim.mountOff > 1.5 && plan.aim.mountOff < 3 && plan.travel > 40);
        QCOMPARE(f.script.sent + f.script.synced, 0); // Nothing happens before the approval.
        f.approve();
        QVERIFY2(f.reaches(State::Moving), qPrintable(f.run->message()));
        QCOMPARE(f.script.synced.load(), 1);
        QTRY_VERIFY(f.guider.status().guide.setupPosition.has_value());
        QVERIFY2(f.reaches(State::Solve, 20000), qPrintable(f.run->message()));
        f.script.pier = PierSide::East;
        f.solve();
        QVERIFY2(f.reaches(State::Moving), qPrintable(f.run->message())); // Without a question.
        QVERIFY(f.run->plan()->correction && !f.run->plan()->sync && f.run->plan()->travel < 2);
        QVERIFY(f.reaches(State::Solve, 20000));
        f.solve();
        QVERIFY(f.reaches(State::Idle));
        QCOMPARE(f.run->outcome(), Outcome::Near);
        QVERIFY2(f.run->plan()->aim.fromCamera < 0.05, qPrintable(QString::number(f.run->plan()->aim.fromCamera)));
        QCOMPARE(f.script.sent.load(), 2);
        QCOMPARE(f.script.synced.load(), 1);
        QCOMPARE(f.script.aborted.load(), 0);
        f.run->stop();
        QCOMPARE(f.run->state(), State::Idle);
        QCOMPARE(f.script.aborted.load(), 0);
    }

    // The mount decides how far it can be corrected. SeleneWatch only warns.
    void leavesTheLimitToTheMount()
    {
        {
            Fixture f;
            f.script.raOff = 21;
            f.script.decOff = -15;
            f.start();
            QVERIFY2(f.toApproval(), qPrintable(f.run->message()));
            QVERIFY(f.run->plan()->farOff() && f.run->plan()->sync);
            QVERIFY2(f.toNextPicture(), qPrintable(f.run->message()));
            f.solve();
            QVERIFY(f.reaches(State::Idle));
            QCOMPARE(f.run->outcome(), Outcome::Near);
        }
        {
            Fixture f;
            f.script.raOff = 40;
            f.start();
            QVERIFY(f.toApproval());
            f.approve();
            QVERIFY(f.reaches(State::Idle));
            QVERIFY2(f.run->message().contains("refused the Sync") && f.run->message().contains("rejected") && f.run->message().contains("nothing is moved")
                && f.run->message().contains("home position"), qPrintable(f.run->message()));
            QCOMPARE(f.run->outcome(), Outcome::None);
            QCOMPARE(f.script.sent.load(), 0);
        }
        {
            // It says yes, and keeps its old position.
            Fixture f;
            f.script.raOff = 3;
            f.script.deafToSync = true;
            f.start();
            QVERIFY(f.toApproval());
            f.approve();
            QVERIFY(f.reaches(State::Idle));
            QVERIFY2(f.run->message().contains("still gives a position") && f.run->message().contains("alignment points"), qPrintable(f.run->message()));
            QCOMPARE(f.script.sent.load(), 0);
        }
        {
            // Without a Sync the slew itself is corrected.
            Fixture f;
            f.script.hasSync = false;
            f.script.raOff = 2;
            f.start();
            QVERIFY(f.toApproval());
            QVERIFY(!f.run->plan()->sync);
            QVERIFY(f.toNextPicture());
            for (int i = 0; i < 2 && f.run->state() == State::Solve; ++i)
            {
                f.solve();
                QTRY_VERIFY_WITH_TIMEOUT((f.run->poll(), f.run->state() == State::Idle || f.script.sent == i + 2), 10000);
                if (f.run->state() != State::Idle) QVERIFY(f.reaches(State::Solve, 20000));
            }
            QCOMPARE(f.run->outcome(), Outcome::Near);
            QCOMPARE(f.script.synced.load(), 0);
        }
    }

    // At home the telescope looks at the pole. There a Sync would say something wrong about right ascension.
    void syncsAfterTheFirstSlewFromThePole()
    {
        Fixture f;
        f.script.raOff = 3;
        f.script.decOff = -1;
        f.start(88);
        QVERIFY2(f.toApproval(), qPrintable(f.run->message()));
        QVERIFY(f.run->plan()->aim.nearPole && !f.run->plan()->sync);
        QVERIFY(f.toNextPicture());
        QCOMPARE(f.script.synced.load(), 0);
        f.solve();
        QVERIFY2(f.reaches(State::Moving), qPrintable(f.run->message()));
        QCOMPARE(f.script.synced.load(), 1);
        QVERIFY(f.reaches(State::Solve, 20000));
        f.solve();
        QVERIFY(f.reaches(State::Idle));
        QCOMPARE(f.run->outcome(), Outcome::Near);
        QCOMPARE(f.script.sent.load(), 2);
    }

    // Feature-144: a star is one more target, with its own place.
    void goesToAStar()
    {
        const auto when = at("2026-12-17T21:00:00Z");
        const GotoTarget star("UCAC4 560-000001", {80, 25});
        QCOMPARE(targetName(star), QString("UCAC4 560-000001"));
        const TargetPlace place = targetPlace(star, {50, 10}, when);
        QVERIFY(place.j2000.raDeg == 80 && place.j2000.decDeg == 25 && place.direction.altitude > 40);
        const QString down = targetProblem(star, {50, 10}, at("2026-12-17T17:00:00Z"));
        QVERIFY2(down.isEmpty() || down.contains("UCAC4"), qPrintable(down));
        QVERIFY2(targetProblem(GotoTarget("X 1", {260, 25}), {50, 10}, when).contains("below the horizon. It reaches 10°"), "a star that is down");

        Fixture f;
        f.target = star;
        f.script.raOff = 2;
        f.script.raLeft = 0.8;
        f.start();
        QVERIFY2(f.toApproval(), qPrintable(f.run->message()));
        QVERIFY(!f.run->plan()->aim.beside); // The stars around it can be solved.
        QVERIFY(f.toNextPicture());
        f.solve();
        QVERIFY(f.reaches(State::Moving) && f.reaches(State::Solve, 20000));
        f.solve();
        QVERIFY(f.reaches(State::Idle));
        QCOMPARE(f.run->outcome(), Outcome::Near);
        QCOMPARE(f.run->target().star, star.star);
    }

    void goesToTheMoonInTwoSteps()
    {
        Fixture f;
        f.target = SkyTarget::Moon;
        f.script.raOff = 2;
        f.script.raLeft = 0.8;
        f.start();
        QVERIFY2(f.toApproval(), qPrintable(f.run->message()));
        QVERIFY(f.run->plan()->aim.beside);
        QVERIFY(f.toNextPicture());
        f.solve();
        QVERIFY2(f.reaches(State::Moving), qPrintable(f.run->message()));
        QVERIFY(!f.run->plan()->aim.beside && f.run->plan()->travel < GotoRun::kShortWayDegrees);
        QVERIFY(f.reaches(State::Idle, 20000)); // No stars are solved on the Moon.
        QCOMPARE(f.run->outcome(), Outcome::Slewed);
        QCOMPARE(f.script.sent.load(), 2);
        const auto p = f.guider.requestPointing().get();
        const StarPosition moon = f.now();
        const double off = mountDistance(p.raDeg + f.script.raOff, p.decDeg + f.script.decOff, moon.raDeg, moon.decDeg);
        QVERIFY2(off < 0.05, qPrintable(QString::number(off)));
    }

    // What the first approval does not cover is asked again.
    void asksAgain()
    {
        {
            Fixture f; // A long way is left.
            f.script.raOff = 2;
            f.script.decLeft = 9;
            f.start();
            QVERIFY(f.toApproval() && f.toNextPicture());
            f.solve();
            QVERIFY(f.reaches(State::Approval));
            QVERIFY2(f.run->message().contains("long") && f.run->plan()->correction, qPrintable(f.run->message()));
            QCOMPARE(f.script.sent.load(), 1);
            QVERIFY(f.toNextPicture());
            f.solve();
            QVERIFY(f.reaches(State::Idle));
            QCOMPARE(f.run->outcome(), Outcome::Near);
        }
        {
            Fixture f; // The correction would end on the other side of the pier.
            f.script.raOff = 2;
            f.script.decLeft = 1;
            f.start();
            QVERIFY(f.toApproval() && f.toNextPicture());
            f.script.answers = PierSide::East;
            f.solve();
            QVERIFY(f.reaches(State::Approval));
            QVERIFY2(f.run->message().contains("side of the pier") && f.run->plan()->flips(), qPrintable(f.run->message()));
            QCOMPARE(f.script.sent.load(), 1);
        }
        {
            Fixture f; // It never gets there.
            f.script.wander = 1.5;
            f.start();
            QVERIFY(f.toApproval() && f.toNextPicture());
            for (int i = 0; i < GotoRun::kCorrections; ++i)
            {
                f.solve();
                QVERIFY2(f.reaches(State::Moving) && f.reaches(State::Solve, 20000), qPrintable(f.run->message()));
            }
            f.solve();
            QVERIFY(f.reaches(State::Idle));
            QVERIFY2(f.run->message().contains("after 3 corrections"), qPrintable(f.run->message()));
            QCOMPARE(f.run->outcome(), Outcome::Slewed);
            QCOMPARE(f.script.sent.load(), 1 + GotoRun::kCorrections);
        }
        {
            Fixture f; // No stars after the slew.
            f.start();
            QVERIFY(f.toApproval() && f.toNextPicture());
            f.run->solved({}, "No stars were found.");
            QCOMPARE(f.run->state(), State::Idle);
            QCOMPARE(f.run->outcome(), Outcome::Slewed);
            QCOMPARE(f.run->message(), QString("No stars were found."));
        }
    }

    // STOP during the Sync, and between the first slew and its correction.
    void stopsBetweenTheSteps()
    {
        Fixture f;
        f.script.raOff = 2;
        f.script.decLeft = 1;
        f.start();
        QVERIFY(f.toApproval());
        f.approve();
        QVERIFY(f.reaches(State::Syncing));
        f.run->stop();
        QVERIFY(f.reaches(State::Idle));
        QVERIFY2(f.run->message().startsWith("Stopped.") && f.run->message().contains("did not move"), qPrintable(f.run->message()));
        QCOMPARE(f.script.sent.load(), 0);
        QVERIFY(f.toApproval() && f.toNextPicture());
        f.run->stop();
        QCOMPARE(f.run->state(), State::Idle);
        QTest::qWait(1500);
        f.run->poll();
        QCOMPARE(f.run->state(), State::Idle);
        QCOMPARE(f.script.sent.load(), 1);
    }

    void stopsAtAnyTime()
    {
        Fixture f;
        f.start();
        f.script.speed = 4;
        f.run->look(f.target);
        f.run->stop();
        QCOMPARE(f.run->state(), State::Idle);
        QVERIFY(f.toApproval());
        f.approve();
        f.run->stop(); // While the mount is read for the last time.
        QTest::qWait(1500);
        f.run->poll();
        QCOMPARE(f.run->state(), State::Idle);
        QCOMPARE(f.script.sent.load(), 0);
        QVERIFY(f.toApproval());
        f.approve();
        QVERIFY(f.reaches(State::Moving));
        f.run->stop(); // In the second before the mount gets the command.
        QVERIFY(f.reaches(State::Idle));
        QVERIFY2(f.run->message() == "Stopped. The telescope did not move.", qPrintable(f.run->message()));
        QCOMPARE(f.script.sent.load(), 0);
        QVERIFY(f.toApproval());
        f.approve();
        QVERIFY(f.reaches(State::Moving));
        QTRY_COMPARE_WITH_TIMEOUT(f.script.sent.load(), 1, 5000);
        QTest::qWait(500);
        f.run->stop();
        QCOMPARE(f.run->state(), State::Stopping);
        QVERIFY(f.reaches(State::Idle));
        QVERIFY2(f.run->message().startsWith("Stopped.") && f.run->outcome() == Outcome::None, qPrintable(f.run->message()));
        QCOMPARE(f.script.aborted.load(), 1);
        // Nothing starts again by itself, and an approval does not count twice.
        f.approve();
        QCOMPARE(f.run->state(), State::Idle);
        QCOMPARE(f.script.sent.load(), 1);
    }

    void sendsTheStopAgainWhenItWasLost()
    {
        Fixture f;
        f.start();
        f.script.speed = 4;
        QVERIFY(f.toApproval());
        f.approve();
        QTRY_COMPARE_WITH_TIMEOUT((f.run->poll(), f.script.sent.load()), 1, 8000);
        f.script.stuck = f.script.deadAbort = true;
        f.run->stop();
        QVERIFY(f.reaches(State::Unknown));
        QVERIFY2(f.run->message().contains("stop at the mount"), qPrintable(f.run->message()));
        QCOMPARE(f.script.aborted.load(), 1);
        f.script.deadAbort = false;
        f.run->stop();
        QTRY_COMPARE_WITH_TIMEOUT(f.script.aborted.load(), 2, 3000);
        QTRY_VERIFY_WITH_TIMEOUT(!f.guider.status().guide.mount.slewing, 3000);
        f.run->look(f.target); // Final for this connection.
        QCOMPARE(f.run->state(), State::Unknown);
    }

    void refusesAndAborts()
    {
        {
            // The driver changes its mind about the side between the warning and the approval.
            Fixture f;
            f.start();
            QVERIFY(f.toApproval());
            QVERIFY(!f.run->plan()->flips());
            f.script.answers = PierSide::East;
            f.approve();
            QTest::qWait(50);
            QVERIFY(f.reaches(State::Approval));
            QTRY_VERIFY_WITH_TIMEOUT((f.run->poll(), f.run->plan()->flips()), 3000);
            QVERIFY(f.run->message().contains("Look at the warning again"));
            QCOMPARE(f.script.sent.load(), 0);
        }
        {
            // A driver without a prediction: allowed, and said.
            Fixture f;
            f.script.saysSide = false;
            f.start();
            QVERIFY(f.toApproval());
            QVERIFY(f.run->plan()->mayFlip() && !f.run->plan()->flips());
            f.approve();
            QVERIFY(f.reaches(State::Moving) && f.reaches(State::Solve, 20000));
        }
        {
            // On its way the mount reports a direction below the horizon.
            Fixture f;
            f.start();
            f.script.speed = 4;
            QVERIFY(f.toApproval());
            f.script.sinks = true;
            f.approve();
            QVERIFY(f.reaches(State::Moving));
            QTRY_VERIFY_WITH_TIMEOUT((f.run->poll(), f.script.aborted.load() == 1), 8000);
            QVERIFY(f.reaches(State::Unknown) || f.run->outcome() == Outcome::None);
        }
        {
            // No stars, and a picture from before the mount stood there.
            Fixture f;
            f.start();
            f.run->look(f.target);
            QVERIFY(f.reaches(State::Solve));
            f.run->solved({}, "No stars were found.");
            QCOMPARE(f.run->state(), State::Idle);
            QCOMPARE(f.run->message(), QString("No stars were found."));
            f.run->look(f.target);
            QVERIFY(f.reaches(State::Solve));
            f.run->solved(PolarSample{{10, 10, 1, 0, false}, system_clock::now() - 20s, steady_clock::now() - 20s, 0.02});
            QVERIFY2(f.run->message().contains("too old"), qPrintable(f.run->message()));
        }
        {
            // Another connection than the one that the window was opened for.
            Fixture f;
            f.start();
            f.guider.requestDisconnect();
            QTRY_VERIFY(!f.guider.status().guide.mountConnected);
            f.guider.requestConnect([&f] { return std::make_unique<SkyMount>(f.script); });
            QTRY_VERIFY(f.guider.status().guide.mountConnected);
            f.run->look(f.target);
            QVERIFY(f.reaches(State::Idle));
            QVERIFY2(f.run->message().contains("connected anew"), qPrintable(f.run->message()));
        }
    }

    // Without an approved reading for exactly this place the guide thread does nothing.
    void theGuideThreadKeepsItsOwnRules()
    {
        Fixture f;
        f.start();
        const StarPosition target = f.now();
        const SlewTarget there{target.raDeg, target.decDeg};
        const auto plain = f.guider.requestPointing().get();
        QCOMPARE(f.guider.requestSlew(plain, there).get().state, SetupResult::State::Refused); // No side was shown.
        const auto approved = f.guider.requestPointing(there).get();
        QVERIFY(approved.destination == PierSide::West);
        auto old = approved;
        old.utc -= 20s;
        QCOMPARE(f.guider.requestSlew(old, there).get().state, SetupResult::State::Refused);
        auto elsewhere = approved;
        elsewhere.decDeg -= 1;
        QCOMPARE(f.guider.requestSlew(elsewhere, there).get().state, SetupResult::State::Refused);
        QCOMPARE(f.guider.requestSlew(approved, {400, 0}).get().state, SetupResult::State::Refused);
        f.guider.offer({}, true); // Monitoring.
        QCOMPARE(f.guider.requestSlew(approved, there).get().state, SetupResult::State::Refused);
        QCOMPARE(f.guider.requestSync(approved, there).get().state, SetupResult::State::Refused);
        QCOMPARE(f.script.synced.load(), 0);
        QCOMPARE(f.script.sent.load(), 0);
        QCOMPARE(f.script.aborted.load(), 0);
    }
};

QTEST_GUILESS_MAIN(GotoTest)
#include "goto_tests.moc"
