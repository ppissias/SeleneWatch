// Feature-129, Go to the Moon: the geometry, and a slew with a scripted mount that turns
// at a limited speed, changes its side of the pier and is off by some degrees. No camera,
// solver, driver or saved settings take part.

#include "crooked_mount.h"
#include "guiding/guider.h"
#include "mounts/slew_watch.h"
#include "recording/event_writer.h"
#include "session/moon_slew.h"
#include "simulation/star_direction.h"
#include "sky/equator.h"
#include "sky/moon_aim.h"
#include "sky/moon_position.h"

#include <QtCore/QTemporaryDir>
#include <QtTest/QtTest>

#include <atomic>
#include <cmath>
#include <numbers>

using namespace std::chrono;
using State = MoonSlew::State;

namespace {

constexpr double kDegree = std::numbers::pi / 180;

system_clock::time_point at(const char* utc)
{
    return system_clock::time_point{milliseconds{QDateTime::fromString(utc, Qt::ISODate).toMSecsSinceEpoch()}};
}

double altitude(StarPosition ofDate, const MoonPlace& place, system_clock::time_point utc, double* azimuth = nullptr)
{
    const double hour = (greenwichSiderealDeg(utc) + place.longitude - ofDate.raDeg) * kDegree;
    const double dec = ofDate.decDeg * kDegree, lat = place.latitude * kDegree;
    const double up = std::sin(lat) * std::sin(dec) + std::cos(lat) * std::cos(dec) * std::cos(hour);
    if (azimuth)
        *azimuth = std::fmod(std::atan2(-std::cos(dec) * std::sin(hour), std::sin(dec) * std::cos(lat) - std::cos(dec) * std::cos(hour) * std::sin(lat)) / kDegree + 360, 360);
    return std::asin(up) / kDegree;
}

// Invented: a place where the Moon stands two hours past the meridian now. It is practice,
// so the Sun does not matter.
MoonPlace moonHigh()
{
    const auto now = system_clock::now();
    const double ra = topocentricMoon(geocentricMoon(now), 10, 0).rightAscensionDeg;
    return {10, std::remainder(ra + 30 - greenwichSiderealDeg(now), 360.0), true};
}

StarPosition moonNow(const MoonPlace& place)
{
    const auto moon = topocentricMoon(geocentricMoon(system_clock::now()), place.latitude, place.longitude);
    return {moon.rightAscensionDeg, moon.declinationDeg};
}

struct Script
{
    MoonPlace place;
    StarPosition start{};              // Of date, as the mount says.
    PierSide pier = PierSide::West, arrives = PierSide::West;
    bool saysSide = true;
    double speed = 60;                 // Degrees per second.
    double raOff = 0, decOff = 0;      // Where the camera looks, less what the mount says.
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
        double azimuth = 0;
        const double height = script_.sinks && script_.sent ? -3 : altitude(p, script_.place, now, &azimuth);
        return MountPointing{azimuth, height, script_.place.latitude, script_.place.longitude, now, true, true,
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
    std::unique_ptr<MoonSlew> run;

    void start()
    {
        script.place = moonHigh();
        const StarPosition moon = moonNow(script.place);
        script.start = {std::fmod(moon.raDeg + 300, 360), 40}; // 60 degrees from the Moon.
        guider.requestConnect([this] { return std::make_unique<SkyMount>(script); });
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mountConnected, 3000);
        run = std::make_unique<MoonSlew>(guider, script.place, guider.status().guide.liveConnection);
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
    // The stars where the camera looks now.
    void solve()
    {
        const auto p = guider.requestPointing().get();
        QTest::qWait(60);
        const auto utc = system_clock::now();
        const StarPosition seen = equatorOf2000({p.raDeg + script.raOff, p.decDeg + script.decOff}, utc);
        run->solved(PolarSample{{seen.raDeg, seen.decDeg, 1, 0, false}, utc, steady_clock::now(), 0.02});
    }
    bool toApproval()
    {
        run->look();
        if (!reaches(State::Solve)) return false;
        solve();
        return reaches(State::Approval);
    }
};

} // namespace

class MoonSlewTest : public QObject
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
        const MoonPlace night{50, -30};
        QVERIFY2(moonSlewProblem(night, at("2026-12-17T21:00:00Z")).isEmpty(), qPrintable(moonSlewProblem(night, at("2026-12-17T21:00:00Z"))));
        const QString day = moonSlewProblem(night, at("2026-12-17T15:00:00Z"));
        QVERIFY2(day.contains("The Sun is above the horizon"), qPrintable(day));
        MoonPlace practice = night;
        practice.simulated = true;
        QVERIFY(!moonSlewProblem(practice, at("2026-12-17T15:00:00Z")).contains("Sun"));
        const QString down = moonSlewProblem(night, at("2026-12-18T06:00:00Z"));
        QVERIFY2(down.contains("The Moon is below the horizon. It reaches 10° at 18 Dec") && down.endsWith("UTC."), qPrintable(down));
    }

    void aimsWithTheErrorOfTheMount()
    {
        const auto when = at("2026-12-17T21:00:00Z");
        const MoonPlace place{50, -30};
        const auto moon = topocentricMoon(geocentricMoon(when), 50, -30);
        const StarPosition moon2000 = equatorOf2000({moon.rightAscensionDeg, moon.declinationDeg}, when);
        const StarPosition says{moon.rightAscensionDeg + 40, 55};
        // A mount without error is told the Moon itself, in its own coordinates.
        MoonAim aim = aimAtMoon(place, equatorOf2000(says, when), says, 1, when);
        QVERIFY2(aim.problem.isEmpty(), qPrintable(aim.problem));
        QVERIFY(aim.mountOff < 1e-6 && mountDistance(aim.target.raDeg, aim.target.decDeg, moon.rightAscensionDeg, moon.declinationDeg) < 1e-6);
        aim = aimAtMoon(place, says, says, 2, when);
        QVERIFY(mountDistance(aim.target.raDeg, aim.target.decDeg, moon2000.raDeg, moon2000.decDeg) < 1e-6);
        // The two differ: 27 years of precession.
        QVERIFY(mountDistance(moon2000.raDeg, moon2000.decDeg, moon.rightAscensionDeg, moon.declinationDeg) > 0.2);
        QVERIFY(aimAtMoon(place, says, says, 3, when).problem.contains("coordinate system 3"));
        QVERIFY(aimAtMoon(place, {says.raDeg, says.decDeg - 11}, says, 1, when).problem.contains("Up to 10°"));
    }

    // A crooked mount with a wrong home position, as three turns. From anywhere, also from
    // the pole, where the solved right ascension says nothing, a second solve beside the
    // Moon brings the camera onto it.
    void secondSolveIsExact_data()
    {
        QTest::addColumn<double>("ra");
        QTest::addColumn<double>("dec");
        QTest::newRow("beside the Moon") << 5.0 << 10.0;
        QTest::newRow("across the sky") << 100.0 << 60.0;
        QTest::newRow("pole home") << 90.0 << 90.0;
        QTest::newRow("south") << -50.0 << -30.0;
    }
    void secondSolveIsExact()
    {
        QFETCH(double, ra);
        QFETCH(double, dec);
        const auto when = at("2026-12-17T21:00:00Z");
        const MoonPlace place{50, -30};
        const auto seen = topocentricMoon(geocentricMoon(when), 50, -30);
        const auto looks = [&](StarPosition says) {
            crooked::Vector v{std::cos(says.decDeg * kDegree) * std::cos(says.raDeg * kDegree),
                std::cos(says.decDeg * kDegree) * std::sin(says.raDeg * kDegree), std::sin(says.decDeg * kDegree)};
            v = crooked::rotated(crooked::rotated(crooked::rotated(v, {0, 0, 1}, 2.5), {0, 1, 0}, -0.9), {1, 0, 0}, 1.4);
            return equatorOf2000({std::fmod(std::atan2(v[1], v[0]) / kDegree + 360, 360), std::asin(std::clamp(v[2], -1.0, 1.0)) / kDegree}, when);
        };
        StarPosition says{std::fmod(seen.rightAscensionDeg + ra + 360, 360), dec};
        double off[3];
        for (double& left : off)
        {
            const MoonAim aim = aimAtMoon(place, looks(says), says, 1, when);
            QVERIFY2(aim.problem.isEmpty(), qPrintable(aim.problem));
            says = aim.target;
            left = aimAtMoon(place, looks(says), says, 1, when).moonFromCamera;
        }
        QVERIFY2(off[0] < 6 && off[1] < 0.2 && off[2] < 0.01, qPrintable(QString("%1 %2 %3").arg(off[0]).arg(off[1]).arg(off[2])));
    }

    void solvesSlewsAndSolvesAgain()
    {
        Fixture f;
        f.script.raOff = 2.5;
        f.script.decOff = -1.2;
        f.script.arrives = PierSide::East;
        f.start();
        QVERIFY2(f.toApproval(), qPrintable(f.run->message()));
        const auto plan = *f.run->plan();
        QVERIFY(plan.flips() && !plan.mayFlip());
        QVERIFY(plan.aim.mountOff > 1.5 && plan.aim.mountOff < 3 && plan.travel > 40);
        QCOMPARE(f.script.sent.load(), 0); // Nothing moves before the approval.
        f.run->approve();
        QVERIFY2(f.reaches(State::Moving), qPrintable(f.run->message()));
        QTRY_VERIFY(f.guider.status().guide.setupPosition.has_value());
        QVERIFY2(f.reaches(State::Idle, 20000) && f.run->arrived(), qPrintable(f.run->message()));
        // The mount's error is not the same everywhere, so the rest is corrected here.
        QVERIFY2(f.toApproval(), qPrintable(f.run->message()));
        QVERIFY(!f.run->arrived());
        QVERIFY2(f.run->plan()->aim.moonFromCamera < 6, qPrintable(QString::number(f.run->plan()->aim.moonFromCamera)));
        f.script.pier = PierSide::East;
        f.run->approve();
        QVERIFY(f.reaches(State::Moving) && f.reaches(State::Idle, 20000) && f.run->arrived());
        QVERIFY(f.toApproval());
        QVERIFY2(f.run->plan()->aim.moonFromCamera < 0.05, qPrintable(QString::number(f.run->plan()->aim.moonFromCamera)));
        QCOMPARE(f.script.sent.load(), 2);
        QCOMPARE(f.script.aborted.load(), 0);
        f.run->stop();
        QCOMPARE(f.run->state(), State::Idle);
        QVERIFY(f.run->message().contains("did not move"));
        QCOMPARE(f.script.aborted.load(), 0);
    }

    void stopsAtAnyTime()
    {
        Fixture f;
        f.start();
        f.script.speed = 4;
        f.run->look();
        f.run->stop();
        QCOMPARE(f.run->state(), State::Idle);
        QVERIFY(f.toApproval());
        f.run->approve();
        f.run->stop(); // While the mount is read for the last time.
        QTest::qWait(1500);
        f.run->poll();
        QCOMPARE(f.run->state(), State::Idle);
        QCOMPARE(f.script.sent.load(), 0);
        QVERIFY(f.toApproval());
        f.run->approve();
        QVERIFY(f.reaches(State::Moving));
        f.run->stop(); // In the second before the mount gets the command.
        QVERIFY(f.reaches(State::Idle));
        QVERIFY2(f.run->message() == "Stopped. The telescope did not move.", qPrintable(f.run->message()));
        QCOMPARE(f.script.sent.load(), 0);
        QVERIFY(f.toApproval());
        f.run->approve();
        QVERIFY(f.reaches(State::Moving));
        QTRY_COMPARE_WITH_TIMEOUT(f.script.sent.load(), 1, 5000);
        QTest::qWait(500);
        f.run->stop();
        QCOMPARE(f.run->state(), State::Stopping);
        QVERIFY(f.reaches(State::Idle));
        QVERIFY2(f.run->message().startsWith("Stopped.") && !f.run->arrived(), qPrintable(f.run->message()));
        QCOMPARE(f.script.aborted.load(), 1);
        // Nothing starts again by itself, and an approval does not count twice.
        f.run->approve();
        QCOMPARE(f.run->state(), State::Idle);
        QCOMPARE(f.script.sent.load(), 1);
    }

    void sendsTheStopAgainWhenItWasLost()
    {
        Fixture f;
        f.start();
        f.script.speed = 4;
        QVERIFY(f.toApproval());
        f.run->approve();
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
        f.run->look(); // Final for this connection.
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
            f.run->approve();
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
            f.run->approve();
            QVERIFY(f.reaches(State::Moving) && f.reaches(State::Idle, 20000) && f.run->arrived());
        }
        {
            // On its way the mount reports a direction below the horizon.
            Fixture f;
            f.start();
            f.script.speed = 4;
            QVERIFY(f.toApproval());
            f.script.sinks = true;
            f.run->approve();
            QVERIFY(f.reaches(State::Moving));
            QTRY_VERIFY_WITH_TIMEOUT((f.run->poll(), f.script.aborted.load() == 1), 8000);
            QVERIFY(f.reaches(State::Unknown) || !f.run->arrived());
        }
        {
            // No stars, and a picture from before the mount stood there.
            Fixture f;
            f.start();
            f.run->look();
            QVERIFY(f.reaches(State::Solve));
            f.run->solved({}, "No stars were found.");
            QCOMPARE(f.run->state(), State::Idle);
            QCOMPARE(f.run->message(), QString("No stars were found."));
            f.run->look();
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
            f.run->look();
            QVERIFY(f.reaches(State::Idle));
            QVERIFY2(f.run->message().contains("connected anew"), qPrintable(f.run->message()));
        }
    }

    // Without an approved reading for exactly this place the guide thread does nothing.
    void theGuideThreadKeepsItsOwnRules()
    {
        Fixture f;
        f.start();
        const StarPosition moon = moonNow(f.script.place);
        const SlewTarget there{moon.raDeg, moon.decDeg};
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
        QCOMPARE(f.script.sent.load(), 0);
        QCOMPARE(f.script.aborted.load(), 0);
    }
};

QTEST_GUILESS_MAIN(MoonSlewTest)
#include "moon_slew_tests.moc"
