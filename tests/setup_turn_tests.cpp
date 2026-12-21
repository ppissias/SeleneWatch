#include "guiding/guider.h"
#include "mounts/ascom_mount.h"
#include "mounts/polar_turn.h"
#include "recording/event_writer.h"
#include "session/polar_sequence.h"
#include "scripted_mount.h"

#include <QtCore/QTemporaryDir>
#include <QtTest/QTest>

#include <cmath>
#include <limits>

namespace {
using namespace std::chrono;
using State = SetupResult::State;
using Phase = PolarSequence::State;
using namespace scripted;

// Use the measured horizontal field after each arrival. No camera, solver
// installation, saved settings or real observation participates.
PolarSample syntheticSolve(const PolarPlan& plan, const MountPointing& p)
{
    QTest::qWait(100);
    const auto utc = system_clock::now();
    const auto position = polarHint(plan,{p.azimuth,p.altitude},utc-40ms);
    return {{position.raDeg,position.decDeg,1,0,false},utc,steady_clock::now(),0.08};
}

// A fresh live reading at pole home for the site and home diagnostics.
MountPointing homeReading(system_clock::time_point utc, double hourAngle = -90,
    std::uint64_t connection = 7)
{
    MountPointing p{0,40,40,0,utc,true,true,5,90,0,PierSide::East,false};
    p.hourAngleDeg = hourAngle;
    p.setupConnection = connection;
    return p;
}

// Each case has a fresh guider and temporary writer. No camera, session,
// settings or saved mount selection is consulted.
struct Fixture
{
    QTemporaryDir directory;
    QObject context;
    EventWriter writer{&context,directory.path(),size_t{1} << 20,{}};
    Script script;
    Guider guider{writer,{}};
    void start(Script::Fault fault)
    {
        script.fault = fault;
        guider.requestConnect([this] { return std::make_unique<TestMount>(script); });
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mountConnected,3000);
    }
};
} // namespace

// The optional integration case can only construct the EQMOD simulator.
// All other tests are local and independent of installed drivers.
class SetupTest final : public QObject
{
    Q_OBJECT
private slots:
    void preflight()
    {
        for (auto fault : {Script::NoAccess,Script::Parked,Script::NoAsync,Script::Flip,Script::StartupDrift})
        {
            Fixture f;
            f.start(fault);
            auto result = f.guider.requestSetupTurn(origin(),15).get();
            QCOMPARE(result.state,State::Refused);
            QCOMPARE(f.script.sent.load(),0);
            QCOMPARE(f.script.aborted.load(),0);
        }
        Fixture f;
        f.start(Script::None);
        auto p = origin();
        for (double step : {0.,4.,46.,-90.})
            QCOMPARE(f.guider.requestSetupTurn(p,step).get().state,State::Refused);
        p.raDeg += 3;
        QCOMPARE(f.guider.requestSetupTurn(p,15).get().state,State::Refused);
        p = origin();
        p.utc -= 20s;
        QCOMPARE(f.guider.requestSetupTurn(p,15).get().state,State::Refused);
        f.guider.offer({},true);
        QCOMPARE(f.guider.requestSetupTurn(origin(),15).get().state,State::Refused);
        QCOMPARE(f.script.sent.load(),0);
    }

    void arriveAndWrap()
    {
        Fixture f;
        f.start(Script::None);
        auto result = f.guider.requestSetupTurn(origin(),15).get();
        QVERIFY2(result.state == State::Arrived,result.reason.c_str());
        QVERIFY(result.position && !result.position->slewing);
        QCOMPARE(result.position->raDeg,350.);
        QCOMPARE(f.script.sent.load(),1);
        QCOMPARE(f.script.aborted.load(),0);
        QCOMPARE(f.script.pulses.load(),0);
    }

    void stopBeforeDispatch()
    {
        Fixture f;
        f.start(Script::SlowCheck);
        auto reply = f.guider.requestSetupTurn(origin(),15);
        QTRY_VERIFY(f.script.checking.load());
        f.guider.abortSetupTurn();
        QCOMPARE(reply.get().state,State::Refused);
        QCOMPARE(f.script.sent.load(),0);
        QCOMPARE(f.script.aborted.load(),0);
    }

    // Issue 1.4: slow serial ASCOM preflight reads (~3.45 s including the
    // mandatory 1.1 s stability wait) must still dispatch using the fresh
    // origin reading, while cancellation during slow preflight still refuses.
    void slowPreflightDispatch()
    {
        Fixture f;
        f.start(Script::None);
        auto p = origin();
        p.utc -= 2s; // Valid (<5 s) at submission, but >5 s old once preflight finishes.
        f.script.preflightReadDelay = 1150ms;
        const auto result = f.guider.requestSetupTurn(p,15).get();
        QVERIFY2(result.state == State::Arrived,result.reason.c_str());
        QVERIFY(result.position && result.position->raDeg == 350.);
        QCOMPARE(f.script.sent.load(),1);
        QCOMPARE(f.script.aborted.load(),0);
        QCOMPARE(f.script.pulses.load(),0);

        Fixture g;
        g.start(Script::None);
        g.script.preflightReadDelay = 1150ms;
        auto reply = g.guider.requestSetupTurn(origin(),15);
        QTest::qWait(300);
        g.guider.abortSetupTurn();
        QCOMPARE(reply.get().state,State::Refused);
        QCOMPARE(g.script.sent.load(),0);
    }

    void stopDuringMotion()
    {
        for (int action = 0; action < 5; ++action)
        {
            Fixture f;
            f.start(Script::Moving);
            auto reply = f.guider.requestSetupTurn(origin(),15);
            QTRY_VERIFY(f.guider.status().guide.setupPosition && f.guider.status().guide.mount.slewing);
            QCOMPARE(f.guider.requestSetupTurn(origin(),15).get().state,State::Refused);
            if (action == 0) f.guider.abortSetupTurn();
            if (action == 1) f.guider.requestDisconnect();
            if (action == 2) f.guider.shutdown();
            if (action == 3) f.guider.offer({},true);
            if (action == 4) f.guider.requestCalibration();
            const auto outcome = reply.get();
            QVERIFY2(outcome.state == State::Stopped,outcome.reason.c_str());
            QVERIFY(outcome.position && !outcome.position->slewing);
            QCOMPARE(f.script.sent.load(),1);
            QCOMPARE(f.script.aborted.load(),1);
            QCOMPARE(f.script.pulses.load(),0);
            if (action == 1 || action == 2) QTRY_COMPARE(f.script.disconnected.load(),1);
        }
    }

    void driverFailures()
    {
        for (auto fault : {Script::Stale,Script::Slip,Script::Dropped,Script::ThrowAfterSend,
                           Script::LateReply,Script::StuckAbort})
        {
            Fixture f;
            f.start(fault);
            auto reply = f.guider.requestSetupTurn(origin(),15);
            QTRY_VERIFY(f.script.sent.load());
            if (fault == Script::StuckAbort) f.guider.abortSetupTurn();
            const auto outcome = reply.get();
            if (fault == Script::Dropped || fault == Script::StuckAbort)
            {
                QCOMPARE(outcome.state,State::Unknown);
                QCOMPARE(f.guider.requestSetupTurn(origin(),15).get().state,State::Refused);
            }
            else
                QVERIFY2(outcome.state == State::Stopped,outcome.reason.c_str());
            QCOMPARE(f.script.aborted.load(),1);
            QCOMPARE(f.script.sent.load(),1);
        }
    }

    void simulatorConnection()
    {
        Fixture f;
        auto create = [&f]{ return std::make_unique<TestMount>(f.script); };
        f.script.fault = Script::Sequence;
        f.guider.offer({},true);
        QVERIFY(!f.guider.requestSimulatorLink(create).get().isEmpty());
        f.guider.endGuiding("Stream stopped.");
        // A read on the guide thread drains the stream-end request first.
        f.guider.requestPointing().wait();
        QVERIFY(f.guider.requestSimulatorLink(create).get().isEmpty());
        const auto first = f.guider.status().guide.setupConnection;
        QVERIFY(first);
        QVERIFY(!f.guider.requestSimulatorLink(create).get().isEmpty());
        QCOMPARE(f.script.disconnected.load(),0);
        QVERIFY(f.guider.requestSimulatorLink({},first).get().isEmpty());
        QCOMPARE(f.script.disconnected.load(),1);
        QVERIFY(f.guider.requestSimulatorLink(create).get().isEmpty());
        QVERIFY(f.guider.requestSimulatorLink({},first).get().isEmpty());
        QCOMPARE(f.script.disconnected.load(),1);
        const auto second = f.guider.status().guide.setupConnection;
        QVERIFY(second && first != second);
        QVERIFY(f.guider.requestSimulatorLink({},second).get().isEmpty());
        f.script.fault = Script::NoAccess;
        QVERIFY(!f.guider.requestSimulatorLink(create).get().isEmpty());
        QVERIFY(!f.guider.status().guide.mountConnected);
        f.start(Script::NoAccess);
        QVERIFY(!f.guider.requestSimulatorLink(create).get().isEmpty());
        QVERIFY(f.guider.status().guide.mountConnected);
        QCOMPARE(f.script.disconnected.load(),2);
        QCOMPARE(f.script.sent.load(),0);
    }

    void homeRoute()
    {
        Fixture f;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        const auto now = system_clock::now();
        const auto leg = polarDeparture(plan,-90,now);
        QVERIFY2(leg.problem.isEmpty(),qPrintable(leg.problem));
        QVERIFY(std::abs(leg.westDeg-20) < 1e-6 && std::abs(leg.decDeg-50) < 1e-6);
        QVERIFY(!polarDeparture(plan,90,now).problem.isEmpty());
        QVERIFY(!polarDeparture(plan,-75,now).problem.isEmpty());
        // A railing spike leaves the planned views clear but blocks a mount
        // which moves in declination before changing RA on its way from home.
        auto railing = plan;
        railing.horizon.lower = {{29.9,0},{30,38},{30.1,0}};
        QVERIFY(checkPolarRoute(railing,now).isEmpty());
        QVERIFY(polarDeparture(railing,-90,now).problem.contains("Home route blocked"));
        auto south = plan;
        south.latitude = -40;
        south.first = trialField({180,80},-40,70,0s);
        south.step = -15;
        const auto mirrored = polarDeparture(south,90,now);
        QVERIFY2(mirrored.problem.isEmpty(),qPrintable(mirrored.problem));
        QVERIFY(std::abs(mirrored.westDeg+20) < 1e-6 && std::abs(mirrored.decDeg+50) < 1e-6);
        auto p = f.guider.requestPointing().get();
        p.decDeg = 80;
        QCOMPARE(f.guider.requestSetupDeparture(p,20,50).get().state,State::Refused);
        plan.horizon.sectors.push_back({15,15.1});
        QVERIFY(checkPolarRoute(plan,now).isEmpty());
        QVERIFY(plan.horizon.opening(0,plan.horizon.margin).obstruction(40).isEmpty());
        PolarSequence blocked(f.guider,plan);
        blocked.approve();
        QTRY_VERIFY((blocked.poll(),blocked.state() == Phase::Failed));
        QVERIFY2(blocked.message().contains("Home route blocked"),qPrintable(blocked.message()));
        QCOMPARE(f.script.sent.load(),0);
    }

    void sequenceApprovals()
    {
        Fixture f;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        PolarSequence run(f.guider,plan);
        for (int i = 0; i < 3; ++i)
        {
            QCOMPARE(run.state(),Phase::Approval);
            QCOMPARE(f.script.sent.load(),i);
            run.approve();
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Solve || run.state() == Phase::Failed),8000);
            QVERIFY2(run.state() == Phase::Solve,qPrintable(run.message()));
            if (i == 1)
            {
                const auto old = run.attempt();
                run.solved(old,{});
                QCOMPARE(run.state(),Phase::Retry);
                run.retry();
                QTRY_VERIFY((run.poll(),run.state() == Phase::Solve));
                run.solved(old,run.samples().front());
                QCOMPARE(run.state(),Phase::Solve);
            }
            run.solved(run.attempt(),syntheticSolve(plan,*run.field()));
            QTRY_VERIFY((run.poll(),run.state() != Phase::Checking));
            QVERIFY2(run.state() != Phase::Failed,qPrintable(run.message()));
        }
        QCOMPARE(run.state(),Phase::Complete);
        QCOMPARE(f.script.sent.load(),3);
        QCOMPARE(f.script.pulses.load(),0);
        QVERIFY(run.report().correction);
    }

    void disconnectWhileWaiting()
    {
        Fixture f;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        PolarSequence run(f.guider,plan);
        run.approve();
        QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Solve),8000);
        run.solved(run.attempt(),syntheticSolve(plan,*run.field()));
        QTRY_VERIFY((run.poll(),run.state() == Phase::Approval));
        f.guider.requestDisconnect();
        QTRY_VERIFY(!f.guider.status().guide.mountConnected);
        f.start(Script::Sequence);
        run.approve();
        QTRY_VERIFY((run.poll(),run.state() == Phase::Failed));
        QVERIFY2(run.message().contains("connection changed"),qPrintable(run.message()));
        QCOMPARE(f.script.sent.load(),1);
    }

    void stopDeparture()
    {
        Fixture f;
        f.start(Script::LeavingHome);
        const auto plan = sequencePlan(f.script.longitude);
        PolarSequence run(f.guider,plan,false);
        run.approve();
        QTRY_VERIFY((run.poll(),f.guider.status().guide.mount.slewing));
        run.stop();
        QCOMPARE(run.state(),Phase::Stopping);
        QTRY_VERIFY((run.poll(),run.state() == Phase::Stopped));
        QCOMPARE(f.script.sent.load(),1);
        QCOMPARE(f.script.aborted.load(),1);
        QCOMPARE(run.attempt(),0u);
        QVERIFY(run.samples().empty());
    }

    void rejectOldExposure()
    {
        Fixture f;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        PolarSequence run(f.guider,plan,false);
        const auto old = syntheticSolve(plan,f.guider.requestPointing().get());
        run.approve();
        QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Solve),8000);
        run.solved(run.attempt(),old);
        QCOMPARE(run.state(),Phase::Failed);
        QCOMPARE(f.script.sent.load(),1);
        QVERIFY(run.samples().empty());
    }

    // A driver chosen in Guiding exposes only the live capability. Every
    // command must name the current live connection.
    void liveConnection()
    {
        Fixture f;
        f.script.live = true;
        f.start(Script::None);
        const auto guide = f.guider.status().guide;
        QVERIFY(guide.liveConnection && !guide.setupConnection);
        const auto p = f.guider.requestPointing().get();
        QCOMPARE(p.setupConnection,guide.liveConnection);
        QVERIFY(!p.hourAngleDeg); // A relative turn needs no hour angle.
        QCOMPARE(f.guider.requestSetupTurn(p,15).get().state,State::Refused);
        QCOMPARE(f.guider.requestSetupTurn(p,15,guide.liveConnection+1).get().state,State::Refused);
        QCOMPARE(f.script.sent.load(),0);
        const auto result = f.guider.requestSetupTurn(p,15,guide.liveConnection).get();
        QVERIFY2(result.state == State::Arrived,result.reason.c_str());
        QCOMPARE(result.position->raDeg,350.);
        QCOMPARE(f.script.sent.load(),1);
        QCOMPARE(f.script.pulses.load(),0);
        // A reconnect invalidates the approval even at the same coordinates.
        f.guider.requestDisconnect();
        QTRY_VERIFY(!f.guider.status().guide.mountConnected);
        f.start(Script::None);
        const auto again = f.guider.status().guide.liveConnection;
        QVERIFY(again && again != guide.liveConnection);
        QCOMPARE(f.guider.requestSetupTurn(*result.position,15,guide.liveConnection).get().state,State::Refused);
        QCOMPARE(f.script.sent.load(),1);
        // A live approval cannot drive the simulator capability.
        Fixture simulator;
        simulator.start(Script::None);
        QVERIFY(!simulator.guider.status().guide.liveConnection);
        QCOMPARE(simulator.guider.requestSetupTurn(origin(),15,1).get().state,State::Refused);
        QCOMPARE(simulator.script.sent.load(),0);
    }

    // Leaving pole home needs the driver's hour angle. A simulator-mode
    // plan cannot command a live driver.
    void liveHomeDeparture()
    {
        for (bool hourAngle : {true,false})
        {
            Fixture f;
            f.script.live = true;
            f.script.noHourAngle = !hourAngle;
            f.start(Script::Sequence);
            const auto plan = sequencePlan(f.script.longitude);
            if (hourAngle)
            {
                PolarSequence simulatorPlan(f.guider,plan,false);
                simulatorPlan.approve();
                QTRY_VERIFY_WITH_TIMEOUT((simulatorPlan.poll(),simulatorPlan.state() == Phase::Failed),8000);
                QCOMPARE(f.script.sent.load(),0);
            }
            PolarSequence run(f.guider,plan,false,f.guider.status().guide.liveConnection);
            run.approve();
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Solve || run.state() == Phase::Failed),8000);
            QVERIFY2(run.state() == (hourAngle ? Phase::Solve : Phase::Failed),qPrintable(run.message()));
            QCOMPARE(f.script.sent.load(),hourAngle ? 1 : 0);
            if (!hourAngle) QVERIFY2(run.message().contains("hour angle unavailable"),qPrintable(run.message()));
        }
    }

    void previewNeverMoves()
    {
        Fixture f;
        f.script.live = true;
        f.start(Script::Sequence);
        const auto plan = sequencePlan(f.script.longitude);
        const auto p = f.guider.requestPointing().get();
        const auto departure = checkedPolarDeparture(plan,p,system_clock::now());
        QVERIFY2(departure.problem.isEmpty(),qPrintable(departure.problem));
        const auto query = polarPrediction(plan,p,departure);
        f.script.flipAt = 2;
        QVERIFY_THROWS_EXCEPTION(PredictedFlip,f.guider.requestPointing(query).get());
        f.script.unknownAt = 3;
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,f.guider.requestPointing(query).get());
        QCOMPARE(f.guider.requestPointing(query).get().setupConnection,p.setupConnection);
        QCOMPARE(f.script.checking.load(),6);
        QCOMPARE(f.script.sent.load(),0);
        // Reading home again for the picture confirmation never moves the mount.
        QCOMPARE(f.guider.requestPointing(polarPrediction(plan,p,departure)).get().setupConnection,p.setupConnection);
        QCOMPARE(f.script.sent.load(),0);
        QCOMPARE(f.script.pulses.load(),0);
        f.script.flipAt = f.script.checking.load()+1; // Prediction changed after the plan was reviewed.
        const auto blocked = f.guider.requestSetupDeparture(p,departure.westDeg,departure.decDeg,p.setupConnection).get();
        QCOMPARE(blocked.state,State::Refused);
        QCOMPARE(f.script.sent.load(),0);
    }

    void liveSequenceHiddenHome()
    {
        Fixture f;
        f.script.live = f.script.polarMount = true;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        plan.horizon.sectors.push_back({355,5});
        QVERIFY(!polarDeparture(plan,-90,system_clock::now()).problem.isEmpty());
        plan.horizon.visibilityOnly = true;
        PolarSequence run(f.guider,plan,false,f.guider.status().guide.liveConnection);
        for (int i = 0; i < 3; ++i)
        {
            QCOMPARE(run.state(),Phase::Approval);
            QCOMPARE(f.script.sent.load(),i);
            run.approve();
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Solve || run.state() == Phase::Failed),8000);
            QVERIFY2(run.state() == Phase::Solve,qPrintable(run.message()));
            QCOMPARE(run.field()->pier,PierSide::NotApplicable);
            run.solved(run.attempt(),syntheticSolve(plan,*run.field()));
            QTRY_VERIFY((run.poll(),run.state() != Phase::Checking));
            QVERIFY2(run.state() != Phase::Failed,qPrintable(run.message()));
        }
        QCOMPARE(run.state(),Phase::Complete);
        QCOMPARE(f.script.sent.load(),3);
        QCOMPARE(f.script.pulses.load(),0);
        QVERIFY(run.report().correction);
    }

    // RA display, pole home readings and the site comparison.
    void homeAndSiteChecks()
    {
        // The same right ascension in hours, minutes and seconds and in degrees.
        QCOMPARE(polarRa(90), QString("6h 00m 00s (90.0000°)"));
        QCOMPARE(polarRa(123.456), QString("8h 13m 49s (123.4560°)"));
        QCOMPARE(polarRa(359.999), QString("0h 00m 00s (359.9990°)"));
        QCOMPARE(polarRa(360), QString("0h 00m 00s (360.0000°)"));
        QCOMPARE(polarRa(std::numeric_limits<double>::quiet_NaN()), QString("unavailable"));
        QCOMPARE(polarRa(-1), QString("unavailable"));
        QCOMPARE(polarRa(361), QString("unavailable"));
        const auto t0 = system_clock::time_point{};
        for (double hour : {-91., -90.5, -89., 89., 90.5, 91.})
            QVERIFY2(homeProblem(homeReading(t0,hour)).isEmpty(), qPrintable(QString::number(hour)));
        for (double hour : {-91.01, -88.99, 88.99, 91.01})
        {
            const auto issue = homeProblem(homeReading(t0,hour));
            QVERIFY2(issue.contains("outside −91° to −89° or +89° to +91°") && issue.contains("±90° within 1°")
                && issue.contains("LST") && issue.contains("RA"), qPrintable(issue));
            QVERIFY(issue.contains("Return the mount to pole home on the controller, then press Check home again."));
        }
        auto p = homeReading(t0);
        p.decDeg = 89.8;
        const auto declination = homeProblem(p);
        QVERIFY(declination.contains("Home declination is 89.8000°") && declination.contains("Expected 90° within 0.1°")
            && declination.contains("Return the mount to pole home"));
        p.decDeg = 89.95;
        QVERIFY(homeProblem(p).isEmpty());
        p = homeReading(t0);
        p.hourAngleDeg.reset();
        QVERIFY(homeProblem(p).contains("Home hour angle unavailable"));
        p.equatorialSystem = 2;
        QVERIFY(homeProblem(p).contains("Unsupported home coordinate system 2"));
        // Site coordinates: matching values, the exact boundary on each
        // axis, just beyond it, a sign error and unusable readings.
        auto m = homeReading(t0);
        m.latitude = 40;
        m.longitude = 10;
        QVERIFY(siteProblem(m,40,10).isEmpty());
        QVERIFY(siteProblem(m,40.05,10).isEmpty());
        QVERIFY(siteProblem(m,40,10.05).isEmpty());
        const auto lat = siteProblem(m,40.050002,10);
        QVERIFY2(lat.contains("latitude exceeds 0.05°") && lat.contains("Saved site 40.050002° N, 10.000000° E")
            && lat.contains("Mount (ASCOM) 40.000000° N, 10.000000° E")
            && lat.contains("Difference in latitude 0.050002°, longitude 0.000000°")
            && lat.contains("east positive"), qPrintable(lat));
        QVERIFY(siteProblem(m,40,10.050002).contains("longitude exceeds 0.05°"));
        QVERIFY(siteProblem(m,40.050002,10.050002).contains("latitude and longitude exceeds 0.05°"));
        QVERIFY(siteProblem(m,40,-10).contains("longitude exceeds 0.05°")); // Longitude sign error.
        m.longitude = -179.98;
        QVERIFY(siteProblem(m,40,179.98).isEmpty()); // 0.04° across the antimeridian.
        m.longitude = std::numeric_limits<double>::quiet_NaN();
        QVERIFY(siteProblem(m,40,10).contains("Mount (ASCOM) site coordinates are invalid or unavailable"));
        m.longitude = 200;
        QVERIFY(siteProblem(m,40,10).contains("invalid or unavailable"));
        m.longitude = 10;
        QVERIFY(siteProblem(m,95,10).contains("Saved site coordinates are invalid"));
        m = homeReading(t0);
        m.longitude = 10;
        QVERIFY(pointingProblem(m,40,10,t0+10s).contains("clocks differ"));
        m.sidereal = false;
        QVERIFY(pointingProblem(m,40,10,t0).contains("sidereal"));
    }

    // A verified home reading lets an hour angle that followed sidereal
    // tracking while waiting still pass as pole home.
    void trackedHome()
    {
        constexpr double rate = 360 / 86164.09;
        const auto t0 = sys_days{2026y/March/20};
        auto home = homeReading(t0,-90);
        const auto later = t0+30min;
        auto drifted = homeReading(later,-90+1800*rate);
        QVERIFY(!homeProblem(drifted).isEmpty());
        bool tracked = false;
        QVERIFY2(homeProblem(drifted,&home,&tracked).isEmpty(), qPrintable(homeProblem(drifted,&home)));
        QVERIFY(tracked);
        // Within ±1° of ±90° the ordinary at-rest check accepts it first.
        auto early = homeReading(t0+3min,-90+180*rate);
        tracked = true;
        QVERIFY(homeProblem(early,&home,&tracked).isEmpty());
        QVERIFY(!tracked);
        // Other readings do not follow sidereal tracking.
        auto off = drifted;
        off.hourAngleDeg = *drifted.hourAngleDeg+1.5;
        tracked = false;
        const auto issue = homeProblem(off,&home,&tracked);
        QVERIFY2(!tracked && issue.contains("Earlier home reading -90.0000° at 1800 s before this check")
            && issue.contains("sidereal tracking would give") && issue.contains("±1°"), qPrintable(issue));
        auto wrongDec = drifted;
        wrongDec.decDeg = 80;
        QVERIFY(homeProblem(wrongDec,&home,&tracked).contains("Home declination is 80.0000°"));
        QVERIFY(!tracked);
        auto wrongPier = drifted;
        wrongPier.pier = PierSide::West;
        tracked = false;
        QVERIFY(homeProblem(wrongPier,&home,&tracked).contains("pier side changed"));
        QVERIFY(!tracked);
        auto wrongConnection = drifted;
        wrongConnection.setupConnection++;
        tracked = false;
        QVERIFY(homeProblem(wrongConnection,&home,&tracked).contains("connection or pier side changed"));
        QVERIFY(!tracked);
        auto earlier = drifted;
        earlier.utc = t0-10s;
        tracked = false;
        QVERIFY(!homeProblem(earlier,&home,&tracked).isEmpty() && !tracked);
        // A reference that was not at home at rest is not a drift anchor.
        auto badReference = homeReading(t0,-80);
        const auto plain = homeProblem(drifted,&badReference,&tracked);
        QVERIFY(!plain.isEmpty() && !plain.contains("Earlier home reading") && !tracked);
        // The drift wraps across ±180°.
        auto plusHome = homeReading(t0,90);
        const double sixHours = 6*3600*rate;
        auto wrapped = homeReading(t0+6h,std::remainder(90+sixHours,360.));
        QVERIFY(std::abs(*wrapped.hourAngleDeg+179.75) < 1);
        tracked = false;
        QVERIFY2(homeProblem(wrapped,&plusHome,&tracked).isEmpty(), qPrintable(homeProblem(wrapped,&plusHome)));
        QVERIFY(tracked);
        // The departure geometry uses the current, drifted hour angle.
        auto plan = sequencePlan(0);
        const auto reference = checkedPolarDeparture(plan,home,t0);
        QVERIFY2(reference.problem.isEmpty(), qPrintable(reference.problem));
        QVERIFY(!reference.homeTracked && std::abs(reference.westDeg-20) < 1e-9);
        const auto moved = checkedPolarDeparture(plan,drifted,later,&home);
        QVERIFY2(moved.problem.isEmpty(), qPrintable(moved.problem));
        QVERIFY(moved.homeTracked);
        QVERIFY(std::abs(moved.westDeg-(20-1800*rate)) < 1e-6);
        QVERIFY(checkedPolarDeparture(plan,drifted,later).problem.contains("outside −91° to −89° or +89° to +91°"));
    }

    // A live run accepts a verified home reading whose hour angle followed
    // sidereal tracking while waiting, and the guide thread dispatches it.
    void liveDepartureAfterDrift()
    {
        Fixture f;
        f.script.live = true;
        f.script.driftDeg = 2.5;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        const auto guide = f.guider.status().guide;
        QVERIFY(guide.liveConnection);
        const auto p = f.guider.requestPointing().get();
        QVERIFY(p.hourAngleDeg && std::abs(*p.hourAngleDeg+87.5) < 1e-9);
        const auto now = system_clock::now();
        QVERIFY(!checkedPolarDeparture(plan,p,now).problem.isEmpty());
        auto home = p;
        home.hourAngleDeg = -90;
        home.utc -= 10min;
        const auto departure = checkedPolarDeparture(plan,p,now,&home);
        QVERIFY2(departure.problem.isEmpty(), qPrintable(departure.problem));
        QVERIFY(departure.homeTracked);
        // Without the verified home reading the sequence refuses to move.
        PolarSequence refused(f.guider,plan,false,guide.liveConnection);
        refused.approve();
        QTRY_VERIFY_WITH_TIMEOUT((refused.poll(),refused.state() == Phase::Failed),8000);
        QVERIFY2(refused.message().contains("outside −91° to −89° or +89° to +91°"),qPrintable(refused.message()));
        QCOMPARE(f.script.sent.load(),0);
        PolarSequence run(f.guider,plan,false,guide.liveConnection,home);
        for (int i = 0; i < 3; ++i)
        {
            QCOMPARE(run.state(),Phase::Approval);
            run.approve();
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Solve || run.state() == Phase::Failed),8000);
            QVERIFY2(run.state() == Phase::Solve, qPrintable(run.message()));
            run.solved(run.attempt(),syntheticSolve(plan,*run.field()));
            QTRY_VERIFY((run.poll(),run.state() != Phase::Checking));
            QVERIFY2(run.state() != Phase::Failed,qPrintable(run.message()));
        }
        QCOMPARE(run.state(),Phase::Complete);
        QCOMPARE(f.script.sent.load(),3);
        QCOMPARE(f.script.pulses.load(),0);
    }

    // Issue 1.1: a rough-aligned un-synced mount (2.1° polar error + 1.4° View 1
    // offset) completes all three views and recovers the axis, while a wildly
    // wrong solve (> 8° from the mount) is still rejected.
    void roughAlignmentSequence()
    {
        constexpr double rad = 3.14159265358979323846 / 180.0;
        struct Vec { double x, y, z; };
        const auto dot = [](Vec a, Vec b) { return a.x*b.x + a.y*b.y + a.z*b.z; };
        const auto cross = [](Vec a, Vec b) { return Vec{a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; };
        const auto rot = [&](Vec v, Vec axis, double deg) {
            const double c = std::cos(deg*rad), s = std::sin(deg*rad), k = dot(axis,v)*(1-c);
            const Vec cr = cross(axis,v);
            return Vec{v.x*c + cr.x*s + axis.x*k, v.y*c + cr.y*s + axis.y*k, v.z*c + cr.z*s + axis.z*k};
        };
        const auto enu = [&](SkyDirection d) {
            const double az = d.azimuth*rad, alt = d.altitude*rad;
            return Vec{std::cos(alt)*std::sin(az), std::cos(alt)*std::cos(az), std::sin(alt)};
        };
        const auto dir = [&](Vec v) {
            double az = std::fmod(std::atan2(v.x,v.y)/rad + 360., 360.);
            return SkyDirection{az, std::atan2(v.z, std::hypot(v.x,v.y))/rad};
        };
        const auto toJ2000 = [&](const PolarPlan& plan, Vec v, system_clock::time_point utc) {
            const auto pos = polarHint(plan, dir(v), utc);
            const double a = pos.raDeg*rad, d = pos.decDeg*rad;
            return Vec{std::cos(d)*std::cos(a), std::cos(d)*std::sin(a), std::sin(d)};
        };

        Fixture f;
        f.script.live = true;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        plan.air.pressureHpa = 0; // Geometric sky for exact comparison.
        const auto guide = f.guider.status().guide;

        // Misaligned mechanical axis: +1.5° too high, +2.0° east (~2.14° total).
        const Vec pole = enu({0, plan.latitude});
        const Vec axis = enu({2.0, plan.latitude + 1.5});
        const double expectedTotalArcmin = 60.0 * std::atan2(std::sqrt(dot(cross(axis,pole),cross(axis,pole))), dot(axis,pole)) / rad;
        // View 1 true sky is ~1.5° away from the un-synced mount's planned View 1.
        const Vec v0 = enu({plan.first.azimuth + 1.4, plan.first.altitude + 0.8});
        const Vec up0Raw = cross(v0, Vec{0,0,1});
        const double up0Len = std::sqrt(dot(up0Raw,up0Raw));
        const Vec up0{up0Raw.x/up0Len, up0Raw.y/up0Len, up0Raw.z/up0Len};

        PolarSequence run(f.guider, plan, false, guide.liveConnection);
        system_clock::time_point t0{};
        for (int i = 0; i < 3; ++i)
        {
            QCOMPARE(run.state(), Phase::Approval);
            run.approve();
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(), run.state() == Phase::Solve || run.state() == Phase::Failed), 8000);
            QVERIFY2(run.state() == Phase::Solve, qPrintable(run.message()));
            QTest::qWait(100);
            const auto utc = system_clock::now();
            const auto mid = utc - 40ms;
            if (i == 0) t0 = mid;
            const double sidereal = duration<double>(mid - t0).count() * 360.0 / 86164.09;
            const double angle = i * plan.step + sidereal;
            const Vec vi = rot(v0, axis, -angle);
            const Vec upi = rot(up0, axis, -angle);
            const auto centrePos = polarHint(plan, dir(vi), mid);
            const Vec jc = toJ2000(plan, vi, mid);
            const Vec jStep = toJ2000(plan, {vi.x + 1e-4*upi.x, vi.y + 1e-4*upi.y, vi.z + 1e-4*upi.z}, mid);
            const Vec jUp{jStep.x - jc.x, jStep.y - jc.y, jStep.z - jc.z};
            const double a = centrePos.raDeg*rad;
            const Vec jEast{-std::sin(a), std::cos(a), 0};
            const Vec jNorth = cross(jc, jEast);
            const double upAngle = std::atan2(dot(jUp, jEast), dot(jUp, jNorth)) / rad;
            const PolarSample shot{{centrePos.raDeg, centrePos.decDeg, 1.0, upAngle, false}, utc, steady_clock::now(), 0.08};
            run.solved(run.attempt(), shot);
            QTRY_VERIFY((run.poll(), run.state() != Phase::Checking));
            QVERIFY2(run.state() != Phase::Failed, qPrintable(run.message()));
        }
        QCOMPARE(run.state(), Phase::Complete);
        QVERIFY(run.report().correction);
        QVERIFY2(std::abs(run.report().correction->total - expectedTotalArcmin) < 0.5,
            qPrintable(QString("expected %1', got %2'").arg(expectedTotalArcmin).arg(run.report().correction->total)));

        // A wildly bogus solve (> 8° from the mount) is still refused.
        Fixture bad;
        bad.script.live = true;
        bad.start(Script::Sequence);
        auto badPlan = sequencePlan(bad.script.longitude);
        badPlan.air.pressureHpa = 0;
        PolarSequence rejected(bad.guider, badPlan, false, bad.guider.status().guide.liveConnection);
        rejected.approve();
        QTRY_VERIFY_WITH_TIMEOUT((rejected.poll(), rejected.state() == Phase::Solve), 8000);
        QTest::qWait(100);
        const auto utc = system_clock::now();
        const auto farPos = polarHint(badPlan, {badPlan.first.azimuth + 12.0, badPlan.first.altitude}, utc - 40ms);
        rejected.solved(rejected.attempt(), PolarSample{{farPos.raDeg, farPos.decDeg, 1, 0, false}, utc, steady_clock::now(), 0.08});
        QTRY_VERIFY((rejected.poll(), rejected.state() == Phase::Failed));
        QVERIFY2(rejected.message().contains("8°"), qPrintable(rejected.message()));
    }

    void departureDiagnostics()
    {
        const auto now = sys_days{2026y/March/20};
        auto plan = sequencePlan(0);
        const auto ok = polarDeparture(plan,-90,now);
        QVERIFY2(ok.problem.isEmpty(),qPrintable(ok.problem));
        QVERIFY(!ok.homeTracked);
        QVERIFY(polarDeparture(plan,-89.0,now).problem.isEmpty());
        QVERIFY(polarDeparture(plan,-88.99,now).problem.contains("Home hour angle -88.99°"));
        QVERIFY(polarDeparture(plan,90,now).problem.contains("Choose a first field between home and the meridian"));
        // View 1 bounds report both failed values with their allowed ranges.
        auto bad = plan;
        bad.first = {400,10};
        const auto bounds = polarDeparture(bad,-90,now);
        QVERIFY2(bounds.problem.startsWith("View 1 — check "),qPrintable(bounds.problem));
        QVERIFY(bounds.problem.contains("azimuth 400° (allowed 0° to 360°)"));
        QVERIFY(bounds.problem.contains("altitude 10° (at least 15° and below 90°)"));
        bad.first = {110,90};
        QVERIFY(polarDeparture(bad,-90,now).problem.contains("altitude 90° (at least 15° and below 90°)"));
        bad.first = {110,14.999};
        QVERIFY(polarDeparture(bad,-90,now).problem.contains("altitude 14.999°"));
        bad.first = {110,15};
        QVERIFY(!polarDeparture(bad,-90,now).problem.contains("View 1 — check"));
        // A live home reading outside ±90° ±1° shows the reading, the range
        // and the driver's LST and RA values.
        auto p = homeReading(now,-88);
        const auto issue = checkedPolarDeparture(plan,p,now);
        QVERIFY2(issue.problem.contains("Home hour angle -88.0000° is outside −91° to −89° or +89° to +91°")
            && issue.problem.contains("LST") && issue.problem.contains("RA"),qPrintable(issue.problem));
        // A mount away from pole home names the distance and the action.
        auto away = homeReading(now,-90);
        away.azimuth = 90;
        away.altitude = 30;
        const auto far = checkedPolarDeparture(plan,away,now);
        QVERIFY2(far.problem.contains("Expected within 0.5°")
            && far.problem.contains("Return the mount to pole home on the controller, then press Check home again."),
            qPrintable(far.problem));
        // A real turn discrepancy names the expected and observed changes.
        MountPointing origin{110,30,40,10,now,true,true,5,20,0,PierSide::East,false};
        PolarTurn turn(origin,15,steady_clock::time_point{});
        auto wrong = origin;
        wrong.utc = now+1s;
        wrong.raDeg = origin.raDeg-3;
        wrong.decDeg = 20.5;
        const auto message = turn.observe(wrong,steady_clock::time_point{}+1s);
        QVERIFY2(message.contains("Expected RA change -15.000°") && message.contains("Dec change 0.000°")
            && message.contains("Observed RA change -3.000°") && message.contains("Dec change 0.500°"),
            qPrintable(message));
    }

    // A visibility-only map frees travel through hidden sky but still checks
    // every settled field, and never bypasses stop or driver protections.
    void visibilityOnlyChecks()
    {
        Fixture f;
        f.start(Script::Sequence);
        auto plan = sequencePlan(f.script.longitude);
        const auto start = std::chrono::system_clock::now();
        auto hiddenPole = plan;
        hiddenPole.horizon.sectors.push_back({355,5});
        QVERIFY(checkPolarRoute(hiddenPole,start).isEmpty()); // The planned views are visible.
        const auto blocked = polarDeparture(hiddenPole,-90,start);
        QVERIFY2(blocked.problem.contains("Home route blocked at pole home"),qPrintable(blocked.problem));
        auto home = f.guider.requestPointing().get();
        QCOMPARE(checkedPolarDeparture(hiddenPole,home,start).problem,blocked.problem);
        auto choices = recommendedPolarViews(hiddenPole,start,-90);
        QVERIFY(choices.views.empty() && choices.problem.contains("Home route blocked"));
        hiddenPole.horizon.visibilityOnly = true;
        const auto allowed = polarDeparture(hiddenPole,-90,start);
        QVERIFY2(allowed.problem.isEmpty(),qPrintable(allowed.problem));
        const auto verified = checkedPolarDeparture(hiddenPole,home,start);
        QVERIFY2(verified.problem.isEmpty(),qPrintable(verified.problem));
        // A narrow blocked sector crossed only in transit is allowed...
        auto transit = plan;
        const double middle = plan.first.azimuth/2;
        transit.horizon.sectors.push_back({middle-1,middle+1});
        QVERIFY(polarDeparture(transit,-90,start).problem.contains("Home route blocked"));
        transit.horizon.visibilityOnly = true;
        QVERIFY2(polarDeparture(transit,-90,start).problem.isEmpty(),
            qPrintable(polarDeparture(transit,-90,start).problem));
        // ...but a blocked view is refused even on a visibility-only map.
        auto blockedView = plan;
        blockedView.horizon.sectors.push_back({plan.first.azimuth-2,plan.first.azimuth+2});
        blockedView.horizon.visibilityOnly = true;
        const auto target = polarDeparture(blockedView,-90,start);
        QVERIFY2(!target.problem.isEmpty() && target.problem.contains("Blocked sector"),qPrintable(target.problem));
        // A final field that drifts behind an edge during adjustment fails.
        PolarPlan arc{40,0,{110,30},15,2min,3min,{}};
        arc.horizon.visibilityOnly = true;
        const auto night = sys_days{2026y/March/20};
        const auto atTwo = trialField(arc.first,40,15,2min);
        const auto atThree = trialField(arc.first,40,15,3min);
        QVERIFY(atThree.altitude > atTwo.altitude);
        // Margin (2°) plus pointing allowance (1.1°) takes 3.1° vertically.
        arc.horizon.upper[0] = (atTwo.altitude+atThree.altitude)/2+3.1;
        QVERIFY2(checkPolarArc(arc,atTwo,0,night,0s).isEmpty(),qPrintable(checkPolarArc(arc,atTwo,0,night,0s)));
        QVERIFY(!checkPolarArc(arc,atTwo,0,night,60s).isEmpty());
        QVERIFY(!checkPolarArc(arc,atThree,0,night,0s).isEmpty());
        // A prohibited route sends no command even when the map is visibility-only.
        Fixture g;
        g.start(Script::Sequence);
        auto targetPlan = sequencePlan(g.script.longitude);
        targetPlan.horizon.visibilityOnly = true;
        targetPlan.horizon.sectors.push_back({targetPlan.first.azimuth-2,targetPlan.first.azimuth+2});
        PolarSequence blockedRun(g.guider,targetPlan,false);
        blockedRun.approve();
        QTRY_VERIFY((blockedRun.poll(),blockedRun.state() == Phase::Failed));
        QVERIFY2(blockedRun.message().contains("Blocked sector"),qPrintable(blockedRun.message()));
        QCOMPARE(g.script.sent.load(),0);
        // Stop and driver failure during motion still end a visibility-only run.
        for (auto fault : {Script::LeavingHome, Script::Dropped})
        {
            Fixture h;
            h.script.sequenceFields = true;
            h.start(fault);
            auto runPlan = sequencePlan(h.script.longitude);
            runPlan.horizon.visibilityOnly = true;
            runPlan.horizon.sectors.push_back({355,5});
            PolarSequence run(h.guider,runPlan,false);
            run.approve();
            if (fault == Script::LeavingHome)
            {
                QTRY_VERIFY_WITH_TIMEOUT((run.poll(),h.guider.status().guide.mount.slewing),8000);
                run.stop();
                QTRY_VERIFY((run.poll(),run.state() == Phase::Stopped));
                QCOMPARE(h.script.sent.load(),1);
                QCOMPARE(h.script.aborted.load(),1);
            }
            else
            {
                QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() == Phase::Unknown || run.state() == Phase::Failed),15000);
                QVERIFY2(run.state() == Phase::Unknown,qPrintable(run.message()));
            }
            QCOMPARE(h.script.pulses.load(),0);
        }
    }

    void eqmodSequence()
    {
        const auto mode = qEnvironmentVariable("SELENEWATCH_EQMOD_SEQUENCE_TEST");
        if (mode != "1" && mode != "stop")
            QSKIP("Optional isolated EQMOD sequence from simulator home");
        Fixture f;
        auto& guider = f.guider;
        guider.requestConnect(&AscomMount::setupSimulator);
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mountConnected || !guider.status().guide.mountError.empty(),10000);
        QVERIFY2(guider.status().guide.mountConnected,guider.status().guide.mountError.c_str());
        const auto plan = sequencePlan(0);
        PolarSequence run(guider,plan,false);
        const auto start = steady_clock::now();
        run.approve();
        if (mode == "stop")
        {
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(),guider.status().guide.mount.slewing ||
                run.state() == Phase::Failed),10000);
            QVERIFY2(run.state() == Phase::Moving,qPrintable(run.message()));
            run.stop();
            QTRY_VERIFY_WITH_TIMEOUT((run.poll(),run.state() != Phase::Stopping),10000);
            QVERIFY2(run.state() == Phase::Stopped,qPrintable(run.message()));
            QVERIFY(!guider.status().guide.mount.slewing);
            QVERIFY(guider.status().guide.mount.tracking);
            QCOMPARE(run.attempt(),0u);
            qInfo() << "EQMOD departure cancelled" << run.message();
            return;
        }
        int moves = 0;
        bool retry = false;
        while (true)
        {
            const auto prior = run.state();
            run.poll();
            if (prior != Phase::Moving && run.state() == Phase::Moving) ++moves;
            if (run.state() == Phase::Solve)
            {
                QVERIFY(run.field() && !run.field()->slewing);
                qInfo() << "EQMOD settled field" << run.samples().size()+1
                        << duration_cast<milliseconds>(steady_clock::now()-start).count() << "ms";
                if (!retry && run.samples().size() == 1)
                {
                    retry = true;
                    run.solved(run.attempt(),{});
                    QCOMPARE(run.state(),Phase::Retry);
                    run.retry();
                }
                else run.solved(run.attempt(),syntheticSolve(plan,*run.field()));
            }
            if (run.state() != Phase::Moving && run.state() != Phase::Checking && run.state() != Phase::Stopping)
                break;
            if (steady_clock::now()-start > 120s) run.stop();
            QTest::qWait(40);
        }
        QVERIFY2(run.state() == Phase::Complete,qPrintable(run.message()));
        QCOMPARE(moves,3);
        QCOMPARE(run.samples().size(),size_t(3));
        QCOMPARE(run.attempt(),4u);
        QVERIFY(run.report().correction);
        QCOMPARE(guider.status().guide.pulses,0);
        QVERIFY(guider.status().guide.mount.tracking);
    }

    void eqmod()
    {
        if (qEnvironmentVariable("SELENEWATCH_EQMOD_TURN_TEST") != "1")
            QSKIP("Optional EQMOD simulator only");
        Fixture f;
        auto& guider = f.guider;
        guider.requestConnect(&AscomMount::setupSimulator);
        QTRY_VERIFY_WITH_TIMEOUT(guider.status().guide.mountConnected || !guider.status().guide.mountError.empty(),10000);
        QVERIFY2(guider.status().guide.mountConnected,guider.status().guide.mountError.c_str());
        const auto initial = guider.requestPointing().get();
        QCOMPARE(guider.requestSetupTurn(initial,46).get().state,State::Refused);
        const auto unchanged = guider.requestPointing().get();
        QVERIFY(!unchanged.slewing && std::abs(std::remainder(unchanged.raDeg-initial.raDeg,360.)) < 0.02);
        qInfo() << "EQMOD 46 degree request refused before movement";
        for (int i = 0; i < 3; ++i)
        {
            const auto p = guider.requestPointing().get();
            const double step = i == 0 ? 15 : -15;
            auto reply = guider.requestSetupTurn(p,step);
            const auto start = steady_clock::now();
            bool sawMotion = false;
            auto stopRequested = start;
            while (reply.wait_for(50ms) != std::future_status::ready)
            {
                const auto status = guider.status().guide;
                if (status.mount.slewing && !sawMotion)
                {
                    sawMotion = true;
                    stopRequested = steady_clock::now();
                    if (i == 1) guider.abortSetupTurn();
                    if (i == 2) guider.requestDisconnect();
                }
                if (steady_clock::now()-start > 40s) guider.abortSetupTurn();
            }
            const auto result = reply.get();
            qInfo() << "EQMOD" << (i == 0 ? "arrival" : i == 1 ? "abort" : "disconnect")
                    << step << "degree command" << result.reason.c_str()
                    << duration_cast<milliseconds>(steady_clock::now()-(i ? stopRequested : start)).count() << "ms";
            QVERIFY2(result.state == (i == 0 ? State::Arrived : State::Stopped),result.reason.c_str());
            QVERIFY(sawMotion && result.position && !result.position->slewing);
            QVERIFY(result.position->pier == p.pier && std::abs(p.decDeg-result.position->decDeg) < 0.1);
            if (i == 2) QTRY_VERIFY(!guider.status().guide.mountConnected);
            else QVERIFY(guider.status().guide.mount.tracking);
            QCOMPARE(guider.status().guide.pulses,0);
        }
    }
};

QTEST_GUILESS_MAIN(SetupTest)
#include "setup_turn_tests.moc"
